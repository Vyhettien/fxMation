// Tests of the dashboard's API layer (plugins/fxMation/src/dashboard): the Engine behind the Control
// tab (tool allow-list, key table, status, tool calls with no Emulator, the live LCD subscription and
// shutdown), and the /api/lcd/events route on a real loopback server (a closed tab is dropped while
// another keeps streaming). Live parts read the Emulator only (no key presses) and skip when it is closed.
#ifndef NOMINMAX  // MSVC builds already define it on the command line
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <shobjidl.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "agents.h"
#include "app.h"
#include "auth.h"
#include "capture/recorder.h"
#include "captures.h"
#include "common/lcd.h"
#include "engine.h"
#include "http.h"
#include "mcp/backend_direct.h"
#include "mcp/config.h"
#include "mcp/emulator_lock.h"
#include "settings_api.h"
#include "nlohmann/json.hpp"
#include "tests/check.h"

namespace fs = std::filesystem;
using json = nlohmann::json;
using fxd::ApiError;
using fxd::Engine;

namespace {

const fs::path kPlugin = "../plugins/fxMation";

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
        if (v < 0) continue;  // '=' padding
        acc = (acc << 6) | v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(uint8_t((acc >> bits) & 0xFF));
        }
    }
    return out;
}

bool wait_until(const std::function<bool()>& f, int ms) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
    while (!f()) {
        if (std::chrono::steady_clock::now() > end) return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return true;
}

// Collects what a sink receives (the sink runs on the poller thread).
struct Collected {
    std::mutex m;
    std::vector<std::pair<std::string, std::string>> events;
    int count(const std::string& name) {
        std::lock_guard<std::mutex> lock(m);
        int n = 0;
        for (const auto& e : events) n += e.first == name;
        return n;
    }
    std::string last(const std::string& name) {
        std::lock_guard<std::mutex> lock(m);
        for (auto it = events.rbegin(); it != events.rend(); ++it)
            if (it->first == name) return it->second;
        return {};
    }
};

Engine::Sink collector(const std::shared_ptr<Collected>& c) {
    return [c](std::string_view ev, std::string_view data) {
        std::lock_guard<std::mutex> lock(c->m);
        c->events.emplace_back(std::string(ev), std::string(data));
        return true;
    };
}

int api_status(const std::function<void()>& f) {
    try {
        f();
    } catch (const ApiError& e) {
        return e.status;
    }
    return 0;
}

void engine_tool_allowed() {
    for (const char* n : {"fx_status", "fx_press", "fx_screen", "fx_wait_idle", "fx_reset", "fx_snapshot", "fx_record",
                          "fx_record_device", "fx_headless"})
        CHECK(fxd::tool_allowed(n));
    for (const char* n : {"fx_read_memory", "", "fx_nope", "FX_PRESS", "fx_press "}) CHECK(!fxd::tool_allowed(n));
}

void engine_keys(Engine& e) {
    json k = e.keys();
    CHECK(k.is_array() && k.size() == 50);
    if (!k.is_array() || k.empty()) return;
    CHECK(k[0]["name"] == "SHIFT");
    CHECK(k[0]["rect"] == json::array({99, 479, 49, 49}));
    for (json key : k) {
        CHECK(key["name"].is_string() && !key["name"].get<std::string>().empty());
        CHECK(key["name"].get<std::string>().find('[') == std::string::npos);
        CHECK(key["rect"].is_array() && key["rect"].size() == 4);
    }
}

// Names the page may not call, and args that are not an object, are refused before FxTools.
void engine_refuses(Engine& e) {
    CHECK(api_status([&] { e.call_tool("fx_read_memory", {{"addr", 0xF800}, {"length", 4}}); }) == 400);
    CHECK(api_status([&] { e.call_tool("fx_nope", json::object()); }) == 400);
    CHECK(api_status([&] { e.call_tool("fx_status", json::array({1})); }) == 400);
    CHECK(api_status([&] { e.call_tool("fx_status", "x"); }) == 400);
}

void engine_status(Engine& e, bool live) {
    json s = e.status();
    CHECK(s.is_object());
    CHECK(s["connected"].is_boolean());
    CHECK(s.contains("pid") && s.contains("idle") && s["idle"].is_boolean());
    CHECK(s["window"].is_object() && s["window"]["on_screen"].is_boolean() && s["window"]["headless"].is_boolean());
    CHECK(s["owner_busy"].is_boolean());
    CHECK(s.contains("owner") && (s["owner"].is_null() || s["owner"].is_string()));
    if (live) CHECK(s["connected"] == true && s["pid"].is_number_integer());
    else CHECK(s["connected"] == false && s["pid"].is_null());
    // fx_status through the tool path answers too (isError while the Emulator is closed).
    json t = e.call_tool("fx_status", json::object());
    CHECK(t["isError"].is_boolean() && t["isError"] == !live);
}

// Review focus 1: with no Emulator a key press is a clear isError result, never an exception.
void engine_no_emulator(Engine& e) {
    json r;
    bool threw = false;
    try {
        r = e.call_tool("fx_press", {{"keys", json::array({"AC"})}});
    } catch (...) {
        threw = true;
    }
    CHECK(!threw);
    CHECK(r.is_object() && r["isError"] == true);
    const std::string text = r.value("content", json::array()).empty() ? "" : r["content"][0].value("text", "");
    CHECK(text.find("emulator window not found") != std::string::npos);
    CHECK(e.status()["connected"] == false);
}

// The poller: status (and, live, lcd) events reach subscribers; a sink that returns false is dropped;
// polling stops when the last subscriber leaves and starts again with the next.
void engine_subscribe(Engine& e, bool live) {
    CHECK(!e.polling());
    std::atomic<int> refused_calls{0};
    e.subscribe([&](std::string_view, std::string_view) {
        ++refused_calls;
        return false;
    });
    auto got = std::make_shared<Collected>();
    const int id = e.subscribe(collector(got));
    CHECK(wait_until([&] { return got->count("status") > 0; }, 2000));
    CHECK(wait_until([&] { return e.subscribers() == 1; }, 2000));  // the refusing sink is gone
    CHECK(refused_calls.load() >= 1);
    const int refused_after = refused_calls.load();
    CHECK(e.polling());
    json st = json::parse(got->last("status"), nullptr, false);
    CHECK(!st.is_discarded() && st["connected"].is_boolean() && st["owner_busy"].is_boolean());
    if (live) {
        CHECK(wait_until([&] { return got->count("lcd") > 0; }, 2000));
        json lcd = json::parse(got->last("lcd"), nullptr, false);
        CHECK(!lcd.is_discarded() && lcd["vram"].is_string() && lcd["mode"].is_number_integer());
        if (!lcd.is_discarded() && lcd["vram"].is_string()) {
            const auto vram = base64_decode(lcd["vram"].get<std::string>());
            CHECK(vram.size() == fx::kVramSize);
        }
    }
    // A second subscriber gets the last known events at once, before any change.
    auto late = std::make_shared<Collected>();
    const int id2 = e.subscribe(collector(late));
    CHECK(late->count("status") >= 1);  // delivered inside subscribe(), no waiting
    if (live) CHECK(late->count("lcd") >= 1);
    e.unsubscribe(id2);

    e.unsubscribe(id);
    e.unsubscribe(id);     // twice: ignored
    e.unsubscribe(12345);  // unknown: ignored
    CHECK(e.subscribers() == 0);
    CHECK(wait_until([&] { return !e.polling(); }, 1000));
    const int seen = got->count("status") + got->count("lcd");
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    CHECK(got->count("status") + got->count("lcd") == seen);  // never called after unsubscribe
    CHECK(refused_calls.load() == refused_after);

    // Polling starts again with a new subscriber.
    auto again = std::make_shared<Collected>();
    const int id3 = e.subscribe(collector(again));
    CHECK(wait_until([&] { return again->count("status") > 0; }, 2000));
    CHECK(e.polling());
    e.unsubscribe(id3);
    CHECK(wait_until([&] { return !e.polling(); }, 1000));
}

// A lock block of another layout version: the busy indicator says "unknown" instead of reading the
// owner name and pids out of a layout it does not know (and no headless flag either).
void engine_lock_version_unknown(Engine& e) {
    fx::SharedBlock& b = fx::detail::shared_block();
    const fx::SharedBlock saved = b;
    b.version = 9;
    std::memcpy(b.owner, "garbage-owner!!", 16);
    b.owner_pid = 4;
    json s = e.status();
    CHECK(s["owner"] == "unknown" && s["owner_busy"] == true);
    CHECK(s["window"]["headless"] == false);
    b = saved;
    s = e.status();
    CHECK(s["owner"] != "unknown");
}


// shutdown(): ends the subscriptions (on_end), stops the poller, refuses later calls; twice is fine.
void engine_shutdown() {
    Engine e(kPlugin);
    auto got = std::make_shared<Collected>();
    std::atomic<int> ended{0};
    e.subscribe(collector(got), [&] { ++ended; });
    CHECK(wait_until([&] { return got->count("status") > 0; }, 2000));
    e.shutdown();
    CHECK(ended.load() == 1);
    CHECK(!e.polling());
    CHECK(e.subscribers() == 0);
    CHECK(api_status([&] { e.call_tool("fx_status", json::object()); }) == 503);
    CHECK(api_status([&] { e.subscribe(collector(got)); }) == 503);
    e.shutdown();
    CHECK(ended.load() == 1);
    // keys() and status() need no tools and still answer.
    CHECK(e.keys().size() == 50);
    CHECK(e.status()["connected"].is_boolean());
}

// A browser tab on /api/lcd/events: a socket that sent the request and reads with a timeout.
struct Tab {
    SOCKET s = INVALID_SOCKET;
    std::string got;
    Tab(uint16_t port, const std::string& token) {
        s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        const DWORD ms = 200;
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&ms), sizeof(ms));
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(port);
        inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
        if (connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) return;
        const std::string req = "GET /api/lcd/events HTTP/1.1\r\nHost: 127.0.0.1:" + std::to_string(port) +
                                "\r\nX-FX-Token: " + token + "\r\n\r\n";
        send(s, req.data(), int(req.size()), 0);
    }
    // Reads until `n` "event: status" lines arrived in total, or ms passed.
    bool read_status_events(size_t n, int ms) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
        char buf[4096];
        while (count() < n && std::chrono::steady_clock::now() < end) {
            const int r = recv(s, buf, sizeof(buf), 0);
            if (r > 0) got.append(buf, size_t(r));
            else if (r == 0) break;
        }
        return count() >= n;
    }
    size_t count() const {
        size_t c = 0;
        for (size_t p = got.find("event: status"); p != std::string::npos; p = got.find("event: status", p + 1)) ++c;
        return c;
    }
    void close() {
        if (s != INVALID_SOCKET) closesocket(s);
        s = INVALID_SOCKET;
    }
    ~Tab() { close(); }
};

