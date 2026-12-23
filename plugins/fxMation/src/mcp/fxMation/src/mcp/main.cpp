// fxMation-mcp: Open-source MCP server over stdio for automating the fx-580VN X Emulator (direct mode).
// stdout carries only JSON-RPC messages (one per line); logs go to stderr. Exits when stdin closes.
#include <fcntl.h>
#include <io.h>
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "capture/mp4.h"
#include "mcp/backend_direct.h"
#include "mcp/config.h"
#include "mcp/emulator_lock.h"
#include "mcp/guide.h"
#include "mcp/server.h"
#include "mcp/tools.h"

namespace {

std::string wide_to_utf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(size_t(std::max(0, n)), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring get_env_w(const wchar_t* name) {
    const DWORD n = GetEnvironmentVariableW(name, nullptr, 0);
    if (n == 0) return {};
    std::wstring buf(n - 1, L'\0');
    GetEnvironmentVariableW(name, buf.data(), n);
    return buf;
}

std::filesystem::path find_llvm_mingw_clang() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const std::wstring env = get_env_w(L"LLVM_MINGW");
    if (!env.empty()) {
        const fs::path p = fs::path(env) / L"bin" / L"x86_64-w64-mingw32-clang++.exe";
        if (fs::exists(p, ec)) return p;
    }
    wchar_t found[MAX_PATH] = {};
    if (SearchPathW(nullptr, L"x86_64-w64-mingw32-clang++.exe", nullptr, MAX_PATH, found, nullptr) > 0) {
        return fs::path(found);
    }
    const std::wstring home = get_env_w(L"USERPROFILE");
    if (!home.empty()) {
        const fs::path tools = fs::path(home) / L"tools";
        if (fs::is_directory(tools, ec)) {
            std::vector<fs::path> hits;
            for (const auto& ent : fs::directory_iterator(tools, ec)) {
                if (!ent.is_directory(ec)) continue;
                const std::wstring nm = ent.path().filename().wstring();
                if (nm.rfind(L"llvm-mingw-", 0) != 0) continue;
                const fs::path cand = ent.path() / L"bin" / L"x86_64-w64-mingw32-clang++.exe";
                if (fs::exists(cand, ec)) hits.push_back(cand);
            }
            if (!hits.empty()) {
                std::sort(hits.begin(), hits.end());
                return hits.back();
            }
        }
    }
    return {};
}

// MSVC's x64 cl.exe from the newest Visual Studio / Build Tools install, or empty. Same places vswhere knows:
// <Program Files[ (x86)]>\Microsoft Visual Studio\<version>\<edition>\VC\Tools\MSVC\<tools>\bin\Hostx64\x64.
std::filesystem::path find_msvc_cl() {
    namespace fs = std::filesystem;
    std::error_code ec;
    std::vector<fs::path> hits;
    for (const wchar_t* root_var : {L"ProgramFiles", L"ProgramFiles(x86)"}) {
        const std::wstring root = get_env_w(root_var);
        if (root.empty()) continue;
        const fs::path vs = fs::path(root) / L"Microsoft Visual Studio";
        if (!fs::is_directory(vs, ec)) continue;
        for (const auto& ver : fs::directory_iterator(vs, ec)) {
            if (!ver.is_directory(ec)) continue;
            for (const auto& edition : fs::directory_iterator(ver.path(), ec)) {
                const fs::path tools = edition.path() / L"VC" / L"Tools" / L"MSVC";
                if (!fs::is_directory(tools, ec)) continue;
                for (const auto& t : fs::directory_iterator(tools, ec)) {
                    const fs::path cl = t.path() / L"bin" / L"Hostx64" / L"x64" / L"cl.exe";
                    if (fs::exists(cl, ec)) hits.push_back(cl);
                }
            }
        }
    }
    if (hits.empty()) return {};
    // Newest toolset: compare the tools version folder (e.g. 14.52.37025) numerically.
    auto version = [](const fs::path& cl) {
        std::vector<int> v;
        const std::wstring s = cl.parent_path().parent_path().parent_path().parent_path().filename().wstring();
        for (size_t i = 0; i < s.size();) {
            size_t j = s.find(L'.', i);
            if (j == std::wstring::npos) j = s.size();
            v.push_back(std::wcstol(s.substr(i, j - i).c_str(), nullptr, 10));
            i = j + 1;
        }
        return v;
    };
    return *std::max_element(hits.begin(), hits.end(), [&](const fs::path& a, const fs::path& b) { return version(a) < version(b); });
}

int run_check() {
    namespace fs = std::filesystem;
    std::error_code ec;
    wchar_t self_buf[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, self_buf, MAX_PATH);
    const fs::path bin_dir = fs::path(self_buf).parent_path();
    const fs::path cap_exe = bin_dir / L"fxMation-capture.exe";

    const std::wstring emu_env = get_env_w(L"FX_EMULATOR_DIR");
    const fs::path emu_dir = emu_env.empty()
                                 ? fs::path(L"C:\\Program Files (x86)\\CASIO\\ClassWiz Emulator Subscription\\fx-580VN X Emulator")
                                 : fs::path(emu_env);
    const fs::path emu_exe = emu_dir / L"fx-580VN X Emulator.exe";

    HWND hwnd = FindWindowW(nullptr, L"fx-580VN X Emulator");
    DWORD pid = 0;
    if (hwnd) GetWindowThreadProcessId(hwnd, &pid);

    const fs::path ff = fx::capture::find_ffmpeg();
    const fs::path cxx = find_llvm_mingw_clang();
    const fs::path msvc = find_msvc_cl();

    std::printf("fxMation-mcp.exe     : OK (%s %s)\n", fx::kServerName, fx::kServerVersion);
    std::printf("fxMation-capture.exe : %s\n",
                fs::exists(cap_exe, ec) ? "OK" : "MISSING (run setup\\build.ps1)");
    const fs::path guide_dir = fx::default_guide_dir();
    const size_t guides = fx::list_guides(guide_dir).size();
    if (guides)
        std::printf("AI guides (src\\guide): OK (%zu files)\n", guides);
    else
        std::printf("AI guides (src\\guide): MISSING (%s)\n", wide_to_utf8(guide_dir.wstring()).c_str());
    fx::reconcile_settings(fx::default_config_path());
    fx::Config config = fx::load_config(fx::default_config_path());
    const std::string config_path = wide_to_utf8(config.file.wstring());
    if (!config.found)
        std::printf("Settings (config)    : not found, defaults used (%s)\n", config_path.c_str());
    else if (!config.error.empty())
        std::printf("Settings (config)    : INVALID, defaults used: %s (%s)\n", config.error.c_str(), config_path.c_str());
    else
        std::printf("Settings (config)    : OK (%s)\n", config_path.c_str());
    fx::capture::set_configured_captures_dir(config.captures_dir);
    std::printf("Captures folder      : %s\n", wide_to_utf8(fx::capture::captures_dir().wstring()).c_str());
    std::printf("Emulator installed   : %s\n",
                fs::exists(emu_exe, ec) ? "OK" : "NOT FOUND at default path");
    if (hwnd && pid) {
        std::printf("Emulator running     : YES (PID %lu)\n", static_cast<unsigned long>(pid));
    } else {
        std::printf("Emulator running     : NO (start Emulator or use --launch)\n");
    }
    if (!ff.empty()) {
        std::printf("ffmpeg (for MP4)     : OK (%s)\n", wide_to_utf8(ff.wstring()).c_str());
    } else {
        std::printf("ffmpeg (for MP4)     : NOT FOUND (optional; GIF/PNG/JPG still work)\n");
    }
    if (!cxx.empty()) {
        std::printf("llvm-mingw (builder) : OK (%s)\n", wide_to_utf8(cxx.wstring()).c_str());
    } else {
        std::printf("llvm-mingw (builder) : NOT FOUND (only needed to compile from source)\n");
    }
    // Either compiler builds the plugin (setup\build.ps1 -Compiler auto|llvm-mingw|msvc).
    if (!msvc.empty()) {
        std::printf("MSVC (builder)       : OK (%s)\n", wide_to_utf8(msvc.wstring()).c_str());
    } else {
        std::printf("MSVC (builder)       : NOT FOUND (only needed to compile from source; llvm-mingw or MSVC is enough)\n");
    }
    return 0;
}

// --show-window: bring back an emulator window a headless server left off-screen (for instance a
// server that was killed). Uses the saved look while another fxMation process keeps the shared state;
// without it the tool-window bit goes, the taskbar button comes back, and a window on no monitor
// moves to the primary work area's top-left.
int run_show_window() {
    SetProcessDPIAware();  // window coordinates in physical pixels, same as the server's
    HWND h = fx::find_emulator_window();
    if (!h) {
        std::printf("emulator window not found: nothing to show\n");
        return 1;
    }
    fx::headless::Window window;
    bool changed = false;
    try {
        changed = window.show(h);
    } catch (const fx::Error& e) {  // the calculator lock stayed busy
        std::printf("could not show the emulator window: %s\n", e.what());
        return 1;
    }
    const fx::headless::WindowInfo w = fx::headless::query(h);
    std::printf("%s at (%ld, %ld), %ldx%ld\n",
                changed ? "emulator window shown" : "emulator window was already on screen", w.rect.left,
                w.rect.top, w.rect.right - w.rect.left, w.rect.bottom - w.rect.top);
    return 0;
}

// Ctrl+C / console close: show a window headless mode hid before the process ends.
std::atomic<fx::DirectBackend*> g_backend{nullptr};

BOOL WINAPI on_console_event(DWORD) {
    if (fx::DirectBackend* b = g_backend.load()) b->restore_window();
    return FALSE;  // then the default handling ends the process
}

}  // namespace

