// Unit tests: MCP protocol handling (both eras) and the fx_* tools on a fake backend.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <fstream>
#include <functional>

#include <string>
#include <vector>

#include "common/lcd.h"
#include "mcp/config.h"
#include "mcp/server.h"
#include "mcp/tools.h"
#include "tests/check.h"

using fx::json;

// Backend that never touches a real emulator: records key presses, serves the fixture VRAM.
class FakeBackend : public fx::Backend {
public:
    std::vector<std::string> pressed;
    std::vector<uint8_t> vram = read_file("tests/fixtures/vram_1plus2.bin");
    bool resets = false;
    // A real reset blanks the LCD at once and keeps it blank for ~3 s; this many VRAM reads after
    // reset() come back blank (0: the ON press had no effect, the old screen stays).
    int blank_reads_after_reset = 2;
    int blank_left = 0;

    std::string name() const override { return "fake"; }
    fx::Status status() override {
        fx::Status s;
        s.connected = true; s.backend = "fake"; s.pid = 42; s.cpu_state = 2; s.mailbox = 1; s.idle = true;
        return s;
    }
    fx::PressResult press(const fx::KeyDef& key, int) override {
        pressed.push_back(key.name);
        return {true, 1};
    }
    bool wait_idle(int) override { return true; }
    std::vector<uint8_t> read_memory(uint32_t addr, uint32_t n) override {
        if (addr == fx::kVramAddr && n == fx::kVramSize) {
            if (blank_left > 0) {
                --blank_left;
                return std::vector<uint8_t>(n, 0);
            }
            return vram;
        }
        return std::vector<uint8_t>(n, 0xAB);
    }
    bool reset(int) override {
        resets = true;
        blank_left = blank_reads_after_reset;
        return true;
    }
};

static json meta() {
    return {{"io.modelcontextprotocol/protocolVersion", "2026-07-28"},
            {"io.modelcontextprotocol/clientCapabilities", json::object()}};
}

static json req(int id, const std::string& method, json params = json::object(), bool with_meta = true) {
    if (with_meta) params["_meta"] = meta();
    return {{"jsonrpc", "2.0"}, {"id", id}, {"method", method}, {"params", params}};
}

static json send(fx::McpServer& s, const json& msg) {
    auto r = s.handle(msg.dump());
    CHECK(r.has_value());
    return r ? json::parse(*r) : json();
}

static int err_code(const json& r) { return r.contains("error") ? r["error"].value("code", 0) : 0; }

static void test_framing() {
    FakeBackend be; fx::FxTools tools(be); fx::McpServer s(tools);
    auto r = s.handle("this is not json");
    CHECK(r && err_code(json::parse(*r)) == -32700 && json::parse(*r)["id"].is_null());
    r = s.handle("[]");
    CHECK(r && err_code(json::parse(*r)) == -32600);
    r = s.handle(R"({"jsonrpc":2,"id":1,"method":"ping"})");
    CHECK(r && err_code(json::parse(*r)) == -32600);
    r = s.handle(R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":7}})");
    CHECK(r && json::parse(*r)["result"]["protocolVersion"] == "2025-11-25");
    CHECK(!s.handle("").has_value());
    CHECK(!s.handle("   \r").has_value());
    // notifications and responses produce nothing
    CHECK(!s.handle(R"({"jsonrpc":"2.0","method":"notifications/initialized"})").has_value());
    CHECK(!s.handle(R"({"jsonrpc":"2.0","method":"anything/else"})").has_value());
    CHECK(!s.handle(R"({"jsonrpc":"2.0","id":5,"result":{}})").has_value());
    // trailing CR (Windows line endings) is fine
    r = s.handle(req(1, "tools/list").dump() + "\r");
    CHECK(r && json::parse(*r).contains("result"));
}

