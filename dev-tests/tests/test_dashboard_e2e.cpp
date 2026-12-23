// End-to-end test of fxMation-dashboard.exe as a server: starts `--serve --no-open --port 0` with a
// private state file (FX_DASHBOARD_STATE), then checks auth (token, Host, mutation guard), the
// /?t= login cookie, a static page, path traversal against a real file planted beside dashboard/,
// `--status` and `--stop`; then the detached default launch with a relative --plugin and a relative
// FX_DASHBOARD_STATE from another folder. Never touches a user's real dashboard.
// The Control API: /api/keys, /api/status, /api/tool guards, an /api/lcd/events stream that stays open
// while the server stops; live (Emulator open): press AC 1 + 2 = and read the new screen from the stream.
// Library, Settings and restart: a second server on a private plugin folder and captures folder lists and
// serves captures (escapes refused), patches a setting, restarts (same token and port) and stops.
#ifndef NOMINMAX  // MSVC builds already define it on the command line
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <functional>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "common/lcd.h"
#include "http.h"
#include "mcp/backend_direct.h"
#include "mcp/config.h"
#include "nlohmann/json.hpp"
#include "state.h"
#include "tests/check.h"

namespace fs = std::filesystem;

namespace {

std::wstring get_env_w(const wchar_t* name) {
    const DWORD n = GetEnvironmentVariableW(name, nullptr, 0);
    if (n == 0) return {};
    std::wstring buf(n - 1, L'\0');
    GetEnvironmentVariableW(name, buf.data(), n);
    return buf;
}

std::wstring quote_arg(const std::wstring& arg) {
    if (!arg.empty() && arg.find_first_of(L" \t\n\v\"") == std::wstring::npos) return arg;
    std::wstring out = L"\"";
    size_t bs = 0;
    for (wchar_t ch : arg) {
        if (ch == L'\\') {
            ++bs;
        } else if (ch == L'"') {
            out.append(bs * 2 + 1, L'\\');
            out.push_back(L'"');
            bs = 0;
        } else {
            out.append(bs, L'\\');
            out.push_back(ch);
            bs = 0;
        }
    }
    out.append(bs * 2, L'\\');
    out.push_back(L'"');
    return out;
}

std::wstring build_cmdline(const std::vector<std::wstring>& args) {
    std::wstring cmd;
    for (size_t i = 0; i < args.size(); ++i) {
        if (i > 0) cmd.push_back(L' ');
        cmd += quote_arg(args[i]);
    }
    return cmd;
}

// Starts a process with stdout captured into a pipe (stderr to NUL); returns its handle.
struct Child {
    HANDLE proc = nullptr;
    HANDLE out = nullptr;
};

Child start(const std::vector<std::wstring>& args, const fs::path& cwd = {}) {
    Child c;
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE r = nullptr, w = nullptr;
    if (!CreatePipe(&r, &w, &sa, 0)) return c;
    SetHandleInformation(r, HANDLE_FLAG_INHERIT, 0);
    HANDLE nul = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                             OPEN_EXISTING, 0, nullptr);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = w;
    si.hStdError = nul;
    si.hStdInput = nul;
    std::wstring cmd = build_cmdline(args);
    PROCESS_INFORMATION pi{};
    const BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                                   cwd.empty() ? nullptr : cwd.c_str(),
                                   &si, &pi);
    CloseHandle(w);
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    if (!ok) {
        CloseHandle(r);
        return c;
    }
    CloseHandle(pi.hThread);
    c.proc = pi.hProcess;
    c.out = r;
    return c;
}

struct CmdResult {
    int code = -1;
    std::string out;
};

// Runs a short command to completion (max 15 s) and returns its exit code and stdout.
CmdResult run(const std::vector<std::wstring>& args, const fs::path& cwd = {}) {
    CmdResult res;
    Child c = start(args, cwd);
    if (!c.proc) return res;
    char buf[512];
    DWORD got = 0;
    while (ReadFile(c.out, buf, sizeof(buf), &got, nullptr) && got > 0) res.out.append(buf, got);
    if (WaitForSingleObject(c.proc, 15000) != WAIT_OBJECT_0) TerminateProcess(c.proc, 1);
    DWORD code = 1;
    GetExitCodeProcess(c.proc, &code);
    res.code = static_cast<int>(code);
    CloseHandle(c.proc);
    CloseHandle(c.out);
    return res;
}

