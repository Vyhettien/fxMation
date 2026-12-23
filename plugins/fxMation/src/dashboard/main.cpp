// fxMation-dashboard: the local control panel. Rebuilds plugins/fxMation/dashboard/ (the render
// gallery and the app page), then serves it on 127.0.0.1 from a detached background process and
// opens it in the default browser.
//
// Usage: fxMation-dashboard [--no-open] [--port N] [--idle-timeout S] [--plugin <root>]
//        fxMation-dashboard --serve [--port N] [--idle-timeout S] [--plugin <root>]
//        fxMation-dashboard --status | --stop | --build-only [--plugin <root>]
//   (none)          rebuild the gallery, reuse the running server or start one detached, print and
//                   open its URL; returns at once
//   --serve         run the server in the foreground (used by the detached child and tests)
//   --no-open       print the URL without opening the browser
//   --port N        fixed port (default 0: any free port)
//   --idle-timeout  exit after S seconds with no request and no open event stream (default 1800,
//                   0 = never)
//   --status        print the running server's URL (exit 1 when none runs)
//   --stop          ask the running server to exit
//   --build-only    rebuild dashboard/ and exit
//   --plugin        plugins/fxMation folder (default: the folder above the one holding this exe)
//   --restart-of P  internal (POST /api/server/restart): --serve as the successor of server pid P; waits
//                   for it to exit, keeps its token and port when it can (else any free port)
// State: FX_DASHBOARD_STATE or %LOCALAPPDATA%\fxMation\dashboard.json.
#ifndef NOMINMAX  // MSVC builds already define it on the command line
#define NOMINMAX
#endif
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <exception>
#include <filesystem>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "agents.h"
#include "app.h"
#include "auth.h"
#include "captures.h"
#include "mcp/config.h"
#include "capture/recorder.h"
#include "dashboard.h"
#include "engine.h"
#include "http.h"
#include "mcp/emulator_lock.h"
#include "state.h"
#include "system.h"

namespace fs = std::filesystem;