// The route on a real server: two tabs stream; one closes and is dropped (its next writes fail), the
// other keeps getting events; the poller stops when both are gone. Then shutdown() ends an open stream.
void app_lcd_stream_tabs() {
    auto engine = std::make_shared<Engine>(kPlugin);
    const std::string token = fxd::auth::new_token();
    fxd::App app(fs::temp_directory_path(), token, [] {});
    fxd::add_engine_routes(app, engine);
    std::atomic<bool> stop{false};
    fxd::http::Server server(0, [&app](fxd::http::Request& r, fxd::http::Connection& c) { app.handle(r, c); });
    app.set_port(server.port());
    std::thread run([&] { server.run(stop); });

    {
        Tab a(server.port(), token), b(server.port(), token);
        CHECK(a.read_status_events(1, 3000));
        CHECK(b.read_status_events(1, 3000));
        CHECK(wait_until([&] { return engine->subscribers() == 2 && server.open_streams() == 2; }, 2000));
        a.close();  // the tab goes away without a word
        // Status goes out at least every kStatusEveryMs: the writes to the closed tab fail within a few.
        CHECK(wait_until([&] { return engine->subscribers() == 1; }, 3 * fxd::kStatusEveryMs + 1000));
        CHECK(wait_until([&] { return server.open_streams() == 1; }, 2000));
        const size_t before = b.count();
        CHECK(b.read_status_events(before + 1, fxd::kStatusEveryMs + 1500));  // the other tab still streams
    }
    CHECK(wait_until([&] { return engine->subscribers() == 0; }, 3 * fxd::kStatusEveryMs + 1000));
    CHECK(wait_until([&] { return !engine->polling(); }, 1000));

    // Server exit: shutdown() ends a stream that is still open, at once.
    Tab c(server.port(), token);
    CHECK(c.read_status_events(1, 3000));
    const auto t0 = std::chrono::steady_clock::now();
    engine->shutdown();
    CHECK(wait_until([&] { return server.open_streams() == 0; }, 1000));
    CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::seconds(1));
    char buf[256];
    CHECK(wait_until([&] { return recv(c.s, buf, sizeof(buf), 0) == 0; }, 2000));  // the server closed it
    // After shutdown the route answers 503 instead of streaming.
    const auto late = fxd::http::http_request(server.port(), "GET", "/api/lcd/events", {{"X-FX-Token", token}});
    CHECK(late.status == 503);
    stop = true;
    run.join();
    CHECK(server.wait_connections(2000));
}

// ---- Library (captures) ------------------------------------------------------------------------

