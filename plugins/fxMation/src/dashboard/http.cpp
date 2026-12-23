#ifndef NOMINMAX  // MSVC builds already define it on the command line
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include "http.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <fstream>
#include <set>
#include <stdexcept>
#include <thread>

namespace fs = std::filesystem;

namespace fxd::http {

namespace detail {
// State shared by the Server and its connection threads, which may outlive a Server object.
struct Shared {
    std::function<void(Request&, Connection&)> handler;
    std::mutex m;
    std::condition_variable cv;
    std::set<uintptr_t> socks;  // open client sockets (guarded by m)
    int active = 0;             // connection threads running (guarded by m)
    bool stopping = false;      // guarded by m
    std::atomic<int> streams{0};
    std::atomic<int64_t> last_ms{0};
};
}  // namespace detail

namespace {

int64_t now_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

bool is_tchar(char c) {
    const unsigned char u = static_cast<unsigned char>(c);
    return std::isalnum(u) || std::string_view("!#$%&'*+-.^_`|~").find(c) != std::string_view::npos;
}

bool is_ctl(char c) {
    const unsigned char u = static_cast<unsigned char>(c);
    return u < 0x20 || u == 0x7f;
}

std::string lower(std::string_view s) {
    std::string out(s);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string_view trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
    return s;
}

int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// Header names and values must never split a line or end the header block.
std::string header_safe(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s)
        if (c != '\r' && c != '\n' && c != '\0') out.push_back(c);
    return out;
}

bool parse_query(std::string_view q, std::map<std::string, std::string>& out) {
    while (!q.empty()) {
        const size_t amp = q.find('&');
        const std::string_view pair = q.substr(0, amp);
        q = amp == std::string_view::npos ? std::string_view{} : q.substr(amp + 1);
        if (pair.empty()) continue;
        const size_t eq = pair.find('=');
        const auto k = percent_decode(pair.substr(0, eq), true);
        const auto v = percent_decode(eq == std::string_view::npos ? std::string_view{} : pair.substr(eq + 1), true);
        if (!k || !v) return false;
        if (k->find('\0') != std::string::npos || v->find('\0') != std::string::npos) return false;
        out.emplace(*k, *v);  // the first value of a repeated key wins
    }
    return true;
}

struct WsaInit {
    bool ok = false;
    WsaInit() {
        WSADATA d;
        ok = WSAStartup(MAKEWORD(2, 2), &d) == 0;
    }
    ~WsaInit() {
        if (ok) WSACleanup();
    }
};

bool winsock_ready() {
    static WsaInit init;
    return init.ok;
}

// Sockets are never inherited by child processes the dashboard starts (AI runs).
SOCKET new_socket() {
    return WSASocketW(AF_INET, SOCK_STREAM, IPPROTO_TCP, nullptr, 0, WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT);
}

void set_timeouts(SOCKET s, DWORD ms) {
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&ms), sizeof(ms));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&ms), sizeof(ms));
}

sockaddr_in loopback(uint16_t port) {
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    return a;
}

void log_error(const char* what) { std::fprintf(stderr, "fxMation-dashboard: %s\n", what); }

constexpr DWORD kIoTimeoutMs = 10000;       // one recv/send may block this long
constexpr int64_t kRequestDeadlineMs = 30000;  // the whole request must arrive within this
constexpr int kMaxConnections = 64;           // a few tabs need a handful; more is refused

void serve_connection(const std::shared_ptr<detail::Shared>& sh, SOCKET c) {
    set_timeouts(c, kIoTimeoutMs);  // a stalled client cannot hold a thread forever
    const BOOL nodelay = TRUE;      // event streams send small writes that must not wait
    setsockopt(c, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&nodelay), sizeof(nodelay));

    std::string buf;
    Request req;
    size_t used = 0;
    Parse p = Parse::incomplete;
    static thread_local char chunk[16 * 1024];
    const int64_t deadline = now_ms() + kRequestDeadlineMs;  // a trickling client cannot hold a thread
    while ((p = parse_request(buf, req, used)) == Parse::incomplete && now_ms() < deadline) {
        const int n = recv(c, chunk, int(sizeof(chunk)), 0);
        if (n <= 0) break;  // closed, timed out or failed before a whole request arrived
        buf.append(chunk, size_t(n));
    }
    {
        Connection conn(uintptr_t(c), sh);
        if (p == Parse::ok) {
            try {
                sh->handler(req, conn);
            } catch (const std::exception& e) {
                log_error(e.what());
            } catch (...) {
                log_error("unknown handler error");
            }
            if (!conn.responded()) conn.send(error_response(500, "internal error"));
        } else if (p == Parse::bad) {
            conn.send(error_response(400, "bad request"));
        } else if (p == Parse::too_large) {
            conn.send(error_response(413, "request too large"));
        }
    }
    // Graceful close: drain a little of what the client still sends, so it reads our reply instead
    // of a connection reset.
    shutdown(c, SD_SEND);
    set_timeouts(c, 200);
    const int64_t until = now_ms() + 1000;
    while (now_ms() < until && recv(c, chunk, int(sizeof(chunk)), 0) > 0) {
    }
    {
        std::lock_guard<std::mutex> lock(sh->m);
        sh->socks.erase(uintptr_t(c));
        closesocket(c);
        --sh->active;
        sh->last_ms = now_ms();
    }
    sh->cv.notify_all();
}

}  // namespace

