#ifndef NOMINMAX  // MSVC builds already define it on the command line
#define NOMINMAX
#endif
#include <windows.h>

#include "engine.h"

#include <chrono>
#include <cstdio>
#include <iterator>
#include <utility>
#include <vector>

#include "capture/recorder.h"
#include "common/keys.h"
#include "common/lcd.h"
#include "common/png.h"
#include "mcp/backend_direct.h"
#include "mcp/config.h"
#include "mcp/emulator_lock.h"
#include "mcp/headless.h"
#include "mcp/tools.h"

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace fxd {

namespace {

constexpr int kOwnerRecentMs = 3000;  // spec 5.4: "AI busy" while another process used it this recently

int64_t now_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

std::string utf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(size_t(n > 0 ? n : 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

// timeBeginPeriod(1) for one tool call: the backend polls the firmware with Sleep(1), and fxMation-mcp
// runs with 1 ms timer resolution too, so key presses take the same time from both.
struct FineTimer {
    FineTimer() { timeBeginPeriod(1); }
    ~FineTimer() { timeEndPeriod(1); }
    FineTimer(const FineTimer&) = delete;
    FineTimer& operator=(const FineTimer&) = delete;
};

}  // namespace

bool tool_allowed(std::string_view name) {
    for (std::string_view t : kAllowedTools)
        if (t == name) return true;
    return false;
}

// The status summary, read through a read-only DirectBackend (WindowMode::leave: it never moves or
// shows the window). Never takes the calculator lock: the shared block is only peeked at.
struct Engine::StatusReader {
    fx::DirectBackend be{false, fx::WindowMode::leave};
    HWND hwnd = nullptr;  // cached emulator window (finding it walks every top-level window)

    json read() {
        const fx::Status s = be.status();
        // A block of another layout version: nothing in it can be read (owner, pids, headless flag).
        bool version_ok = true;
        bool busy = false;
        std::string owner;
        try {
            const fx::LockInfo info = fx::peek_lock();
            version_ok = info.version_ok;
            if (version_ok) {
                owner = info.owner;
                busy = fx::other_active(kOwnerRecentMs);
            } else {
                owner = "unknown";
                busy = true;  // someone with another layout may be using the calculator
            }
        } catch (const fx::Error&) {
        }
        json window = {{"on_screen", false}, {"headless", false}};
        if (s.connected) {
            DWORD pid = 0;
            if (!hwnd || !IsWindow(hwnd) || !GetWindowThreadProcessId(hwnd, &pid) || pid != s.pid)
                hwnd = fx::find_emulator_window();
            if (hwnd) {
                window["on_screen"] = fx::headless::query(hwnd).on_screen;
                try {
                    // The shared hidden flag, read without the mutex like peek_lock(): a display hint only.
                    const fx::SharedHeadless& h = fx::detail::shared_block().headless;
                    window["headless"] =
                        version_ok && h.hidden != 0 && h.hwnd == uint64_t(reinterpret_cast<uintptr_t>(hwnd));
                } catch (const fx::Error&) {  // the shared block could not be opened
                }
            }
        }
        return {{"connected", s.connected},
                {"pid", s.connected ? json(s.pid) : json(nullptr)},
                {"idle", s.connected && s.idle},
                {"detail", s.detail},
                {"window", window},
                {"owner_busy", busy},
                {"owner", busy && !owner.empty() ? json(owner) : json(nullptr)}};
    }
};

Engine::Engine(const fs::path& plugin) {
    // As fxMation-mcp's main(): settings (a missing or invalid file means the defaults), the captures
    // folder FxTools writes to, the guides, and a backend that leaves the window alone (spec 5.3: a
    // hidden or headless window belongs to whoever set it).
    fx::Config config = fx::load_config(plugin / "config" / "fx-settings.json");
    if (!config.error.empty())
        std::fprintf(stderr, "fxMation-dashboard: %s ignored, defaults used: %s\n", utf8(config.file.wstring()).c_str(),
                     config.error.c_str());
    fx::capture::set_configured_captures_dir(config.captures_dir);
    backend_ = std::make_unique<fx::DirectBackend>(false, fx::WindowMode::leave);
    tools_ = std::make_unique<fx::FxTools>(*backend_, fx::FxTools::default_reader(), plugin / "src" / "guide",
                                           std::move(config));
    status_reader_ = std::make_unique<StatusReader>();
}

Engine::~Engine() { shutdown(); }

json Engine::call_tool(const std::string& name, const json& args) {
    if (!tool_allowed(name)) throw ApiError(400, "unknown tool: " + name.substr(0, 64));
    if (!args.is_null() && !args.is_object()) throw ApiError(400, "args must be an object");
    std::lock_guard<std::mutex> lock(tool_mutex_);  // FxTools is not thread-safe: one call at a time
    if (!tools_) throw ApiError(503, "the dashboard is shutting down");
    FineTimer timer;
    return tools_->call_tool(name, args.is_null() ? json::object() : args);
}

json Engine::keys() const {
    json out = json::array();
    for (const fx::KeyDef& k : fx::all_keys()) {
        std::string name = k.name;
        if (name.size() >= 2 && name.front() == '[' && name.back() == ']') name = name.substr(1, name.size() - 2);
        out.push_back({{"name", name}, {"rect", json::array({k.x, k.y, k.w, k.h})}});
    }
    return out;
}

json Engine::status() {
    std::lock_guard<std::mutex> lock(status_mutex_);
    return status_reader_->read();
}

json Engine::launch_emulator() {
    fx::Status launched;
    {
        std::lock_guard<std::mutex> lock(launch_mutex_);  // two quick clicks start one Emulator
        fx::DirectBackend launcher(true, fx::WindowMode::leave);
        launched = launcher.status();  // starts it when missing and waits for the first key wait
    }
    json s = status();
    if (!launched.connected) s["detail"] = launched.detail;  // why the start failed
    return s;
}

int Engine::subscribe(Sink sink, std::function<void()> on_end) {
    std::lock_guard<std::mutex> lock(subs_mutex_);
    if (stopped_) throw ApiError(503, "the dashboard is shutting down");
    const int id = next_id_++;
    // Catch up first: the screen and status as last published, so a new page draws at once.
    bool keep = true;
    if (!last_lcd_.empty()) keep = sink("lcd", last_lcd_);
    if (keep && !last_status_.empty()) keep = sink("status", last_status_);
    if (keep) subs_.emplace(id, Sub{std::move(sink), std::move(on_end)});
    if (!poller_.joinable()) poller_ = std::thread([this] { poll_loop(); });
    subs_cv_.notify_all();
    return id;
}

void Engine::unsubscribe(int id) {
    std::lock_guard<std::mutex> lock(subs_mutex_);  // also waits for a publish in progress
    if (subs_.erase(id) && subs_.empty()) subs_cv_.notify_all();
}

size_t Engine::subscribers() const {
    std::lock_guard<std::mutex> lock(subs_mutex_);
    return subs_.size();
}

void Engine::publish_locked(const char* event, const std::string& data) {
    for (auto it = subs_.begin(); it != subs_.end();) {
        bool ok = false;
        try {
            ok = it->second.sink(event, data);
        } catch (const std::exception& e) {
            std::fprintf(stderr, "fxMation-dashboard: event stream: %s\n", e.what());
        }
        it = ok ? std::next(it) : subs_.erase(it);
    }
    if (std::string_view(event) == "lcd") last_lcd_ = data;
    else last_status_ = data;
}

// The SETUP items in the calculator's RAM, found by changing each item and comparing memory (fx-580VN X
// Emulator): 0xD11A number format (0 Norm 1, 4 Norm 2, 8 Fix, 9 Sci), 0xD11B its digits, 0xD11C decimal
// mark (1 Dot), 0xD11D angle unit (4 Deg, 5 Rad, 6 Grad), 0xD11E Math input (1) or Line, 0xD11F fraction
// result (1 ab/c, 0 d/c), 0xD120 complex (1 a+bi, 0 r∠θ), 0xD121 statistics frequency, 0xD122 recurring
// decimal, 0xD124 decimal output (1), 0xD126 table (1 f(x),g(x)), 0xD127 Engineer symbols, 0xD128 digit
// separator, 0xD12A equation complex roots (1 = On). The page decodes them (app.js, decodeSetup).
constexpr uint32_t kSetupAddr = 0xD11A;
constexpr uint32_t kSetupSize = 0x11;
// Calculator memory variables in RAM (fx-580VN X Emulator): 12 x 10-byte slots from 0xD31A:
// M (+0), Ans (+10), A (+20), B (+30), C (+40), D (+50), E (+60), F (+70), x (+80), y (+90),
// PreAns (+100), z (+110). Decoded in app.js (decodeVars).
constexpr uint32_t kVarsAddr = 0xD31A;
constexpr uint32_t kVarsSize = 0x78;

void Engine::poll_loop() {
    // The poller's own reader (this thread only): ReadProcessMemory needs no calculator lock.
    StatusReader reader;
    std::vector<uint8_t> last_vram, last_setup, last_vars;
    int last_mode = -1;
    bool last_connected = false;
    std::string last_status;
    int64_t last_status_sent = 0, last_status_check = 0;
    const int64_t t0 = now_ms();

    std::unique_lock<std::mutex> lock(subs_mutex_);
    while (!stopped_) {
        if (subs_.empty()) {
            // Nobody watches: forget what was sent (the next subscriber gets fresh events) and sleep.
            polling_ = false;
            last_lcd_.clear();
            last_status_.clear();
            last_vram.clear();
            last_setup.clear();
            last_vars.clear();
            last_mode = -1;
            last_status.clear();
            subs_cv_.wait(lock, [&] { return stopped_ || !subs_.empty(); });
            continue;
        }
        polling_ = true;
        lock.unlock();

        std::string lcd_event, status_event;
        bool connected = true;
        try {
            std::vector<uint8_t> vram = reader.be.read_memory(fx::kVramAddr, fx::kVramSize);
            std::vector<uint8_t> setup = reader.be.read_memory(kSetupAddr, kSetupSize);
            std::vector<uint8_t> vars = reader.be.read_memory(kVarsAddr, kVarsSize);
            const uint8_t mode = fx::capture::read_mode(reader.be);
            if (vram != last_vram || setup != last_setup || vars != last_vars || mode != last_mode) {
                lcd_event = json{{"vram", fx::base64(vram)}, {"setup", fx::base64(setup)},
                                 {"vars", fx::base64(vars)}, {"mode", mode}, {"t", now_ms() - t0}}.dump();
                last_vram = std::move(vram);
                last_setup = std::move(setup);
                last_vars = std::move(vars);
                last_mode = mode;
            }
        } catch (const std::exception&) {  // fx::Error or anything else: never terminate the poller
            connected = false;  // closed or restarting: the status event says so
            last_vram.clear();  // a screen read after a reconnect is always sent
            last_setup.clear();
            last_vars.clear();
            last_mode = -1;
        }
        const int64_t now = now_ms();
        if (connected != last_connected || now - last_status_check >= kStatusCheckMs) {
            last_status_check = now;
            last_connected = connected;
            std::string s;
            try {
                // Replace bad bytes (e.g. a torn read of the shared block) instead of throwing.
                s = reader.read().dump(-1, ' ', false, json::error_handler_t::replace);
            } catch (const std::exception&) {
                s = last_status;  // keep the last good status; the next check tries again
            }
            if (s != last_status || now - last_status_sent >= kStatusEveryMs) {
                last_status_sent = now;
                last_status = s;
                status_event = std::move(s);
            }
        }

        lock.lock();
        if (stopped_) break;
        if (!lcd_event.empty()) publish_locked("lcd", lcd_event);
        if (!status_event.empty()) publish_locked("status", status_event);
        subs_cv_.wait_for(lock, std::chrono::milliseconds(connected ? kPollMs : kPollClosedMs),
                          [&] { return stopped_ || subs_.empty(); });
    }
    polling_ = false;
}

void Engine::shutdown() {
    std::lock_guard<std::mutex> once(shutdown_mutex_);
    std::map<int, Sub> ended;
    {
        std::lock_guard<std::mutex> lock(subs_mutex_);
        stopped_ = true;
        ended.swap(subs_);
        subs_cv_.notify_all();
    }
    if (poller_.joinable()) poller_.join();
    for (auto& entry : ended)
        if (entry.second.on_end) entry.second.on_end();  // the event streams end now

    // Waits for a tool call in progress. Shows the window again first if this process hid it (saving
    // a recording can take a while, and the process may be killed meanwhile), as fxMation-mcp does.
    std::lock_guard<std::mutex> lock(tool_mutex_);
    if (backend_) backend_->restore_window();
    tools_.reset();  // saves a running recording
    backend_.reset();
}

}  // namespace fxd
