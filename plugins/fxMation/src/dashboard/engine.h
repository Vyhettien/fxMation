// The dashboard's Emulator engine: one FxTools on a DirectBackend (the same code paths as the AI's
// fxMation-mcp), the key table, a status summary, and the live LCD poller that publishes VRAM and
// status changes to subscribers (the /api/lcd/events streams).
//
// Threads: every public member is safe to call from any connection thread. Tool calls are serialized
// by one mutex (FxTools is not thread-safe). The poller has its own read-only DirectBackend and never
// takes the calculator lock (EmulatorLock): it only reads memory and peeks at the shared block.
#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>

#include <nlohmann/json.hpp>

#include "app.h"

namespace fx {
class DirectBackend;
class FxTools;
}  // namespace fx

namespace fxd {

// The fxMation tools the page and an AI run may call (spec 5.3, 5.5): every fx_* tool except
// fx_read_memory. The one list: tool_allowed() checks it and claude_args() (agents.cpp) builds the AI's
// --allowedTools from it.
inline constexpr std::string_view kAllowedTools[] = {"fx_status",   "fx_press",  "fx_screen",
                                                     "fx_wait_idle", "fx_reset",  "fx_snapshot",
                                                     "fx_record",   "fx_record_device", "fx_headless"};

bool tool_allowed(std::string_view name);

// Poller timing (spec 5.3): VRAM every kPollMs, a status event on change and at least every
// kStatusEveryMs. While the Emulator is closed the poller only looks for it every kPollClosedMs.
constexpr int kPollMs = 30, kStatusCheckMs = 200, kStatusEveryMs = 2000, kPollClosedMs = 500;

class Engine {
public:
    // Called on the poller thread with ("lcd" | "status", JSON text). It must not block and must not
    // call back into the Engine; returning false drops the subscriber (its client went away).
    using Sink = std::function<bool(std::string_view event, std::string_view data)>;

    // plugin: the plugin root (guides from plugin/src/guide, settings from plugin/config). Never
    // touches the Emulator and never fails because it is closed.
    explicit Engine(const std::filesystem::path& plugin);
    ~Engine();  // shutdown()
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    // FxTools::call_tool, one call at a time. Throws ApiError 400 for a tool the page may not call or
    // args that are not an object, 503 after shutdown(). A busy calculator or a closed Emulator is a
    // normal result with isError, exactly as the AI gets it.
    nlohmann::json call_tool(const std::string& name, const nlohmann::json& args);
    // [{name, rect:[x,y,w,h]}] from fx::all_keys(), names without brackets, face coordinates.
    nlohmann::json keys() const;
    // {connected, pid, idle, detail, window:{on_screen, headless}, owner_busy, owner}. owner_busy: another
    // process holds the calculator or used it within 3 s; owner is its name then, else null.
    nlohmann::json status();
    // Starts the Emulator when it is not running (a separate DirectBackend(true, leave)), then status().
    nlohmann::json launch_emulator();

    // Adds a subscriber; the poller starts with the first one. It first gets the last known lcd and
    // status events (when there are any), then every change. on_end runs (on the caller of shutdown())
    // when the engine stops while the subscriber is still there. Throws ApiError 503 after shutdown().
    int subscribe(Sink sink, std::function<void()> on_end = {});
    // Removes a subscriber (unknown ids are ignored). When it returns, its sink is not running and is
    // never called again. The poller stops polling when none is left.
    void unsubscribe(int id);

    // Stops the poller, ends every subscription (on_end), shows the window again if this process hid
    // it, then destroys FxTools (a running recording is saved). Waits for a tool call in progress.
    // Safe to call more than once; later tool calls and subscriptions get ApiError 503.
    void shutdown();

    // For tests.
    size_t subscribers() const;
    bool polling() const { return polling_; }

    // Reads the status summary through its own read-only backend (one thread at a time).
    struct StatusReader;

private:
    struct Sub {
        Sink sink;
        std::function<void()> on_end;
    };
    void poll_loop();
    // Calls every sink with one event and drops those that return false (subs_mutex_ held).
    void publish_locked(const char* event, const std::string& data);

    std::mutex shutdown_mutex_;  // one shutdown() at a time

    // Tool calls (FxTools and its backend).
    std::mutex tool_mutex_;
    std::unique_ptr<fx::DirectBackend> backend_;
    std::unique_ptr<fx::FxTools> tools_;

    // GET /api/status has its own backend (never the poller's, never the tools').
    std::mutex status_mutex_;
    std::unique_ptr<StatusReader> status_reader_;
    std::mutex launch_mutex_;  // one Emulator start at a time

    // Subscribers and the poller.
    mutable std::mutex subs_mutex_;
    std::condition_variable subs_cv_;
    std::map<int, Sub> subs_;
    int next_id_ = 1;
    bool stopped_ = false;  // shutdown() ran (guarded by subs_mutex_)
    std::string last_lcd_, last_status_;  // last published events (guarded by subs_mutex_)
    std::thread poller_;
    std::atomic<bool> polling_{false};
};

}  // namespace fxd