std::optional<std::string> percent_decode(std::string_view s, bool plus_is_space) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        const char c = s[i];
        if (c == '%') {
            if (i + 2 >= s.size()) return std::nullopt;  // needs two hex digits
            const int hi = hex_value(s[i + 1]), lo = hex_value(s[i + 2]);
            if (hi < 0 || lo < 0) return std::nullopt;
            out.push_back(static_cast<char>(hi * 16 + lo));
            i += 2;
        } else if (c == '+' && plus_is_space) {
            out.push_back(' ');
        } else {
            out.push_back(c);
        }
    }
    return out;
}

Parse parse_request(std::string_view raw, Request& out, size_t& consumed) {
    const size_t end = raw.find("\r\n\r\n");
    if (end == std::string_view::npos) return raw.size() > kMaxHeader ? Parse::too_large : Parse::incomplete;
    const size_t head_len = end + 4;
    if (head_len > kMaxHeader) return Parse::too_large;
    const std::string_view head = raw.substr(0, end);

    Request r;
    // Request line: METHOD SP target SP HTTP/1.x
    const size_t eol = std::min(head.find("\r\n"), head.size());
    const std::string_view line = head.substr(0, eol);
    const size_t sp1 = line.find(' ');
    const size_t sp2 = sp1 == std::string_view::npos ? sp1 : line.find(' ', sp1 + 1);
    if (sp2 == std::string_view::npos || line.find(' ', sp2 + 1) != std::string_view::npos) return Parse::bad;
    const std::string_view method = line.substr(0, sp1), target = line.substr(sp1 + 1, sp2 - sp1 - 1),
                           version = line.substr(sp2 + 1);
    if (method.empty() || method.size() > 16 ||
        !std::all_of(method.begin(), method.end(), [](char c) { return c >= 'A' && c <= 'Z'; }))
        return Parse::bad;
    if (version != "HTTP/1.1" && version != "HTTP/1.0") return Parse::bad;
    if (target.empty() || target.front() != '/' ||
        std::any_of(target.begin(), target.end(), [](char c) { return is_ctl(c) || c == ' '; }))
        return Parse::bad;
    r.method = method;

    // Header lines: name ":" OWS value OWS. No folding, no duplicates.
    size_t pos = eol + 2;
    while (pos < head.size()) {
        const size_t next = std::min(head.find("\r\n", pos), head.size());
        const std::string_view h = head.substr(pos, next - pos);
        pos = next + 2;
        if (h.empty() || h.front() == ' ' || h.front() == '\t') return Parse::bad;
        const size_t colon = h.find(':');
        if (colon == std::string_view::npos || colon == 0) return Parse::bad;
        const std::string_view name = h.substr(0, colon), value = trim(h.substr(colon + 1));
        if (!std::all_of(name.begin(), name.end(), is_tchar)) return Parse::bad;
        if (std::any_of(value.begin(), value.end(), [](char c) { return is_ctl(c) && c != '\t'; })) return Parse::bad;
        if (!r.headers.emplace(lower(name), std::string(value)).second) return Parse::bad;
    }
    // Chunked bodies are not supported; refusing them also rules out length ambiguities.
    if (r.headers.count("transfer-encoding")) return Parse::bad;
    size_t len = 0;
    if (const auto it = r.headers.find("content-length"); it != r.headers.end()) {
        const std::string& v = it->second;
        if (v.empty() || v.size() > 12 || !std::all_of(v.begin(), v.end(), [](char c) { return c >= '0' && c <= '9'; }))
            return Parse::bad;
        const unsigned long long n = std::stoull(v);
        if (n > kMaxBody) return Parse::too_large;
        len = static_cast<size_t>(n);
    }
    if (raw.size() - head_len < len) return Parse::incomplete;
    r.body = raw.substr(head_len, len);

    // Target: path[?query]; the path is decoded once and may not hold control bytes.
    const size_t q = target.find('?');
    const auto path = percent_decode(target.substr(0, q), false);
    if (!path || std::any_of(path->begin(), path->end(), is_ctl)) return Parse::bad;
    r.path = *path;
    if (q != std::string_view::npos && !parse_query(target.substr(q + 1), r.query)) return Parse::bad;

    out = std::move(r);
    consumed = head_len + len;
    return Parse::ok;
}