static void test_modern_era() {
    FakeBackend be; fx::FxTools tools(be); fx::McpServer s(tools);
    json r = send(s, req(1, "tools/list", json::object(), false));
    CHECK(err_code(r) == -32602);  // no _meta and no initialize

    r = send(s, req(2, "tools/list"));
    CHECK(r["id"] == 2 && r["result"]["resultType"] == "complete");
    CHECK(r["result"]["tools"].size() == 10);
    // The key log title is the problem statement, verbatim: up to 2000 characters for both recorders.
    for (const json& t : r["result"]["tools"])
        if (t["name"] == "fx_record" || t["name"] == "fx_record_device")
            CHECK(t["inputSchema"]["properties"]["title"]["maxLength"] == 2000);

    json bad = req(3, "tools/list");
    bad["params"]["_meta"]["io.modelcontextprotocol/protocolVersion"] = "1900-01-01";
    r = send(s, bad);
    CHECK(err_code(r) == -32022);
    CHECK(r["error"]["data"]["requested"] == "1900-01-01");
    CHECK(r["error"]["data"]["supported"] == json::array({"2026-07-28"}));

    json nocaps = req(4, "tools/list");
    nocaps["params"]["_meta"].erase("io.modelcontextprotocol/clientCapabilities");
    CHECK(err_code(send(s, nocaps)) == -32602);

    r = send(s, req(5, "server/discover"));
    CHECK(r["result"]["resultType"] == "complete");
    CHECK(r["result"]["supportedVersions"][0] == "2026-07-28");
    CHECK(r["result"]["ttlMs"].is_number() && r["result"]["cacheScope"] == "public");
    CHECK(r["result"]["_meta"]["io.modelcontextprotocol/serverInfo"]["name"] == "fxMation-mcp");

    CHECK(err_code(send(s, req(6, "no/such/method"))) == -32601);
    CHECK(err_code(send(s, req(7, "tools/call", {{"name", "fx_nope"}}))) == -32602);
    CHECK(err_code(send(s, req(8, "resources/read", {{"uri", "fxmation://nope"}}))) == -32602);
    CHECK(!s.legacy());
}

static void test_legacy_era() {
    FakeBackend be; fx::FxTools tools(be); fx::McpServer s(tools);
    json r = send(s, req(1, "initialize",
                         {{"protocolVersion", "2025-06-18"}, {"capabilities", json::object()},
                          {"clientInfo", {{"name", "t"}, {"version", "1"}}}},
                         false));
    CHECK(r["result"]["protocolVersion"] == "2025-06-18");
    CHECK(r["result"]["serverInfo"]["name"] == "fxMation-mcp");
    CHECK(r["result"].contains("capabilities"));
    CHECK(s.legacy());
    r = send(s, req(2, "initialize", {{"protocolVersion", "2099-01-01"}}, false));
    CHECK(r["result"]["protocolVersion"] == "2025-11-25");  // unknown -> newest legacy
    r = send(s, req(3, "ping", json::object(), false));
    CHECK(r["result"].is_object() && r["result"].empty());
    r = send(s, req(4, "tools/list", json::object(), false));
    CHECK(r["result"]["tools"].size() == 10 && !r["result"].contains("resultType"));
}

static json call(fx::McpServer& s, const std::string& tool, json args) {
    return send(s, req(100, "tools/call", {{"name", tool}, {"arguments", args}}))["result"];
}