// A private temp folder for one test; removed at scope exit (junctions inside are removed first, so
// remove_all never walks through one).
struct TempDir {
    fs::path path;
    std::vector<fs::path> junctions;
    explicit TempDir(const std::string& name) {
        path = fs::temp_directory_path() / ("fxmation-api-" + std::to_string(GetCurrentProcessId()) + "-" + name);
        std::error_code ec;
        fs::remove_all(path, ec);
        fs::create_directories(path);
    }
    ~TempDir() {
        for (const fs::path& j : junctions) RemoveDirectoryW(j.c_str());
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

void write_bytes(const fs::path& p, const std::string& bytes) {
    std::ofstream(p, std::ios::binary | std::ios::trunc) << bytes;
}

std::string read_bytes(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

// `mklink /J link target` through cmd (junctions need no admin rights, unlike symlinks).
bool make_junction(const fs::path& link, const fs::path& target) {
    std::wstring cmd = L"cmd.exe /d /c mklink /J \"" + link.wstring() + L"\" \"" + target.wstring() + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
        return false;
    WaitForSingleObject(pi.hProcess, 10000);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    std::error_code ec;
    return code == 0 && fs::is_directory(link, ec);
}

const std::string kAnh = "\xE1\xBA\xA3nh.gif";  // "ảnh.gif" in UTF-8
const std::wstring kAnhW = L"\u1EA3nh.gif";

// A captures root: a.png (oldest), %41.png, sub/ảnh.gif (newest), and files the Library must not show
// (notes.txt, sub/deeper/x.png); outside.png lies beside the root, a real target for escapes.
struct CapturesFixture {
    TempDir dir;
    fs::path root, outside;
    explicit CapturesFixture(const std::string& name) : dir(name) {
        root = dir.path / "captures";
        outside = dir.path / "outside.png";
        fs::create_directories(root / "sub" / "deeper");
        write_bytes(root / "a.png", "PNGDATA");
        write_bytes(root / "%41.png", "percent");
        write_bytes(root / L"sub" / kAnhW, "GIF89a");
        write_bytes(root / "notes.txt", "text");
        write_bytes(root / "sub" / "deeper" / "x.png", "deep");
        write_bytes(outside, "OUTSIDE-SECRET");
        const auto now = fs::file_time_type::clock::now();
        fs::last_write_time(root / "a.png", now - std::chrono::hours(3));
        fs::last_write_time(root / "%41.png", now - std::chrono::hours(2));
        fs::last_write_time(root / L"sub" / kAnhW, now - std::chrono::hours(1));
    }
};

void capture_kinds() {
    CHECK(fxd::capture_kind("a.png") == "png");
    CHECK(fxd::capture_kind("A.PNG") == "png");
    CHECK(fxd::capture_kind("x/y.Gif") == "gif");
    CHECK(fxd::capture_kind("v.mp4") == "mp4");
    CHECK(fxd::capture_kind("k.jpg") == "jpg");
    for (const char* n : {"a.jpeg", "a.txt", "a", "png", "a.png.exe", ".png", "a.png/"}) CHECK(fxd::capture_kind(n).empty());
}

void capture_paths() {
    CapturesFixture fx("paths");
    const fs::path& root = fx.root;

    // Listing: depth <= 1, the four kinds only, newest first, UTF-8 names that round-trip.
    json list = fxd::list_captures(root);
    CHECK(list.is_array() && list.size() == 3);
    if (list.is_array() && list.size() == 3) {
        CHECK(list[0]["path"] == "sub/" + kAnh && list[0]["name"] == kAnh && list[0]["folder"] == "sub");
        CHECK(list[0]["kind"] == "gif" && list[0]["bytes"] == 6);
        CHECK(list[1]["path"] == "%41.png" && list[1]["folder"] == "");
        CHECK(list[2]["path"] == "a.png" && list[2]["name"] == "a.png" && list[2]["kind"] == "png" && list[2]["bytes"] == 7);
        CHECK(list[0]["mtime"].is_number_integer() && list[0]["mtime"] > list[1]["mtime"] && list[1]["mtime"] > list[2]["mtime"]);
        CHECK(json::parse(list.dump()) == list);  // valid UTF-8 JSON
        // Every listed path is accepted back as-is.
        for (const json& f : list) CHECK(fxd::safe_capture_path(root, f["path"].get<std::string>()).has_value());
    }

    // Accepted: canonical files inside the root.
    const auto a = fxd::safe_capture_path(root, "a.png");
    CHECK(a && *a == fs::canonical(root / "a.png"));
    const auto anh = fxd::safe_capture_path(root, "sub/" + kAnh);
    CHECK(anh && *anh == fs::canonical(root / L"sub" / kAnhW));
    // Decoded exactly once (by the HTTP layer): "%41.png" names the file called "%41.png", never "A.png".
    const auto pct = fxd::safe_capture_path(root, "%41.png");
    CHECK(pct && pct->filename() == fs::path("%41.png"));

    // Refused. outside.png exists, so a missing guard would return it.
    CHECK(fs::exists(fx.outside));
    const std::string out_native = fx.outside.string(), out_generic = fx.outside.generic_string();
    const std::vector<std::string> refused = {
        "../x", "C:/Windows/win.ini", "sub/../../x", "missing.png",  // the brief's cases
        "../outside.png", "sub/../../outside.png", "..\\outside.png", "./../outside.png",
        out_native, out_generic, "/" + out_generic, "\\\\?\\" + out_native, "//?/" + out_generic,
        "//localhost/C$/Windows/win.ini", "\\\\localhost\\C$\\Windows\\win.ini", "C:outside.png",
        "%2e%2e/outside.png", "%2E%2E%2Foutside.png", "sub/%2e%2e/%2e%2e/outside.png",
        "", ".", "..", "/", "a.png/", "./a.png", "sub//" + kAnh, "a.png.", "a.png ", "a.png:stream",
        "a.png::$DATA", "a*.png", "a?.png", std::string("a.png\0.txt", 10), "a\x01.png", "\xFF\xFE.png",
        "notes.txt", "sub", "sub/deeper", "sub/deeper/x.png", std::string(2000, 'a') + ".png"};
    for (const std::string& r : refused) {
        const auto got = fxd::safe_capture_path(root, r);
        if (got) std::fprintf(stderr, "  safe_capture_path accepted: %s\n", r.c_str());
        CHECK(!got);
    }

    // A junction inside the root pointing outside: refused, and not listed.
    const fs::path out_dir = fx.dir.path / "out";
    fs::create_directories(out_dir);
    write_bytes(out_dir / "x.png", "JUNCTION-SECRET");
    const fs::path j = root / "j";
    const bool made = make_junction(j, out_dir);
    CHECK(made);
    if (made) {
        fx.dir.junctions.push_back(j);
        CHECK(fs::exists(j / "x.png"));  // the escape target is real
        CHECK(!fxd::safe_capture_path(root, "j/x.png"));
        bool listed = false;
        for (const json& f : fxd::list_captures(root)) listed |= f["path"].get<std::string>().rfind("j/", 0) == 0;
        CHECK(!listed);
    }
    // The root itself reached through a junction still works (canonical on both sides).
    const fs::path root_link = fx.dir.path / "rootlink";
    if (make_junction(root_link, root)) {
        fx.dir.junctions.insert(fx.dir.junctions.begin(), root_link);
        const auto via = fxd::safe_capture_path(root_link, "a.png");
        CHECK(via && *via == fs::canonical(root / "a.png"));
        CHECK(fxd::list_captures(root_link).size() == 3);
    } else {
        CHECK(false);
    }

    // A missing root lists nothing and is not created.
    const fs::path none = fx.dir.path / "no-captures-yet";
    CHECK(fxd::list_captures(none) == json::array());
    CHECK(!fs::exists(none));
    CHECK(!fxd::safe_capture_path(none, "a.png"));
}

// recycle(): the file is gone from disk (the Recycle Bin itself is not checked); a missing file throws.
void capture_recycle() {
    TempDir dir("recycle");
    const fs::path f = dir.path / "recycle-me.png";
    write_bytes(f, "bin");
    bool threw = false;
    try {
        fxd::recycle(f);
    } catch (const std::exception& e) {
        threw = true;
        std::fprintf(stderr, "  recycle: %s\n", e.what());
    }
    CHECK(!threw);
    CHECK(!fs::exists(f));
    threw = false;
    try {
        fxd::recycle(dir.path / "missing.png");
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(threw);
}

// The sink's PreDeleteItem decision: go ahead only when the shell says it will recycle.
void capture_recycle_decision() {
    CHECK(!fxd::delete_would_recycle(0));
    CHECK(fxd::delete_would_recycle(TSF_DELETE_RECYCLE_IF_POSSIBLE));
    CHECK(fxd::delete_would_recycle(TSF_DELETE_RECYCLE_IF_POSSIBLE | TSF_NORMAL | 0x400));
    CHECK(!fxd::delete_would_recycle(~static_cast<unsigned long>(TSF_DELETE_RECYCLE_IF_POSSIBLE)));
}

// A free drive letter for `subst` (Z: downwards), or 0.
wchar_t free_drive_letter() {
    const DWORD used = GetLogicalDrives();
    for (wchar_t c = L'Z'; c >= L'M'; --c)
        if (!(used & (1u << (c - L'A')))) return c;
    return 0;
}

bool run_cmd(std::wstring cmd) {
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
        return false;
    WaitForSingleObject(pi.hProcess, 10000);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return code == 0;
}

void capture_range() {
    using R = fxd::http::ByteRange;
    auto is = [](R r, R::Kind k, uint64_t first = 0, uint64_t last = 0) {
        return r.kind == k && (k != R::partial || (r.first == first && r.last == last));
    };
    CHECK(is(fxd::http::parse_range("", 100), R::full));
    CHECK(is(fxd::http::parse_range("bytes=0-9", 100), R::partial, 0, 9));
    CHECK(is(fxd::http::parse_range("bytes=90-", 100), R::partial, 90, 99));
    CHECK(is(fxd::http::parse_range("bytes=-10", 100), R::partial, 90, 99));
    CHECK(is(fxd::http::parse_range("bytes=-200", 100), R::partial, 0, 99));
    CHECK(is(fxd::http::parse_range("bytes=0-999", 100), R::partial, 0, 99));
    CHECK(is(fxd::http::parse_range("bytes = 5-6", 100), R::full));  // not the grammar: ignored
    CHECK(is(fxd::http::parse_range("bytes=100-", 100), R::unsatisfiable));
    CHECK(is(fxd::http::parse_range("bytes=-0", 100), R::unsatisfiable));
    CHECK(is(fxd::http::parse_range("bytes=0-", 0), R::unsatisfiable));
    for (const char* bad : {"bytes=5-2", "bytes=0-1,5-6", "items=0-1", "bytes=abc", "bytes=-", "bytes=1-2-3",
                            "bytes=99999999999999999999999-"})
        CHECK(is(fxd::http::parse_range(bad, 100), R::full));
}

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
    fxd::http::ClientReply get(const std::string& path, std::vector<std::pair<std::string, std::string>> h = {}) {
        h.emplace_back("X-FX-Token", token);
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

// A drive with no Recycle Bin (a `subst` drive: no admin rights needed): recycle() refuses with
// NotRecyclable and the file stays on disk. Only a temp file is involved.
void capture_recycle_no_bin() {
    TempDir dir("nobin");
    fs::create_directories(dir.path / "caps");
    write_bytes(dir.path / "caps" / "keep-me.png", "KEEP");
    const wchar_t letter = free_drive_letter();
    const std::wstring drive = letter ? std::wstring(1, letter) + L":" : L"";
    if (drive.empty() || !run_cmd(L"cmd.exe /d /c subst " + drive + L" \"" + dir.path.wstring() + L"\"")) {
        std::printf("test_dashboard_api: subst unavailable, no-Recycle-Bin check skipped\n");
        return;
    }
    struct Unsubst {
        std::wstring d;
        ~Unsubst() { run_cmd(L"cmd.exe /d /c subst " + d + L" /d"); }
    } unsubst{drive};
    const fs::path file = fs::path(drive + L"\\caps\\keep-me.png");
    CHECK(fs::exists(file));
    bool refused = false;
    try {
        fxd::recycle(file);
    } catch (const fxd::NotRecyclable& e) {
        refused = true;
        std::printf("  subst drive refused: %s\n", e.what());
    } catch (const std::exception& e) {
        std::fprintf(stderr, "  subst drive: unexpected error: %s\n", e.what());
    }
    CHECK(refused);
    CHECK(fs::exists(dir.path / "caps" / "keep-me.png") && read_bytes(dir.path / "caps" / "keep-me.png") == "KEEP");
    // (The DELETE route is not driven here: safe_capture_path canonicalizes a subst path to the real C:
    // path, which has a Recycle Bin. A share or NAS path stays a UNC path and gets this refusal: 409.)
}

void library_routes() {
    CapturesFixture fx("routes");
    // A video larger than one 64 KB chunk, streamed from disk.
    std::string video(300 * 1024 + 17, '\0');
    for (size_t i = 0; i < video.size(); ++i) video[i] = char((i * 31 + 7) & 0xFF);
    write_bytes(fx.root / "clip.mp4", video);
    write_bytes(fx.root / "delete-me.png", "bye");
    TestServer s([&](fxd::App& app) { fxd::add_library_routes(app, fx.root); });

    auto list = s.get("/api/captures");
    CHECK(list.status == 200);
    json lj = json::parse(list.body, nullptr, false);
    CHECK(!lj.is_discarded() && lj["files"].is_array() && lj["files"].size() == 5 && lj["root"].is_string());

    auto png = s.get("/api/captures/file?path=a.png");
    CHECK(png.status == 200 && png.body == "PNGDATA");
    CHECK(png.headers["content-type"] == "image/png");
    CHECK(png.headers["cache-control"] == "no-store" && png.headers["x-content-type-options"] == "nosniff");
    auto gif = s.get("/api/captures/file?path=sub%2F%E1%BA%A3nh.gif");  // the Vietnamese name, encoded once
    CHECK(gif.status == 200 && gif.body == "GIF89a" && gif.headers["content-type"] == "image/gif");
    auto mp4 = s.get("/api/captures/file?path=clip.mp4");
    CHECK(mp4.status == 200 && mp4.body == video && mp4.headers["content-type"] == "video/mp4");
    CHECK(mp4.headers["accept-ranges"] == "bytes");
    auto part = s.get("/api/captures/file?path=clip.mp4", {{"Range", "bytes=70000-70009"}});
    CHECK(part.status == 206 && part.body == video.substr(70000, 10));
    CHECK(part.headers["content-range"] == "bytes 70000-70009/" + std::to_string(video.size()));
    auto beyond = s.get("/api/captures/file?path=clip.mp4", {{"Range", "bytes=999999999-"}});
    CHECK(beyond.status == 416 && beyond.headers["content-range"] == "bytes */" + std::to_string(video.size()));

    // Escapes aimed at a real file: 400, and its bytes never appear.
    const std::string abs = fx.outside.generic_string();
    for (const std::string& q : {std::string("..%2Foutside.png"), std::string("%2E%2E%2Foutside.png"),
                                 std::string("%252e%252e%2Foutside.png"), std::string("sub%2F..%2F..%2Foutside.png"),
                                 std::string("..%5Coutside.png"), abs, std::string("notes.txt"), std::string("")}) {
        auto r = s.get("/api/captures/file?path=" + q);
        CHECK(r.status == 400);
        CHECK(r.body.find("OUTSIDE-SECRET") == std::string::npos);
    }
    CHECK(s.get("/api/captures/file").status == 400);  // no path at all

    // open: refused paths never reach the shell (valid ones are not opened here: no windows in tests).
    CHECK(s.mutate("POST", "/api/captures/open", R"({"path":"../outside.png"})").status == 400);
    CHECK(s.mutate("POST", "/api/captures/open", R"({"path":"missing.png","reveal":true})").status == 400);
    CHECK(s.mutate("POST", "/api/captures/open", R"({"path":7})").status == 400);
    CHECK(s.mutate("POST", "/api/captures/open", "{oops").status == 400);
    CHECK(s.mutate("POST", "/api/captures/open", R"({"path":"a.png"})", false).status == 403);  // no X-FX-Request

    // delete: guarded like the rest; a good one goes to the Recycle Bin.
    CHECK(s.mutate("DELETE", "/api/captures?path=..%2Foutside.png").status == 400);
    CHECK(fs::exists(fx.outside));
    CHECK(s.mutate("DELETE", "/api/captures?path=delete-me.png", {}, false).status == 403);
    CHECK(fs::exists(fx.root / "delete-me.png"));
    auto del = s.mutate("DELETE", "/api/captures?path=delete-me.png");
    CHECK(del.status == 200);
    CHECK(!fs::exists(fx.root / "delete-me.png"));
    CHECK(s.get("/api/captures/file?path=delete-me.png").status == 400);
}

// ---- Settings ----------------------------------------------------------------------------------

const fs::path kSettingsFixture = "tests/fixtures/config/fx-settings.json";

// Every key of an ordered_json document as dotted paths, in file order ("$" notes included).
void key_order(const nlohmann::ordered_json& j, const std::string& prefix, std::vector<std::string>& out) {
    if (!j.is_object()) return;
    for (auto it = j.begin(); it != j.end(); ++it) {
        const std::string k = prefix.empty() ? it.key() : prefix + "." + it.key();
        out.push_back(k);
        key_order(it.value(), k, out);
    }
}

std::vector<std::string> key_order_of(const fs::path& f) {
    std::vector<std::string> out;
    key_order(nlohmann::ordered_json::parse(read_bytes(f)), "", out);
    return out;
}

bool contains(const std::optional<std::string>& s, const std::string& part) {
    return s && s->find(part) != std::string::npos;
}

void settings_validate() {
    CHECK(fx::setting_choices().at("setup.angle_unit") == (std::vector<std::string>{"Degree", "Radian", "Gradian"}));
    CHECK(!fx::validate_setting("setup.angle_unit", "Radian"));
    const auto foo = fx::validate_setting("setup.angle_unit", "Foo");
    CHECK(contains(foo, "Foo") && contains(foo, "Degree"));
    const auto yes = fx::validate_setting("setup.enforce", "yes");
    CHECK(contains(yes, "true or false"));
    CHECK(contains(fx::validate_setting("nope.x", 1), "unknown setting"));
    CHECK(!fx::validate_setting("captures_dir", "%USERPROFILE%\\Pictures"));
    CHECK(contains(fx::validate_setting("captures_dir", 5), "must be a string"));
    CHECK(!fx::validate_setting("recall.preset", {{"A", 9.8}, {"x", -1}}));
    CHECK(contains(fx::validate_setting("recall.preset", {{"G", 1}}), "not a calculator variable"));
    CHECK(contains(fx::validate_setting("recall.preset", 3), "must be an object"));
    CHECK(!fx::validate_setting("language.captions", "en"));
    CHECK(!fx::validate_setting("setup.complex", "r\xE2\x88\xA0\xCE\xB8"));
    for (const char* p : {"setup", "", ".", "setup.", ".setup.angle_unit", "setup..angle_unit", "$comment",
                          "setup.$enforce", "recall.preset.A", "setup.angle_unit.x", "captures_dir.x"})
        CHECK(contains(fx::validate_setting(p, "Degree"), "unknown setting"));
}

void settings_patch_keeps_order() {
    TempDir dir("patch");
    const fs::path f = dir.path / "fx-settings.json";
    fs::copy_file(kSettingsFixture, f);
    const auto order = key_order_of(f);
    auto before = nlohmann::ordered_json::parse(read_bytes(f));
    CHECK(before["language"]["captions"] == "vi");

    const auto err = fxd::patch_setting(f, "language.captions", "en");
    CHECK(!err);
    if (err) std::fprintf(stderr, "  patch_setting: %s\n", err->c_str());
    CHECK(key_order_of(f) == order);
    auto after = nlohmann::ordered_json::parse(read_bytes(f));
    CHECK(after.contains("$comment") && after["language"].contains("$captions") && after["recall"].contains("$preset"));
    before["language"]["captions"] = "en";
    CHECK(after == before);  // nothing else changed
    const fx::Config c = fx::load_config(f);
    CHECK(c.error.empty() && c.settings["language"]["captions"] == "en");
    // A whole preset, then a nested bool: still valid for load_config.
    CHECK(!fxd::patch_setting(f, "recall.preset", {{"A", 9.8}}));
    CHECK(!fxd::patch_setting(f, "setup.enforce", false));
    const fx::Config c2 = fx::load_config(f);
    CHECK(c2.error.empty() && c2.settings["recall"]["preset"]["A"] == 9.8 && c2.settings["setup"]["enforce"] == false);
    CHECK(key_order_of(f).size() == order.size() + 1);  // preset gained "A"
    // Atomic write: no temporary file is left behind.
    size_t files = 0;
    for (const auto& e : fs::directory_iterator(dir.path)) files += e.is_regular_file();
    CHECK(files == 1);
}

void settings_refuses() {
    TempDir dir("refuse");
    const fs::path f = dir.path / "fx-settings.json";
    const std::string original = read_bytes(kSettingsFixture);

    // // comments: load_config accepts them, a rewrite would drop them, so the file is not touched.
    std::string commented = original;
    commented.insert(commented.find('\n') + 1, "  // note\n");
    write_bytes(f, commented);
    CHECK(fx::load_config(f).error.empty());  // still a valid settings file
    const auto e1 = fxd::patch_setting(f, "language.captions", "en");
    CHECK(contains(e1, "comments"));
    CHECK(read_bytes(f) == commented);
    std::string block = original;
    block.insert(block.find('\n') + 1, "  /* note */\n");
    write_bytes(f, block);
    CHECK(contains(fxd::patch_setting(f, "language.captions", "en"), "comments"));
    CHECK(read_bytes(f) == block);
    // "//" inside a string is not a comment.
    std::string url = original;
    url.insert(url.find('\n') + 1, "  \"$link\": \"https://example.com\",\n");
    write_bytes(f, url);
    CHECK(!fxd::patch_setting(f, "language.captions", "en"));

    // Invalid value, unknown path, broken file: the reason, file byte-identical.
    write_bytes(f, original);
    CHECK(contains(fxd::patch_setting(f, "setup.angle_unit", "Foo"), "Foo"));
    CHECK(contains(fxd::patch_setting(f, "nope.x", 1), "unknown setting"));
    CHECK(contains(fxd::patch_setting(f, "setup", json::object()), "unknown setting"));
    CHECK(read_bytes(f) == original);
    write_bytes(f, "{ \"setup\": ");
    CHECK(contains(fxd::patch_setting(f, "language.captions", "en"), "not valid JSON"));
    CHECK(read_bytes(f) == "{ \"setup\": ");
    write_bytes(f, "{ \"language\": 5 }");
    CHECK(fxd::patch_setting(f, "language.captions", "en").has_value());
    CHECK(read_bytes(f) == "{ \"language\": 5 }");
}

void settings_patch_formats() {
    TempDir dir("formats");
    const fs::path f = dir.path / "fx-settings.json";
    // BOM and CRLF survive the rewrite.
    std::string crlf;
    for (char c : read_bytes(kSettingsFixture)) {
        if (c == '\n') crlf += '\r';
        crlf += c;
    }
    write_bytes(f, "\xEF\xBB\xBF" + crlf);
    CHECK(!fxd::patch_setting(f, "setup.angle_unit", "Radian"));
    const std::string out = read_bytes(f);
    CHECK(out.rfind("\xEF\xBB\xBF{", 0) == 0);
    CHECK(out.find("\r\n") != std::string::npos);
    bool lone_lf = false;
    for (size_t i = 0; i < out.size(); ++i) lone_lf |= out[i] == '\n' && (i == 0 || out[i - 1] != '\r');
    CHECK(!lone_lf);
    CHECK(fx::load_config(f).settings["setup"]["angle_unit"] == "Radian");

    // A missing file is created from fx-settings-default.json beside it (its notes included).
    TempDir dir2("create");
    const fs::path f2 = dir2.path / "fx-settings.json";
    fs::copy_file("../plugins/fxMation/config/fx-settings-default.json", dir2.path / "fx-settings-default.json");
    CHECK(!fxd::patch_setting(f2, "setup.angle_unit", "Gradian"));
    const fx::Config c = fx::load_config(f2);
    CHECK(c.found && c.error.empty() && c.settings["setup"]["angle_unit"] == "Gradian");
    CHECK(nlohmann::ordered_json::parse(read_bytes(f2)).contains("$comment"));
    // ... or from the built-in defaults when there is no such file either.
    TempDir dir3("create-bare");
    const fs::path f3 = dir3.path / "fx-settings.json";
    CHECK(!fxd::patch_setting(f3, "language.captions", "en"));
    const fx::Config c3 = fx::load_config(f3);
    CHECK(c3.found && c3.error.empty() && c3.settings["language"]["captions"] == "en");
}

void settings_payload() {
    json p = fxd::settings_payload(kSettingsFixture);
    CHECK(p["found"] == true && p["error"].is_null() && p["writable"] == true);
    CHECK(p["file"].is_string() && p["file"].get<std::string>().find("fx-settings.json") != std::string::npos);
    CHECK(p["settings"]["language"]["captions"] == "vi" && p["settings"]["setup"]["angle_unit"] == "Degree");
    CHECK(p["defaults"] == fx::default_settings());
    CHECK(p["choices"]["setup.angle_unit"] == json::array({"Degree", "Radian", "Gradian"}));
    CHECK(p["notes"]["help"]["captures_dir"].is_string() && p["notes"]["help"]["language.captions"].is_string());
    CHECK(!p["notes"]["help"].contains("$comment") && !p["notes"]["help"].contains("comment"));
    CHECK(p["notes"]["captures_dir"].get<std::string>().find("restart") != std::string::npos);
    CHECK(p["notes"]["mcp"].is_string());
    CHECK(!p["notes"].contains("readonly"));

    TempDir dir("payload");
    const fs::path f = dir.path / "fx-settings.json";
    write_bytes(f, "{\n  // mine\n  \"language\": {\"captions\": \"en\"}\n}\n");
    p = fxd::settings_payload(f);
    CHECK(p["found"] == true && p["error"].is_null() && p["writable"] == false);
    CHECK(p["settings"]["language"]["captions"] == "en");
    CHECK(p["notes"]["readonly"].get<std::string>().find("comments") != std::string::npos);
    // No notes in the file: the help comes from fx-settings-default.json beside it, when there is one.
    fs::copy_file("../plugins/fxMation/config/fx-settings-default.json", dir.path / "fx-settings-default.json");
    p = fxd::settings_payload(f);
    CHECK(p["notes"]["help"]["setup.enforce"].is_string());

    p = fxd::settings_payload(dir.path / "missing.json");
    CHECK(p["found"] == false && p["writable"] == true && p["settings"] == fx::default_settings());
    write_bytes(f, "{ \"setup\": {\"angle_unit\": \"Foo\"} }");
    p = fxd::settings_payload(f);
    CHECK(p["found"] == true && p["error"].get<std::string>().find("angle_unit") != std::string::npos);
    CHECK(p["writable"] == true);  // the form can fix the bad value
}

void settings_routes() {
    TempDir dir("settings-routes");
    const fs::path f = dir.path / "fx-settings.json";
    fs::copy_file(kSettingsFixture, f);
    std::atomic<int> spawned{0}, stopped{0};
    std::atomic<bool> spawn_ok{false};
    TestServer s([&](fxd::App& app) {
        fxd::add_settings_routes(
            app, f,
            [&] {
                ++spawned;
                return spawn_ok.load();
            },
            [&] { ++stopped; });
    });

    auto get = s.get("/api/settings");
    CHECK(get.status == 200);
    json g = json::parse(get.body, nullptr, false);
    CHECK(!g.is_discarded() && g["settings"]["setup"]["angle_unit"] == "Degree" && g["writable"] == true);

    auto ok = s.mutate("PATCH", "/api/settings", R"({"path":"setup.angle_unit","value":"Radian"})");
    CHECK(ok.status == 200);
    json oj = json::parse(ok.body, nullptr, false);
    CHECK(!oj.is_discarded() && oj["settings"]["setup"]["angle_unit"] == "Radian");
    CHECK(fx::load_config(f).settings["setup"]["angle_unit"] == "Radian");

    const std::string now = read_bytes(f);
    auto bad = s.mutate("PATCH", "/api/settings", R"({"path":"setup.angle_unit","value":"Foo"})");
    CHECK(bad.status == 400 && bad.body.find("Foo") != std::string::npos);
    CHECK(s.mutate("PATCH", "/api/settings", R"({"path":"nope.x","value":1})").status == 400);
    CHECK(s.mutate("PATCH", "/api/settings", R"({"value":1})").status == 400);
    CHECK(s.mutate("PATCH", "/api/settings", R"({"path":"setup.angle_unit"})").status == 400);
    CHECK(s.mutate("PATCH", "/api/settings", "[1]").status == 400);
    CHECK(s.mutate("PATCH", "/api/settings", R"({"path":"setup.angle_unit","value":"Gradian"})", false).status == 403);
    CHECK(read_bytes(f) == now);

    // Restart: no successor, no stop; with one, 202 and then the ordered stop.
    CHECK(s.mutate("POST", "/api/server/restart").status == 500);
    CHECK(spawned == 1 && stopped == 0);
    CHECK(s.mutate("POST", "/api/server/restart", {}, false).status == 403);
    CHECK(spawned == 1);
    spawn_ok = true;
    CHECK(s.mutate("POST", "/api/server/restart").status == 202);
    CHECK(wait_until([&] { return stopped == 1; }, 2000));
    CHECK(spawned == 2);
}

// ---- AI runs (agents) ------------------------------------------------------------------------

const fs::path kClaudeFixture = "tests/fixtures/agents/claude_stream.ndjson";

std::vector<std::string> read_lines(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::vector<std::string> out;
    for (std::string line; std::getline(f, line);) out.push_back(line);
    return out;
}

std::vector<json> parse_all(const std::vector<std::string>& lines) {
    std::vector<json> out;
    for (const auto& l : lines)
        for (auto& e : fxd::parse_claude_line(l)) out.push_back(std::move(e));
    return out;
}

void agents_claude_args() {
    // The 9 fxMation tools by name (never a wildcard: it would admit fx_read_memory), then reading.
    const std::vector<std::wstring> head = {L"-p",
                                            L"--output-format",
                                            L"stream-json",
                                            L"--verbose",
                                            L"--strict-mcp-config",
                                            L"--mcp-config",
                                            L"C:\\t m\\c.json",
                                            L"--allowedTools",
                                            L"mcp__fxMation__fx_status",
                                            L"mcp__fxMation__fx_press",
                                            L"mcp__fxMation__fx_screen",
                                            L"mcp__fxMation__fx_wait_idle",
                                            L"mcp__fxMation__fx_reset",
                                            L"mcp__fxMation__fx_snapshot",
                                            L"mcp__fxMation__fx_record",
                                            L"mcp__fxMation__fx_record_device",
                                            L"mcp__fxMation__fx_headless",
                                            L"Read",
                                            L"Glob",
                                            L"Grep",
                                            // Deny beats the user's own allow rules.
                                            L"--disallowedTools",
                                            L"Bash",
                                            L"PowerShell",
                                            L"Write",
                                            L"Edit",
                                            L"MultiEdit",
                                            L"NotebookEdit",
                                            L"WebFetch",
                                            L"WebSearch",
                                            L"Task",
                                            L"Agent",
                                            L"mcp__fxMation__fx_read_memory",
                                            L"--permission-mode",
                                            L"dontAsk"};
    auto has = [](const std::vector<std::wstring>& a, const std::wstring& flag) {
        return std::find(a.begin(), a.end(), flag) != a.end();
    };
    auto value_of = [](const std::vector<std::wstring>& a, const std::wstring& flag) -> std::wstring {
        const auto it = std::find(a.begin(), a.end(), flag);
        return it == a.end() || it + 1 == a.end() ? L"" : *(it + 1);
    };
    const auto a = fxd::claude_args(L"C:\\t m\\c.json", "", "");
    CHECK(a.size() >= head.size() && std::equal(head.begin(), head.end(), a.begin()));
    CHECK(!has(a, L"--model") && !has(a, L"--resume"));
    CHECK(value_of(a, L"--permission-mode") == L"dontAsk");  // nothing outside the allow-list, even in auto mode
    const auto b = fxd::claude_args(L"C:\\t m\\c.json", "haiku", "6b0e1c52-7d1a-4c3e-9a51-2f4d8e9b0a17");
    CHECK(std::equal(head.begin(), head.end(), b.begin()));
    CHECK(value_of(b, L"--model") == L"haiku");
    CHECK(value_of(b, L"--resume") == L"6b0e1c52-7d1a-4c3e-9a51-2f4d8e9b0a17");
    CHECK(a.size() == head.size() && b.size() == head.size() + 4);
    for (const auto* v : {&a, &b}) {
        for (const auto& arg : *v) {
            CHECK(arg.find(L"dangerously") == std::wstring::npos);
            CHECK(arg.find(L"bypassPermissions") == std::wstring::npos);
            CHECK(arg.find(L'*') == std::wstring::npos);  // no wildcard tool rule
        }
        // fx_read_memory only ever appears once: in the deny-list, after --disallowedTools.
        const auto deny = std::find(v->begin(), v->end(), std::wstring(L"--disallowedTools"));
        CHECK(std::count(v->begin(), v->end(), std::wstring(L"mcp__fxMation__fx_read_memory")) == 1 &&
              std::find(v->begin(), deny, std::wstring(L"mcp__fxMation__fx_read_memory")) == deny);
    }
    // The allow-list is the page's list: every tool there is allowed, fx_read_memory is not.
    for (std::string_view t : fxd::kAllowedTools) {
        CHECK(fxd::tool_allowed(t));
        CHECK(has(a, L"mcp__fxMation__" + std::wstring(t.begin(), t.end())));
    }
    CHECK(!fxd::tool_allowed("fx_read_memory"));

    // Command lines: an .exe gets C-runtime quoting; a .cmd goes through cmd.exe with every argument
    // quoted, and refuses what cmd.exe would still expand.
    const std::wstring exe = fxd::command_line(L"C:\\Program Files\\claude.exe", {L"-p", L"a b", L"mcp__fxMation__*"});
    CHECK(exe == L"\"C:\\Program Files\\claude.exe\" -p \"a b\" mcp__fxMation__*");
    const std::wstring cmd = fxd::command_line(L"C:\\npm dir\\claude.cmd", {L"-p", L"a&b"});
    CHECK(cmd.find(L"/d /s /c \"\"C:\\npm dir\\claude.cmd\" \"-p\" \"a&b\"\"") != std::wstring::npos);
    CHECK(cmd.rfind(L"\"", 0) == 0 || cmd.find(L"cmd.exe") != std::wstring::npos);
    for (const wchar_t* bad : {L"50%", L"a!b", L"a\"b", L"a\nb"}) {
        bool threw = false;
        try {
            fxd::command_line(L"C:\\x\\claude.cmd", {bad});
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        CHECK(threw);
    }
}

void agents_mcp_config() {
    const fs::path exe = fs::absolute(kPlugin / "bin" / "fxMation-mcp.exe").lexically_normal();
    json j = json::parse(fxd::mcp_config_json(exe), nullptr, false);
    CHECK(!j.is_discarded() && j.is_object() && j.size() == 1 && j["mcpServers"].size() == 1);
    const json& s = j["mcpServers"]["fxMation"];
    CHECK(s["command"].is_string() && fs::path(s["command"].get<std::string>()) == exe);
    CHECK(fs::path(s["command"].get<std::string>()).is_absolute());
    CHECK(s["args"].is_array() && s["args"].empty());
    // A relative path is made absolute: the agent runs in another folder.
    j = json::parse(fxd::mcp_config_json("bin/fxMation-mcp.exe"), nullptr, false);
    CHECK(fs::path(j["mcpServers"]["fxMation"]["command"].get<std::string>()).is_absolute());
}

void agents_parse_claude() {
    const auto lines = read_lines(kClaudeFixture);
    CHECK(lines.size() >= 10 && lines.size() <= 20);
    const auto events = parse_all(lines);
    int tools = 0, texts = 0, results = 0;
    bool press = false;
    for (const json& e : events) {
        const std::string type = e.value("type", "");
        if (type == "tool") {
            ++tools;
            const std::string name = e.value("name", "");
            if (name == "fx_press") press = e.value("summary", "") == "[AC] [1] [+] [2] [=]";
        }
        texts += type == "text";
        results += type == "result";
        CHECK(type == "tool" || type == "text" || type == "result" || type == "error");
    }
    CHECK(tools >= 1 && press && texts >= 1 && results == 1);
    CHECK(!events.empty() && events.back().value("type", "") == "result");
    if (!events.empty()) {
        const json& r = events.back();
        CHECK(r.value("conversation_id", "") == "6b0e1c52-7d1a-4c3e-9a51-2f4d8e9b0a17");
        CHECK(!r.value("text", "").empty() && r.value("is_error", true) == false);
        CHECK(r.contains("cost") && r["cost"].is_number() && r["cost"].get<double>() > 0);
    }
    // Garbage never throws: one error event for a line that is not JSON, nothing for blank lines or
    // JSON that is not an event.
    auto bad = fxd::parse_claude_line("{not json");
    CHECK(bad.size() == 1 && bad[0]["type"] == "error" && bad[0]["text"].get<std::string>().find("not json") != std::string::npos);
    CHECK(fxd::parse_claude_line("").empty() && fxd::parse_claude_line("  \r").empty());
    CHECK(fxd::parse_claude_line("[1,2]").empty() && fxd::parse_claude_line("{\"type\":5}").empty());
    CHECK(fxd::parse_claude_line(R"({"type":"assistant","message":{"content":"x"}})").empty());
    CHECK(fxd::parse_claude_line(std::string("\xff\xfe", 2)).size() == 1);
    // A failed result: the result (is_error) plus an error event.
    auto failed = fxd::parse_claude_line(R"({"type":"result","subtype":"error_during_execution","is_error":true,"result":"boom","session_id":"abc"})");
    CHECK(failed.size() == 2);
    if (failed.size() == 2) {
        CHECK(failed[0]["type"] == "error" && failed[1]["type"] == "result" && failed[1]["is_error"] == true);
        CHECK(failed[1]["conversation_id"] == "abc" && !failed[1].contains("cost"));
    }
    // Other tools: the name stays, the summary is short JSON.
    auto other = fxd::parse_claude_line(
        R"({"type":"assistant","message":{"content":[{"type":"tool_use","name":"Read","input":{"file_path":"a.txt"}}]}})");
    CHECK(other.size() == 1 && other[0]["name"] == "Read" && other[0]["summary"].get<std::string>().find("a.txt") != std::string::npos);
    std::string long_input = R"({"type":"assistant","message":{"content":[{"type":"tool_use","name":"Grep","input":{"pattern":")" +
                             std::string(5000, 'x') + R"("}}]}})";
    auto longer = fxd::parse_claude_line(long_input);
    CHECK(longer.size() == 1 && longer[0]["summary"].get<std::string>().size() <= 200);

    auto agy = fxd::parse_agy_line("hello");
    CHECK(agy.size() == 1 && agy[0]["type"] == "text" && agy[0]["text"] == "hello");
    CHECK(fxd::parse_agy_line("").empty());
    auto agy_delta = fxd::parse_agy_line(R"({"event":"step_update","step_update":{"text_delta":"42"}})");
    CHECK(agy_delta.size() == 1 && agy_delta[0]["type"] == "text" && agy_delta[0]["text"] == "42" &&
          agy_delta[0]["delta"] == true);
    auto agy_res = fxd::parse_agy_line(R"({"event":"result","result":{"conversation_id":"c1","status":"SUCCESS","response":"done"}})");
    CHECK(agy_res.size() == 1 && agy_res[0]["type"] == "result" && agy_res[0]["text"] == "done" &&
          agy_res[0]["conversation_id"] == "c1" && agy_res[0]["is_error"] == false);
}

