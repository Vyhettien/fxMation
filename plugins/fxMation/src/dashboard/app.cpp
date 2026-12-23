#ifndef NOMINMAX  // MSVC builds already define it on the command line
#define NOMINMAX
#endif
#include <windows.h>

#include "app.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <mutex>
#include <optional>
#include <string_view>
#include <utility>

#include "auth.h"
#include "captures.h"
#include "engine.h"
#include "mcp/server.h"
#include "sequences.h"
#include "settings_api.h"

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace fxd {

ApiError::ApiError(int s, std::string m) : std::runtime_error(std::move(m)), status(s) {}

namespace {

bool is_api(const std::string& path) { return path == "/api" || path.rfind("/api/", 0) == 0; }

http::Response text_response(int status, std::string text) {
    http::Response r;
    r.status = status;
    r.type = "text/plain; charset=utf-8";
    r.body = std::move(text);
    return r;
}

// API callers get JSON; a browser opening a page gets a line it can show.
http::Response refuse(const http::Request& req, int status, const char* message) {
    return is_api(req.path) ? http::error_response(status, message) : text_response(status, std::string(message) + "\n");
}

constexpr char kNoSession[] =
    "fxMation dashboard: no session. Open the link that fxMation-dashboard prints (run it again to get it).";

}  // namespace

App::App(fs::path plugin, std::string token, std::function<void()> stop)
    : plugin_(std::move(plugin)), token_(std::move(token)), stop_(std::move(stop)) {
    route("GET", "/api/ping", [](http::Request&, http::Connection&) {
        return http::json_response(
            200, {{"ok", true}, {"version", fx::kServerVersion}, {"pid", static_cast<uint32_t>(GetCurrentProcessId())}});
    });
    // Answers first, then stops: the server closes every connection once it stops.
    route("POST", "/api/shutdown", [this](http::Request&, http::Connection& c) {
        c.send(http::json_response(200, {{"ok", true}}));
        if (stop_) stop_();
        return http::Response{};
    });
}

void App::route(std::string method, std::string path, Handler h) {
    Route r;
    r.method = std::move(method);
    r.prefix = !path.empty() && path.back() == '*';
    if (r.prefix) path.pop_back();
    r.path = std::move(path);
    r.handler = std::move(h);
    routes_.push_back(std::move(r));
}

void App::handle(http::Request& req, http::Connection& conn) {
    http::Response resp;
    try {
        resp = dispatch(req, conn);
    } catch (const ApiError& e) {
        resp = http::error_response(e.status, e.what());
    } catch (const std::exception& e) {
        std::fprintf(stderr, "fxMation-dashboard: %s %s: %s\n", req.method.c_str(), req.path.c_str(), e.what());
        resp = http::error_response(500, "internal error");
    }
    if (!conn.responded()) conn.send(resp);
}

http::Response App::dispatch(http::Request& req, http::Connection& conn) {
    // 1. DNS rebinding: only our exact loopback host.
    if (!auth::host_ok(req, port_)) return refuse(req, 421, "wrong Host");

    // 2. Login: /?t=<token> sets the session cookie and drops the token from the address bar.
    if (req.method == "GET" && req.path == "/" && req.query.count("t")) {
        if (!auth::equal_ct(req.query["t"], token_)) return refuse(req, 401, kNoSession);
        http::Response r;
        r.status = 302;
        r.type.clear();
        r.headers = {{"Location", "/"}, {"Set-Cookie", auth::session_cookie(token_)}};
        return r;
    }

    // 3. Every other request, pages included, needs the session.
    if (!auth::authenticated(req, token_)) return refuse(req, 401, kNoSession);

    // 4. CSRF: anything but GET needs the marker header and a same-origin Origin.
    if (req.method != "GET" && !auth::mutation_ok(req, port_))
        return refuse(req, 403, "refused: missing X-FX-Request or foreign Origin");

    // 5. Routes, then static files.
    bool path_known = false;
    for (Route& r : routes_) {
        const bool match = r.prefix ? req.path.rfind(r.path, 0) == 0 : req.path == r.path;
        if (!match) continue;
        path_known = true;
        if (r.method == req.method) return r.handler(req, conn);
    }
    if (path_known) return refuse(req, 405, "method not allowed");
    if (is_api(req.path)) return http::error_response(404, "no such API");
    if (req.method != "GET") return refuse(req, 405, "method not allowed");
    return serve_static(req);
}

// ---- Control API -------------------------------------------------------------------------------

namespace {

// Events waiting for one stream. The poller only queues them here (never blocks on a client); the
// stream's own connection thread writes them. A newer event replaces a queued one of the same name,
// so a slow client gets the latest screen and status, never a backlog.
struct StreamQueue {
    std::mutex m;
    std::condition_variable cv;
    std::vector<std::pair<std::string, std::string>> pending;  // at most one per event name
    bool dead = false;   // a write failed: the client is gone
    bool ended = false;  // the engine stopped

    bool push(std::string_view event, std::string_view data) {
        std::lock_guard<std::mutex> lock(m);
        if (dead) return false;  // the poller drops this subscriber
        bool replaced = false;
        for (auto& e : pending)
            if (e.first == event) {
                e.second.assign(data);
                replaced = true;
            }
        if (!replaced) pending.emplace_back(std::string(event), std::string(data));
        cv.notify_one();
        return true;
    }
};

// GET /api/lcd/events: subscribe, then write queued events until the client goes away or the engine
// stops; a comment every kSseHeartbeatMs while nothing else is sent.
http::Response lcd_events(Engine& engine, http::Connection& conn) {
    auto q = std::make_shared<StreamQueue>();
    const int id = engine.subscribe([q](std::string_view ev, std::string_view data) { return q->push(ev, data); },
                                    [q] {
                                        std::lock_guard<std::mutex> lock(q->m);
                                        q->ended = true;
                                        q->cv.notify_one();
                                    });
    if (conn.begin_sse()) {
        using Clock = std::chrono::steady_clock;
        auto last_write = Clock::now();
        std::unique_lock<std::mutex> lock(q->m);
        while (!q->ended) {
            const bool ready = q->cv.wait_until(lock, last_write + std::chrono::milliseconds(kSseHeartbeatMs),
                                                [&] { return q->ended || !q->pending.empty(); });
            if (q->ended) break;
            auto batch = std::move(q->pending);
            q->pending.clear();
            lock.unlock();
            bool ok = true;
            if (!ready) ok = conn.sse_comment("keep-alive");
            for (const auto& [ev, data] : batch)
                if (ok) ok = conn.sse(ev, data);
            last_write = Clock::now();
            lock.lock();
            if (!ok) {
                q->dead = true;
                break;
            }
        }
    }
    engine.unsubscribe(id);
    return {};
}

}  // namespace

void add_engine_routes(App& app, std::shared_ptr<Engine> engine) {
    app.route("POST", "/api/tool", [engine](http::Request& req, http::Connection&) {
        const json body = json::parse(req.body, nullptr, false);
        if (body.is_discarded() || !body.is_object()) throw ApiError(400, "the body must be a JSON object");
        const auto name = body.find("name");
        if (name == body.end() || !name->is_string()) throw ApiError(400, "name must be a tool name");
        const auto args = body.find("args");
        return http::json_response(200, engine->call_tool(name->get<std::string>(),
                                                          args == body.end() ? json::object() : *args));
    });
    app.route("GET", "/api/keys", [engine](http::Request&, http::Connection&) {
        return http::json_response(200, engine->keys());
    });
    app.route("GET", "/api/status", [engine](http::Request&, http::Connection&) {
        return http::json_response(200, engine->status());
    });
    app.route("POST", "/api/emulator/launch", [engine](http::Request&, http::Connection&) {
        return http::json_response(200, engine->launch_emulator());
    });
    app.route("GET", "/api/lcd/events", [engine](http::Request&, http::Connection& c) { return lcd_events(*engine, c); });
}

// ---- Library and Settings API ------------------------------------------------------------------

namespace {

std::string utf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(size_t(n > 0 ? n : 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

json object_body(const http::Request& req) {
    json body = json::parse(req.body, nullptr, false);
    if (body.is_discarded() || !body.is_object()) throw ApiError(400, "the body must be a JSON object");
    return body;
}

// The capture a request names (query or body value, used as given: the HTTP layer decoded it once).
fs::path capture_or_400(const fs::path& root, std::string_view rel) {
    auto file = safe_capture_path(root, rel);
    if (!file) throw ApiError(400, "not a capture: path must name a png, gif, mp4 or jpg file in the captures folder");
    return *file;
}

fs::path query_capture(const fs::path& root, const http::Request& req) {
    const auto it = req.query.find("path");
    if (it == req.query.end()) throw ApiError(400, "path is required");
    return capture_or_400(root, it->second);
}

// GET /api/captures/file: streamed from disk (videos can be large), one byte range for seeking.
http::Response send_capture(const fs::path& root, const http::Request& req, http::Connection& conn) {
    const fs::path file = query_capture(root, req);
    const auto type = http::mime_for(file);
    std::error_code ec;
    const uint64_t size = fs::file_size(file, ec);
    if (!type || ec) throw ApiError(400, "not a capture");
    const auto range_header = req.headers.find("range");
    const http::ByteRange range =
        http::parse_range(range_header == req.headers.end() ? std::string_view{} : range_header->second, size);
    if (range.kind == http::ByteRange::unsatisfiable) {
        http::Response r = http::error_response(416, "range not satisfiable");
        r.headers.emplace_back("Content-Range", "bytes */" + std::to_string(size));
        return r;
    }
    http::Response head;
    head.type = *type;
    head.headers.emplace_back("Accept-Ranges", "bytes");
    uint64_t offset = 0, length = size;
    if (range.kind == http::ByteRange::partial) {
        head.status = 206;
        offset = range.first;
        length = range.last - range.first + 1;
        head.headers.emplace_back("Content-Range", "bytes " + std::to_string(range.first) + "-" +
                                                       std::to_string(range.last) + "/" + std::to_string(size));
    }
    if (!conn.send_file(head, file, offset, length) && !conn.responded())
        throw ApiError(404, "the file could not be read");
    return {};
}

}  // namespace

void add_library_routes(App& app, std::shared_ptr<WorkspaceStore> ws) {
    app.route("GET", "/api/workspace", [ws](http::Request&, http::Connection&) {
        return http::json_response(200, ws->to_json());
    });
    app.route("POST", "/api/workspace/select", [ws](http::Request& req, http::Connection&) {
        const json body = object_body(req);
        try {
            if (body.value("default", false)) return http::json_response(200, ws->reset_default());
            const auto path = body.find("path");
            if (path == body.end() || !path->is_string()) throw ApiError(400, "path must be a string");
            return http::json_response(200, ws->select(path->get<std::string>()));
        } catch (const RenameRefused& e) {
            throw ApiError(e.status, e.what());
        }
    });
    app.route("POST", "/api/workspace/pick", [](http::Request&, http::Connection&) {
        try {
            const auto chosen = pick_folder_dialog();
            if (!chosen) return http::json_response(200, {{"ok", true}, {"cancelled", true}, {"path", ""}});
            return http::json_response(200, {{"ok", true}, {"cancelled", false}, {"path", utf8(chosen->wstring())}});
        } catch (const std::runtime_error& e) {
            throw ApiError(500, e.what());
        }
    });
    app.route("POST", "/api/workspace/remove", [ws](http::Request& req, http::Connection&) {
        const json body = object_body(req);
        const auto path = body.find("path");
        if (path == body.end() || !path->is_string()) throw ApiError(400, "path must be a string");
        try {
            return http::json_response(200, ws->remove_recent(path->get<std::string>()));
        } catch (const RenameRefused& e) {
            throw ApiError(e.status, e.what());
        }
    });

    app.route("GET", "/api/captures", [ws](http::Request&, http::Connection&) {
        const fs::path root = ws->active();
        return http::json_response(200, {{"root", utf8(root.wstring())},
                                         {"default_root", utf8(ws->default_root().wstring())},
                                         {"is_default", ws->is_default()},
                                         {"folders", list_folders(root)},
                                         {"files", list_captures(root)}});
    });
    app.route("GET", "/api/captures/summary", [ws](http::Request&, http::Connection&) {
        return http::json_response(200, captures_summary(ws->active()));
    });
    app.route("GET", "/api/captures/file",
              [ws](http::Request& req, http::Connection& c) { return send_capture(ws->active(), req, c); });
    app.route("POST", "/api/captures/open-folder", [ws](http::Request&, http::Connection&) {
        const fs::path root = ws->active();
        std::error_code ec;
        fs::create_directories(root, ec);
        try {
            open_capture(root, false);
        } catch (const std::runtime_error& e) {
            throw ApiError(500, e.what());
        }
        return http::json_response(200, {{"ok", true}});
    });
    app.route("POST", "/api/captures/open", [ws](http::Request& req, http::Connection&) {
        const fs::path root = ws->active();
        const json body = object_body(req);
        const auto path = body.find("path");
        if (path == body.end() || !path->is_string()) throw ApiError(400, "path must be a string");
        const auto reveal = body.find("reveal");
        if (reveal != body.end() && !reveal->is_boolean()) throw ApiError(400, "reveal must be true or false");
        const fs::path file = capture_or_400(root, path->get<std::string>());
        try {
            open_capture(file, reveal != body.end() && reveal->get<bool>());
        } catch (const std::runtime_error& e) {
            throw ApiError(500, e.what());
        }
        return http::json_response(200, {{"ok", true}});
    });
    app.route("POST", "/api/captures/rename", [ws](http::Request& req, http::Connection&) {
        const fs::path root = ws->active();
        const json body = object_body(req);
        const auto path = body.find("path");
        if (path == body.end() || !path->is_string()) throw ApiError(400, "path must be a string");
        const auto name = body.find("name");
        if (name == body.end() || !name->is_string()) throw ApiError(400, "name must be a string");
        const fs::path file = capture_or_400(root, path->get<std::string>());
        try {
            return http::json_response(200, {{"ok", true}, {"path", rename_capture(root, file, name->get<std::string>())}});
        } catch (const RenameRefused& e) {
            throw ApiError(e.status, e.what());
        } catch (const std::runtime_error& e) {
            throw ApiError(500, e.what());
        }
    });

    app.route("POST", "/api/captures/folders", [ws](http::Request& req, http::Connection&) {
        const json body = object_body(req);
        const auto name = body.find("name");
        if (name == body.end() || !name->is_string()) throw ApiError(400, "name must be a string");
        try {
            return http::json_response(200, {{"ok", true}, {"name", create_folder(ws->active(), name->get<std::string>())}});
        } catch (const RenameRefused& e) {
            throw ApiError(e.status, e.what());
        } catch (const std::runtime_error& e) {
            throw ApiError(500, e.what());
        }
    });
    app.route("POST", "/api/captures/folders/rename", [ws](http::Request& req, http::Connection&) {
        const json body = object_body(req);
        const auto name = body.find("name");
        const auto next = body.find("new_name");
        if (name == body.end() || !name->is_string()) throw ApiError(400, "name must be a string");
        if (next == body.end() || !next->is_string()) throw ApiError(400, "new_name must be a string");
        try {
            return http::json_response(
                200, {{"ok", true}, {"name", rename_folder(ws->active(), name->get<std::string>(), next->get<std::string>())}});
        } catch (const RenameRefused& e) {
            throw ApiError(e.status, e.what());
        } catch (const std::runtime_error& e) {
            throw ApiError(500, e.what());
        }
    });
    app.route("DELETE", "/api/captures/folders", [ws](http::Request& req, http::Connection&) {
        const auto it = req.query.find("name");
        if (it == req.query.end() || it->second.empty()) throw ApiError(400, "name is required");
        try {
            recycle_folder(ws->active(), it->second);
        } catch (const RenameRefused& e) {
            throw ApiError(e.status, e.what());
        } catch (const NotRecyclable& e) {
            throw ApiError(409, e.what());
        } catch (const std::runtime_error& e) {
            throw ApiError(500, e.what());
        }
        return http::json_response(200, {{"ok", true}});
    });
    app.route("POST", "/api/captures/move", [ws](http::Request& req, http::Connection&) {
        const json body = object_body(req);
        const auto paths_it = body.find("paths");
        if (paths_it == body.end() || !paths_it->is_array() || paths_it->empty())
            throw ApiError(400, "paths must be a non-empty array");
        std::vector<std::string> paths;
        for (const json& item : *paths_it) {
            if (!item.is_string()) throw ApiError(400, "each path must be a string");
            paths.push_back(item.get<std::string>());
        }
        const auto folder_it = body.find("folder");
        const std::string folder = (folder_it != body.end() && folder_it->is_string()) ? folder_it->get<std::string>() : "";
        const bool create = body.value("create", true);
        try {
            return http::json_response(200, move_captures(ws->active(), paths, folder, create));
        } catch (const RenameRefused& e) {
            throw ApiError(e.status, e.what());
        } catch (const std::runtime_error& e) {
            throw ApiError(500, e.what());
        }
    });
    app.route("POST", "/api/captures/organize", [ws](http::Request& req, http::Connection&) {
        const json body = object_body(req);
        const auto mode_it = body.find("mode");
        if (mode_it == body.end() || !mode_it->is_string()) throw ApiError(400, "mode must be a string");
        std::vector<std::string> paths;
        if (const auto pit = body.find("paths"); pit != body.end() && pit->is_array()) {
            for (const json& item : *pit) {
                if (item.is_string()) paths.push_back(item.get<std::string>());
            }
        }
        const bool include_sub = body.value("include_subfolders", false);
        const bool dry_run = body.value("dry_run", true);
        try {
            return http::json_response(200, organize_captures(ws->active(), mode_it->get<std::string>(), paths, include_sub, dry_run));
        } catch (const RenameRefused& e) {
            throw ApiError(e.status, e.what());
        } catch (const std::runtime_error& e) {
            throw ApiError(500, e.what());
        }
    });

    // The Keylogger's saved key sequences (sequences.h).
    app.route("GET", "/api/sequences", [ws](http::Request&, http::Connection&) {
        return http::json_response(200, {{"sequences", list_sequences(ws->active())}});
    });
    app.route("PUT", "/api/sequences", [ws](http::Request& req, http::Connection&) {
        const json body = object_body(req);
        const auto name = body.find("name");
        if (name == body.end() || !name->is_string()) throw ApiError(400, "name must be a string");
        const auto rows = body.find("rows");
        if (rows == body.end()) throw ApiError(400, "rows is required");
        try {
            return http::json_response(200, save_sequence(ws->active(), name->get<std::string>(), *rows));
        } catch (const RenameRefused& e) {
            throw ApiError(e.status, e.what());
        } catch (const std::runtime_error& e) {
            throw ApiError(500, e.what());
        }
    });
    app.route("DELETE", "/api/sequences", [ws](http::Request& req, http::Connection&) {
        const auto it = req.query.find("name");
        if (it == req.query.end()) throw ApiError(400, "name is required");
        try {
            delete_sequence(ws->active(), it->second);
        } catch (const RenameRefused& e) {
            throw ApiError(e.status, e.what());
        } catch (const NotRecyclable& e) {
            throw ApiError(409, e.what());
        } catch (const std::runtime_error& e) {
            throw ApiError(500, e.what());
        }
        return http::json_response(200, {{"ok", true}});
    });
    app.route("DELETE", "/api/captures", [ws](http::Request& req, http::Connection&) {
        const fs::path file = query_capture(ws->active(), req);
        try {
            recycle(file);
        } catch (const NotRecyclable& e) {
            throw ApiError(409, e.what());
        } catch (const std::runtime_error& e) {
            throw ApiError(500, e.what());
        }
        return http::json_response(200, {{"ok", true}});
    });
}

void add_library_routes(App& app, fs::path root) {
    add_library_routes(app, std::make_shared<WorkspaceStore>(std::move(root)));
}

void add_settings_routes(App& app, fs::path file, std::function<bool()> spawn_successor, std::function<void()> stop) {
    app.route("GET", "/api/settings",
              [file](http::Request&, http::Connection&) { return http::json_response(200, settings_payload(file)); });
    app.route("PATCH", "/api/settings", [file](http::Request& req, http::Connection&) {
        const json body = object_body(req);
        const auto path = body.find("path");
        if (path == body.end() || !path->is_string()) throw ApiError(400, "path must be a setting name");
        const auto value = body.find("value");
        if (value == body.end()) throw ApiError(400, "value is required");
        std::optional<std::string> refused;
        try {
            refused = patch_setting(file, path->get<std::string>(), *value);
        } catch (const std::runtime_error& e) {
            throw ApiError(500, e.what());
        }
        if (refused) throw ApiError(400, *refused);
        return http::json_response(200, settings_payload(file));
    });
    // One restart per server: a second click while this one stops would start a second successor.
    auto restarting = std::make_shared<std::atomic<bool>>(false);
    app.route("POST", "/api/server/restart",
              [spawn_successor, stop, restarting](http::Request&, http::Connection& c) {
                  if (restarting->exchange(true)) throw ApiError(409, "the server is already restarting");
                  if (!spawn_successor || !spawn_successor()) {
                      *restarting = false;
                      throw ApiError(500, "could not start a new server; this one keeps running");
                  }
                  // Answer first: the server closes every connection once it stops.
                  c.send(http::json_response(202, {{"ok", true}, {"restarting", true}}));
                  if (stop) stop();
                  return http::Response{};
              });
}

http::Response App::serve_static(const http::Request& req) const {
    const std::string path = req.path == "/" ? "/app.html" : req.path;
    const auto file = http::safe_static_path(plugin_ / "dashboard", path);
    const auto type = file ? http::mime_for(*file) : std::nullopt;
    if (!file || !type) return text_response(404, "not found\n");
    std::ifstream f(*file, std::ios::binary);
    if (!f) return text_response(404, "not found\n");
    http::Response r;
    r.type = *type;
    if (r.type.rfind("text/html", 0) == 0) {
        r.headers.emplace_back(
            "Content-Security-Policy",
            "default-src 'self'; img-src 'self' data: blob:; media-src 'self' data: blob:; "
            "font-src 'self' data:; style-src 'self' 'unsafe-inline'; script-src 'self'; "
            "connect-src 'self'; object-src 'none'; base-uri 'self'; frame-ancestors 'self'");
    }
    r.body.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    return r;
}

}  // namespace fxd