static void test_tools() {
    FakeBackend be; fx::FxTools tools(be); fx::McpServer s(tools);
    json r = call(s, "fx_press", {{"keys", {"AC", "1", "+", "2", "="}}});
    CHECK(r["isError"] == false);
    CHECK((be.pressed == std::vector<std::string>{"[AC]", "[1]", "[+]", "[2]", "[=]"}));
    bool has_image = false;
    for (auto& c : r["content"])
        if (c["type"] == "image" && c["mimeType"] == "image/png" && c["data"].get<std::string>().rfind("iVBOR", 0) == 0)
            has_image = true;
    CHECK(has_image);

    be.pressed.clear();
    r = call(s, "fx_press", {{"keys", {"1", "zzz", "2"}}});
    CHECK(r["isError"] == true && be.pressed.empty());  // nothing pressed when a name is wrong
    // A number is not a key name, even if it looks like one ("5" is valid, 5 is not).
    r = call(s, "fx_press", {{"keys", json::array({"1", 5})}});
    CHECK(r["isError"] == true && be.pressed.empty());
    CHECK(r["content"][0]["text"].get<std::string>().find("keys[1] must be a string") != std::string::npos);
    CHECK(call(s, "fx_press", {{"keys", json::array()}})["isError"] == true);
    CHECK(call(s, "fx_press", json::object())["isError"] == true);
    CHECK(call(s, "fx_press", {{"keys", {"1"}}, {"timeout_ms", 5}})["isError"] == true);
    r = call(s, "fx_press", {{"keys", {"sin"}}, {"screen", false}});
    CHECK(r["isError"] == false && r["content"].size() == 1);

    r = call(s, "fx_screen", {{"scale", 2}, {"ascii", true}});
    CHECK(r["isError"] == false && r["content"].size() == 2);
    CHECK(r["content"][1]["text"].get<std::string>().find('#') != std::string::npos);
    {
        // All 63 rows, also the blank ones (row numbers stay meaningful).
        const std::string t = r["content"][1]["text"].get<std::string>();
        const std::string dots = t.substr(t.find('\n') + 1);
        int rows = 0;
        bool widths_ok = true;
        for (size_t a = 0, b; (b = dots.find('\n', a)) != std::string::npos; a = b + 1, ++rows)
            widths_ok = widths_ok && b - a == size_t(fx::kLcdW);
        CHECK(rows == fx::kLcdH && widths_ok);
        // The fixture's dots end at row 60; rows 61-62 are blank and must still be there.
        const std::string blank_row = std::string(fx::kLcdW, '.') + "\n";
        CHECK(dots.size() >= 2 * blank_row.size() && dots.substr(dots.size() - 2 * blank_row.size()) == blank_row + blank_row);
    }
    CHECK(call(s, "fx_screen", {{"scale", 9}})["isError"] == true);

    r = call(s, "fx_read_memory", {{"address", "0xF800"}, {"length", 20}});
    CHECK(r["isError"] == false);
    CHECK(r["content"][0]["text"].get<std::string>().rfind("0F800: AB", 0) == 0);
    CHECK(call(s, "fx_read_memory", {{"address", 0x48E00}})["isError"] == false);
    CHECK(call(s, "fx_read_memory", {{"address", "48E00h"}, {"length", 1}})["isError"] == false);
    CHECK(call(s, "fx_read_memory", {{"address", 0x1000}})["isError"] == true);          // ROM window
    CHECK(call(s, "fx_read_memory", {{"address", 0xFFF0}, {"length", 32}})["isError"] == true);  // runs past 0xFFFF
    CHECK(call(s, "fx_read_memory", {{"address", 0xF800}, {"length", 300}})["isError"] == true);
    CHECK(call(s, "fx_read_memory", {{"address", "zz"}})["isError"] == true);
    CHECK(call(s, "fx_read_memory", {{"address", "-4294914048"}})["isError"] == true);  // would wrap to 0xD000
    CHECK(call(s, "fx_read_memory", {{"address", " 0xD000"}})["isError"] == true);
    // Too large, as a number or as a hex string: the same "out of range" message.
    auto mem_error = [&](json address) {
        const json res = call(s, "fx_read_memory", {{"address", address}});
        return res["isError"] == true ? res["content"][0]["text"].get<std::string>() : std::string("(no error)");
    };
    CHECK(mem_error(0x100000).find("out of range") != std::string::npos);
    CHECK(mem_error("0x100000").find("out of range") != std::string::npos);
    CHECK(mem_error("100000h").find("out of range") != std::string::npos);
    CHECK(mem_error("0xFFFFFFFFFFFFFFFFFFFF").find("out of range") != std::string::npos);
    CHECK(mem_error("0xZZ").find("must be a number") != std::string::npos);
    CHECK(mem_error("0xFFFFFFFFFFFFFFFFFFFFzz").find("must be a number") != std::string::npos);  // malformed first
    CHECK(mem_error("1e5").find("must be a number") != std::string::npos);
    CHECK(mem_error("0x0000000000000000D000").find("(no error)") == 0);  // leading zeros are fine

    r = call(s, "fx_status", json::object());
    CHECK(r["isError"] == false && r["structuredContent"]["idle"] == true);
    CHECK(call(s, "fx_wait_idle", json::object())["isError"] == false);
    CHECK(call(s, "fx_reset", json::object())["isError"] == false && be.resets);
    // ON pressed but the screen never went blank (the press had no effect yet): not "done".
    be.blank_reads_after_reset = 0;
    r = call(s, "fx_reset", {{"timeout_ms", 600}});
    CHECK(r["isError"] == true && r["content"][0]["text"].get<std::string>().find("did not restart") != std::string::npos);
    be.blank_reads_after_reset = 2;

    r = send(s, req(9, "resources/read", {{"uri", "fxmation://keys"}}))["result"];
    CHECK(json::parse(r["contents"][0]["text"].get<std::string>()).size() == 50);
    r = send(s, req(10, "resources/list"))["result"];
    CHECK(r["resources"].size() == 3);  // spec, keys, config (no guide folder)
}

