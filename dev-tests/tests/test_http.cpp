// Tests of the dashboard's HTTP layer (plugins/fxMation/src/dashboard): request parsing and limits,
// static path safety, MIME table, SSE framing, auth rules (Host, token, mutation guard), and a real
// loopback Server: a round trip, the route dispatcher's error mapping, and an SSE stream whose client
// goes away.
#ifndef NOMINMAX  // MSVC builds already define it on the command line
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "app.h"
#include "auth.h"
#include "http.h"
#include "tests/check.h"

namespace fs = std::filesystem;
using namespace fxd;

static void test_parse_basic() {
    http::Request r;
    size_t used = 0;
    const std::string raw = "GET /api/x?a=1&b=%C3%A1 HTTP/1.1\r\nHost: 127.0.0.1:5\r\nX-Thing:  v \r\n\r\n";
    CHECK(http::parse_request(raw, r, used) == http::Parse::ok);
    CHECK(used == raw.size());
    CHECK(r.method == "GET" && r.path == "/api/x");
    CHECK(r.query["a"] == "1" && r.query["b"] == "\xC3\xA1");  // "á"
    CHECK(r.headers["host"] == "127.0.0.1:5" && r.headers["x-thing"] == "v");
    CHECK(r.body.empty());

    // A body of exactly Content-Length bytes completes the request.
    const std::string post = "POST /p HTTP/1.1\r\nContent-Length: 5\r\n\r\nhello";
    CHECK(http::parse_request(post, r, used) == http::Parse::ok);
    CHECK(r.method == "POST" && r.body == "hello" && used == post.size());
}

static void test_parse_incomplete() {
    http::Request r;
    size_t used = 0;
    CHECK(http::parse_request("GET / HTTP/1.1\r\nHost: x\r\n", r, used) == http::Parse::incomplete);
    CHECK(http::parse_request("", r, used) == http::Parse::incomplete);
    CHECK(http::parse_request("POST / HTTP/1.1\r\nContent-Length: 10\r\n\r\nshort", r, used) ==
          http::Parse::incomplete);
}

static void test_parse_limits() {
    http::Request r;
    size_t used = 0;
    std::string big = "GET / HTTP/1.1\r\n";
    while (big.size() < 17 * 1024) big += "X-Pad: " + std::string(100, 'a') + "\r\n";
    CHECK(http::parse_request(big, r, used) == http::Parse::too_large);           // no blank line yet
    CHECK(http::parse_request(big + "\r\n", r, used) == http::Parse::too_large);  // complete but too big
    CHECK(http::parse_request("POST / HTTP/1.1\r\nContent-Length: 2000000\r\n\r\n", r, used) ==
          http::Parse::too_large);
}

static void test_parse_bad() {
    http::Request r;
    size_t used = 0;
    for (const char* raw : {
             "GARBAGE\r\n\r\n",
             "GET noslash HTTP/1.1\r\n\r\n",
             "GET / HTTP/2.0\r\n\r\n",
             "get / HTTP/1.1\r\n\r\n",
             "GET / HTTP/1.1\r\nNoColon\r\n\r\n",
             "GET / HTTP/1.1\r\n Folded: x\r\n\r\n",
             "POST / HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n",
             "POST / HTTP/1.1\r\nContent-Length: 1\r\nContent-Length: 1\r\n\r\nx",
             "POST / HTTP/1.1\r\nContent-Length: -1\r\n\r\n",
             "GET / HTTP/1.1\r\nHost: a\r\nHost: b\r\n\r\n",
             "GET /a%zz HTTP/1.1\r\n\r\n",
             "GET /a%00b HTTP/1.1\r\n\r\n",
             "GET /?q=%G1 HTTP/1.1\r\n\r\n",
         }) {
        const http::Parse p = http::parse_request(raw, r, used);
        if (p != http::Parse::bad) std::fprintf(stderr, "not bad: %s\n", raw);
        CHECK(p == http::Parse::bad);
    }
}

// What a server without any guard would open for `url`: decode, treat '\' as '/', join to the root
// (or take a drive path as it is). Used to prove each attack below really reaches a file.
static bool naive_reaches(const fs::path& root, const std::string& url) {
    const auto d = http::percent_decode(url, false);
    if (!d) return false;
    std::string s = *d;
    for (char& c : s)
        if (c == '\\') c = '/';
    while (!s.empty() && s.front() == '/') s.erase(0, 1);
    const fs::path p = s.size() > 1 && s[1] == ':' ? fs::path(s) : root / fs::path(s);
    std::error_code ec;
    return fs::is_regular_file(p, ec);
}

