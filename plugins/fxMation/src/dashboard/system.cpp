#ifndef NOMINMAX  // MSVC builds already define it on the command line
#define NOMINMAX
#endif
#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <shobjidl.h>

#include "system.h"

#include <chrono>
#include <ctime>
#include <exception>
#include <fstream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>

#include "agents.h"
#include "app.h"
#include "capture/mp4.h"
#include "mcp/backend.h"
#include "mcp/backend_direct.h"
#include "mcp/config.h"
#include "mcp/emulator_lock.h"
#include "mcp/headless.h"

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace fxd {

namespace {

// Where the Emulator installs (the same path the direct backend launches; it is private there).
constexpr wchar_t kEmulatorExe[] =
    L"C:\\Program Files (x86)\\CASIO\\ClassWiz Emulator Subscription\\fx-580VN X Emulator\\fx-580VN X Emulator.exe";
constexpr unsigned long kFfmpegProbeMs = 4000;  // inside the 5 s a probe may take

std::string utf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(size_t(n > 0 ? n : 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

int64_t unix_ms(const FILETIME& ft) {
    const int64_t t = (int64_t(ft.dwHighDateTime) << 32) | int64_t(ft.dwLowDateTime);  // 100 ns since 1601
    return (t - 116444736000000000LL) / 10000;
}

struct FileInfo {
    uint64_t bytes = 0;
    int64_t mtime_ms = 0;
};

std::optional<FileInfo> file_info(const fs::path& file) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExW(file.c_str(), GetFileExInfoStandard, &d) || (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
        return std::nullopt;
    return FileInfo{(uint64_t(d.nFileSizeHigh) << 32) | d.nFileSizeLow, unix_ms(d.ftLastWriteTime)};
}

int64_t now_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

json check(const char* id, json ok, std::string detail) { return {{"id", id}, {"ok", std::move(ok)}, {"detail", std::move(detail)}}; }

// A failed probe is a result, not a crash of the whole report.
template <class F>
json guarded(const char* id, F&& probe) {
    try {
        return probe();
    } catch (const std::exception& e) {
        return check(id, false, std::string("the check failed: ") + e.what());
    }
}

json probe_emulator() {
    const bool installed = GetFileAttributesW(kEmulatorExe) != INVALID_FILE_ATTRIBUTES;
    json c = check("emulator", false, installed ? "installed, not running: open the fx-580VN X Emulator"
                                                : "the fx-580VN X Emulator is not installed");
    c["installed"] = installed;
    c["path"] = installed ? json(utf8(kEmulatorExe)) : json(nullptr);
    c["pid"] = nullptr;
    HWND hwnd = fx::find_emulator_window();  // read-only: only looks at windows
    if (!hwnd) return c;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    RECT rc{};
    GetClientRect(hwnd, &rc);
    const bool hidden = fx::headless::looks_hidden(hwnd);
    const int w = int(rc.right - rc.left), h = int(rc.bottom - rc.top);
    c["ok"] = true;
    c["pid"] = pid;
    c["width"] = w;
    c["height"] = h;
    c["hidden"] = hidden;
    c["detail"] = "running (pid " + std::to_string(pid) + "), window " + std::to_string(w) + "x" + std::to_string(h) +
                  (hidden ? ", hidden (headless)" : ", shown");
    return c;
}

json probe_ffmpeg() {
    const fs::path exe = fx::capture::find_ffmpeg();
    if (exe.empty())
        return check("ffmpeg", false, "not found: set FX_FFMPEG to ffmpeg.exe or put it on PATH (only MP4 needs it)");
    json c = check("ffmpeg", false, "found, but `-version` did not run");
    c["path"] = utf8(exe.wstring());
    std::optional<std::string> out;
    try {
        out = run_capture(command_line(exe, {L"-version"}), kFfmpegProbeMs);
    } catch (const std::invalid_argument&) {  // a .cmd path cmd.exe cannot run safely
    }
    if (!out) return c;
    std::string line = out->substr(0, out->find_first_of("\r\n"));
    if (line.size() > 200) line.resize(200);
    c["ok"] = true;
    c["version"] = line;
    c["detail"] = line;
    return c;
}

// Creates and removes a temp file in `dir`: the real test of "can a capture be written here".
bool can_write_in(const fs::path& dir) {
    const fs::path probe = dir / (L".fxmation-write-test-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
                                  std::to_wstring(GetTickCount64()) + L".tmp");
    HANDLE h = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                           FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    CloseHandle(h);  // deleted on close
    return true;
}

json probe_captures(const fs::path& root) {
    json c = check("captures", false, "");
    c["path"] = utf8(root.wstring());
    std::error_code ec;
    fs::path dir = root;
    bool exists = fs::is_directory(dir, ec);
    const bool root_exists = exists;
    c["exists"] = root_exists;
    // Not made yet (the first capture creates it): its nearest existing parent must take a file.
    while (!exists && dir.has_parent_path() && dir.parent_path() != dir) {
        dir = dir.parent_path();
        exists = fs::is_directory(dir, ec);
    }
    if (!exists) {
        c["writable"] = false;
        c["tested_dir"] = nullptr;
        c["detail"] = "the folder and its parents do not exist";
        return c;
    }
    const bool writable = can_write_in(dir);
    c["writable"] = writable;
    c["ok"] = writable;
    c["tested_dir"] = utf8(dir.wstring());
    if (root_exists)
        c["detail"] = writable ? "writable" : "cannot write a file in " + utf8(dir.wstring());
    else
        c["detail"] = std::string("the folder does not exist yet (it is created on the first capture); tested its parent ") +
                      utf8(dir.wstring()) + (writable ? ": writable" : ": not writable");
    return c;
}

json file_check(const char* id, const fs::path& file, const char* missing) {
    json c = check(id, false, missing);
    c["path"] = utf8(file.wstring());
    if (const auto info = file_info(file)) {
        c["ok"] = true;
        c["bytes"] = info->bytes;
        c["mtime_ms"] = info->mtime_ms;
        c["detail"] = std::to_string(info->bytes) + " bytes";
    }
    return c;
}

json probe_lock() {
    try {
        const fx::LockInfo info = fx::peek_lock();
        if (!info.version_ok) {
            json c = check("lock", false, "the shared calculator lock has another layout version (" +
                                              std::to_string(info.version) + "); update every fxMation process");
            c["busy"] = true;
            c["owner"] = "unknown";
            return c;
        }
        // Held now by any live process (this dashboard too) or used by another one a moment ago.
        const bool busy = (info.pid != 0 && fx::process_alive(info.pid)) || info.held_by_other || fx::other_active();
        json c = check("lock", true,
                       busy ? "busy (used by " + (info.owner.empty() ? std::string("another process") : info.owner) + ")"
                            : "free");
        c["busy"] = busy;
        c["owner"] = busy && !info.owner.empty() ? json(info.owner) : json(nullptr);
        c["pid"] = info.pid != 0 ? json(info.pid) : json(nullptr);
        return c;
    } catch (const fx::Error& e) {
        json c = check("lock", nullptr, std::string("the lock could not be read: ") + e.what());
        c["busy"] = nullptr;
        return c;
    }
}

json probe_settings(const fs::path& plugin) {
    const fs::path file = plugin / L"config" / L"fx-settings.json";
    json c = check("settings", false, "");
    c["path"] = utf8(file.wstring());
    std::error_code ec;
    if (!fs::is_regular_file(file, ec)) {
        c["detail"] = "config/fx-settings.json is missing (defaults are used)";
        return c;
    }
    const fx::Config cfg = fx::load_config(file);  // reads, parses and checks every value; never throws
    if (!cfg.error.empty()) {
        c["detail"] = cfg.error;
        return c;
    }
    c["ok"] = true;
    c["detail"] = "readable, valid JSON";
    return c;
}

}  // namespace

int64_t file_mtime_ms(const fs::path& file) {
    const auto info = file_info(file);
    return info ? info->mtime_ms : 0;
}

json system_report(const SystemPaths& p) {
    json checks = json::array();
    checks.push_back(guarded("emulator", probe_emulator));
    checks.push_back(guarded("ffmpeg", probe_ffmpeg));
    const fs::path active_caps = p.captures_root_fn ? p.captures_root_fn() : p.captures_root;
    checks.push_back(guarded("captures", [&] { return probe_captures(active_caps); }));
    checks.push_back(guarded("mcp", [&] { return file_check("mcp", p.mcp_exe, "fxMation-mcp.exe is missing: run setup\\build.ps1"); }));
    checks.push_back(guarded("dashboard", [&] { return file_check("dashboard", p.dashboard_exe, "the dashboard exe cannot be read"); }));
    checks.push_back(guarded("lock", probe_lock));
    checks.push_back(guarded("settings", [&] { return probe_settings(p.plugin); }));
    bool ready = true;
    for (const json& c : checks)
        if (c["id"] == "emulator" || c["id"] == "captures" || c["id"] == "mcp" || c["id"] == "settings")
            ready = ready && c["ok"] == true;
    return {{"ready", ready}, {"checks", checks}};
}

ServerStatus::ServerStatus(fs::path exe) : exe_(std::move(exe)), started_ms_(now_ms()), mtime_at_start_(file_mtime_ms(exe_)) {}

json ServerStatus::report() const {
    const int64_t now = file_mtime_ms(exe_);
    return {{"started_ms", started_ms_},
            {"exe_mtime_ms_at_start", mtime_at_start_},
            {"exe_mtime_ms_now", now},
            {"outdated", mtime_at_start_ != 0 && now != 0 && now != mtime_at_start_}};
}


namespace {

constexpr GUID kClsidShellLink = {0x00021401, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
constexpr GUID kIidShellLinkW = {0x000214F9, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
constexpr GUID kIidPersistFile = {0x0000010b, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};

std::wstring env_wide(const wchar_t* name) {
    const DWORD n = GetEnvironmentVariableW(name, nullptr, 0);
    if (n <= 1) return {};
    std::wstring out(n - 1, L'\0');
    const DWORD got = GetEnvironmentVariableW(name, out.data(), n);
    out.resize(got);
    return out;
}

}  // namespace

fs::path desktop_dir() {
    if (auto ov = env_wide(L"FX_DESKTOP_DIR"); !ov.empty()) return fs::path(ov);
    PWSTR raw = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Desktop, 0, nullptr, &raw)) && raw) {
        fs::path out(raw);
        CoTaskMemFree(raw);
        return out;
    }
    if (auto home = env_wide(L"USERPROFILE"); !home.empty()) return fs::path(home) / L"Desktop";
    return fs::temp_directory_path();
}

fs::path create_desktop_shortcut(const fs::path& plugin, const fs::path& dashboard_exe) {
    std::error_code ec;
    const fs::path gui_launcher = plugin / L"dashboard" / L"fxMationDashboard.exe";
    const fs::path target = fs::is_regular_file(gui_launcher, ec) ? fs::absolute(gui_launcher) : fs::absolute(dashboard_exe);
    if (!fs::is_regular_file(target, ec))
        throw std::runtime_error("dashboard executable not found: " + utf8(target.wstring()));

    const fs::path ico = plugin / L"src" / L"dashboard" / L"launcher" / L"fxMationDashboard.ico";
    const fs::path icon = fs::is_regular_file(ico, ec) ? fs::absolute(ico) : target;
    const fs::path desk = desktop_dir();
    fs::create_directories(desk, ec);
    if (ec) throw std::runtime_error("cannot create desktop folder: " + ec.message());
    const fs::path link = desk / L"fxMation Dashboard.lnk";

    std::exception_ptr err;
    std::thread worker([&] {
        const HRESULT co = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        if (FAILED(co)) {
            err = std::make_exception_ptr(std::runtime_error("COM initialization failed"));
            return;
        }
        IShellLinkW* psl = nullptr;
        IPersistFile* ppf = nullptr;
        try {
            HRESULT hr = CoCreateInstance(kClsidShellLink, nullptr, CLSCTX_INPROC_SERVER, kIidShellLinkW,
                                          reinterpret_cast<void**>(&psl));
            if (FAILED(hr) || !psl) throw std::runtime_error("CoCreateInstance(IShellLinkW) failed");
            if (FAILED(psl->SetPath(target.c_str()))) throw std::runtime_error("IShellLinkW::SetPath failed");
            psl->SetWorkingDirectory(target.parent_path().c_str());
            psl->SetIconLocation(icon.c_str(), 0);
            psl->SetDescription(L"fxMation Dashboard");
            hr = psl->QueryInterface(kIidPersistFile, reinterpret_cast<void**>(&ppf));
            if (FAILED(hr) || !ppf) throw std::runtime_error("QueryInterface(IPersistFile) failed");
            hr = ppf->Save(link.c_str(), TRUE);
            if (FAILED(hr)) throw std::runtime_error("IPersistFile::Save failed");
        } catch (...) {
            err = std::current_exception();
        }
        if (ppf) ppf->Release();
        if (psl) psl->Release();
        CoUninitialize();
    });
    worker.join();
    if (err) std::rethrow_exception(err);
    return link;
}

std::pair<bool, fs::path> remove_desktop_shortcut() {
    const fs::path link = desktop_dir() / L"fxMation Dashboard.lnk";
    std::error_code ec;
    const bool removed = fs::remove(link, ec);
    return {removed, link};
}

void add_system_routes(App& app, SystemPaths paths) {
    auto status = std::make_shared<ServerStatus>(paths.dashboard_exe);
    app.route("GET", "/api/system",
              [paths](http::Request&, http::Connection&) { return http::json_response(200, system_report(paths)); });
    app.route("GET", "/api/server/status",
              [status](http::Request&, http::Connection&) { return http::json_response(200, status->report()); });
    app.route("POST", "/api/system/shortcut", [paths](http::Request&, http::Connection&) {
        const fs::path link = create_desktop_shortcut(paths.plugin, paths.dashboard_exe);
        return http::json_response(200, {{"ok", true}, {"path", utf8(link.wstring())}});
    });
}

}  // namespace fxd