// Waits until the run has ended (history() lists it).
bool wait_run_end(const fxd::RunManager& rm, const std::string& id, int ms) {
    return wait_until(
        [&] {
            const json h = rm.history();
            return !h.empty() && h[0].value("id", "") == id && rm.running().empty();
        },
        ms);
}

struct RunEvents {
    std::mutex m;
    std::vector<std::pair<std::string, json>> events;
    bool ended() {
        std::lock_guard<std::mutex> lock(m);
        return !events.empty() && events.back().first == "end";
    }
    std::string joined_text(const std::string& type) {
        std::lock_guard<std::mutex> lock(m);
        std::string all;
        for (const auto& e : events)
            if (e.first == type) all += e.second.value("text", "") + "\n";
        return all;
    }
    int count(const std::string& type) {
        std::lock_guard<std::mutex> lock(m);
        int n = 0;
        for (const auto& e : events) n += e.first == type;
        return n;
    }
};

fxd::RunManager::Sink run_sink(const std::shared_ptr<RunEvents>& r) {
    return [r](std::string_view ev, std::string_view data) {
        std::lock_guard<std::mutex> lock(r->m);
        r->events.emplace_back(std::string(ev), json::parse(data, nullptr, false));
        return true;
    };
}

const wchar_t kPing3[] = L"cmd.exe /d /c ping -n 3 127.0.0.1";