static void test_ranges() {
    CHECK(fx::memory_range_allowed(0xD000, 256));
    CHECK(fx::memory_range_allowed(0xFF00, 256));
    CHECK(!fx::memory_range_allowed(0xFF01, 256));
    CHECK(!fx::memory_range_allowed(0xCFFF, 2));
    CHECK(fx::memory_range_allowed(0x4B700, 256));
    CHECK(!fx::memory_range_allowed(0x4B701, 256));
    CHECK(!fx::memory_range_allowed(0xD000, 0));
}

// fxmation://guide resources: the fxMation-*.md files of the guide folder, overview first.
static void test_guides() {
    FakeBackend be;
    fx::FxTools tools(be, fx::FxTools::default_reader(), "tests/fixtures/guide");
    fx::McpServer s(tools);
    json list = send(s, req(1, "resources/list"))["result"]["resources"];
    CHECK(list.size() == 7);  // spec, keys, config + 4 guides (notes.md and fxMation-x.txt are skipped)
    CHECK(list[3]["uri"] == "fxmation://guide" && list[3]["title"] == "Overview title");
    CHECK(list[4]["uri"] == "fxmation://guide/mode-table" && list[4]["title"] == "Table mode");
    CHECK(list[5]["uri"] == "fxmation://guide/setup" && list[5]["name"] == "fxMation-setup");
    // A non-ASCII file name is listed as UTF-8, not through the ANSI code page.
    CHECK(list[6]["uri"] == "fxmation://guide/\xE1\xBB\xA9ng-d\xE1\xBB\xA5ng" && list[6]["title"] == "Ghi ch\xC3\xBA");

    json r = send(s, req(2, "resources/read", {{"uri", "fxmation://guide"}}))["result"];
    CHECK(r["contents"][0]["text"] == "# Overview title\n\nOverview body.\n");
    CHECK(r["contents"][0]["mimeType"] == "text/markdown");
    r = send(s, req(3, "resources/read", {{"uri", "fxmation://guide/mode-table"}}))["result"];
    CHECK(r["contents"][0]["text"].get<std::string>().find("Table body.") != std::string::npos);
    CHECK(r["contents"][0]["text"].get<std::string>().rfind("# Table mode", 0) == 0);  // BOM removed

    // Only listed guides are readable: no other file, no path tricks.
    CHECK(err_code(send(s, req(4, "resources/read", {{"uri", "fxmation://guide/notes"}}))) == -32602);
    CHECK(err_code(send(s, req(5, "resources/read", {{"uri", "fxmation://guide/../notes"}}))) == -32602);
    CHECK(err_code(send(s, req(6, "resources/read", {{"uri", "fxmation://guide/x"}}))) == -32602);

    // Missing folder: no guide resources, and reading one is "not found".
    fx::FxTools none(be, fx::FxTools::default_reader(), "tests/fixtures/no-such-folder");
    fx::McpServer s2(none);
    CHECK(send(s2, req(7, "resources/list"))["result"]["resources"].size() == 3);  // spec, keys, config
    CHECK(err_code(send(s2, req(8, "resources/read", {{"uri", "fxmation://guide"}}))) == -32602);
}