// Kills the server at scope exit if the test did not stop it, so no process is ever left behind.
struct ServerGuard {
    Child c;
    ~ServerGuard() {
        if (!c.proc) return;
        if (WaitForSingleObject(c.proc, 0) == WAIT_TIMEOUT) {
            std::fprintf(stderr, "server still running: killing it\n");
            TerminateProcess(c.proc, 1);
            WaitForSingleObject(c.proc, 5000);
        }
        CloseHandle(c.proc);
        if (c.out) CloseHandle(c.out);
    }
};

// Kills a detached server (known only by pid) at scope exit if it is still running.
struct PidGuard {
    uint32_t pid = 0;
    ~PidGuard() {
        if (!pid) return;
        HANDLE h = OpenProcess(SYNCHRONIZE | PROCESS_TERMINATE, FALSE, pid);
        if (!h) return;
        if (WaitForSingleObject(h, 0) == WAIT_TIMEOUT) {
            std::fprintf(stderr, "detached server still running: killing it\n");
            TerminateProcess(h, 1);
            WaitForSingleObject(h, 5000);
        }
        CloseHandle(h);
    }
};

// An event-stream client: sends one GET and collects everything the server writes on a thread,
// until the server closes the connection or close() is called.
struct SseClient {
    SOCKET s = INVALID_SOCKET;
    std::thread th;
    std::mutex m;
    std::string raw;
    std::atomic<bool> closed{false};

    bool open(uint16_t port, const std::string& path, const std::vector<std::pair<std::string, std::string>>& headers) {
        s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s == INVALID_SOCKET) return false;
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(port);
        inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
        if (connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) return false;
        std::string req = "GET " + path + " HTTP/1.1\r\nHost: 127.0.0.1:" + std::to_string(port) + "\r\n";
        for (const auto& [k, v] : headers) req += k + ": " + v + "\r\n";
        req += "\r\n";
        if (::send(s, req.data(), int(req.size()), 0) != int(req.size())) return false;
        th = std::thread([this] {
            char buf[8192];
            for (int n; (n = recv(s, buf, int(sizeof(buf)), 0)) > 0;) {
                std::lock_guard<std::mutex> lock(m);
                raw.append(buf, size_t(n));
            }
            closed = true;
        });
        return true;
    }
    std::string text() {
        std::lock_guard<std::mutex> lock(m);
        return raw;
    }
    // (event, data) pairs received so far, in order.
    std::vector<std::pair<std::string, std::string>> events() {
        const std::string t = text();
        std::vector<std::pair<std::string, std::string>> out;
        size_t pos = t.find("\r\n\r\n");
        if (pos == std::string::npos) return out;
        pos += 4;
        for (size_t end; (end = t.find("\n\n", pos)) != std::string::npos; pos = end + 2) {
            const std::string block = t.substr(pos, end - pos);
            std::string ev, data;
            size_t lp = 0;
            while (lp <= block.size()) {
                const size_t nl = std::min(block.find('\n', lp), block.size());
                const std::string line = block.substr(lp, nl - lp);
                if (line.rfind("event: ", 0) == 0) ev = line.substr(7);
                else if (line.rfind("data: ", 0) == 0) data += line.substr(6);
                lp = nl + 1;
            }
            if (!ev.empty()) out.emplace_back(ev, data);
        }
        return out;
    }
    int count(const std::string& ev) {
        int n = 0;
        for (const auto& e : events()) n += e.first == ev;
        return n;
    }
    void close() {
        if (s != INVALID_SOCKET) shutdown(s, SD_BOTH);
        if (th.joinable()) th.join();
        if (s != INVALID_SOCKET) closesocket(s);
        s = INVALID_SOCKET;
    }
    ~SseClient() { close(); }
};

bool wait_for(const std::function<bool()>& f, int ms) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
    while (!f()) {
        if (std::chrono::steady_clock::now() > end) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return true;
}

std::vector<uint8_t> base64_decode(const std::string& s) {
    auto val = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
    };
    std::vector<uint8_t> out;
    int bits = 0, acc = 0;
    for (char c : s) {
        const int v = val(c);
        if (v < 0) continue;
        acc = (acc << 6) | v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(uint8_t((acc >> bits) & 0xFF));
        }
    }
    return out;
}