std::string status_text(int status) {
    switch (status) {
        case 200: return "OK";
        case 201: return "Created";
        case 202: return "Accepted";
        case 204: return "No Content";
        case 206: return "Partial Content";
        case 302: return "Found";
        case 304: return "Not Modified";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 409: return "Conflict";
        case 413: return "Content Too Large";
        case 416: return "Range Not Satisfiable";
        case 421: return "Misdirected Request";
        case 423: return "Locked";
        case 429: return "Too Many Requests";
        case 500: return "Internal Server Error";
        case 501: return "Not Implemented";
        case 503: return "Service Unavailable";
        default: return "Status";
    }
}

namespace {
// Status line and headers, up to and including the blank line.
std::string serialize_head(const Response& r, uint64_t content_length) {
    std::string s = "HTTP/1.1 " + std::to_string(r.status) + " " + status_text(r.status) + "\r\n";
    if (!r.type.empty()) s += "Content-Type: " + header_safe(r.type) + "\r\n";
    s += "Content-Length: " + std::to_string(content_length) + "\r\n";
    s += "Connection: close\r\n"
         "Cache-Control: no-store\r\n"
         "X-Content-Type-Options: nosniff\r\n"
         "Referrer-Policy: no-referrer\r\n"
         "X-Frame-Options: SAMEORIGIN\r\n";
    for (const auto& [k, v] : r.headers) s += header_safe(k) + ": " + header_safe(v) + "\r\n";
    s += "\r\n";
    return s;
}
}  // namespace

std::string serialize(const Response& r) { return serialize_head(r, r.body.size()) + r.body; }

ByteRange parse_range(std::string_view header, uint64_t size) {
    ByteRange full;
    constexpr std::string_view kUnit = "bytes=";
    if (header.substr(0, kUnit.size()) != kUnit) return full;
    const std::string_view spec = header.substr(kUnit.size());
    const size_t dash = spec.find('-');
    if (dash == std::string_view::npos || spec.find('-', dash + 1) != std::string_view::npos) return full;
    // Up to 18 digits: no overflow, and far beyond any capture file.
    auto number = [](std::string_view s, uint64_t& out) {
        if (s.empty() || s.size() > 18 || !std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; }))
            return false;
        out = std::stoull(std::string(s));
        return true;
    };
    const std::string_view a = spec.substr(0, dash), b = spec.substr(dash + 1);
    uint64_t first = 0, last = 0;
    ByteRange r;
    r.kind = ByteRange::partial;
    if (a.empty()) {  // "-n": the last n bytes
        if (!number(b, last)) return full;
        if (last == 0 || size == 0) return {ByteRange::unsatisfiable, 0, 0};
        r.first = last >= size ? 0 : size - last;
        r.last = size - 1;
        return r;
    }
    if (!number(a, first)) return full;
    if (!b.empty()) {
        if (!number(b, last)) return full;
        if (last < first) return full;  // invalid: ignored, as RFC 9110 asks
    } else {
        last = UINT64_MAX;
    }
    if (first >= size) return {ByteRange::unsatisfiable, 0, 0};
    r.first = first;
    r.last = std::min(last, size - 1);
    return r;
}

Response json_response(int status, const nlohmann::json& j) {
    Response r;
    r.status = status;
    r.body = j.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
    return r;
}

Response error_response(int status, std::string_view message) {
    return json_response(status, {{"error", std::string(message)}});
}