void agents_validation() {
    CHECK(fxd::utf8_length("a\xc3\xa9\xe2\x82\xac\xf0\x9f\x98\x80") == 4);  // a é € 😀
    CHECK(fxd::utf8_truncate("a\xc3\xa9\xe2\x82\xac", 2) == "a\xc3\xa9");
    CHECK(fxd::utf8_truncate("abc", 10) == "abc");
    CHECK(fxd::valid_model("") && fxd::valid_model("haiku") && fxd::valid_model("claude-haiku-5.5_x"));
    CHECK(!fxd::valid_model("a b") && !fxd::valid_model("a;b") && !fxd::valid_model("--x y") &&
          !fxd::valid_model(std::string(65, 'a')) && fxd::valid_model(std::string(64, 'a')));
    // Values that follow a flag must never read as one (claude's --resume value is optional).
    CHECK(!fxd::valid_model("-x") && !fxd::valid_model("-") && !fxd::valid_model(".x") && !fxd::valid_model("_x"));
    CHECK(fxd::valid_resume("") && fxd::valid_resume("6b0e1c52-7d1a-4c3e-9a51-2f4d8e9b0a17") &&
          fxd::valid_resume("6B0E1C52-7D1A-4C3E-9A51-2F4D8E9B0A17"));
    CHECK(!fxd::valid_resume("--dangerously-skip-permissions") && !fxd::valid_resume("-p"));
    CHECK(!fxd::valid_resume("zzzzzzzz-zzzz-zzzz-zzzz-zzzzzzzzzzzz"));          // 36 chars, not hex
    CHECK(!fxd::valid_resume("6b0e1c527d1a4c3e9a512f4d8e9b0a17abcd"));          // 36 hex chars, no dashes
    CHECK(!fxd::valid_resume("6b0e1c52-7d1a-4c3e-9a51-2f4d8e9b0a1"));           // one short
    CHECK(!fxd::valid_resume("a_b") && !fxd::valid_resume("a b") && !fxd::valid_resume("a.b") &&
          !fxd::valid_resume(std::string(65, 'a')));

    TempDir dir("agents-validation");
    fxd::RunManager rm(dir.path / "history.json", dir.path / "caps", kPlugin / "bin" / "fxMation-mcp.exe", kPing3);
    auto status = [&](const std::string& agent, const std::string& prompt, const std::string& model,
                      const std::string& resume) {
        return api_status([&] { rm.start(agent, prompt, model, resume); });
    };
    CHECK(status("claude", "", "", "") == 400);
    CHECK(status("claude", std::string(fxd::kMaxPromptChars + 1, 'a'), "", "") == 400);
    // 32000 code points of a 3-byte character: counted as characters, not bytes, so it is not too long;
    // it fails on the model instead.
    std::string euros;
    for (size_t i = 0; i < fxd::kMaxPromptChars; ++i) euros += "\xe2\x82\xac";
    CHECK(status("claude", euros, "a b", "") == 400);
    CHECK(status("claude", "hi", "a b", "") == 400);
    CHECK(status("claude", "hi", "", "x y") == 400);
    CHECK(status("claude", "hi", "", "--dangerously-skip-permissions") == 400);
    CHECK(status("claude", "hi", "", "-p") == 400);
    CHECK(status("claude", "hi", "-x", "") == 400);
    CHECK(status("gpt", "hi", "", "") == 400);
    CHECK(rm.running().empty() && rm.history().empty());

    const std::string id = rm.start("claude", "hi", "", "");
    CHECK(id.size() == 16 && id.find_first_not_of("0123456789abcdef") == std::string::npos);
    CHECK(rm.running() == id);
    CHECK(status("claude", "again", "", "") == 409);
    CHECK(fs::is_directory(dir.path / "caps"));  // the working folder is created
    CHECK(rm.cancel(id));
    CHECK(wait_run_end(rm, id, 5000));
    CHECK(!rm.cancel(id));  // already ended
    CHECK(api_status([&] { rm.cancel("0000000000000000"); }) == 404);
    CHECK(api_status([&] { rm.subscribe("0000000000000000", [](std::string_view, std::string_view) { return true; }); }) == 404);
    const json h = rm.history();
    CHECK(h.size() == 1 && h[0]["status"] == "cancelled" && h[0]["agent"] == "claude" && h[0]["prompt"] == "hi");
    // A new run may start once the last one ended.
    // A valid model and conversation UUID are accepted.
    const std::string id2 = rm.start("claude", "hi again", "haiku", "6b0e1c52-7d1a-4c3e-9a51-2f4d8e9b0a17");
    CHECK(!id2.empty() && id2 != id);
    CHECK(rm.cancel(id2));
    CHECK(wait_run_end(rm, id2, 5000));

    // A failure after the slot is reserved (here: TMP/TEMP name no folder, so temp_directory_path
    // throws) answers 500 and releases the slot: the next start is not a 409.
    const char* old_tmp = std::getenv("TMP");
    const char* old_temp = std::getenv("TEMP");
    const std::string keep_tmp = old_tmp ? old_tmp : "", keep_temp = old_temp ? old_temp : "";
    const std::string bad = (dir.path / "no-such-temp-folder").string();
    _putenv_s("TMP", bad.c_str());
    _putenv_s("TEMP", bad.c_str());
    const int failed = status("claude", "x", "", "");
    _putenv_s("TMP", keep_tmp.c_str());
    _putenv_s("TEMP", keep_temp.c_str());
    CHECK(failed == 500);
    CHECK(rm.running().empty());
    const std::string id3 = rm.start("claude", "after the failure", "", "");
    CHECK(!id3.empty());
    CHECK(rm.cancel(id3));
    CHECK(wait_run_end(rm, id3, 5000));
}

