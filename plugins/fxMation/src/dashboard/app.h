// The dashboard's request handling: access checks (Host, session, mutation guard), the /?t= login,
// a route table for /api/*, and static files from <plugin>/dashboard/. Later features add routes
// with App::route; handlers throw ApiError for a clean error reply.
#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "http.h"

namespace fxd {

// Thrown by a route handler: becomes error_response(status, what()). Any other exception becomes a
// 500 that does not leak its message.
struct ApiError : std::runtime_error {
    int status;
    ApiError(int s, std::string m);
};

class App {
public:
    // Returns the reply; a handler that streams (Connection::begin_sse) or answers itself
    // (Connection::send) may return anything, it is ignored.
    using Handler = std::function<http::Response(http::Request&, http::Connection&)>;

    // plugin: the plugin root (static files from plugin/dashboard). stop: asks the server to exit.
    // Registers GET /api/ping and POST /api/shutdown.
    App(std::filesystem::path plugin, std::string token, std::function<void()> stop);

    // The port the server listens on; set before the server runs (Host and Origin checks use it).
    void set_port(uint16_t port) { port_ = port; }
    uint16_t port() const { return port_; }
    const std::filesystem::path& plugin() const { return plugin_; }
    const std::string& token() const { return token_; }

    // `path` ending in '*' matches every path starting with the part before it.
    void route(std::string method, std::string path, Handler);

    // The Server handler.
    void handle(http::Request&, http::Connection&);

private:
    struct Route {
        std::string method, path;
        bool prefix = false;
        Handler handler;
    };
    http::Response dispatch(http::Request&, http::Connection&);
    http::Response serve_static(const http::Request&) const;

    std::filesystem::path plugin_;
    std::string token_;
    std::function<void()> stop_;
    uint16_t port_ = 0;
    std::vector<Route> routes_;
};

class Engine;

// An open event stream with no event to send gets a comment this often (spec 5.2), so proxies and the
// browser keep it, and a dead client is noticed.
constexpr int kSseHeartbeatMs = 15000;

// The Control tab's API on an Engine (spec 5.5): POST /api/tool {name, args}, GET /api/keys,
// GET /api/status, POST /api/emulator/launch and GET /api/lcd/events (SSE: "lcd" and "status"
// events). The engine is shared-owned: a request still running when the server stops keeps it alive.
void add_engine_routes(App& app, std::shared_ptr<Engine> engine);

// The Library tab's API (spec 5.5) on the captures folder `captures_root`, resolved once at server start
// exactly as fxMation-mcp resolves it (a captures_dir change applies after a restart):
//   GET    /api/captures              {root, files: list_captures(root)}
//   GET    /api/captures/summary      {count, newest_mtime_ms} (counts exactly what GET /api/captures lists)
//   GET    /api/captures/file?path=   the file (its MIME type, no-store, nosniff, Range for video)
//   POST   /api/captures/open         {path, reveal?} -> {ok}
//   POST   /api/captures/rename       {path, name} -> {ok, path}: same folder, same extension, never overwrites
//   GET    /api/sequences             {sequences: [{name, rows, mtime}]} (Keylogger, sequences.h)
//   PUT    /api/sequences             {name, rows} -> the saved sequence (replaces one of that name)
//   DELETE /api/sequences?name=       to the Recycle Bin -> {ok}
//   DELETE /api/captures?path=        to the Recycle Bin -> {ok}; 409 (file kept) when it would be a
//                                     permanent delete (no Recycle Bin there, file too large, ...)
// Every path goes through safe_capture_path(); a refused one is 400.
class WorkspaceStore;
void add_library_routes(App& app, std::shared_ptr<WorkspaceStore> workspace);
void add_library_routes(App& app, std::filesystem::path captures_root);

// The Settings tab's API (spec 5.5) on `settings_file` (<plugin>/config/fx-settings.json):
//   GET   /api/settings            settings_payload(file)
//   PATCH /api/settings {path, value}  patch_setting(); the new settings_payload, or 400 with the reason
//   POST  /api/server/restart      202 once `spawn_successor` started a new server, then `stop` (the
//                                  ordered shutdown of this one); 500 when it could not start one
void add_settings_routes(App& app, std::filesystem::path settings_file, std::function<bool()> spawn_successor,
                         std::function<void()> stop);

}  // namespace fxd