std::string sse_event(std::string_view event, std::string_view data) {
    std::string s = "event: " + header_safe(event) + "\n";
    size_t start = 0;
    for (size_t i = 0; i <= data.size(); ++i) {
        if (i < data.size() && data[i] != '\n' && data[i] != '\r') continue;
        s += "data: ";
        s += data.substr(start, i - start);
        s += "\n";
        if (i + 1 < data.size() && data[i] == '\r' && data[i + 1] == '\n') ++i;
        start = i + 1;
    }
    s += "\n";
    return s;
}

std::optional<std::string> mime_for(const fs::path& p) {
    static const std::map<std::string, std::string> kTypes = {
        {".html", "text/html; charset=utf-8"},
        {".htm", "text/html; charset=utf-8"},
        {".js", "text/javascript; charset=utf-8"},
        {".mjs", "text/javascript; charset=utf-8"},
        {".css", "text/css; charset=utf-8"},
        {".json", "application/json; charset=utf-8"},
        {".txt", "text/plain; charset=utf-8"},
        {".md", "text/plain; charset=utf-8"},
        {".png", "image/png"},
        {".svg", "image/svg+xml"},
        {".jpg", "image/jpeg"},
        {".jpeg", "image/jpeg"},
        {".gif", "image/gif"},
        {".webp", "image/webp"},
        {".ico", "image/x-icon"},
        {".mp4", "video/mp4"},
        {".woff2", "font/woff2"},
        {".ttf", "font/ttf"},
        {".otf", "font/otf"},
        {".ttf", "font/ttf"},
        {".otf", "font/otf"},
    };
    const auto it = kTypes.find(lower(p.extension().string()));
    if (it == kTypes.end()) return std::nullopt;
    return it->second;
}

std::optional<fs::path> safe_static_path(const fs::path& root, std::string_view url_path) {
    const auto decoded = percent_decode(url_path, false);
    if (!decoded || decoded->empty() || decoded->front() != '/') return std::nullopt;
    const std::string& s = *decoded;
    // Backslashes, drive letters / NTFS streams (':') and wildcard or control bytes never name a page.
    for (char c : s)
        if (is_ctl(c) || std::string_view("\\:*?\"<>|").find(c) != std::string_view::npos) return std::nullopt;
    fs::path p = root;
    size_t start = 1;
    while (true) {
        const size_t slash = s.find('/', start);
        const std::string seg = s.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
        // Windows drops trailing dots and spaces from names, so "a.js." would alias "a.js": refuse.
        if (seg.empty() || seg == "." || seg == ".." || seg.back() == '.' || seg.back() == ' ') return std::nullopt;
        p /= fs::path(std::u8string(seg.begin(), seg.end()));
        if (slash == std::string::npos) break;
        start = slash + 1;
    }
    std::error_code ec;
    if (!fs::is_regular_file(p, ec)) return std::nullopt;
    const fs::path real = fs::canonical(p, ec);
    if (ec) return std::nullopt;
    const fs::path real_root = fs::canonical(root, ec);
    if (ec) return std::nullopt;
    // Inside the root, also after links and junctions are resolved.
    auto r = real_root.begin();
    auto f = real.begin();
    for (; r != real_root.end(); ++r, ++f)
        if (f == real.end() || *f != *r) return std::nullopt;
    if (f == real.end()) return std::nullopt;
    return real;
}

// ---- Connection -------------------------------------------------------------------------------

Connection::Connection(uintptr_t sock, std::shared_ptr<detail::Shared> shared)
    : sock_(sock), shared_(std::move(shared)) {}

Connection::~Connection() {
    if (streaming_) --shared_->streams;
}

bool Connection::write_locked(std::string_view bytes) {
    if (failed_) return false;
    while (!bytes.empty()) {
        const int chunk = int(std::min<size_t>(bytes.size(), 64 * 1024));
        const int n = ::send(SOCKET(sock_), bytes.data(), chunk, 0);
        if (n <= 0) {
            failed_ = true;
            return false;
        }
        bytes.remove_prefix(size_t(n));
    }
    return true;
}

// The checks of responded_/streaming_ and the write happen under one lock, so two threads can never
// both answer, and an event can never go out before the stream's header.
bool Connection::send(const Response& r) {
    const std::string bytes = serialize(r);
    std::lock_guard<std::mutex> lock(write_mutex_);
    if (responded_) return false;
    responded_ = true;
    return write_locked(bytes);
}