static void usage() {
    std::fprintf(stderr,
                 "usage: fxMation-mcp [--launch] [--headless] [--check] [--show-window] [--version]\n"
                 "  --launch   start the emulator if it is not running\n"
                 "  --headless keep the emulator window off-screen (keys and screen reads still work);\n"
                 "             it is shown again when the server exits (see also the fx_headless tool)\n"
                 "  --check    verify binaries, emulator, ffmpeg, and compiler prerequisites\n"
                 "  --show-window  bring back an emulator window left off-screen (e.g. by a killed\n"
                 "             headless server), then exit\n"
                 "  --version  print server name and version\n"
                 "Speaks MCP (JSON-RPC 2.0) on stdin/stdout using read-only memory & Win32 window messages.\n");
}

int main(int argc, char** argv) {
    fx::set_lock_owner("mcp");  // how the dashboard names this process while it holds the calculator
    bool launch = false, headless = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--launch") == 0) {
            launch = true;
        } else if (std::strcmp(argv[i], "--headless") == 0) {
            headless = true;
        } else if (std::strcmp(argv[i], "--check") == 0) {
            return run_check();
        } else if (std::strcmp(argv[i], "--show-window") == 0) {
            return run_show_window();
        } else if (std::strcmp(argv[i], "--version") == 0) {
            std::printf("%s %s\n", fx::kServerName, fx::kServerVersion);
            return 0;
        } else {
            usage();
            return std::strcmp(argv[i], "--help") == 0 ? 0 : 2;
        }
    }

    // Without --headless the server still brings back a window an earlier server left hidden.
    auto backend = std::make_unique<fx::DirectBackend>(
        launch, headless ? fx::WindowMode::headless : fx::WindowMode::show);
    g_backend = backend.get();
    SetConsoleCtrlHandler(on_console_event, TRUE);

    _setmode(_fileno(stdin), _O_BINARY);   // no CRLF translation on the JSON-RPC stream
    _setmode(_fileno(stdout), _O_BINARY);
    timeBeginPeriod(1);                    // 1 ms Sleep granularity for idle polling

    // Settings: a missing or invalid file is not fatal (defaults); say why on stderr.
    fx::reconcile_settings(fx::default_config_path());
    fx::Config config = fx::load_config(fx::default_config_path());
    if (!config.error.empty())
        std::fprintf(stderr, "[fxMation-mcp] %s ignored, defaults used: %s\n",
                     wide_to_utf8(config.file.wstring()).c_str(), config.error.c_str());
    fx::capture::set_configured_captures_dir(config.captures_dir);
    fx::FxTools tools(*backend, fx::FxTools::default_reader(), fx::default_guide_dir(), std::move(config));
    fx::McpServer server(tools);
    std::fprintf(stderr, "[fxMation-mcp] %s ready (backend direct%s)\n", fx::kServerVersion,
                 headless ? ", headless" : "");

    constexpr size_t kMaxLine = 1 << 20;  // 1 MB: far above any valid request here
    auto send = [](const std::string& s) {
        std::fwrite(s.data(), 1, s.size(), stdout);
        std::fputc('\n', stdout);
        std::fflush(stdout);
    };
    std::string line;
    while (std::getline(std::cin, line)) {
        if (line.size() > kMaxLine) {
            send(R"({"jsonrpc":"2.0","id":null,"error":{"code":-32600,"message":"Request too large"}})");
            continue;
        }
        try {
            if (auto reply = server.handle(line)) send(*reply);
        } catch (const std::exception& e) {  // never die on one bad message
            std::fprintf(stderr, "[fxMation-mcp] internal error: %s\n", e.what());
            send(R"({"jsonrpc":"2.0","id":null,"error":{"code":-32603,"message":"Internal error"}})");
        }
    }
    std::fprintf(stderr, "[fxMation-mcp] stdin closed, exiting\n");
    timeEndPeriod(1);
    // Before the tools are destroyed: saving a running recording can take a while, and the client
    // may kill the process meanwhile. (The backend destructor would show the window too.)
    backend->restore_window();
    // The handler must not reach the backend while it is destroyed. (A call already running on
    // the handler's thread is harmless: restore_window() takes the calculator mutex.)
    SetConsoleCtrlHandler(on_console_event, FALSE);
    g_backend = nullptr;
    return 0;
}