// A directory junction (no admin rights needed, unlike symbolic links). False when it cannot be made.
static bool make_junction(const fs::path& link, const fs::path& target) {
    std::wstring cmd = L"cmd.exe /d /c mklink /J \"" + link.wstring() + L"\" \"" + target.wstring() + L"\" >nul 2>&1";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
        return false;
    WaitForSingleObject(pi.hProcess, 10000);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    std::error_code ec;
    return fs::is_directory(link, ec);
}

static void test_static_paths() {
    // base/root is the served folder; base/fxmation-secret.txt and base/outside/ sit beside it.
    const fs::path base = fs::temp_directory_path() / "fxmation-http-test";
    const fs::path root = base / "root";
    fs::remove_all(base);
    fs::create_directories(root / "a");
    fs::create_directories(base / "outside");
    std::ofstream(root / "app.js") << "x";
    std::ofstream(root / "a" / "b.css") << "y";
    const fs::path secret = base / "fxmation-secret.txt";
    std::ofstream(secret) << "secret";
    std::ofstream(base / "outside" / "secret2.txt") << "secret";

    const auto ok = http::safe_static_path(root, "/app.js");
    CHECK(ok && fs::exists(*ok) && ok->filename() == "app.js");
    CHECK(http::safe_static_path(root, "/a/b.css").has_value());

    // Every form of escaping the root, each aimed at a real file outside it.
    const std::string abs_fwd = secret.generic_string();  // C:/Users/.../fxmation-secret.txt
    std::string abs_back = abs_fwd;
    for (char& c : abs_back)
        if (c == '/') c = '\\';
    const std::vector<std::string> escapes = {
        "/../fxmation-secret.txt",
        "/%2e%2e/fxmation-secret.txt",
        "/%2E%2E/fxmation-secret.txt",
        "/..%2ffxmation-secret.txt",
        "/a/../../fxmation-secret.txt",
        "/a/%2e%2e/%2e%2e/fxmation-secret.txt",
        "/..\\fxmation-secret.txt",
        "/a\\..\\..\\fxmation-secret.txt",
        "/%2e%2e%5cfxmation-secret.txt",
        "/a%5c..%5c..%5cfxmation-secret.txt",
        "/" + abs_fwd,   // drive letter
        "/" + abs_back,  // drive letter, backslashes
        abs_fwd,         // absolute, no leading slash
    };
    for (const std::string& url : escapes) {
        if (!naive_reaches(root, url)) std::fprintf(stderr, "test bug, reaches nothing: %s\n", url.c_str());
        CHECK(naive_reaches(root, url));
        const auto p = http::safe_static_path(root, url);
        if (p) std::fprintf(stderr, "accepted: %s\n", url.c_str());
        CHECK(!p);
    }
    // A junction inside the root that points outside it: only the canonical-containment check stops it.
    if (make_junction(root / "link", base / "outside")) {
        CHECK(naive_reaches(root, "/link/secret2.txt"));
        CHECK(!http::safe_static_path(root, "/link/secret2.txt"));
    } else {
        std::fprintf(stderr, "test_http: skipped the junction case (mklink /J failed)\n");
    }

    // Malformed or non-file paths inside the root.
    for (const char* bad : {"/app.js%00.png", "/missing.js", "/", "/a", "/a/../app.js", "/./app.js", "//app.js",
                            "app.js", "/app.js.", "/app.js::$DATA", "/a/%2e%2e/app.js", "/%zz"}) {
        const auto p = http::safe_static_path(root, bad);
        if (p) std::fprintf(stderr, "accepted: %s\n", bad);
        CHECK(!p);
    }
    std::error_code ec;
    fs::remove(root / "link", ec);  // the junction only, never its target's contents
    fs::remove_all(base, ec);

    CHECK(http::mime_for("a/index.html").value_or("").rfind("text/html", 0) == 0);
    CHECK(http::mime_for("x.PNG").value_or("") == "image/png");
    CHECK(http::mime_for("x.js").value_or("").rfind("text/javascript", 0) == 0);
    CHECK(!http::mime_for("x.exe") && !http::mime_for("noext"));
}