bool Connection::send_file(const Response& head, const fs::path& file, uint64_t offset, uint64_t length) {
    // Opened before answering, so a file that vanished still gets a clean error reply from the caller.
    std::ifstream in(file, std::ios::binary);
    if (in) in.seekg(std::streamoff(offset));
    if (!in) return false;
    const std::string bytes = serialize_head(head, length);
    std::lock_guard<std::mutex> lock(write_mutex_);
    if (responded_) return false;
    responded_ = true;
    if (!write_locked(bytes)) return false;
    std::vector<char> chunk(64 * 1024);
    while (length > 0) {
        const size_t want = size_t(std::min<uint64_t>(length, chunk.size()));
        in.read(chunk.data(), std::streamsize(want));
        const size_t got = size_t(in.gcount());
        if (got == 0) {
            failed_ = true;  // shorter than promised: the client sees the connection end early
            return false;
        }
        if (!write_locked(std::string_view(chunk.data(), got))) return false;
        length -= got;
    }
    return true;
}

bool Connection::begin_sse() {
    std::lock_guard<std::mutex> lock(write_mutex_);
    if (responded_) return false;
    responded_ = true;
    streaming_ = true;
    ++shared_->streams;
    return write_locked(
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: text/event-stream; charset=utf-8\r\n"
        "Cache-Control: no-store\r\n"
        "Connection: keep-alive\r\n"
        "X-Content-Type-Options: nosniff\r\n"
        "\r\n");
}

bool Connection::sse(std::string_view event, std::string_view data) {
    const std::string bytes = sse_event(event, data);
    std::lock_guard<std::mutex> lock(write_mutex_);
    return streaming_ && write_locked(bytes);
}

bool Connection::sse_comment(std::string_view text) {
    const std::string bytes = ": " + header_safe(text) + "\n\n";
    std::lock_guard<std::mutex> lock(write_mutex_);
    return streaming_ && write_locked(bytes);
}

// ---- Server -----------------------------------------------------------------------------------

Server::Server(uint16_t port, Handler handler)
    : listener_(uintptr_t(INVALID_SOCKET)), shared_(std::make_shared<detail::Shared>()) {
    shared_->handler = std::move(handler);
    shared_->last_ms = now_ms();
    if (!winsock_ready()) throw std::runtime_error("Winsock could not start");
    const SOCKET s = new_socket();
    if (s == INVALID_SOCKET) throw std::runtime_error("socket() failed: " + std::to_string(WSAGetLastError()));
    const BOOL excl = TRUE;  // no other process may bind the same port while we hold it
    setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&excl), sizeof(excl));
    sockaddr_in addr = loopback(port);
    if (bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 || listen(s, SOMAXCONN) != 0) {
        const int err = WSAGetLastError();
        closesocket(s);
        throw std::runtime_error("cannot listen on 127.0.0.1:" + std::to_string(port) + " (error " +
                                 std::to_string(err) + ")");
    }
    int len = sizeof(addr);
    getsockname(s, reinterpret_cast<sockaddr*>(&addr), &len);
    port_ = ntohs(addr.sin_port);
    listener_ = uintptr_t(s);
}

Server::~Server() {
    if (SOCKET(listener_) != INVALID_SOCKET) closesocket(SOCKET(listener_));
    std::unique_lock<std::mutex> lock(shared_->m);
    shared_->stopping = true;
    for (uintptr_t c : shared_->socks) shutdown(SOCKET(c), SD_BOTH);
    shared_->cv.wait_for(lock, std::chrono::seconds(5), [&] { return shared_->active == 0; });
}

void Server::run(const std::atomic<bool>& stop) {
    const SOCKET ls = SOCKET(listener_);
    while (!stop && ls != INVALID_SOCKET) {
        fd_set rd;
        FD_ZERO(&rd);
        FD_SET(ls, &rd);
        timeval tv{0, 100 * 1000};
        const int n = select(0, &rd, nullptr, nullptr, &tv);
        if (n == SOCKET_ERROR) {
            log_error(("select() failed: " + std::to_string(WSAGetLastError())).c_str());
            break;
        }
        if (n == 0) continue;
        const SOCKET c = accept(ls, nullptr, nullptr);
        if (c == INVALID_SOCKET) continue;
        SetHandleInformation(reinterpret_cast<HANDLE>(c), HANDLE_FLAG_INHERIT, 0);
        {
            std::lock_guard<std::mutex> lock(shared_->m);
            if (shared_->active >= kMaxConnections) {
                closesocket(c);
                continue;
            }
            shared_->socks.insert(uintptr_t(c));
            ++shared_->active;
        }
        try {
            std::thread([sh = shared_, c] { serve_connection(sh, c); }).detach();
        } catch (const std::exception& e) {
            log_error(e.what());
            std::lock_guard<std::mutex> lock(shared_->m);
            shared_->socks.erase(uintptr_t(c));
            closesocket(c);
            --shared_->active;
        }
    }
    if (ls != INVALID_SOCKET) closesocket(ls);
    listener_ = uintptr_t(INVALID_SOCKET);
    // End every open connection (event streams see their next write fail) and wait for the threads.
    std::unique_lock<std::mutex> lock(shared_->m);
    shared_->stopping = true;
    for (uintptr_t c : shared_->socks) shutdown(SOCKET(c), SD_BOTH);
    shared_->cv.wait_for(lock, std::chrono::seconds(5), [&] { return shared_->active == 0; });
}