// A fake agent that prints the recorded stream: events, a late subscriber's replay, the history entry
// (also on disk, and read back by a new manager), the 40-entry cap and the stored prompt length.
void agents_run_events() {
    TempDir dir("agents-events");
    const fs::path hist = dir.path / "sub" / "dashboard_prompts.json";
    const std::wstring type_fixture = L"cmd.exe /d /c type \"" + fs::absolute(kClaudeFixture).lexically_normal().make_preferred().wstring() + L"\"";
    {
        fxd::RunManager rm(hist, dir.path / "caps", kPlugin / "bin" / "fxMation-mcp.exe", type_fixture);
        const std::string long_prompt(2500, 'p');
        const std::string id = rm.start("claude", long_prompt, "haiku", "");
        auto live = std::make_shared<RunEvents>();
        const int sub = rm.subscribe(id, run_sink(live));
        CHECK(sub > 0);
        CHECK(wait_until([&] { return live->ended(); }, 10000));
        CHECK(wait_run_end(rm, id, 5000));
        // A subscriber that comes after the end gets everything, in order, then "end".
        auto late = std::make_shared<RunEvents>();
        rm.subscribe(id, run_sink(late));
        CHECK(late->ended());
        {
            std::lock_guard<std::mutex> a(live->m), b(late->m);
            CHECK(live->events.size() == late->events.size());
            for (size_t i = 0; i < live->events.size() && i < late->events.size(); ++i)
                CHECK(live->events[i].first == late->events[i].first && live->events[i].second == late->events[i].second);
            CHECK(!late->events.empty() && late->events.back().second.value("status", "") == "done");
        }
        CHECK(late->count("tool") >= 2 && late->count("result") == 1 && late->count("text") >= 1);
        const json h = rm.history();
        CHECK(h.size() == 1);
        if (h.size() == 1) {
            const json& e = h[0];
            CHECK(e["id"] == id && e["agent"] == "claude" && e["model"] == "haiku" && e["status"] == "done");
            CHECK(e["prompt"].get<std::string>().size() == fxd::kHistoryPromptChars);
            CHECK(e["conversation_id"] == "6b0e1c52-7d1a-4c3e-9a51-2f4d8e9b0a17");
            CHECK(!e["text"].get<std::string>().empty() && e["cost"].is_number());
            CHECK(e["started"].is_number_integer() && e["ended"].get<int64_t>() >= e["started"].get<int64_t>());
            CHECK(!e.contains("events"));  // never the whole stream
        }
        const json disk = json::parse(read_bytes(hist), nullptr, false);
        CHECK(disk == h);
    }
    // Read back at start; the newest 40 are kept.
    fxd::RunManager rm(hist, dir.path / "caps", kPlugin / "bin" / "fxMation-mcp.exe", L"cmd.exe /d /c exit 3");
    CHECK(rm.history().size() == 1);
    std::string last;
    for (int i = 0; i < 41; ++i) {
        last = rm.start("claude", "n" + std::to_string(i), "", "");
        CHECK(wait_run_end(rm, last, 5000));
    }
    const json h = rm.history();
    CHECK(h.size() == fxd::kHistoryMax && h[0]["id"] == last && h[0]["prompt"] == "n40");
    CHECK(h[0]["status"] == "error");  // exit code 3, no result
    CHECK(json::parse(read_bytes(hist), nullptr, false).size() == fxd::kHistoryMax);
    // A broken history file is not fatal: the manager starts empty.
    write_bytes(hist, "{oops");
    fxd::RunManager broken(hist, dir.path / "caps", kPlugin / "bin" / "fxMation-mcp.exe", L"cmd.exe /d /c exit 0");
    CHECK(broken.history().empty());
}

// The prompt goes to the agent's stdin (then stdin closes): sort.exe reads to the end and prints it.
void agents_stdin() {
    TempDir dir("agents-stdin");
    wchar_t sys[MAX_PATH];
    GetSystemDirectoryW(sys, MAX_PATH);
    const std::wstring sort = L"\"" + std::wstring(sys) + L"\\sort.exe\"";
    fxd::RunManager rm(dir.path / "h.json", dir.path / "caps", kPlugin / "bin" / "fxMation-mcp.exe", sort);
    const std::string id = rm.start("claude", "zeta line\nalpha line", "", "");
    auto ev = std::make_shared<RunEvents>();
    rm.subscribe(id, run_sink(ev));
    CHECK(wait_until([&] { return ev->ended(); }, 10000));
    const std::string text = ev->joined_text("error");
    const size_t a = text.find("alpha line"), z = text.find("zeta line");
    CHECK(a != std::string::npos && z != std::string::npos && a < z);
}

std::wstring get_env(const wchar_t* name) {
    const DWORD n = GetEnvironmentVariableW(name, nullptr, 0);
    if (n == 0) return {};
    std::wstring v(n - 1, L'\0');
    GetEnvironmentVariableW(name, v.data(), n);
    return v;
}