static http::Request with_headers(std::initializer_list<std::pair<const char*, std::string>> h,
                                  const char* method = "GET") {
    http::Request r;
    r.method = method;
    r.path = "/api/ping";
    for (const auto& [k, v] : h) r.headers[k] = v;
    return r;
}

static void test_auth_rules() {
    const std::string tok = auth::new_token();
    CHECK(tok.size() == 64 && tok.find_first_not_of("0123456789abcdef") == std::string::npos);
    CHECK(auth::new_token() != tok);

    // Host
    CHECK(auth::host_ok(with_headers({{"host", "127.0.0.1:8123"}}), 8123));
    CHECK(!auth::host_ok(with_headers({{"host", "127.0.0.1:8124"}}), 8123));
    CHECK(!auth::host_ok(with_headers({{"host", "localhost:8123"}}), 8123));
    CHECK(!auth::host_ok(with_headers({{"host", "127.0.0.1"}}), 8123));
    CHECK(!auth::host_ok(with_headers({}), 8123));

    // Token: header or cookie, exact match only.
    CHECK(auth::authenticated(with_headers({{"x-fx-token", tok}}), tok));
    CHECK(auth::authenticated(with_headers({{"cookie", "a=b; fx_session=" + tok + "; c=d"}}), tok));
    CHECK(auth::authenticated(with_headers({{"cookie", "fx_session=" + tok}}), tok));
    CHECK(!auth::authenticated(with_headers({}), tok));
    CHECK(!auth::authenticated(with_headers({{"x-fx-token", tok.substr(1)}}), tok));  // other length
    CHECK(!auth::authenticated(with_headers({{"x-fx-token", tok + "0"}}), tok));
    CHECK(!auth::authenticated(with_headers({{"x-fx-token", std::string(64, '0')}}), tok));
    CHECK(!auth::authenticated(with_headers({{"x-fx-token", ""}}), tok));
    CHECK(!auth::authenticated(with_headers({{"cookie", "fx_session=" + tok + "x"}}), tok));
    CHECK(!auth::authenticated(with_headers({{"cookie", "xfx_session=" + tok}}), tok));
    CHECK(!auth::authenticated(with_headers({{"cookie", "a=" + tok}}), tok));
    CHECK(!auth::authenticated(with_headers({{"x-fx-token", ""}}), ""));  // an empty token never matches

    // Mutation guard
    CHECK(auth::mutation_ok(with_headers({{"x-fx-request", "1"}}, "POST"), 8123));
    CHECK(auth::mutation_ok(with_headers({{"x-fx-request", "1"}, {"origin", "http://127.0.0.1:8123"}}, "POST"), 8123));
    CHECK(!auth::mutation_ok(with_headers({}, "POST"), 8123));
    CHECK(!auth::mutation_ok(with_headers({{"x-fx-request", "0"}}, "POST"), 8123));
    CHECK(!auth::mutation_ok(with_headers({{"x-fx-request", "1"}, {"origin", "http://localhost:8123"}}, "POST"), 8123));
    CHECK(!auth::mutation_ok(with_headers({{"x-fx-request", "1"}, {"origin", "http://127.0.0.1:9"}}, "POST"), 8123));
    CHECK(!auth::mutation_ok(with_headers({{"x-fx-request", "1"}, {"origin", "null"}}, "POST"), 8123));
    CHECK(!auth::mutation_ok(with_headers({{"x-fx-request", "1"}, {"sec-fetch-site", "cross-site"}}, "POST"), 8123));
    CHECK(auth::mutation_ok(with_headers({{"x-fx-request", "1"}, {"sec-fetch-site", "same-origin"}}, "POST"), 8123));
}

static void test_sse_format() {
    CHECK(http::sse_event("lcd", "a\nb") == "event: lcd\ndata: a\ndata: b\n\n");
    CHECK(http::sse_event("s", "x") == "event: s\ndata: x\n\n");
    CHECK(http::sse_event("s", "a\r\nb") == "event: s\ndata: a\ndata: b\n\n");  // CR never ends up raw

    http::Response r = http::json_response(201, {{"ok", true}});
    r.headers.push_back({"X-A", "b\r\nInjected: 1"});
    const std::string s = http::serialize(r);
    CHECK(s.rfind("HTTP/1.1 201 Created\r\n", 0) == 0);
    CHECK(s.find("Content-Length: 11\r\n") != std::string::npos);
    CHECK(s.find("\r\nInjected") == std::string::npos);  // header values cannot split lines
    CHECK(s.size() >= 11 && s.substr(s.size() - 11) == "{\"ok\":true}");
    const http::Response e = http::error_response(404, "nope");
    CHECK(e.status == 404 && nlohmann::json::parse(e.body)["error"] == "nope");
}