bool Server::wait_connections(int ms) {
    std::unique_lock<std::mutex> lock(shared_->m);
    return shared_->cv.wait_for(lock, std::chrono::milliseconds(ms), [&] { return shared_->active == 0; });
}

int Server::open_streams() const { return shared_->streams.load(); }

int64_t Server::idle_ms() const {
    std::lock_guard<std::mutex> lock(shared_->m);
    if (shared_->active > 0) return 0;
    return now_ms() - shared_->last_ms.load();
}

// ---- Client -----------------------------------------------------------------------------------

ClientReply http_request(uint16_t port, std::string_view method, std::string_view path,
                         std::vector<std::pair<std::string, std::string>> headers, std::string_view body) {
    ClientReply reply;
    if (!winsock_ready()) return reply;
    const SOCKET s = new_socket();
    if (s == INVALID_SOCKET) return reply;
    set_timeouts(s, kIoTimeoutMs);
    sockaddr_in addr = loopback(port);
    if (connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        closesocket(s);
        return reply;
    }
    bool has_host = false, has_len = false, has_conn = false;
    for (const auto& [k, v] : headers) {
        const std::string l = lower(k);
        has_host |= l == "host";
        has_len |= l == "content-length";
        has_conn |= l == "connection";
    }
    std::string req = std::string(method) + " " + std::string(path) + " HTTP/1.1\r\n";
    if (!has_host) req += "Host: 127.0.0.1:" + std::to_string(port) + "\r\n";
    for (const auto& [k, v] : headers) req += k + ": " + v + "\r\n";
    if (!has_len && (!body.empty() || (method != "GET" && method != "HEAD")))
        req += "Content-Length: " + std::to_string(body.size()) + "\r\n";
    if (!has_conn) req += "Connection: close\r\n";
    req += "\r\n";
    req += body;
    // A failed send is not fatal: the server may answer (413) before reading everything.
    for (std::string_view rest = req; !rest.empty();) {
        const int n = ::send(s, rest.data(), int(std::min<size_t>(rest.size(), 64 * 1024)), 0);
        if (n <= 0) break;
        rest.remove_prefix(size_t(n));
    }
    std::string raw;
    char buf[16 * 1024];
    for (int n; (n = recv(s, buf, int(sizeof(buf)), 0)) > 0;) raw.append(buf, size_t(n));
    closesocket(s);

    const size_t end = raw.find("\r\n\r\n");
    if (end == std::string::npos || raw.rfind("HTTP/1.", 0) != 0) return reply;
    const size_t sp = raw.find(' ');
    if (sp == std::string::npos || sp + 4 > end) return reply;
    try {
        reply.status = std::stoi(raw.substr(sp + 1, 3));
    } catch (const std::exception&) {
        return reply;
    }
    size_t pos = raw.find("\r\n") + 2;
    while (pos < end) {
        const size_t next = raw.find("\r\n", pos);
        const std::string_view h = std::string_view(raw).substr(pos, next - pos);
        pos = next + 2;
        const size_t colon = h.find(':');
        if (colon == std::string_view::npos) continue;
        std::string& slot = reply.headers[lower(h.substr(0, colon))];
        if (!slot.empty()) slot += ", ";
        slot += trim(h.substr(colon + 1));
    }
    reply.body = raw.substr(end + 4);
    if (const auto it = reply.headers.find("content-length"); it != reply.headers.end()) {
        try {
            const size_t n = std::stoul(it->second);
            if (n < reply.body.size()) reply.body.resize(n);
        } catch (const std::exception&) {
        }
    }
    return reply;
}

}  // namespace fxd::http
