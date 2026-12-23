// The dashboard's System tab and staleness check (spec: features learned from TestMation):
//   GET /api/system         {ready, checks: [{id, ok: true|false|null, detail, version?, path?, ...}]}
//   GET /api/server/status  {started_ms, exe_mtime_ms_at_start, exe_mtime_ms_now, outdated}
// Every probe is read-only: nothing here launches, moves or presses anything on the Emulator.
#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>

#include <nlohmann/json.hpp>

namespace fxd {

class App;

// Where the probes look. All paths are absolute.
struct SystemPaths {
    std::filesystem::path plugin;        // plugin root: config/fx-settings.json is read from here
    std::filesystem::path captures_root; // the folder the server really writes to
    std::filesystem::path mcp_exe;       // fxMation-mcp.exe
    std::filesystem::path dashboard_exe; // this process's exe, as it was started
    // Optional dynamic getter for the currently active captures folder (overrides captures_root when set).
    std::function<std::filesystem::path()> captures_root_fn = {};
};

// Unix time in milliseconds of the file's last write, 0 when it cannot be read.
int64_t file_mtime_ms(const std::filesystem::path& file);

// The checks, in this order: emulator, ffmpeg, captures, mcp, dashboard, lock, settings. Each has
// {id, ok, detail} and, where it applies, version, path and a few numbers (emulator: pid, width, height,
// hidden, installed; mcp and dashboard: bytes, mtime_ms; lock: busy, owner, pid; captures: writable).
//   emulator  ok: the window is open. Read-only: finds the window, never launches or moves it.
//   ffmpeg    ok: found (as the capture code finds it: FX_FFMPEG, PATH, ~\tools\ffmpeg-*) and `-version` ran.
//   captures  ok: the folder (or, while it does not exist yet, its nearest existing parent) is writable;
//             exists says which, tested_dir is the folder the temp file went into.
//   mcp       ok: fxMation-mcp.exe exists.
//   dashboard ok: its own exe is readable.
//   lock      ok: the shared calculator lock block is readable (busy is information, not a failure; it is true while this dashboard holds the lock too).
//   settings  ok: config/fx-settings.json exists, parses and passes the checks the server applies.
// ready: emulator, captures, mcp and settings are all ok. Each probe finishes within 5 s.
nlohmann::json system_report(const SystemPaths& paths);

// When this server started and whether its exe file has been replaced since (a build renames the
// running exe to *.exe.old and writes a new one at the original path).
class ServerStatus {
public:
    explicit ServerStatus(std::filesystem::path exe);  // notes the start time and the exe's mtime now
    // {started_ms, exe_mtime_ms_at_start, exe_mtime_ms_now, outdated}. outdated: the file at the path the
    // process started from has another mtime than at start (a rebuilt exe). Not outdated when either time is
    // unknown (0). A file that is missing right now (mid-build) is
    // reported as mtime 0 and not outdated.
    nlohmann::json report() const;

private:
    std::filesystem::path exe_;
    int64_t started_ms_ = 0, mtime_at_start_ = 0;
};

// User's real Windows Desktop folder (handles OneDrive redirection; FX_DESKTOP_DIR overrides in tests).
std::filesystem::path desktop_dir();
// Creates or updates `fxMation Dashboard.lnk` on Desktop pointing to dashboard\fxMationDashboard.exe
// (falling back to dashboard_exe). Throws std::runtime_error on failure.
std::filesystem::path create_desktop_shortcut(const std::filesystem::path& plugin,
                                              const std::filesystem::path& dashboard_exe);
// Removes `fxMation Dashboard.lnk` from Desktop if present. Returns {removed, path}.
std::pair<bool, std::filesystem::path> remove_desktop_shortcut();

void add_system_routes(App& app, SystemPaths paths);

}  // namespace fxd