// One Server on a loopback port; run() in a thread until stop.
struct LiveServer {
    std::atomic<bool> stop{false};
    http::Server server;
    std::thread th;
    explicit LiveServer(http::Server::Handler h) : server(0, std::move(h)) {
        th = std::thread([this] { server.run(stop); });
    }
    ~LiveServer() {
        stop = true;
        th.join();
    }
};

static void test_server_roundtrip() {
    LiveServer s([](http::Request& req, http::Connection& c) {
        c.send(http::json_response(200, {{"path", req.path}, {"body", req.body}, {"q", req.query["k"]}}));
    });
    CHECK(s.server.port() != 0);
    http::ClientReply r = http::http_request(s.server.port(), "POST", "/echo?k=v", {{"X-A", "1"}}, "hi");
    CHECK(r.status == 200);
    const auto j = nlohmann::json::parse(r.body, nullptr, false);
    CHECK(!j.is_discarded() && j["path"] == "/echo" && j["body"] == "hi" && j["q"] == "v");
    CHECK(r.headers["content-type"].rfind("application/json", 0) == 0);

    // A declared body over the limit is refused before it is read.
    const http::ClientReply big = http::http_request(s.server.port(), "POST", "/x", {{"Content-Length", "2000000"}});
    CHECK(big.status == 413);
    // Garbage is a 400.
    const http::ClientReply bad = http::http_request(s.server.port(), "GET", "/a%zz");
    CHECK(bad.status == 400);
}

// The App's dispatcher: Host first, then token, mutation guard, routes, ApiError mapping.
static void test_app_dispatch() {
    const std::string tok = auth::new_token();
    App app(fs::temp_directory_path(), tok, [] {});
    app.route("GET", "/api/boom", [](http::Request&, http::Connection&) -> http::Response {
        throw ApiError(409, "busy right now");
    });
    app.route("GET", "/api/oops", [](http::Request&, http::Connection&) -> http::Response {
        throw std::runtime_error("C:\\secret\\path leaked");
    });
    app.route("POST", "/api/items/*", [](http::Request& r, http::Connection&) {
        return http::json_response(200, {{"path", r.path}});
    });
    LiveServer s([&app](http::Request& r, http::Connection& c) { app.handle(r, c); });
    app.set_port(s.server.port());
    const uint16_t port = s.server.port();
    const std::pair<std::string, std::string> auth_h{"X-FX-Token", tok};

    CHECK(http::http_request(port, "GET", "/api/ping").status == 401);
    CHECK(http::http_request(port, "GET", "/api/ping", {auth_h}).status == 200);
    CHECK(http::http_request(port, "GET", "/api/ping", {auth_h, {"Host", "evil.example:1"}}).status == 421);
    const http::ClientReply boom = http::http_request(port, "GET", "/api/boom", {auth_h});
    CHECK(boom.status == 409 && nlohmann::json::parse(boom.body)["error"] == "busy right now");
    const http::ClientReply oops = http::http_request(port, "GET", "/api/oops", {auth_h});
    CHECK(oops.status == 500 && oops.body.find("secret") == std::string::npos);
    CHECK(http::http_request(port, "GET", "/api/nothing", {auth_h}).status == 404);
    CHECK(http::http_request(port, "GET", "/api/items/3", {auth_h}).status == 405);
    CHECK(http::http_request(port, "POST", "/api/items/3", {auth_h}).status == 403);
    const http::ClientReply item = http::http_request(port, "POST", "/api/items/3", {auth_h, {"X-FX-Request", "1"}});
    CHECK(item.status == 200 && nlohmann::json::parse(item.body)["path"] == "/api/items/3");
}