namespace {

constexpr int kStartWaitMs = 10000;  // how long the launcher waits for the detached server
constexpr int kStopWaitMs = 5000;    // how long --stop waits for the server to exit
// A restart's successor waits this long for the old server to exit (it may be saving a recording), then
// retries binding the old port this long before it takes any free port.
constexpr DWORD kRestartWaitMs = 60000;
constexpr int kRestartBindMs = 5000;

std::atomic<bool> g_stop{false};
std::atomic<bool> g_restarting{false};  // a successor was started: it takes over the state file
HANDLE g_done = nullptr;  // set once --serve has cleaned up

// Ctrl+C, Ctrl+Break, console close: stop the server and give it time to clean up.
BOOL WINAPI on_console(DWORD) {
    g_stop = true;
    if (g_done) WaitForSingleObject(g_done, kStopWaitMs);
    return TRUE;
}

fs::path exe_path() {
    std::wstring buf(MAX_PATH, L'\0');
    for (;;) {
        const DWORD n = GetModuleFileNameW(nullptr, buf.data(), DWORD(buf.size()));
        if (n < buf.size()) return fs::path(buf.substr(0, n));
        buf.resize(buf.size() * 2);
    }
}

std::string utf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(size_t(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), out.data(), n, nullptr, nullptr);
    return out;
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

enum class Mode { launch, serve, status, stop, build_only, shortcut, remove_shortcut };

struct Options {
    Mode mode = Mode::launch;
    fs::path plugin;
    bool open = true;
    long port = 0;
    long idle_s = 1800;
    long restart_of = 0;  // --serve as the successor of this server pid (POST /api/server/restart)
};

void usage() {
    std::fprintf(stderr,
                 "usage: fxMation-dashboard [--no-open] [--port N] [--idle-timeout S] [--plugin <root>]\n"
                 "       fxMation-dashboard --serve [--port N] [--idle-timeout S] [--plugin <root>]\n"
                 "       fxMation-dashboard --status | --stop | --build-only | --shortcut | --remove-shortcut [--plugin <root>]\n");
}

std::optional<long> parse_number(const std::wstring& s, long max) {
    if (s.empty() || s.size() > 9 || s.find_first_not_of(L"0123456789") != std::wstring::npos) return std::nullopt;
    const long v = std::stol(s);
    if (v > max) return std::nullopt;
    return v;
}

// nullopt: bad command line (usage printed).
std::optional<Options> parse_args() {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return std::nullopt;
    std::vector<std::wstring> args(argv + 1, argv + argc);
    LocalFree(argv);

    Options o;
    o.plugin = exe_path().parent_path().parent_path();
    int modes = 0;
    auto set_mode = [&](Mode m) {
        o.mode = m;
        ++modes;
    };
    for (size_t i = 0; i < args.size(); ++i) {
        const std::wstring& a = args[i];
        const bool has_value = i + 1 < args.size();
        std::optional<long> n;
        // Absolute: the detached server runs in another folder than the caller.
        if (a == L"--plugin" && has_value) o.plugin = fs::absolute(fs::path(args[++i])).lexically_normal();
        else if (a == L"--port" && has_value && (n = parse_number(args[++i], 65535))) o.port = *n;
        else if (a == L"--idle-timeout" && has_value && (n = parse_number(args[++i], 365L * 24 * 3600))) o.idle_s = *n;
        else if (a == L"--restart-of" && has_value && (n = parse_number(args[++i], 999999999L)) && *n > 0) o.restart_of = *n;
        else if (a == L"--no-open") o.open = false;
        else if (a == L"--serve") set_mode(Mode::serve);
        else if (a == L"--status") set_mode(Mode::status);
        else if (a == L"--stop") set_mode(Mode::stop);
        else if (a == L"--build-only") set_mode(Mode::build_only);
        else if (a == L"--shortcut") set_mode(Mode::shortcut);
        else if (a == L"--remove-shortcut") set_mode(Mode::remove_shortcut);
        else {
            usage();
            return std::nullopt;
        }
    }
    if (modes > 1) {
        usage();
        return std::nullopt;
    }
    return o;
}

int run_shortcut(const fs::path& plugin) {
    const fs::path link = fxd::create_desktop_shortcut(plugin, exe_path());
    std::printf("%s\n", utf8(link.wstring()).c_str());
    return 0;
}

int run_remove_shortcut() {
    const auto [removed, link] = fxd::remove_desktop_shortcut();
    std::printf("%s: %s\n", removed ? "removed" : "not found", utf8(link.wstring()).c_str());
    return 0;
}

int build_gallery(const fs::path& plugin) {
    const size_t n = fxd::build(plugin);
    const fs::path page = fs::absolute(plugin / "dashboard" / "index.html");
    std::printf("%zu pictures\n%s\n", n, utf8(page.wstring()).c_str());
    return 0;
}

bool wait_process_exit(uint32_t pid, DWORD ms) {
    HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (!h) return true;  // already gone
    const bool gone = WaitForSingleObject(h, ms) == WAIT_OBJECT_0;
    CloseHandle(h);
    return gone;
}

int run_status() {
    const auto s = fxd::live_server();
    if (!s) {
        std::printf("fxMation dashboard is not running\n");
        return 1;
    }
    std::printf("%s\n", fxd::server_url(*s).c_str());
    return 0;
}

int run_stop() {
    const auto s = fxd::live_server();
    if (!s) {
        std::printf("fxMation dashboard is not running\n");
        return 0;
    }
    const auto r = fxd::http::http_request(s->port, "POST", "/api/shutdown", {{"X-FX-Token", s->token}, {"X-FX-Request", "1"}});
    if (r.status != 200) {
        std::fprintf(stderr, "fxMation-dashboard: the server refused to stop (HTTP %d)\n", r.status);
        return 1;
    }
    if (!wait_process_exit(s->pid, kStopWaitMs)) {
        std::fprintf(stderr, "fxMation-dashboard: the server (pid %u) did not exit\n", unsigned(s->pid));
        return 1;
    }
    std::printf("stopped\n");
    return 0;
}

// Re-launches this exe as a detached `--serve` (no console, own process group, out of the caller's
// job when allowed, so closing the caller's terminal does not stop it). It inherits this process's
// environment: FX_DASHBOARD_STATE (absolute, see run()) and FX_CAPTURES mean the same files to it.
HANDLE spawn_server(const Options& o) {
    const fs::path exe = exe_path();
    std::wstring cmd = quote_arg(exe.wstring()) + L" --serve --port " + std::to_wstring(o.port) + L" --idle-timeout " +
                       std::to_wstring(o.idle_s) + L" --plugin " + quote_arg(o.plugin.wstring());
    if (o.restart_of > 0) cmd += L" --restart-of " + std::to_wstring(o.restart_of);
    const std::wstring cwd = exe.parent_path().wstring();
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    const DWORD base = DETACHED_PROCESS | CREATE_NO_WINDOW | CREATE_NEW_PROCESS_GROUP;
    BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, base | CREATE_BREAKAWAY_FROM_JOB, nullptr,
                             cwd.c_str(), &si, &pi);
    if (!ok && GetLastError() == ERROR_ACCESS_DENIED)  // the job forbids breakaway
        ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, base, nullptr, cwd.c_str(), &si, &pi);
    if (!ok) {
        std::fprintf(stderr, "fxMation-dashboard: cannot start the server (error %lu)\n", GetLastError());
        return nullptr;
    }
    CloseHandle(pi.hThread);
    return pi.hProcess;
}