// A file planted beside dashboard/ for the traversal checks; removed at scope exit.
struct PlantedFile {
    fs::path path;
    ~PlantedFile() {
        std::error_code ec;
        fs::remove(path, ec);
    }
};

std::optional<fxd::ServerState> wait_state(const fs::path& state, const std::function<bool(const fxd::ServerState&)>& ok,
                                           int ms) {
    std::optional<fxd::ServerState> st;
    wait_for([&] {
        st = fxd::read_state(state);
        return st && ok(*st);
    }, ms);
    return st && ok(*st) ? st : std::nullopt;
}

// The Library and Settings API over the wire, then POST /api/server/restart, on a server with a private
// plugin folder (its own config/fx-settings.json) and a private captures folder (FX_CAPTURES): the
// user's settings and captures are never touched.
void library_settings_restart(const fs::path& exe, const fs::path& dir) {
    const fs::path plugin = dir / "lib-plugin", caps = dir / "caps", settings = plugin / "config" / "fx-settings.json";
    fs::create_directories(plugin / "config");
    fs::create_directories(caps / "sub");
    fs::copy_file("tests/fixtures/config/fx-settings.json", settings);
    { std::ofstream(caps / "shot.png", std::ios::binary) << "PNG-E2E"; }
    { std::ofstream(caps / L"sub" / L"\u1EA3nh.gif", std::ios::binary) << "GIF-E2E"; }
    const std::string marker = "E2E-OUTSIDE-" + std::to_string(GetCurrentProcessId());
    { std::ofstream(dir / "outside.png", std::ios::binary) << marker; }  // a real file beside the captures

    const fs::path state = dir / "lib-state.json";
    const fs::path home = dir / "lib-home";
    SetEnvironmentVariableW(L"FX_DASHBOARD_STATE", state.wstring().c_str());
    SetEnvironmentVariableW(L"FXMATION_HOME", home.wstring().c_str());
    SetEnvironmentVariableW(L"FX_CAPTURES", caps.wstring().c_str());  // inherited by the server (and its successor)
    ServerGuard server{start({exe.wstring(), L"--serve", L"--no-open", L"--port", L"0", L"--idle-timeout", L"60",
                              L"--plugin", plugin.wstring()})};
    SetEnvironmentVariableW(L"FX_CAPTURES", nullptr);
    CHECK(server.c.proc != nullptr);
    const auto st = wait_state(state, [](const fxd::ServerState&) { return true; }, 10000);
    CHECK(st.has_value());
    if (!st) return;
    const uint16_t port = st->port;
    const std::pair<std::string, std::string> tok{"X-FX-Token", st->token}, mut{"X-FX-Request", "1"};

    // Library: the private folder, the Vietnamese name, the file bytes with safe headers, no escapes.
    auto list = fxd::http::http_request(port, "GET", "/api/captures", {tok});
    CHECK(list.status == 200);
    auto lj = nlohmann::json::parse(list.body, nullptr, false);
    CHECK(!lj.is_discarded() && lj["files"].is_array() && lj["files"].size() == 2);
    if (!lj.is_discarded() && lj["root"].is_string()) {
        const std::string root = lj["root"].get<std::string>();
        CHECK(fs::path(std::u8string(root.begin(), root.end())) == caps);
    }
    auto shot = fxd::http::http_request(port, "GET", "/api/captures/file?path=shot.png", {tok});
    CHECK(shot.status == 200 && shot.body == "PNG-E2E" && shot.headers["content-type"] == "image/png");
    CHECK(shot.headers["x-content-type-options"] == "nosniff" && shot.headers["cache-control"] == "no-store");
    auto anh = fxd::http::http_request(port, "GET", "/api/captures/file?path=sub%2F%E1%BA%A3nh.gif", {tok});
    CHECK(anh.status == 200 && anh.body == "GIF-E2E");
    for (const std::string& q : {std::string("..%2Foutside.png"), std::string("%2e%2e/outside.png"),
                                 std::string("%252e%252e%252foutside.png"), (dir / "outside.png").generic_string()}) {
        auto r = fxd::http::http_request(port, "GET", "/api/captures/file?path=" + q, {tok});
        CHECK(r.status == 400 && r.body.find(marker) == std::string::npos);
    }
    CHECK(fxd::http::http_request(port, "GET", "/api/captures/file?path=shot.png").status == 401);
    CHECK(fxd::http::http_request(port, "DELETE", "/api/captures?path=shot.png", {tok}).status == 403);
    CHECK(fs::exists(caps / "shot.png"));

    // Settings: read, a refused value (file untouched), a good one (written, load_config agrees).
    auto sg = fxd::http::http_request(port, "GET", "/api/settings", {tok});
    CHECK(sg.status == 200);
    auto sj = nlohmann::json::parse(sg.body, nullptr, false);
    CHECK(!sj.is_discarded() && sj["settings"]["language"]["captions"] == "vi" && sj["writable"] == true);
    std::string before;
    {
        std::ifstream f(settings, std::ios::binary);
        before.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    }
    auto bad = fxd::http::http_request(port, "PATCH", "/api/settings", {tok, mut}, R"({"path":"language.captions","value":"fr"})");
    CHECK(bad.status == 400 && bad.body.find("fr") != std::string::npos);
    CHECK(fxd::http::http_request(port, "PATCH", "/api/settings", {tok}, R"({"path":"language.captions","value":"en"})").status == 403);
    {
        std::ifstream f(settings, std::ios::binary);
        CHECK(std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()) == before);
    }
    auto good = fxd::http::http_request(port, "PATCH", "/api/settings", {tok, mut}, R"({"path":"language.captions","value":"en"})");
    CHECK(good.status == 200);
    CHECK(fx::load_config(settings).settings["language"]["captions"] == "en");

    // Restart: 202, the old process exits cleanly, a new one serves the same token (and port, when it
    // could have it back); then --stop ends it and removes the state file.
    const DWORD old_pid = GetProcessId(server.c.proc);
    const auto t0 = std::chrono::steady_clock::now();
    auto rs = fxd::http::http_request(port, "POST", "/api/server/restart", {tok, mut});
    CHECK(rs.status == 202);
    CHECK(WaitForSingleObject(server.c.proc, 15000) == WAIT_OBJECT_0);
    DWORD code = 1;
    GetExitCodeProcess(server.c.proc, &code);
    CHECK(code == 0);
    const auto next = wait_state(state, [&](const fxd::ServerState& s) { return s.pid != old_pid; }, 20000);
    PidGuard successor{next ? next->pid : 0};
    CHECK(next.has_value());
    if (next) {
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
        std::printf("test_dashboard_e2e: restarted in %lld ms (port %u -> %u)\n", static_cast<long long>(ms), unsigned(port),
                    unsigned(next->port));
        CHECK(next->token == st->token);  // the open page's session cookie still works
        CHECK(next->port == port);        // and its address
        auto ping = fxd::http::http_request(next->port, "GET", "/api/ping", {tok});
        CHECK(ping.status == 200);
        auto pj = nlohmann::json::parse(ping.body, nullptr, false);
        CHECK(!pj.is_discarded() && pj.value("pid", uint64_t{0}) == next->pid);
        auto list2 = fxd::http::http_request(next->port, "GET", "/api/captures", {tok});
        CHECK(list2.status == 200 && list2.body.find("shot.png") != std::string::npos);  // FX_CAPTURES inherited
        CHECK(run({exe.wstring(), L"--stop"}).code == 0);
        HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, next->pid);
        CHECK(!h || WaitForSingleObject(h, 5000) == WAIT_OBJECT_0);
        if (h) CloseHandle(h);
        CHECK(!fs::exists(state));
    }
}

}  // namespace

