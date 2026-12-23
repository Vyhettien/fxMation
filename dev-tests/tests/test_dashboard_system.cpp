// Tests of the dashboard routes learned from TestMation (plugins/fxMation/src/dashboard): the agents'
// sign-in state (injected probe, never the real CLI) and the 409 for a signed-out agent, the AI history
// (duration, full text, delete, clear), GET /api/system, GET /api/server/status and
// GET /api/captures/summary. Nothing here presses a key or touches the Emulator window.
#ifndef NOMINMAX  // MSVC builds already define it on the command line
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "agents.h"
#include "app.h"
#include "auth.h"
#include "captures.h"
#include "http.h"
#include "mcp/backend_direct.h"
#include "mcp/emulator_lock.h"
#include "system.h"
#include "nlohmann/json.hpp"
#include "tests/check.h"

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

const fs::path kPlugin = "../plugins/fxMation";
const fs::path kClaudeFixture = "tests/fixtures/agents/claude_stream.ndjson";

struct TempDir {
    fs::path path;
    explicit TempDir(const std::string& name) {
        path = fs::temp_directory_path() / ("fxmation-sys-" + std::to_string(GetCurrentProcessId()) + "-" + name);
        std::error_code ec;
        fs::remove_all(path, ec);
        fs::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

void write_bytes(const fs::path& p, const std::string& bytes) {
    fs::create_directories(p.parent_path());
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    f << bytes;
}

std::string read_bytes(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

json parse(const std::string& s) { return json::parse(s, nullptr, false); }

// A server with the given routes on a free port, stopped at scope exit.
struct TestServer {
    std::string token = fxd::auth::new_token();
    fxd::App app;
    std::atomic<bool> stop{false};
    std::unique_ptr<fxd::http::Server> server;
    std::thread th;
    explicit TestServer(const std::function<void(fxd::App&)>& add) : app(fs::temp_directory_path(), token, [] {}) {
        add(app);
        server = std::make_unique<fxd::http::Server>(
            uint16_t{0}, [this](fxd::http::Request& r, fxd::http::Connection& c) { app.handle(r, c); });
        app.set_port(server->port());
        th = std::thread([this] { server->run(stop); });
    }
    ~TestServer() {
        stop = true;
        th.join();
        server->wait_connections(2000);
    }
    fxd::http::ClientReply get(const std::string& path, bool with_token = true) {
        std::vector<std::pair<std::string, std::string>> h;
        if (with_token) h.emplace_back("X-FX-Token", token);
        return fxd::http::http_request(server->port(), "GET", path, h);
    }
    fxd::http::ClientReply mutate(const std::string& method, const std::string& path, const std::string& body = {},
                                  bool marker = true) {
        std::vector<std::pair<std::string, std::string>> h = {{"X-FX-Token", token}};
        if (marker) h.emplace_back("X-FX-Request", "1");
        if (!body.empty()) h.emplace_back("Content-Type", "application/json");
        return fxd::http::http_request(server->port(), method, path, h, body);
    }
};

// ---- Sign-in state -----------------------------------------------------------------------------

void signin_parse() {
    // What `claude auth status --json` prints: only the method survives, never the account.
    const auto in = fxd::parse_claude_auth_status(
        R"({"loggedIn":true,"authMethod":"claude.ai","email":"someone@example.com","orgName":"Org","subscriptionType":"max"})");
    CHECK(in.signed_in == true && in.method == "claude.ai");
    const auto out = fxd::parse_claude_auth_status(R"({"loggedIn":false})");
    CHECK(out.signed_in == false && out.method.empty());
    const auto out2 = fxd::parse_claude_auth_status("  {\"loggedIn\": false, \"authMethod\": \"none\"}\r\n");
    CHECK(out2.signed_in == false && out2.method.empty());
    // Anything else is unknown, never a guess.
    CHECK(!fxd::parse_claude_auth_status("").signed_in);
    CHECK(!fxd::parse_claude_auth_status("not json").signed_in);
    CHECK(!fxd::parse_claude_auth_status("[1]").signed_in);
    CHECK(!fxd::parse_claude_auth_status(R"({"loggedIn":"yes"})").signed_in);
    CHECK(!fxd::parse_claude_auth_status(R"({"authMethod":"claude.ai"})").signed_in);
    // A warning line (stderr shares the pipe) around the object does not hide it.
    const auto warned = fxd::parse_claude_auth_status(
        "(node:1) Warning: something\n{\n  \"loggedIn\": false,\n  \"authMethod\": \"none\"\n}\nnotice: update available\n");
    CHECK(warned.signed_in == false);
    const auto warned_in = fxd::parse_claude_auth_status("warn\n{\"loggedIn\":true,\"authMethod\":\"claude.ai\"}\n");
    CHECK(warned_in.signed_in == true && warned_in.method == "claude.ai");
    // Plain text: only the signed-out wording is understood.
    CHECK(fxd::parse_claude_auth_status("You are not logged in. Run claude auth login.\n").signed_in == false);
    CHECK(fxd::parse_claude_auth_status("Not signed in").signed_in == false);
    CHECK(!fxd::parse_claude_auth_status("Logged in as somebody").signed_in);
    CHECK(!fxd::parse_claude_auth_status("everything is fine").signed_in);
}

// A plugin folder with the shipped default settings, so a local edit of the real file cannot fail a test.
fs::path temp_plugin(const TempDir& dir) {
    const fs::path plugin = dir.path / "plugin";
    write_bytes(plugin / "config" / "fx-settings.json", read_bytes(kPlugin / "config" / "fx-settings-default.json"));
    return plugin;
}

void signin_detect_and_routes() {
    std::atomic<int> calls{0};
    std::optional<bool> answer = false;
    fxd::set_sign_in_probe_for_test([&](const std::string&) {
        ++calls;
        return fxd::SignInState{answer, answer == true ? "claude.ai" : ""};
    });

    // Cached with the detection: two plain calls probe once, a refresh probes again.
    auto agents = fxd::detect_agents(true);
    CHECK(agents.size() == 2 && calls == 1);
    CHECK(agents[0].signed_in == false && agents[0].login_hint == "claude auth login");
    CHECK(!agents[1].signed_in.has_value());  // agy: unknown
    fxd::detect_agents();
    CHECK(calls == 1);
    fxd::detect_agents(true);
    CHECK(calls == 2);

    TempDir dir("signin");
    const std::wstring type_fixture =
        L"cmd.exe /d /c type \"" + fs::absolute(kClaudeFixture).lexically_normal().make_preferred().wstring() + L"\"";
    auto rm = std::make_shared<fxd::RunManager>(dir.path / "h.json", dir.path / "caps",
                                                kPlugin / "bin" / "fxMation-mcp.exe", type_fixture);
    TestServer s([&](fxd::App& app) { fxd::add_ai_routes(app, rm); });

    const json a = parse(s.get("/api/agents?refresh=1").body);
    CHECK(a["agents"][0]["signed_in"] == false && a["agents"][0]["login_hint"] == "claude auth login" &&
          a["agents"][0]["auth_method"] == "" && a["agents"][1]["signed_in"].is_null());
    CHECK(calls == 3);
    // Signed out: the run is refused before anything starts.
    const auto refused = s.mutate("POST", "/api/ai/run", R"({"agent":"claude","prompt":"x"})");
    CHECK(refused.status == 409);
    const json rj = parse(refused.body);
    CHECK(rj.value("error", "").find("signed out") != std::string::npos);
    CHECK(rj.value("error", "").find("claude auth login") != std::string::npos);
    CHECK(rm->running().empty() && rm->history().empty());

    // Unknown (the probe could not tell): the run goes on.
    answer = std::nullopt;
    s.get("/api/agents?refresh=1");
    const json unk = parse(s.get("/api/agents").body);
    CHECK(unk["agents"][0]["signed_in"].is_null());
    CHECK(s.mutate("POST", "/api/ai/run", R"({"agent":"claude","prompt":"x"})").status == 200);
    for (int i = 0; i < 100 && (!rm->running().empty() || rm->history().empty()); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // Signed in: the run goes on and the method is shown.
    answer = true;
    s.get("/api/agents?refresh=1");
    const json yes = parse(s.get("/api/agents").body);
    CHECK(yes["agents"][0]["signed_in"] == true && yes["agents"][0]["auth_method"] == "claude.ai");
    CHECK(s.mutate("POST", "/api/ai/run", R"({"agent":"claude","prompt":"x"})").status == 200);
    for (int i = 0; i < 100 && (!rm->running().empty() || rm->history().size() < 2); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    CHECK(rm->history().size() == 2);

    fxd::set_sign_in_probe_for_test({});  // the real probe again for whatever runs next
}

// ---- AI history --------------------------------------------------------------------------------

// A command that prints one stream-json result line with `chars` letters.
std::wstring result_command(const fs::path& file, size_t chars) {
    write_bytes(file, std::string(R"({"type":"result","subtype":"success","is_error":false,"result":")") +
                          std::string(chars, 'a') + R"(","session_id":"6b0e1c52-7d1a-4c3e-9a51-2f4d8e9b0a17"})" + "\n");
    return L"cmd.exe /d /c type \"" + fs::absolute(file).lexically_normal().make_preferred().wstring() + L"\"";
}

void wait_for_history(fxd::RunManager& rm, size_t n) {
    for (int i = 0; i < 200 && (!rm.running().empty() || rm.history().size() < n); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
}

void history_entries() {
    TempDir dir("hist");
    // 5000 letters: the short text is cut to 4000 code points, text_full keeps all of it.
    {
        fxd::RunManager rm(dir.path / "h.json", dir.path / "caps", kPlugin / "bin" / "fxMation-mcp.exe",
                           result_command(dir.path / "r.ndjson", 5000));
        rm.start("claude", "hello", "", "");
        wait_for_history(rm, 1);
        const json h = rm.history();
        CHECK(h.size() == 1);
        if (h.size() != 1) return;
        CHECK(h[0]["text"].get<std::string>().size() == fxd::kHistoryTextChars);
        CHECK(h[0]["text_full"].get<std::string>().size() == 5000);
        CHECK(h[0]["duration_ms"].is_number_integer() && h[0]["duration_ms"].get<int64_t>() >= 0 &&
              h[0]["duration_ms"].get<int64_t>() < 60000);
        CHECK(h[0]["status"] == "done" && h[0]["prompt"] == "hello");
        // Written to the file as well.
        const json f = parse(read_bytes(dir.path / "h.json"));
        CHECK(f.is_array() && f.size() == 1 && f[0]["text_full"].get<std::string>().size() == 5000 &&
              f[0].contains("duration_ms"));
    }
    // 250000 letters: text_full is capped at 200 KB.
    {
        fxd::RunManager rm(dir.path / "h2.json", dir.path / "caps", kPlugin / "bin" / "fxMation-mcp.exe",
                           result_command(dir.path / "big.ndjson", 250000));
        rm.start("claude", "big", "", "");
        wait_for_history(rm, 1);
        const json h = rm.history();
        CHECK(h.size() == 1 && h[0]["text_full"].get<std::string>().size() == fxd::kHistoryFullBytes &&
              fxd::kHistoryFullBytes == 200 * 1024);
    }
}

void history_delete_and_clear() {
    TempDir dir("histdel");
    const fs::path hist = dir.path / "h.json";
    auto rm = std::make_shared<fxd::RunManager>(hist, dir.path / "caps", kPlugin / "bin" / "fxMation-mcp.exe",
                                                result_command(dir.path / "r.ndjson", 10));
    TestServer s([&](fxd::App& app) { fxd::add_ai_routes(app, rm); });

    std::vector<std::string> ids;
    for (int i = 0; i < 3; ++i) {
        const auto r = s.mutate("POST", "/api/ai/run", R"({"agent":"claude","prompt":"x"})");
        CHECK(r.status == 200);
        ids.push_back(parse(r.body).value("id", ""));
        wait_for_history(*rm, size_t(i) + 1);
    }
    CHECK(rm->history().size() == 3);

    // The list is light (no text_full); one run with its full text comes from ?id=.
    const json listed = parse(s.get("/api/ai/history").body)["runs"];
    CHECK(listed.size() == 3 && !listed[0].contains("text_full") && listed[0].contains("text") &&
          listed[0].contains("duration_ms"));
    const auto one = s.get("/api/ai/history?id=" + ids[0]);
    CHECK(one.status == 200);
    const json entry = parse(one.body)["entry"];
    CHECK(entry["id"] == ids[0] && entry["text_full"].get<std::string>().size() == 10 && entry.contains("duration_ms"));
    CHECK(s.get("/api/ai/history?id=0000000000000000").status == 404);

    CHECK(s.mutate("DELETE", "/api/ai/history", {}, false).status == 403);          // marker header needed
    CHECK(s.mutate("DELETE", "/api/ai/history").status == 400);                      // no id
    CHECK(s.mutate("DELETE", "/api/ai/history?id=0000000000000000").status == 404);  // unknown
    const auto del = s.mutate("DELETE", "/api/ai/history?id=" + ids[1]);
    CHECK(del.status == 200 && parse(del.body)["ok"] == true);
    const json after = parse(s.get("/api/ai/history").body)["runs"];
    CHECK(after.size() == 2 && after[0]["id"] == ids[2] && after[1]["id"] == ids[0]);
    const json file = parse(read_bytes(hist));  // the file was rewritten
    CHECK(file.is_array() && file.size() == 2);
    CHECK(s.mutate("DELETE", "/api/ai/history?id=" + ids[1]).status == 404);  // gone
    CHECK(s.get("/api/ai/" + ids[1] + "/events").status == 404);

    const auto cleared = s.mutate("POST", "/api/ai/history/clear");
    CHECK(cleared.status == 200 && parse(cleared.body)["ok"] == true && parse(cleared.body)["removed"] == 2);
    CHECK(parse(s.get("/api/ai/history").body)["runs"].empty());
    const json emptied = parse(read_bytes(hist));
    CHECK(emptied.is_array() && emptied.empty());
    CHECK(s.mutate("POST", "/api/ai/history/clear", {}, false).status == 403);
    CHECK(parse(s.mutate("POST", "/api/ai/history/clear").body)["removed"] == 0);
    // The old prefix routes still work next to the new ones.
    CHECK(s.mutate("POST", "/api/ai/0000000000000000/cancel").status == 404);
}

// The history file cannot be replaced (a folder sits at its path): delete and clear answer 500 and keep the
// entries, instead of showing a delete that comes back after a restart.
void history_write_failure() {
    TempDir dir("histfail");
    const fs::path hist = dir.path / "h.json";
    auto rm = std::make_shared<fxd::RunManager>(hist, dir.path / "caps", kPlugin / "bin" / "fxMation-mcp.exe",
                                                result_command(dir.path / "r.ndjson", 10));
    TestServer s([&](fxd::App& app) { fxd::add_ai_routes(app, rm); });
    const std::string id = parse(s.mutate("POST", "/api/ai/run", R"({"agent":"claude","prompt":"x"})").body).value("id", "");
    wait_for_history(*rm, 1);
    CHECK(!id.empty() && rm->history().size() == 1);

    fs::remove(hist);
    fs::create_directories(hist / "blocker");  // MoveFileEx cannot replace a non-empty folder
    const auto del = s.mutate("DELETE", "/api/ai/history?id=" + id);
    CHECK(del.status == 500 && !parse(del.body).value("error", "").empty());
    CHECK(rm->history().size() == 1);  // still there
    CHECK(s.mutate("POST", "/api/ai/history/clear").status == 500);
    CHECK(rm->history().size() == 1);

    fs::remove_all(hist);  // writable again
    CHECK(s.mutate("DELETE", "/api/ai/history?id=" + id).status == 200);
    CHECK(rm->history().empty());
    const json file = parse(read_bytes(hist));
    CHECK(file.is_array() && file.empty());
}

void history_running_is_kept() {
    TempDir dir("histrun");
    auto rm = std::make_shared<fxd::RunManager>(dir.path / "h.json", dir.path / "caps",
                                                kPlugin / "bin" / "fxMation-mcp.exe",
                                                L"cmd.exe /d /c ping -n 30 127.0.0.1");
    TestServer s([&](fxd::App& app) { fxd::add_ai_routes(app, rm); });
    const std::string id = parse(s.mutate("POST", "/api/ai/run", R"({"agent":"claude","prompt":"x"})").body).value("id", "");
    CHECK(!id.empty() && rm->running() == id);
    CHECK(s.mutate("DELETE", "/api/ai/history?id=" + id).status == 409);  // still going
    CHECK(parse(s.mutate("POST", "/api/ai/history/clear").body)["removed"] == 0);
    CHECK(rm->running() == id);  // the clear did not touch it
    CHECK(s.mutate("POST", "/api/ai/" + id + "/cancel").status == 200);
    wait_for_history(*rm, 1);
    CHECK(rm->history().size() == 1 && rm->history()[0]["status"] == "cancelled");
    CHECK(s.mutate("DELETE", "/api/ai/history?id=" + id).status == 200);  // finished now
    CHECK(rm->history().empty());
}

// ---- Captures summary --------------------------------------------------------------------------

void captures_summary_route() {
    TempDir dir("caps");
    const fs::path root = dir.path / "captures";
    TestServer s([&](fxd::App& app) { fxd::add_library_routes(app, root); });

    // No folder yet: nothing, and nothing is created.
    json sum = parse(s.get("/api/captures/summary").body);
    CHECK(sum["count"] == 0 && sum["newest_mtime_ms"] == 0 && !fs::exists(root));

    write_bytes(root / "a.png", "x");
    write_bytes(root / "b.txt", "x");              // not a capture
    write_bytes(root / "sub" / "c.GIF", "xx");     // one folder deep: counted
    write_bytes(root / "sub" / "deep" / "d.png", "x");  // two folders deep: not listed
    write_bytes(root / "e.mp4", "x");
    auto same_as_list = [&] {
        const json list = parse(s.get("/api/captures").body)["files"];
        const json sm = parse(s.get("/api/captures/summary").body);
        int64_t newest = 0;
        for (const json& f : list) newest = std::max<int64_t>(newest, f["mtime"].get<int64_t>());
        CHECK(sm["count"].get<size_t>() == list.size());
        CHECK(sm["newest_mtime_ms"].get<int64_t>() == newest);
        return sm;
    };
    sum = same_as_list();
    CHECK(sum["count"] == 3 && sum["newest_mtime_ms"].get<int64_t>() > 0);

    write_bytes(root / "f.jpg", "x");  // a new file shows up
    CHECK(same_as_list()["count"] == 4);
    // The same file changing in place (a recording being written) moves the newest time.
    const int64_t before = parse(s.get("/api/captures/summary").body)["newest_mtime_ms"].get<int64_t>();
    fs::last_write_time(root / "a.png", fs::file_time_type::clock::now() + std::chrono::hours(1));
    const json moved = same_as_list();
    CHECK(moved["newest_mtime_ms"].get<int64_t>() > before);
    fs::remove(root / "sub" / "c.GIF");
    CHECK(same_as_list()["count"] == 3);

    CHECK(s.get("/api/captures/summary", false).status == 401);
    CHECK(s.mutate("POST", "/api/captures/summary").status == 405);
}

// ---- Server status -----------------------------------------------------------------------------

void server_status_route() {
    TempDir dir("status");
    const fs::path exe = dir.path / "fake-dashboard.exe";
    write_bytes(exe, "v1");
    const int64_t t0 = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    TestServer s([&](fxd::App& app) { fxd::add_system_routes(app, {dir.path, dir.path, dir.path / "mcp.exe", exe}); });

    json st = parse(s.get("/api/server/status").body);
    CHECK(st.is_object() && st["outdated"] == false);
    CHECK(st["started_ms"].get<int64_t>() >= t0 - 1000 && st["started_ms"].get<int64_t>() < t0 + 60000);
    CHECK(st["exe_mtime_ms_at_start"].get<int64_t>() > 0);
    CHECK(st["exe_mtime_ms_now"] == st["exe_mtime_ms_at_start"]);

    // A build renames the running exe and writes a new file at the same path.
    fs::rename(exe, dir.path / "fake-dashboard.exe.old");
    st = parse(s.get("/api/server/status").body);
    CHECK(st["outdated"] == false && st["exe_mtime_ms_now"] == 0);  // mid-build: not there for a moment
    write_bytes(exe, "v2");
    fs::last_write_time(exe, fs::file_time_type::clock::now() + std::chrono::seconds(30));
    st = parse(s.get("/api/server/status").body);
    CHECK(st["outdated"] == true);
    CHECK(st["exe_mtime_ms_now"].get<int64_t>() > st["exe_mtime_ms_at_start"].get<int64_t>());
    CHECK(s.get("/api/server/status", false).status == 401);
}

// ---- System checks -----------------------------------------------------------------------------

const json* find_check(const json& report, const std::string& id) {
    for (const json& c : report["checks"])
        if (c["id"] == id) return &c;
    return nullptr;
}

void system_route() {
    TempDir dir("system");
    const fs::path caps = dir.path / "caps";
    fs::create_directories(caps);
    const fs::path mcp = dir.path / "fxMation-mcp.exe";
    write_bytes(mcp, "12345");
    const fs::path dash = dir.path / "fxMation-dashboard.exe";
    write_bytes(dash, "123");

    const fs::path plugin = temp_plugin(dir);
    TestServer s([&](fxd::App& app) { fxd::add_system_routes(app, {plugin, caps, mcp, dash}); });
    const auto t0 = std::chrono::steady_clock::now();
    const auto reply = s.get("/api/system");
    CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::seconds(20));  // 7 probes, each under 5 s
    CHECK(reply.status == 200);
    const json r = parse(reply.body);
    CHECK(r.is_object() && r["ready"].is_boolean() && r["checks"].is_array() && r["checks"].size() == 7);
    if (!r.is_object() || r["checks"].size() != 7) return;

    const std::vector<std::string> ids = {"emulator", "ffmpeg", "captures", "mcp", "dashboard", "lock", "settings"};
    for (size_t i = 0; i < ids.size(); ++i) {
        const json& c = r["checks"][i];
        CHECK(c["id"] == ids[i]);
        CHECK(c["ok"].is_boolean() || c["ok"].is_null());
        CHECK(c["detail"].is_string() && !c["detail"].get<std::string>().empty());
    }
    const bool live = fx::find_emulator_window() != nullptr;
    const json& emu = *find_check(r, "emulator");
    CHECK(emu["ok"] == live);
    if (live) CHECK(emu["pid"].is_number() && emu["width"].get<int>() > 0 && emu["hidden"].is_boolean());
    else CHECK(emu["pid"].is_null());

    const json& ff = *find_check(r, "ffmpeg");
    CHECK(ff["ok"].is_boolean());
    if (ff["ok"] == true) CHECK(ff["path"].is_string() && ff["version"].get<std::string>().find("ffmpeg") != std::string::npos);

    const json& cap = *find_check(r, "captures");
    CHECK(cap["ok"] == true && cap["writable"] == true && cap["path"].is_string() && cap["exists"] == true &&
          cap["tested_dir"] == cap["path"]);
    // The write test leaves nothing behind.
    CHECK(fs::is_empty(caps));

    const json& m = *find_check(r, "mcp");
    CHECK(m["ok"] == true && m["bytes"] == 5 && m["mtime_ms"].get<int64_t>() > 0 && m["path"].is_string());
    const json& d = *find_check(r, "dashboard");
    CHECK(d["ok"] == true && d["bytes"] == 3);
    const json& lock = *find_check(r, "lock");
    CHECK(lock["ok"] == true && lock["busy"] == false && lock["owner"].is_null());
    const json& set = *find_check(r, "settings");
    CHECK(set["ok"] == true);
    // ready = emulator, captures, mcp and settings.
    CHECK(r["ready"] == (live && cap["ok"] == true && m["ok"] == true && set["ok"] == true));
    // Read-only: looking at the system never changed the calculator window.
    CHECK((fx::find_emulator_window() != nullptr) == live);
}

std::string utf8_path(const fs::path& p) { return p.string(); }

void system_failures() {
    TempDir dir("sysfail");
    const fs::path plugin = dir.path / "plugin";
    write_bytes(plugin / "config" / "fx-settings.json", "{ not json");
    const fs::path dash = dir.path / "d.exe";
    write_bytes(dash, "1");
    // A captures folder that does not exist yet (its parent does): fine, it is made on the first capture.
    const fxd::SystemPaths paths{plugin, dir.path / "later" , dir.path / "missing-mcp.exe", dash};
    const json r = fxd::system_report(paths);
    const json& cap = *find_check(r, "captures");
    CHECK(cap["ok"] == true && cap["writable"] == true && !fs::exists(dir.path / "later"));
    CHECK(cap["exists"] == false && cap["tested_dir"] == utf8_path(dir.path));
    CHECK(cap["detail"].get<std::string>().find("does not exist yet") != std::string::npos &&
          cap["detail"].get<std::string>().find(utf8_path(dir.path)) != std::string::npos);
    const json& m = *find_check(r, "mcp");
    CHECK(m["ok"] == false && m["detail"].get<std::string>().find("missing") != std::string::npos);
    const json& set = *find_check(r, "settings");
    CHECK(set["ok"] == false && !set["detail"].get<std::string>().empty());
    CHECK(r["ready"] == false);
    // A missing settings file is reported too.
    fs::remove(plugin / "config" / "fx-settings.json");
    CHECK((*find_check(fxd::system_report(paths), "settings"))["ok"] == false);
}

// The dashboard's own hold on the calculator counts as busy (the owner is "dashboard").
void lock_held_by_self() {
    TempDir dir("lockself");
    const fs::path file = dir.path / "x.exe";
    write_bytes(file, "1");
    const fxd::SystemPaths paths{temp_plugin(dir), dir.path, file, file};
    CHECK((*find_check(fxd::system_report(paths), "lock"))["busy"] == false);
    fx::EmulatorLock hold(1000);
    const json r = fxd::system_report(paths);
    const json& lock = *find_check(r, "lock");
    CHECK(lock["ok"] == true && lock["busy"] == true && lock["owner"] == "dashboard" &&
          lock["detail"].get<std::string>().find("dashboard") != std::string::npos);
}

// An exe whose time could not be read at start is never reported as outdated.
void server_status_unknown_start() {
    TempDir dir("statusunk");
    const fs::path exe = dir.path / "later.exe";
    const fxd::ServerStatus st(exe);  // missing at start
    write_bytes(exe, "1");
    const json r = st.report();
    CHECK(r["exe_mtime_ms_at_start"] == 0 && r["exe_mtime_ms_now"].get<int64_t>() > 0 && r["outdated"] == false);
}


void desktop_shortcut_route() {
    TempDir dir("shortcut");
    const fs::path desk = dir.path / L"Màn hình Desktop";
    fs::create_directories(desk);
    const fs::path exe = dir.path / "fxMation-dashboard.exe";
    write_bytes(exe, "MZ");
    const fs::path plugin = temp_plugin(dir);
    SetEnvironmentVariableW(L"FX_DESKTOP_DIR", desk.c_str());
    const fxd::SystemPaths paths{plugin, dir.path, exe, exe};
    TestServer s([&](fxd::App& app) { fxd::add_system_routes(app, paths); });
    const auto r = s.mutate("POST", "/api/system/shortcut", "{}");
    CHECK(r.status == 200);
    const json j = parse(r.body);
    CHECK(j["ok"] == true);
    const fs::path lnk = desk / L"fxMation Dashboard.lnk";
    CHECK(fs::is_regular_file(lnk));
    const auto [removed, rpath] = fxd::remove_desktop_shortcut();
    CHECK(removed == true && rpath == lnk && !fs::exists(lnk));
    SetEnvironmentVariableW(L"FX_DESKTOP_DIR", nullptr);
}

}  // namespace

int main() {
    // A private calculator lock: never wait for (or block) a real fxMation-mcp or dashboard.
    fx::set_lock_names_for_test(L"-test-dashboard-system-" + std::to_wstring(GetCurrentProcessId()));
    fx::set_lock_owner("dashboard");

    signin_parse();
    signin_detect_and_routes();
    history_entries();
    history_delete_and_clear();
    history_write_failure();
    history_running_is_kept();
    captures_summary_route();
    server_status_route();
    system_route();
    system_failures();
    lock_held_by_self();
    server_status_unknown_start();
    desktop_shortcut_route();
    return test_result("test_dashboard_system");
}