// The child's environment drops the variables that bind claude to the session that launched the
// dashboard (exact names and prefixes, any case) and keeps everything else (user settings included); it runs in the working folder; the temporary MCP config exists during the run
// and is gone after it.
void agents_child_env() {
    const wchar_t* names[] = {L"CLAUDECODE",           L"CLAUDE_CODE_ENTRYPOINT",       L"CLAUDE_CODE_SSE_PORT",
                              L"CLAUDE_CODE_SESSION_ID", L"Claude_Code_Messaging_FxTest", L"claude_Agent_SDK_FxTest",
                              L"CLAUDE_CODE_USE_FXTEST",  L"FX_TEST_KEEP"};
    std::vector<std::pair<std::wstring, bool>> saved;
    for (const wchar_t* n : names) saved.emplace_back(get_env(n), GetEnvironmentVariableW(n, nullptr, 0) > 0);
    SetEnvironmentVariableW(L"CLAUDECODE", L"1");
    SetEnvironmentVariableW(L"claude_code_entrypoint", L"cli");  // names compare without case
    SetEnvironmentVariableW(L"CLAUDE_CODE_SSE_PORT", L"1234");
    SetEnvironmentVariableW(L"CLAUDE_CODE_SESSION_ID", L"parent-session");          // exact name
    SetEnvironmentVariableW(L"Claude_Code_Messaging_FxTest", L"sock");              // CLAUDE_CODE_MESSAGING_*
    SetEnvironmentVariableW(L"claude_Agent_SDK_FxTest", L"1");                      // CLAUDE_AGENT_SDK_*
    SetEnvironmentVariableW(L"CLAUDE_CODE_USE_FXTEST", L"kept");                    // user setting: stays
    SetEnvironmentVariableW(L"FX_TEST_KEEP", L"yes");

    const std::wstring block = fxd::child_environment();
    CHECK(block.size() >= 2 && block[block.size() - 1] == L'\0' && block[block.size() - 2] == L'\0');
    bool keep = false, path = false, dropped = false, use_kept = false;
    for (size_t p = 0; p < block.size() && block[p];) {
        const std::wstring entry = block.c_str() + p;
        p += entry.size() + 1;
        std::wstring name = entry.substr(0, entry.find(L'=', 1));
        CharUpperBuffW(name.data(), DWORD(name.size()));
        dropped |= name == L"CLAUDECODE" || name == L"CLAUDE_CODE_ENTRYPOINT" || name == L"CLAUDE_CODE_SSE_PORT" ||
                   name == L"CLAUDE_CODE_SESSION_ID" || name.rfind(L"CLAUDE_CODE_MESSAGING_", 0) == 0 ||
                   name.rfind(L"CLAUDE_AGENT_SDK_", 0) == 0;
        keep |= entry == L"FX_TEST_KEEP=yes";
        use_kept |= entry == L"CLAUDE_CODE_USE_FXTEST=kept";
        path |= name == L"PATH";
    }
    CHECK(!dropped && keep && path && use_kept);

    TempDir dir("agents-env");
    const fs::path caps = dir.path / "caps folder";
    fxd::RunManager rm(dir.path / "h.json", caps, kPlugin / "bin" / "fxMation-mcp.exe",
                       L"cmd.exe /d /c (cd & set & echo CONFIG={config}& if exist {config} echo CONFIG-EXISTS)");
    const std::string id = rm.start("claude", "x", "", "");
    auto ev = std::make_shared<RunEvents>();
    rm.subscribe(id, run_sink(ev));
    CHECK(wait_until([&] { return ev->ended(); }, 10000));
    const std::string out = ev->joined_text("error");
    CHECK(out.find("FX_TEST_KEEP=yes") != std::string::npos);
    CHECK(out.find("CLAUDECODE=") == std::string::npos);
    CHECK(out.find("CLAUDE_CODE_ENTRYPOINT=") == std::string::npos && out.find("claude_code_entrypoint=") == std::string::npos);
    CHECK(out.find("CLAUDE_CODE_SSE_PORT=") == std::string::npos);
    std::string upper = out;
    for (char& ch : upper) ch = char(std::toupper(static_cast<unsigned char>(ch)));
    CHECK(upper.find("CLAUDE_CODE_SESSION_ID=") == std::string::npos);
    CHECK(upper.find("CLAUDE_CODE_MESSAGING_") == std::string::npos);
    CHECK(upper.find("CLAUDE_AGENT_SDK_") == std::string::npos);
    CHECK(out.find("CLAUDE_CODE_USE_FXTEST=kept") != std::string::npos);
    CHECK(out.find(caps.string() + "\n") != std::string::npos);  // cwd = the working folder
    CHECK(out.find("CONFIG-EXISTS") != std::string::npos);
    const size_t c = out.find("CONFIG=\"");
    CHECK(c != std::string::npos);
    if (c != std::string::npos) {
        const size_t from = c + 8, to = out.find('"', from);
        const fs::path config = out.substr(from, to - from);
        CHECK(config.filename().string().rfind("fxmation-mcp-" + id, 0) == 0 && config.extension() == ".json");
        CHECK(config.parent_path() == fs::temp_directory_path().lexically_normal() ||
              fs::equivalent(config.parent_path(), fs::temp_directory_path()));
        CHECK(wait_run_end(rm, id, 5000));
        CHECK(!fs::exists(config));  // deleted when the run ended
    }

    for (size_t i = 0; i < saved.size(); ++i)
        SetEnvironmentVariableW(names[i], saved[i].second ? saved[i].first.c_str() : nullptr);
}

// shutdown() kills a running agent's whole tree, writes the history, ends the streams, and refuses
// new work afterwards.
void agents_shutdown() {
    TempDir dir("agents-shutdown");
    // ping in a nested cmd: a grandchild, killed with the job.
    fxd::RunManager rm(dir.path / "h.json", dir.path / "caps", kPlugin / "bin" / "fxMation-mcp.exe",
                       L"cmd.exe /d /c cmd.exe /d /c ping -n 30 127.0.0.1");
    const std::string id = rm.start("claude", "x", "", "");
    auto ev = std::make_shared<RunEvents>();
    rm.subscribe(id, run_sink(ev));
    CHECK(wait_until([&] { return ev->count("error") >= 1; }, 5000));  // ping is talking
    const auto t0 = std::chrono::steady_clock::now();
    rm.shutdown();
    CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::seconds(5));
    CHECK(ev->ended());
    {
        std::lock_guard<std::mutex> lock(ev->m);
        CHECK(!ev->events.empty() && ev->events.back().second.value("status", "") == "cancelled");
    }
    const json h = json::parse(read_bytes(dir.path / "h.json"), nullptr, false);
    CHECK(h.is_array() && h.size() == 1 && h[0]["status"] == "cancelled");
    CHECK(api_status([&] { rm.start("claude", "x", "", ""); }) == 503);
    CHECK(api_status([&] { rm.subscribe(id, [](std::string_view, std::string_view) { return true; }); }) == 503);
    rm.shutdown();  // twice is fine
}

void agents_detect() {
    const auto agents = fxd::detect_agents(true);
    CHECK(agents.size() == 2);
    if (agents.size() != 2) return;
    CHECK(agents[0].name == "claude" && agents[1].name == "agy");
    const fxd::AgentInfo& agy = agents[1];
    if (agy.exe.empty()) {
        CHECK(!agy.available && !agy.reason.empty());
    } else {
        CHECK(fs::path(agy.exe).is_absolute() && fs::exists(fs::path(agy.exe)));
        CHECK(agy.available == !agy.version.empty());
    }
    const fxd::AgentInfo& claude = agents[0];
    if (claude.exe.empty()) {
        std::printf("test_dashboard_api: claude not on PATH, version check skipped\n");
        CHECK(!claude.available && !claude.reason.empty());
    } else {
        CHECK(fs::path(claude.exe).is_absolute() && fs::exists(fs::path(claude.exe)));
        CHECK(claude.available == !claude.version.empty());
    }
    // Cached: the second call does not start the programs again.
    const auto t0 = std::chrono::steady_clock::now();
    const auto again = fxd::detect_agents();
    CHECK(std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(100));
    CHECK(again.size() == 2 && again[0].exe == claude.exe && again[0].version == claude.version);
}

void agents_routes() {
    TempDir dir("agents-routes");
    const std::wstring type_fixture = L"cmd.exe /d /c type \"" + fs::absolute(kClaudeFixture).lexically_normal().make_preferred().wstring() + L"\"";
    auto rm = std::make_shared<fxd::RunManager>(dir.path / "h.json", dir.path / "caps",
                                                kPlugin / "bin" / "fxMation-mcp.exe", type_fixture);
    TestServer s([&](fxd::App& app) { fxd::add_ai_routes(app, rm); });

    auto agents = s.get("/api/agents");
    CHECK(agents.status == 200);
    json aj = json::parse(agents.body, nullptr, false);
    CHECK(!aj.is_discarded() && aj["agents"].size() == 2 && aj["agents"][1]["name"] == "agy" &&
          aj["running"].is_null());

    CHECK(s.mutate("POST", "/api/ai/run", R"({"agent":"claude","prompt":"x"})", false).status == 403);
    CHECK(s.mutate("POST", "/api/ai/run", "[1]").status == 400);
    CHECK(s.mutate("POST", "/api/ai/run", R"({"agent":"claude"})").status == 400);
    CHECK(s.mutate("POST", "/api/ai/run", R"({"agent":"claude","prompt":""})").status == 400);
    CHECK(s.mutate("POST", "/api/ai/run", R"({"agent":"claude","prompt":"x","model":"a b"})").status == 400);
    CHECK(s.mutate("POST", "/api/ai/run", R"({"agent":"claude","prompt":"x","model":5})").status == 400);
    CHECK(s.mutate("POST", "/api/ai/run", R"({"agent":"claude","prompt":"x","conversation_id":"a b"})").status == 400);
    CHECK(s.mutate("POST", "/api/ai/run",
                   R"({"agent":"claude","prompt":"x","conversation_id":"--dangerously-skip-permissions"})")
              .status == 400);
    CHECK(s.mutate("POST", "/api/ai/run", R"({"agent":"claude","prompt":"x","model":"-x"})").status == 400);
    auto run = s.mutate("POST", "/api/ai/run", R"({"agent":"claude","prompt":"x","model":null,"conversation_id":""})");
    CHECK(run.status == 200);
    const std::string id = json::parse(run.body, nullptr, false).value("id", "");
    CHECK(!id.empty());
    // The stream ends after "end": the whole body arrives once the run is over.
    auto events = s.get("/api/ai/" + id + "/events");
    CHECK(events.status == 200 && events.headers["content-type"].find("text/event-stream") != std::string::npos);
    CHECK(events.body.find("event: tool\ndata: {") != std::string::npos);
    CHECK(events.body.find("event: result\n") != std::string::npos);
    CHECK(events.body.find("event: end\ndata: {\"status\":\"done\"}") != std::string::npos);
    CHECK(events.body.find("event: tool") < events.body.find("event: result"));
    auto hist = s.get("/api/ai/history");
    CHECK(hist.status == 200);
    json hj = json::parse(hist.body, nullptr, false);
    CHECK(!hj.is_discarded() && hj["runs"].size() == 1 && hj["runs"][0]["id"] == id);
    CHECK(s.mutate("POST", "/api/ai/" + id + "/cancel").status == 200);  // {ok:false}: already over
    CHECK(s.mutate("POST", "/api/ai/0000000000000000/cancel").status == 404);
    CHECK(s.get("/api/ai/0000000000000000/events").status == 404);
    CHECK(s.get("/api/ai/" + id + "/other").status == 404);
    CHECK(s.mutate("POST", "/api/ai/" + id + "/cancel", {}, false).status == 403);
}