// config/fx-settings.json: defaults, merging, every kind of error, %VAR% and relative captures_dir,
// and the fxmation://config resource.
static void test_config() {
    namespace fs = std::filesystem;
    const fs::path dir = "tests/fixtures/config";

    // Missing file: not an error, the defaults.
    fx::Config c = fx::load_config(dir / "no-such-file.json");
    CHECK(!c.found && c.error.empty() && c.captures_dir.empty());
    CHECK(c.settings == fx::default_settings());
    CHECK(c.settings["setup"]["angle_unit"] == "Degree" && c.settings["language"]["calculator_menu"] == "en");

    // Valid file: its values on top of the defaults; "$comment" and // comments are skipped.
    c = fx::load_config(dir / "ok.json");
    CHECK(c.found && c.error.empty());
    CHECK(c.settings["setup"]["angle_unit"] == "Radian" && c.settings["setup"]["number_format"] == "Fix 3");
    CHECK(c.settings["setup"]["complex"] == "r\xE2\x88\xA0\xCE\xB8");
    CHECK(c.settings["setup"]["input_output"] == "MathI/MathO");  // not in the file: default kept
    CHECK(c.settings["language"]["captions"] == "en" && c.settings["language"]["calculator_menu"] == "en");
    CHECK(c.settings["recall"]["clear_before"] == true && c.settings["recall"]["preset"]["A"] == 9.8 &&
          c.settings["recall"]["preset"]["z"] == -1);
    CHECK(!c.settings.contains("$comment"));
    // A relative captures_dir starts at the plugin folder, the parent of the file's folder.
    CHECK(c.captures_dir == fs::path("tests/fixtures/caps-out"));

    // %VAR% is expanded.
    SetEnvironmentVariableW(L"FXM_TEST_ROOT", L"C:\\fxm-root");
    c = fx::load_config(dir / "env.json");
    CHECK(c.error.empty() && c.captures_dir == fs::path(L"C:\\fxm-root\\shots"));
    SetEnvironmentVariableW(L"FXM_TEST_ROOT", nullptr);

    // Invalid files are ignored as a whole, with the reason.
    auto bad = [&](const char* name, const std::string& part) {
        const fx::Config b = fx::load_config(dir / name);
        CHECK(b.found && b.error.find(part) != std::string::npos);
        CHECK(b.settings == fx::default_settings() && b.captures_dir.empty());
        if (b.error.find(part) == std::string::npos) std::printf("  %s: %s\n", name, b.error.c_str());
    };
    bad("bad-json.json", "not valid JSON");
    bad("unknown-key.json", "unknown setting setup.angle");
    bad("bad-choice.json", "setup.angle_unit must be one of: Degree, Radian, Gradian");
    bad("bad-type.json", "setup.enforce must be true or false");
    bad("bad-variable.json", "recall.preset.G is not a calculator variable");
    bad("not-object.json", "the file must be an object");

    // The resource: file, found, error, settings and the folder files really go to.
    FakeBackend be;
    fx::FxTools tools(be, fx::FxTools::default_reader(), {}, fx::load_config(dir / "bad-choice.json"));
    fx::McpServer s(tools);
    json list = send(s, req(1, "resources/list"))["result"]["resources"];
    CHECK(list.size() == 3 && list[2]["uri"] == "fxmation://config" && list[2]["mimeType"] == "application/json");
    json r = send(s, req(2, "resources/read", {{"uri", "fxmation://config"}}))["result"];
    const json report = json::parse(r["contents"][0]["text"].get<std::string>());
    CHECK(report["found"] == true && report["error"].get<std::string>().find("setup.angle_unit") != std::string::npos);
    CHECK(report["settings"] == fx::default_settings());
    CHECK(report["captures_dir"].is_string() && !report["captures_dir"].get<std::string>().empty());
    CHECK(report["file"].get<std::string>().find("bad-choice.json") != std::string::npos);

    // config/fx-settings-default.json (the user's backup of the defaults) must hold exactly the built-in
    // defaults: every key, no other key, same values. Notes ($ keys) are left out before comparing.
    {
        const fs::path backup = "../plugins/fxMation/config/fx-settings-default.json";
        const fx::Config d = fx::load_config(backup);
        CHECK(d.found && d.error.empty() && d.settings == fx::default_settings());
        std::ifstream in(backup);
        json raw = json::parse(in, nullptr, false, true);
        std::function<void(json&)> strip = [&](json& j) {
            if (!j.is_object()) return;
            for (auto it = j.begin(); it != j.end();)
                if (it.key().rfind('$', 0) == 0) it = j.erase(it); else strip(*it++);
        };
        strip(raw);
        CHECK(raw == fx::default_settings());
        if (raw != fx::default_settings()) std::printf("  fxMation fx-settings-default.json differs: %s\n", raw.dump().c_str());
    }

    // Default-constructed tools: the defaults, no file.
    fx::FxTools plain(be);
    fx::McpServer s2(plain);
    r = send(s2, req(3, "resources/read", {{"uri", "fxmation://config"}}))["result"];
    const json def = json::parse(r["contents"][0]["text"].get<std::string>());
    CHECK(def["found"] == false && def["error"].is_null() && def["settings"] == fx::default_settings());
}

int main() {
    test_framing();
    test_guides();
    test_config();
    test_modern_era();
    test_legacy_era();
    test_tools();
    test_ranges();
    return test_result("test_jsonrpc");
}