// A handler streaming SSE notices that its client went away and stops within a second.
static void test_sse_disconnect_drops_subscriber() {
    std::atomic<bool> ended{false};
    std::atomic<int> sent{0};
    LiveServer s([&](http::Request&, http::Connection& c) {
        if (c.begin_sse()) {
            while (c.sse("tick", "x")) {
                ++sent;
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        }
        ended = true;
    });

    SOCKET sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(s.server.port());
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    CHECK(connect(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0);
    const std::string req = "GET /s HTTP/1.1\r\nHost: 127.0.0.1:" + std::to_string(s.server.port()) + "\r\n\r\n";
    send(sock, req.data(), int(req.size()), 0);
    std::string got;
    char buf[512];
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (got.find("event: tick") == std::string::npos && std::chrono::steady_clock::now() < deadline) {
        const int n = recv(sock, buf, sizeof(buf), 0);
        if (n <= 0) break;
        got.append(buf, size_t(n));
    }
    CHECK(got.find("text/event-stream") != std::string::npos && got.find("event: tick") != std::string::npos);
    CHECK(s.server.open_streams() == 1);
    closesocket(sock);

    const auto t0 = std::chrono::steady_clock::now();
    while (!ended && std::chrono::steady_clock::now() - t0 < std::chrono::seconds(1))
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    CHECK(ended.load());
    CHECK(sent.load() > 0);
    for (int i = 0; i < 100 && s.server.open_streams() != 0; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));
    CHECK(s.server.open_streams() == 0);
}

// Everything the server writes for one GET, until it closes the connection.
static std::string raw_get(uint16_t port, const std::string& path) {
    SOCKET sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    std::string got;
    if (connect(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0) {
        const std::string req = "GET " + path + " HTTP/1.1\r\nHost: 127.0.0.1:" + std::to_string(port) + "\r\n\r\n";
        send(sock, req.data(), int(req.size()), 0);
        char buf[4096];
        for (int n; (n = recv(sock, buf, sizeof(buf), 0)) > 0;) got.append(buf, size_t(n));
    }
    closesocket(sock);
    return got;
}

static size_t count_of(const std::string& s, const std::string& what) {
    size_t n = 0;
    for (size_t p = s.find(what); p != std::string::npos; p = s.find(what, p + what.size())) ++n;
    return n;
}

// One Connection used from several threads (the LCD poller and a connection thread): exactly one of
// two racing send() calls writes a response, send() after begin_sse() is refused, and events written
// from two threads arrive whole, never interleaved.
static void test_connection_threads() {
    std::atomic<int> race_wins{0}, races{0}, late_send_ok{0};
    const std::string pa(3000, 'a'), pb(3000, 'b');
    constexpr int kEach = 200;
    LiveServer s([&](http::Request& req, http::Connection& c) {
        if (req.path == "/race") {
            std::atomic<bool> go{false};
            auto racer = [&](const char* who) {
                while (!go) std::this_thread::yield();
                if (c.send(http::json_response(200, {{"who", who}}))) ++race_wins;
            };
            std::thread a(racer, "a"), b(racer, "b");
            go = true;
            a.join();
            b.join();
            ++races;
            return;
        }
        if (!c.begin_sse()) return;
        if (c.send(http::json_response(200, {{"late", true}}))) ++late_send_ok;
        std::thread a([&] {
            for (int i = 0; i < kEach; ++i) c.sse("a", pa);
        });
        std::thread b([&] {
            for (int i = 0; i < kEach; ++i) c.sse("b", pb);
        });
        a.join();
        b.join();
    });
    for (int i = 0; i < 20; ++i) {
        const std::string got = raw_get(s.server.port(), "/race");
        CHECK(count_of(got, "HTTP/1.1 ") == 1);
    }
    CHECK(races.load() == 20 && race_wins.load() == 20);

    const std::string got = raw_get(s.server.port(), "/sse");
    CHECK(late_send_ok.load() == 0);
    CHECK(count_of(got, "HTTP/1.1 ") == 1);
    const size_t head = got.find("\r\n\r\n");
    CHECK(head != std::string::npos);
    if (head == std::string::npos) return;
    int na = 0, nb = 0, broken = 0;
    for (size_t pos = head + 4, end; (end = got.find("\n\n", pos)) != std::string::npos; pos = end + 2) {
        const std::string block = got.substr(pos, end - pos);
        if (block == "event: a\ndata: " + pa) ++na;
        else if (block == "event: b\ndata: " + pb) ++nb;
        else ++broken;
    }
    CHECK(na == kEach && nb == kEach && broken == 0);
}

int main() {
    test_parse_basic();
    test_parse_incomplete();
    test_parse_limits();
    test_parse_bad();
    test_static_paths();
    test_auth_rules();
    test_sse_format();
    test_server_roundtrip();
    test_app_dispatch();
    test_sse_disconnect_drops_subscriber();
    test_connection_threads();
    return test_result("test_http");
}