// A stream that is open while the run goes: it gets the live events and ends when the run is cancelled.
void agents_routes_live_cancel() {
    TempDir dir("agents-live");
    auto rm = std::make_shared<fxd::RunManager>(dir.path / "h.json", dir.path / "caps",
                                                kPlugin / "bin" / "fxMation-mcp.exe",
                                                L"cmd.exe /d /c ping -n 30 127.0.0.1");
    TestServer s([&](fxd::App& app) { fxd::add_ai_routes(app, rm); });
    auto run = s.mutate("POST", "/api/ai/run", R"({"agent":"claude","prompt":"x"})");
    const std::string id = json::parse(run.body, nullptr, false).value("id", "");
    CHECK(run.status == 200 && !id.empty());
    CHECK(s.mutate("POST", "/api/ai/run", R"({"agent":"claude","prompt":"y"})").status == 409);
    json aj = json::parse(s.get("/api/agents").body, nullptr, false);
    CHECK(aj["running"] == id);
    fxd::http::ClientReply events;
    std::thread reader([&] { events = s.get("/api/ai/" + id + "/events"); });
    std::this_thread::sleep_for(std::chrono::milliseconds(1500));
    auto cancel = s.mutate("POST", "/api/ai/" + id + "/cancel");
    CHECK(cancel.status == 200 && json::parse(cancel.body, nullptr, false)["ok"] == true);
    reader.join();
    CHECK(events.status == 200 && events.body.find("event: error") != std::string::npos);
    CHECK(events.body.find("event: end\ndata: {\"status\":\"cancelled\"}") != std::string::npos);
}


// ---- CSP header, external workspace switching, folder organization & shared settings -----------

void html_csp_header() {
    TempDir dir("csp");
    fs::create_directories(dir.path / "dashboard");
    write_bytes(dir.path / "dashboard" / "app.html", "<!doctype html><title>ok</title>");
    const std::string token = fxd::auth::new_token();
    fxd::App app(dir.path, token, [] {});
    std::atomic<bool> stop{false};
    fxd::http::Server server(uint16_t{0}, [&](fxd::http::Request& r, fxd::http::Connection& c) { app.handle(r, c); });
    app.set_port(server.port());
    std::thread th([&] { server.run(stop); });
    const auto r = fxd::http::http_request(server.port(), "GET", "/", {{"Cookie", "fx_session=" + token}});
    stop = true;
    th.join();
    CHECK(r.status == 200);
    const auto it = r.headers.find("content-security-policy");
    CHECK(it != r.headers.end());
    if (it != r.headers.end()) {
        CHECK(it->second.find("default-src 'self'") != std::string::npos);
        CHECK(it->second.find("object-src 'none'") != std::string::npos);
        CHECK(it->second.find("frame-ancestors 'self'") != std::string::npos);
    }
}

void workspace_and_folders_api() {
    TempDir dir("ws-folders");
    const fs::path def_dir = dir.path / "default_caps";
    const fs::path ext_dir = dir.path / "external_caps";
    const fs::path persist = dir.path / "workspaces.json";
    fs::create_directories(def_dir);
    fs::create_directories(ext_dir);
    write_bytes(def_dir / "def.png", "DEF");
    write_bytes(ext_dir / "bai1_cau1.png", "ONE");
    write_bytes(ext_dir / "bai1_cau2.gif", "TWO");
    write_bytes(ext_dir / "de2-a.png", "THREE");

    std::string switched_to;
    auto ws = std::make_shared<fxd::WorkspaceStore>(
        def_dir, persist, [&](const fs::path& p) { switched_to = p.string(); });
    TestServer s([&](fxd::App& app) { fxd::add_library_routes(app, ws); });

    // Initial default workspace
    auto r = s.get("/api/workspace");
    CHECK(r.status == 200);
    json wj = json::parse(r.body, nullptr, false);
    CHECK(wj["is_default"] == true && wj["recent"].empty());

    // Switch to external folder
    r = s.mutate("POST", "/api/workspace/select", json({{"path", ext_dir.string()}}).dump());
    CHECK(r.status == 200);
    wj = json::parse(r.body, nullptr, false);
    CHECK(wj["is_default"] == false && wj["recent"].size() == 1);
    CHECK(!switched_to.empty());

    // Persistence check in a fresh WorkspaceStore
    {
        fxd::WorkspaceStore reloaded(def_dir, persist);
        CHECK(!reloaded.is_default());
        CHECK(reloaded.to_json()["recent"].size() == 1);
    }

    // Create, list, and rename folder
    r = s.mutate("POST", "/api/captures/folders", R"({"name":"Chuong1"})");
    CHECK(r.status == 200 && json::parse(r.body)["name"] == "Chuong1");
    CHECK(s.mutate("POST", "/api/captures/folders", R"({"name":"sequences"})").status == 400);  // reserved
    CHECK(s.mutate("POST", "/api/captures/folders", R"({"name":"Chuong1"})").status == 409);    // duplicate

    r = s.mutate("POST", "/api/captures/folders/rename", R"({"name":"Chuong1","new_name":"Chuong2"})");
    CHECK(r.status == 200 && json::parse(r.body)["name"] == "Chuong2");

    // Move file into Chuong2 and verify collision auto-suffix never overwrites
    write_bytes(ext_dir / "Chuong2" / "de2-a.png", "EXISTING");
    r = s.mutate("POST", "/api/captures/move", R"({"paths":["de2-a.png"],"folder":"Chuong2","create":false})");
    CHECK(r.status == 200);
    json mj = json::parse(r.body);
    CHECK(mj["moved"].size() == 1 && mj["moved"][0]["to"] == "Chuong2/de2-a-2.png");
    CHECK(read_bytes(ext_dir / "Chuong2" / "de2-a.png") == "EXISTING");
    CHECK(read_bytes(ext_dir / "Chuong2" / "de2-a-2.png") == "THREE");

    // Organize by_prefix dry-run & apply
    r = s.mutate("POST", "/api/captures/organize", R"({"mode":"by_prefix","include_subfolders":false,"dry_run":true})");
    CHECK(r.status == 200);
    json oj = json::parse(r.body);
    CHECK(oj["dry_run"] == true && oj["total"] == 2 && oj["folder_counts"]["bai1"] == 2);

    r = s.mutate("POST", "/api/captures/organize", R"({"mode":"by_prefix","include_subfolders":false,"dry_run":false})");
    CHECK(r.status == 200);
    oj = json::parse(r.body);
    CHECK(oj["dry_run"] == false && oj["total"] == 2);
    CHECK(fs::exists(ext_dir / "bai1" / "bai1_cau1.png") && fs::exists(ext_dir / "bai1" / "bai1_cau2.gif"));

    // Organize by_kind & by_date dry-runs
    r = s.mutate("POST", "/api/captures/organize", R"({"mode":"by_kind","include_subfolders":true,"dry_run":true})");
    CHECK(r.status == 200 && json::parse(r.body)["total"] == 4);
    r = s.mutate("POST", "/api/captures/organize", R"({"mode":"by_date","include_subfolders":true,"dry_run":true})");
    CHECK(r.status == 200 && json::parse(r.body)["total"] == 4);

    // GET /api/captures returns folders + files
    r = s.get("/api/captures");
    CHECK(r.status == 200);
    json cj = json::parse(r.body);
    CHECK(cj["is_default"] == false && cj["folders"].size() == 2 && cj["files"].size() == 4);

    // Recycle a subfolder (moves to Recycle Bin)
    r = s.mutate("DELETE", "/api/captures/folders?name=Chuong2");
    CHECK(r.status == 200 && !fs::exists(ext_dir / "Chuong2"));

    // Runtime workspace override must beat FX_CAPTURES env var when active, and fall back when cleared
    {
        wchar_t prev_fx[32768];
        const DWORD had_fx = GetEnvironmentVariableW(L"FX_CAPTURES", prev_fx, 32768);
        SetEnvironmentVariableW(L"FX_CAPTURES", def_dir.c_str());
        fx::capture::set_override_captures_dir(ext_dir);
        CHECK(fs::canonical(fx::capture::captures_dir()) == fs::canonical(ext_dir));
        fx::capture::set_override_captures_dir({});
        CHECK(fs::canonical(fx::capture::captures_dir()) == fs::canonical(def_dir));
        if (had_fx > 0 && had_fx < 32768) SetEnvironmentVariableW(L"FX_CAPTURES", prev_fx);
        else SetEnvironmentVariableW(L"FX_CAPTURES", nullptr);
    }

    // Reset default & remove recent
    r = s.mutate("POST", "/api/workspace/select", R"({"default":true})");
    CHECK(r.status == 200 && json::parse(r.body)["is_default"] == true);
    r = s.mutate("POST", "/api/workspace/remove", json({{"path", ext_dir.string()}}).dump());
    CHECK(r.status == 200 && json::parse(r.body)["recent"].empty());
}

void shared_settings_reconcile() {
    TempDir dir("shared-settings");
    wchar_t prev[32768];
    const DWORD had = GetEnvironmentVariableW(L"FXMATION_HOME", prev, 32768);
    const fs::path home = dir.path / "fxhome";
    SetEnvironmentVariableW(L"FXMATION_HOME", home.c_str());

    const fs::path plugin_cfg = dir.path / "plugin" / "config" / "fx-settings.json";
    fs::create_directories(plugin_cfg.parent_path());
    write_bytes(plugin_cfg, R"({"setup":{"angle_unit":"Radian"}})");

    // 1) Plugin file exists, shared does not -> reconcile seeds shared backup
    fx::reconcile_settings(plugin_cfg);
    const fs::path shared = home / "fx-settings.json";
    CHECK(fs::exists(shared));
    CHECK(read_bytes(shared).find("Radian") != std::string::npos);

    // 2) Simulate plugin update wiping plugin_cfg -> reconcile restores from shared
    fs::remove(plugin_cfg);
    CHECK(!fs::exists(plugin_cfg));
    fx::reconcile_settings(plugin_cfg);
    CHECK(fs::exists(plugin_cfg));
    CHECK(read_bytes(plugin_cfg).find("Radian") != std::string::npos);

    if (had > 0 && had < 32768) SetEnvironmentVariableW(L"FXMATION_HOME", prev);
    else SetEnvironmentVariableW(L"FXMATION_HOME", nullptr);
}

}  // namespace

int main() {
    // A private calculator lock: never wait for (or block) a real fxMation-mcp or dashboard.
    fx::set_lock_names_for_test(L"-test-dashboard-api-" + std::to_wstring(GetCurrentProcessId()));
    fx::set_lock_owner("dashboard");
    const bool live = fx::find_emulator_window() != nullptr;
    if (!live) std::printf("test_dashboard_api: Emulator closed, live parts skipped\n");

    engine_tool_allowed();
    {
        Engine e(kPlugin);
        engine_keys(e);
        engine_refuses(e);
        engine_status(e, live);
        if (!live) engine_no_emulator(e);
        engine_subscribe(e, live);
        engine_lock_version_unknown(e);
    }
    engine_shutdown();
    app_lcd_stream_tabs();

    capture_kinds();
    capture_paths();
    capture_recycle();
    capture_recycle_decision();
    capture_recycle_no_bin();
    capture_range();
    library_routes();
    settings_validate();
    settings_patch_keeps_order();
    settings_refuses();
    settings_patch_formats();
    settings_payload();
    settings_routes();

    agents_claude_args();
    agents_mcp_config();
    agents_parse_claude();
    agents_validation();
    agents_run_events();
    agents_stdin();
    agents_child_env();
    agents_shutdown();
    agents_detect();
    agents_routes();
    agents_routes_live_cancel();
    html_csp_header();
    workspace_and_folders_api();
    shared_settings_reconcile();
    return test_result("test_dashboard_api");
}