using ServerPtr = std::unique_ptr<fxd::http::Server>;

// Listens on `port`. A restart's successor retries the old server's port for a while (it was just
// released, or is about to be), then takes any free port: the open page then cannot follow and the
// user runs fxMation-dashboard again for the new URL. nullptr: another server took over meanwhile.
ServerPtr listen_on(uint16_t port, bool restarting, const fxd::http::Server::Handler& handler) {
    if (!restarting || port == 0) return std::make_unique<fxd::http::Server>(port, handler);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(kRestartBindMs);
    while (true) {
        try {
            return std::make_unique<fxd::http::Server>(port, handler);
        } catch (const std::runtime_error& e) {
            if (std::chrono::steady_clock::now() >= deadline) {
                if (fxd::live_server()) return nullptr;  // e.g. a second successor won the port
                std::fprintf(stderr, "fxMation-dashboard: %s; using another port\n", e.what());
                return std::make_unique<fxd::http::Server>(uint16_t{0}, handler);
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}

int run_serve(const Options& o) {
    const fs::path state = fxd::state_path();
    std::string token;
    if (o.restart_of > 0) {
        // The successor of POST /api/server/restart: keep the old server's token (the open page's
        // session cookie stays valid) when the state file still names that server, then wait until it
        // is gone: it frees the port and leaves the state file to us.
        const auto old = fxd::read_state(state);
        if (old && old->pid == uint32_t(o.restart_of)) token = old->token;
        if (!wait_process_exit(uint32_t(o.restart_of), kRestartWaitMs)) {
            std::fprintf(stderr, "fxMation-dashboard: the old server (pid %ld) did not exit\n", o.restart_of);
            return 1;
        }
    }
    if (const auto s = fxd::live_server()) {
        std::printf("already running: %s\n", fxd::server_url(*s).c_str());
        return 0;
    }
    // 1 ms timer resolution for the server lifetime: the LCD poller and dashboard recordings sample at
    // about 20 ms (fxMation-mcp does the same for its whole run).
    struct FineTimerScope {
        FineTimerScope() { timeBeginPeriod(1); }
        ~FineTimerScope() { timeEndPeriod(1); }
    } fine_timer;
    fx::set_lock_owner("dashboard");  // how fxMation-mcp names this process while it holds the calculator
    if (token.empty()) token = fxd::auth::new_token();
    // Reconcile plugin settings with ~/.fxmation/fx-settings.json so updates preserve user choices.
    fx::reconcile_settings(o.plugin / L"config" / L"fx-settings.json");
    // Shared-owned by the handler: a connection thread that outlives the waits below still finds the
    // App and the Engine alive (the Engine answers 503 once shut down).
    auto engine = std::make_shared<fxd::Engine>(o.plugin);  // never touches the Emulator here
    // Default captures folder resolved as fxMation-mcp resolves it; users can switch live to any
    // external folder via WorkspaceStore without restarting the server.
    const fs::path default_captures_root = fx::capture::captures_dir();
    auto app = std::make_shared<fxd::App>(o.plugin, token, [] { g_stop = true; });
    fxd::add_engine_routes(*app, engine);
    // AI runs: one at a time, in the active workspace folder, with fxMation-mcp.exe from this exe's folder;
    // the history sits beside the state file (tests isolate both through FX_DASHBOARD_STATE).
    auto runs = std::make_shared<fxd::RunManager>(state.parent_path() / L"dashboard_prompts.json", default_captures_root,
                                                  exe_path().parent_path() / L"fxMation-mcp.exe");
    auto workspace = std::make_shared<fxd::WorkspaceStore>(
        default_captures_root, state.parent_path() / L"workspaces.json",
        [runs, default_captures_root](const fs::path& next_root) {
            fx::capture::set_override_captures_dir(next_root == default_captures_root ? fs::path{} : next_root);
            runs->set_workdir(next_root);
        });
    if (!workspace->is_default()) {
        fx::capture::set_override_captures_dir(workspace->active());
        runs->set_workdir(workspace->active());
    }
    fxd::add_library_routes(*app, workspace);
    fxd::add_ai_routes(*app, runs);
    fxd::warm_agent_cache();
    fxd::add_system_routes(
        *app, {o.plugin, workspace->active(), exe_path().parent_path() / L"fxMation-mcp.exe", exe_path(),
               [workspace] { return workspace->active(); }});
    ServerPtr server;
    // POST /api/server/restart: a detached successor on the same port, plugin and idle timeout, which
    // waits for this process to exit (see above), then this server stops the usual way.
    auto spawn_successor = [&o, a = app.get()] {
        Options next = o;
        next.port = a->port();
        next.restart_of = long(GetCurrentProcessId());
        HANDLE child = spawn_server(next);
        if (!child) return false;
        CloseHandle(child);
        g_restarting = true;
        return true;
    };
    fxd::add_settings_routes(*app, o.plugin / L"config" / L"fx-settings.json", spawn_successor, [] { g_stop = true; });
    server = listen_on(static_cast<uint16_t>(o.port), o.restart_of > 0,
                       [app](fxd::http::Request& r, fxd::http::Connection& c) { app->handle(r, c); });
    if (!server) {
        const auto s = fxd::live_server();
        std::printf("already running: %s\n", s ? fxd::server_url(*s).c_str() : "?");
        runs->shutdown();
        engine->shutdown();
        return 0;
    }
    app->set_port(server->port());

    g_done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    SetConsoleCtrlHandler(on_console, TRUE);
    const fxd::ServerState st{GetCurrentProcessId(), server->port(), token, static_cast<int64_t>(std::time(nullptr))};
    fxd::write_state(state, st);
    std::printf("%s\n", fxd::server_url(st).c_str());
    std::fflush(stdout);

    std::thread idle([&] {
        const int64_t limit_ms = int64_t(o.idle_s) * 1000;
        while (!g_stop) {
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            // A running AI run keeps the server up even when no page watches it.
            if (limit_ms > 0 && server->idle_ms() >= limit_ms && runs->running().empty()) g_stop = true;
        }
        // Right away, while run() closes the connections: ends the event streams (their threads wait
        // for events, not on the socket), waits for a tool call in progress, shows a window this
        // process hid and saves a running recording. A running AI run is killed (its whole process
        // tree, through its Job) first, its history written and its event streams ended.
        runs->shutdown();
        engine->shutdown();
    });
    server->run(g_stop);
    g_stop = true;  // run() also returns on a select() failure: the idle thread must end then too
    idle.join();
    // Every handler has an answer now (the engine refuses new work): let the threads finish before
    // the App and the Engine go away.
    if (!server->wait_connections(kStopWaitMs))
        std::fprintf(stderr, "fxMation-dashboard: a connection is still open at exit\n");
    // A successor overwrites the state file once this process has exited; removing it here would
    // only open a gap in which a launcher starts a second server.
    if (!g_restarting) fxd::remove_state_if(state, token);
    if (g_done) SetEvent(g_done);
    return 0;
}

// A named mutex `Local\fxMation-dashboard-<kind>-<hash of the lower-cased path>`, held for the
// guard's lifetime (released at scope exit). Throws when it cannot be taken in time.
class NamedLock {
public:
    NamedLock(const wchar_t* kind, const fs::path& key_path, DWORD wait_ms) {
        std::wstring key = key_path.wstring();
        CharLowerBuffW(key.data(), DWORD(key.size()));
        uint64_t h = 1469598103934665603ull;  // FNV-1a
        for (wchar_t c : key) h = (h ^ uint64_t(c)) * 1099511628211ull;
        wchar_t name[96];
        swprintf(name, 96, L"Local\\fxMation-dashboard-%ls-%016llx", kind, static_cast<unsigned long long>(h));
        m_ = CreateMutexW(nullptr, FALSE, name);
        if (!m_) throw std::runtime_error("cannot create the launch lock");
        const DWORD w = WaitForSingleObject(m_, wait_ms);
        if (w != WAIT_OBJECT_0 && w != WAIT_ABANDONED) {
            CloseHandle(m_);
            throw std::runtime_error("another fxMation-dashboard is still starting; try again");
        }
    }
    ~NamedLock() {
        ReleaseMutex(m_);
        CloseHandle(m_);
    }
    NamedLock(const NamedLock&) = delete;
    NamedLock& operator=(const NamedLock&) = delete;

private:
    HANDLE m_ = nullptr;
};

// Rebuilding dashboard/ (remove img/, copy) must not interleave with another rebuild of the same plugin.
int build_gallery_locked(const fs::path& plugin) {
    NamedLock build(L"build", plugin, 60000);
    return build_gallery(plugin);
}

int run_launch(const Options& o) {
    std::optional<fxd::ServerState> s;
    {
        // One launcher at a time per state file (two quick double-clicks start one server), and the
        // gallery rebuild happens inside that turn.
        NamedLock launch(L"start", fxd::state_path(), kStartWaitMs + 60000);
        build_gallery_locked(o.plugin);
        s = fxd::live_server();
        if (!s) {
            if (HANDLE child = spawn_server(o)) {
                const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(kStartWaitMs);
                while (!s && std::chrono::steady_clock::now() < deadline) {
                    if (WaitForSingleObject(child, 100) == WAIT_OBJECT_0) break;  // it exited: port taken, ...
                    s = fxd::live_server();
                }
                if (!s) s = fxd::live_server();
                CloseHandle(child);
            }
        }
    }
    if (!s) {
        std::fprintf(stderr, "fxMation-dashboard: the server did not start\n");
        return 1;
    }
    const std::string url = fxd::server_url(*s);
    std::printf("%s\n", url.c_str());
    std::fflush(stdout);
    if (o.open) {
        const HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        const std::wstring wurl(url.begin(), url.end());  // ASCII
        const auto r = reinterpret_cast<INT_PTR>(
            ShellExecuteW(nullptr, L"open", wurl.c_str(), nullptr, nullptr, SW_SHOWNORMAL));
        if (SUCCEEDED(co)) CoUninitialize();
        if (r <= 32) {
            std::fprintf(stderr, "fxMation-dashboard: could not open the browser (ShellExecute error %d)\n", int(r));
            return 1;
        }
    }
    return 0;
}

int run() {
    const auto o = parse_args();
    if (!o) return 2;
    // A relative FX_DASHBOARD_STATE is pinned to this process's folder before any child (the detached
    // server, which runs in the exe folder) inherits it.
    if (GetEnvironmentVariableW(L"FX_DASHBOARD_STATE", nullptr, 0) > 1)
        SetEnvironmentVariableW(L"FX_DASHBOARD_STATE", fxd::state_path().c_str());
    switch (o->mode) {
        case Mode::build_only: return build_gallery_locked(o->plugin);
        case Mode::shortcut: return run_shortcut(o->plugin);
        case Mode::remove_shortcut: return run_remove_shortcut();
        case Mode::status: return run_status();
        case Mode::stop: return run_stop();
        case Mode::serve: return run_serve(*o);
        case Mode::launch: return run_launch(*o);
    }
    return 2;
}

}  // namespace

int main() {
    try {
        return run();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "fxMation-dashboard: %s\n", e.what());
        return 1;
    }
}