int main() {
    const fs::path bin = get_env_w(L"FXMATION_BIN_DIR");
    const fs::path exe = bin / L"fxMation-dashboard.exe";
    if (bin.empty() || !fs::exists(exe)) {
        std::fprintf(stderr, "fxMation-dashboard.exe not found (set FXMATION_BIN_DIR)\n");
        CHECK(false);
        return test_result("test_dashboard_e2e");
    }
    // Private state file: never reuse or stop a user's dashboard.
    const fs::path dir = fs::temp_directory_path() / ("fxmation-e2e-" + std::to_string(GetCurrentProcessId()));
    fs::remove_all(dir);
    fs::create_directories(dir);
    const fs::path state = dir / "dashboard.json";
    const fs::path home = dir / "fxmation-home";
    SetEnvironmentVariableW(L"FX_DASHBOARD_STATE", state.wstring().c_str());
    SetEnvironmentVariableW(L"FXMATION_HOME", home.wstring().c_str());
    CHECK(fxd::state_path() == state);

    std::vector<std::wstring> serve = {exe.wstring(), L"--serve", L"--no-open", L"--port", L"0", L"--idle-timeout", L"60"};
    const std::wstring plugin = get_env_w(L"FXMATION_PLUGIN_DIR");  // CMake builds: the exe is not in <plugin>\bin
    if (!plugin.empty()) serve.insert(serve.end(), {L"--plugin", plugin});
    ServerGuard server{start(serve)};
    CHECK(server.c.proc != nullptr);

    std::optional<fxd::ServerState> st;
    for (int i = 0; i < 100 && !st; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        st = fxd::read_state(state);
    }
    CHECK(st.has_value());
    if (!st) return test_result("test_dashboard_e2e");
    CHECK(st->port != 0 && st->token.size() == 64 && st->pid == GetProcessId(server.c.proc));
    const uint16_t port = st->port;
    const std::pair<std::string, std::string> tok{"X-FX-Token", st->token};

    CHECK(fxd::http::http_request(port, "GET", "/api/ping").status == 401);
    auto ping = fxd::http::http_request(port, "GET", "/api/ping", {tok});
    CHECK(ping.status == 200);
    const auto pj = nlohmann::json::parse(ping.body, nullptr, false);
    CHECK(!pj.is_discarded() && pj.value("ok", false) && pj.contains("version") && pj["version"].is_string());
    CHECK(fxd::http::http_request(port, "GET", "/api/ping", {tok, {"Host", "localhost:" + std::to_string(port)}}).status == 421);

    CHECK(fxd::http::http_request(port, "POST", "/api/shutdown", {tok}).status == 403);
    CHECK(fxd::http::http_request(port, "POST", "/api/shutdown",
                                  {tok, {"X-FX-Request", "1"}, {"Origin", "http://evil.example"}}).status == 403);
    CHECK(fxd::http::http_request(port, "POST", "/api/shutdown", {{"X-FX-Request", "1"}}).status == 401);

    CHECK(fxd::http::http_request(port, "GET", "/?t=" + std::string(64, '0')).status == 401);
    auto login = fxd::http::http_request(port, "GET", "/?t=" + st->token);
    CHECK(login.status == 302 && login.headers["location"] == "/");
    const std::string cookie = login.headers["set-cookie"];
    CHECK(cookie.rfind("fx_session=" + st->token, 0) == 0);
    CHECK(cookie.find("HttpOnly") != std::string::npos && cookie.find("SameSite=Strict") != std::string::npos);
    CHECK(cookie.find("Path=/") != std::string::npos);

    const std::pair<std::string, std::string> jar{"Cookie", "fx_session=" + st->token};
    auto page = fxd::http::http_request(port, "GET", "/app.html", {jar});
    CHECK(page.status == 200 && page.headers["content-type"].rfind("text/html", 0) == 0 && !page.body.empty());
    CHECK(fxd::http::http_request(port, "GET", "/", {jar}).status == 200);
    CHECK(fxd::http::http_request(port, "GET", "/app.html").status == 401);  // static files need the session too
    CHECK(fxd::http::http_request(port, "GET", "/nope.html", {jar}).status == 404);

    // Traversal over the wire, aimed at a real file planted beside dashboard/ (a server without the
    // guard would serve it: .txt is in the MIME table).
    const fs::path plugin_root = fs::canonical(plugin.empty() ? bin / L".." : fs::path(plugin));
    const std::string secret_name = "fxmation-e2e-secret-" + std::to_string(GetCurrentProcessId()) + ".txt";
    const std::string marker = "E2E-SECRET-" + st->token.substr(0, 8);
    PlantedFile planted{plugin_root / secret_name};
    { std::ofstream(planted.path, std::ios::binary) << marker; }
    CHECK(fs::exists(plugin_root / "dashboard" / ".." / secret_name));  // the attacks below hit a real file
    const std::string abs = planted.path.generic_string();             // C:/.../plugins/fxMation/<name>
    for (const std::string& url :
         {"/../" + secret_name, "/%2e%2e/" + secret_name, "/%2E%2E%2F" + secret_name, "/..%2f" + secret_name,
          "/..%5c" + secret_name, "/..\\" + secret_name, "/app.html/../../" + secret_name, "/" + abs,
          "/%2e%2e%5c" + secret_name}) {
        const auto r = fxd::http::http_request(port, "GET", url, {jar});
        if (r.status != 404 && r.status != 400) std::fprintf(stderr, "traversal not refused (%d): %s\n", r.status, url.c_str());
        CHECK(r.status == 404 || r.status == 400);
        CHECK(r.body.find(marker) == std::string::npos);
    }

    // ---- Control API ----
    const std::pair<std::string, std::string> mut{"X-FX-Request", "1"};
    const auto keys = fxd::http::http_request(port, "GET", "/api/keys", {tok});
    CHECK(keys.status == 200);
    auto kj = nlohmann::json::parse(keys.body, nullptr, false);
    CHECK(kj.is_array() && kj.size() == 50 && kj[0]["name"] == "SHIFT");
    const auto stat = fxd::http::http_request(port, "GET", "/api/status", {tok});
    CHECK(stat.status == 200);
    auto sj = nlohmann::json::parse(stat.body, nullptr, false);
    CHECK(!sj.is_discarded() && sj["connected"].is_boolean() && sj["owner_busy"].is_boolean());
    const std::string status_body = R"({"name":"fx_status","args":{}})";
    CHECK(fxd::http::http_request(port, "POST", "/api/tool", {tok}, status_body).status == 403);  // no X-FX-Request
    CHECK(fxd::http::http_request(port, "POST", "/api/tool", {tok, mut}, R"({"name":"fx_read_memory","args":{}})").status == 400);
    CHECK(fxd::http::http_request(port, "POST", "/api/tool", {tok, mut}, "{not json").status == 400);
    CHECK(fxd::http::http_request(port, "POST", "/api/tool", {tok, mut}, R"({"args":{}})").status == 400);
    const auto fxs = fxd::http::http_request(port, "POST", "/api/tool", {tok, mut}, status_body);
    CHECK(fxs.status == 200);
    auto fxsj = nlohmann::json::parse(fxs.body, nullptr, false);
    CHECK(!fxsj.is_discarded() && fxsj["isError"].is_boolean() && fxsj["content"].is_array());

    // The LCD stream: a status event at once (also with the Emulator closed). It stays open while the
    // server stops below, which must still exit cleanly.
    SseClient sse;
    CHECK(sse.open(port, "/api/lcd/events", {tok}));
    CHECK(wait_for([&] { return sse.count("status") > 0; }, 3000));
    CHECK(sse.text().find("text/event-stream") != std::string::npos);

    const bool live = fx::find_emulator_window() != nullptr;
    if (!live) {
        std::printf("test_dashboard_e2e: Emulator closed, live part skipped\n");
    } else {
        CHECK(wait_for([&] { return sse.count("lcd") > 0; }, 3000));  // the current screen
        const int before = sse.count("lcd");
        const auto t0 = std::chrono::steady_clock::now();
        const auto press = fxd::http::http_request(
            port, "POST", "/api/tool", {tok, mut},
            R"({"name":"fx_press","args":{"keys":["AC","1","+","2","="],"screen":false}})");
        CHECK(press.status == 200);
        auto pj2 = nlohmann::json::parse(press.body, nullptr, false);
        const std::string ptext = pj2.is_discarded() ? "" : pj2["content"][0].value("text", "");
        if (!pj2.is_discarded() && pj2["isError"] == true && ptext.find("busy") != std::string::npos) {
            std::printf("test_dashboard_e2e: calculator busy (%s), live press skipped\n", ptext.c_str());
        } else {
            if (pj2.is_discarded() || pj2["isError"] != false)
                std::fprintf(stderr, "fx_press failed (HTTP %d): %s\n", press.status, press.body.substr(0, 400).c_str());
            CHECK(!pj2.is_discarded() && pj2["isError"] == false);
            const int remaining = 3000 - int(std::chrono::duration_cast<std::chrono::milliseconds>(
                                                 std::chrono::steady_clock::now() - t0).count());
            CHECK(wait_for([&] { return sse.count("lcd") > before; }, std::max(remaining, 0)));
            std::string last;
            for (const auto& e : sse.events())
                if (e.first == "lcd") last = e.second;
            auto lj = nlohmann::json::parse(last, nullptr, false);
            CHECK(!lj.is_discarded() && lj["vram"].is_string() && lj["mode"].is_number_integer());
            if (!lj.is_discarded() && lj["vram"].is_string()) {
                const auto vram = base64_decode(lj["vram"].get<std::string>());
                CHECK(vram.size() == fx::kVramSize);
                if (vram.size() == fx::kVramSize) {
                    const fx::Lcd lcd = fx::decode_vram(vram.data());
                    CHECK(std::any_of(lcd.px.begin(), lcd.px.end(), [](uint8_t p) { return p != 0; }));
                }
            }
        }
    }

    const CmdResult status = run({exe.wstring(), L"--status"});
    CHECK(status.code == 0);
    CHECK(status.out.find("http://127.0.0.1:" + std::to_string(port) + "/") != std::string::npos);

    const CmdResult stop = run({exe.wstring(), L"--stop"});
    CHECK(stop.code == 0);
    CHECK(WaitForSingleObject(server.c.proc, 5000) == WAIT_OBJECT_0);
    DWORD code = 1;
    GetExitCodeProcess(server.c.proc, &code);
    CHECK(code == 0);
    CHECK(!fs::exists(state));
    CHECK(wait_for([&] { return sse.closed.load(); }, 2000));  // the open stream ended with the server
    sse.close();

    // Nothing running now: --status says so with a non-zero exit, --stop is a no-op.
    CHECK(run({exe.wstring(), L"--status"}).code == 1);
    CHECK(run({exe.wstring(), L"--stop"}).code == 0);

    // The default (detached) launch from another folder, with a relative --plugin and a relative
    // FX_DASHBOARD_STATE: the detached server (cwd = its exe folder) must still serve the plugin's
    // pages and write the state file the launcher waits for.
    std::error_code ec;
    const fs::path rel_plugin = fs::relative(plugin_root, dir, ec);
    if (ec || rel_plugin.empty() || rel_plugin.is_absolute()) {
        std::fprintf(stderr, "test_dashboard_e2e: skipped the relative launch (no relative path to the plugin)\n");
    } else {
        const fs::path rel_state_abs = dir / "rel-state.json";
        SetEnvironmentVariableW(L"FX_DASHBOARD_STATE", L"rel-state.json");
        const CmdResult launch = run({exe.wstring(), L"--no-open", L"--idle-timeout", L"60", L"--plugin",
                                      rel_plugin.wstring()}, dir);
        SetEnvironmentVariableW(L"FX_DASHBOARD_STATE", rel_state_abs.wstring().c_str());
        const auto st2 = fxd::read_state(rel_state_abs);
        PidGuard detached{st2 ? st2->pid : 0};
        // On a regression the child resolves the relative state path against its own folder: clean
        // that up too, so a failing run leaves no server and no stray file behind.
        const fs::path stray = bin / L"rel-state.json";
        const auto stray_state = fxd::read_state(stray);
        PidGuard stray_server{stray_state ? stray_state->pid : 0};
        CHECK(!stray_state);
        PlantedFile stray_file{stray};
        if (launch.code != 0) std::fprintf(stderr, "relative launch output:\n%s\n", launch.out.c_str());
        CHECK(launch.code == 0);
        CHECK(st2.has_value());
        if (st2) {
            CHECK(launch.out.find(fxd::server_url(*st2)) != std::string::npos);
            auto page2 = fxd::http::http_request(st2->port, "GET", "/app.html",
                                                       {{"Cookie", "fx_session=" + st2->token}});
            CHECK(page2.status == 200 && page2.headers["content-type"].rfind("text/html", 0) == 0);
            CHECK(run({exe.wstring(), L"--stop"}).code == 0);
            CHECK(!fs::exists(rel_state_abs));
        }
    }

    library_settings_restart(exe, dir);

    SetEnvironmentVariableW(L"FX_DASHBOARD_STATE", state.wstring().c_str());
    fs::remove_all(dir);
    return test_result("test_dashboard_e2e");
}
