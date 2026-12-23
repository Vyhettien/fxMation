// Pure C++20 stdio & CLI end-to-end test for fxMation-mcp.exe and fxMation-capture.exe.
// Part A (always runs, no emulator required): CLI flags (--version, --check, bad flag) and real
// Win32-pipe JSON-RPC 2.0 protocol checks (framing, >1 MB guard, modern 2026-07-28 _meta era,
// legacy initialize era, clean EOF exit).
// Part B (runs when fx-580VN X Emulator is open; skips cleanly when closed): live stdio E2E
// pressing AC 1 + 2 =, verifying LCD ASCII against fixture, snapshot, GIF recording, and CLI snap.
#ifndef NOMINMAX  // MSVC builds already define it on the command line
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

#include "common/lcd.h"
#include "nlohmann/json.hpp"
#include "tests/check.h"

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

std::wstring get_env_w(const wchar_t* name) {
    const DWORD n = GetEnvironmentVariableW(name, nullptr, 0);
    if (n == 0) return {};
    std::wstring buf(n - 1, L'\0');
    GetEnvironmentVariableW(name, buf.data(), n);
    return buf;
}

std::wstring quote_arg(const std::wstring& arg) {
    if (!arg.empty() && arg.find_first_of(L" \t\n\v\"") == std::wstring::npos) return arg;
    std::wstring out = L"\"";
    size_t bs = 0;
    for (wchar_t ch : arg) {
        if (ch == L'\\') {
            ++bs;
        } else if (ch == L'"') {
            out.append(bs * 2 + 1, L'\\');
            out.push_back(L'"');
            bs = 0;
        } else {
            out.append(bs, L'\\');
            out.push_back(ch);
            bs = 0;
        }
    }
    out.append(bs * 2, L'\\');
    out.push_back(L'"');
    return out;
}

std::wstring build_cmdline(const std::vector<std::wstring>& args) {
    std::wstring cmd;
    for (size_t i = 0; i < args.size(); ++i) {
        if (i > 0) cmd.push_back(L' ');
        cmd += quote_arg(args[i]);
    }
    return cmd;
}

fs::path find_bin_dir() {
    std::error_code ec;
    const std::wstring env = get_env_w(L"FXMATION_BIN_DIR");
    if (!env.empty() && fs::exists(fs::path(env) / L"fxMation-mcp.exe", ec)) return fs::path(env);
    for (const fs::path& cand : {fs::path(L"..\\..\\..\\bin"), fs::path(L"..\\..\\bin"), fs::path(L"build")}) {
        if (fs::exists(cand / L"fxMation-mcp.exe", ec)) return fs::weakly_canonical(cand, ec);
    }
    return {};
}

struct CmdResult {
    int code = -1;
    std::string out;
};

CmdResult run_capture(const std::vector<std::wstring>& args) {
    CmdResult res;
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE r = nullptr, w = nullptr;
    if (!CreatePipe(&r, &w, &sa, 0)) return res;
    SetHandleInformation(r, HANDLE_FLAG_INHERIT, 0);

    HANDLE nul = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = w;
    si.hStdError = nul != INVALID_HANDLE_VALUE ? nul : w;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

    std::wstring cmd = build_cmdline(args);
    PROCESS_INFORMATION pi{};
    const BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &si, &pi);
    CloseHandle(w);
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    if (!ok) {
        CloseHandle(r);
        return res;
    }

    char buf[512];
    DWORD got = 0;
    while (ReadFile(r, buf, sizeof(buf), &got, nullptr) && got > 0) res.out.append(buf, got);
    WaitForSingleObject(pi.hProcess, 15000);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    res.code = static_cast<int>(code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CloseHandle(r);
    return res;
}

class StdioClient {
public:
    explicit StdioClient(const fs::path& exe) {
        SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
        HANDLE in_r = nullptr, in_w = nullptr, out_r = nullptr, out_w = nullptr;
        if (!CreatePipe(&in_r, &in_w, &sa, 0)) return;
        if (!CreatePipe(&out_r, &out_w, &sa, 0)) {
            CloseHandle(in_r);
            CloseHandle(in_w);
            return;
        }
        SetHandleInformation(in_w, HANDLE_FLAG_INHERIT, 0);
        SetHandleInformation(out_r, HANDLE_FLAG_INHERIT, 0);
        HANDLE nul = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);

        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = in_r;
        si.hStdOutput = out_w;
        si.hStdError = nul != INVALID_HANDLE_VALUE ? nul : GetStdHandle(STD_ERROR_HANDLE);

        std::wstring cmd = quote_arg(exe.wstring());
        PROCESS_INFORMATION pi{};
        const BOOL ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &si, &pi);
        CloseHandle(in_r);
        CloseHandle(out_w);
        if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
        if (!ok) {
            CloseHandle(in_w);
            CloseHandle(out_r);
            return;
        }
        CloseHandle(pi.hThread);
        proc_ = pi.hProcess;
        in_w_ = in_w;
        out_r_ = out_r;
    }

    ~StdioClient() {
        if (proc_) close_and_wait();
    }

    bool ok() const { return proc_ != nullptr; }

    bool write_raw(const std::string& data) {
        size_t off = 0;
        while (off < data.size()) {
            DWORD wrote = 0;
            const DWORD chunk = static_cast<DWORD>(std::min<size_t>(data.size() - off, 65536));
            if (!WriteFile(in_w_, data.data() + off, chunk, &wrote, nullptr) || wrote == 0) return false;
            off += wrote;
        }
        return true;
    }

    bool read_line(std::string& line) {
        line.clear();
        while (true) {
            const size_t nl = buf_.find('\n');
            if (nl != std::string::npos) {
                line = buf_.substr(0, nl);
                if (!line.empty() && line.back() == '\r') line.pop_back();
                buf_.erase(0, nl + 1);
                return true;
            }
            char tmp[4096];
            DWORD got = 0;
            if (!ReadFile(out_r_, tmp, sizeof(tmp), &got, nullptr) || got == 0) return false;
            buf_.append(tmp, got);
        }
    }

    json request(const std::string& method, json params = json::object(), bool with_meta = true) {
        const int id = next_id_++;
        if (with_meta) {
            params["_meta"] = {
                {"io.modelcontextprotocol/protocolVersion", "2026-07-28"},
                {"io.modelcontextprotocol/clientCapabilities", json::object()},
            };
        }
        const json msg = {{"jsonrpc", "2.0"}, {"id", id}, {"method", method}, {"params", params}};
        if (!write_raw(msg.dump() + "\n")) return json();
        std::string line;
        if (!read_line(line)) return json();
        return json::parse(line, nullptr, false);
    }

    json call_tool(const std::string& name, const json& args) {
        const json r = request("tools/call", {{"name", name}, {"arguments", args}}, true);
        return r.contains("result") ? r["result"] : json();
    }

    int close_and_wait() {
        if (in_w_) {
            CloseHandle(in_w_);
            in_w_ = nullptr;
        }
        int code = -1;
        if (proc_) {
            if (WaitForSingleObject(proc_, 10000) == WAIT_OBJECT_0) {
                DWORD ec = 1;
                GetExitCodeProcess(proc_, &ec);
                code = static_cast<int>(ec);
            } else {
                TerminateProcess(proc_, 1);
            }
            CloseHandle(proc_);
            proc_ = nullptr;
        }
        if (out_r_) {
            CloseHandle(out_r_);
            out_r_ = nullptr;
        }
        return code;
    }

private:
    HANDLE proc_ = nullptr;
    HANDLE in_w_ = nullptr;
    HANDLE out_r_ = nullptr;
    std::string buf_;
    int next_id_ = 1;
};

int err_code(const json& r) { return r.contains("error") ? r["error"].value("code", 0) : 0; }

void test_cli_and_protocol(const fs::path& mcp_exe) {
    // 1. CLI flags
    const CmdResult ver = run_capture({mcp_exe.wstring(), L"--version"});
    CHECK(ver.code == 0 && ver.out.find("fxMation-mcp 0.12.23") != std::string::npos);

    const CmdResult chk = run_capture({mcp_exe.wstring(), L"--check"});
    CHECK(chk.code == 0 && chk.out.find("fxMation-mcp.exe") != std::string::npos &&
          chk.out.find("Emulator installed") != std::string::npos);

    const CmdResult bad = run_capture({mcp_exe.wstring(), L"--no-such-flag"});
    CHECK(bad.code == 2);

    // 2. Modern 2026-07-28 stdio session over Win32 pipes
    {
        StdioClient c(mcp_exe);
        CHECK(c.ok());
        if (!c.ok()) return;

        // Framing errors & >1 MB line guard
        CHECK(c.write_raw("not valid json\n"));
        std::string line;
        CHECK(c.read_line(line));
        json r = json::parse(line, nullptr, false);
        CHECK(err_code(r) == -32700 && r["id"].is_null());

        CHECK(c.write_raw("[]\n"));
        CHECK(c.read_line(line));
        CHECK(err_code(json::parse(line, nullptr, false)) == -32600);

        // Oversized line (> 1 MB) returns -32600 without killing the server
        std::string huge(1050000, 'x');
        huge.push_back('\n');
        CHECK(c.write_raw(huge));
        CHECK(c.read_line(line));
        r = json::parse(line, nullptr, false);
        CHECK(err_code(r) == -32600 &&
              r["error"]["message"].get<std::string>().find("Request too large") != std::string::npos);

        // Missing _meta before initialize -> -32602
        CHECK(err_code(c.request("tools/list", json::object(), false)) == -32602);

        // server/discover, tools/list, resources/list, resources/read
        r = c.request("server/discover");
        CHECK(r.contains("result") && r["result"]["resultType"] == "complete" &&
              r["result"]["supportedVersions"][0] == "2026-07-28");

        r = c.request("tools/list");
        CHECK(r.contains("result") && r["result"]["tools"].size() == 10);

        // spec, keys and the plugin's src/guide/fxMation-*.md files (overview first).
        r = c.request("resources/list");
        CHECK(r.contains("result") && r["result"]["resources"].size() > 4 &&
              r["result"]["resources"][2]["uri"] == "fxmation://config" &&
              r["result"]["resources"][3]["uri"] == "fxmation://guide");

        r = c.request("resources/read", {{"uri", "fxmation://guide"}});
        CHECK(r.contains("result") && !r["result"]["contents"][0]["text"].get<std::string>().empty());

        r = c.request("resources/read", {{"uri", "fxmation://keys"}});
        CHECK(r.contains("result") && json::parse(r["result"]["contents"][0]["text"].get<std::string>()).size() == 50);

        r = c.request("resources/read", {{"uri", "fxmation://spec"}});
        CHECK(r.contains("result") && !r["result"]["contents"][0]["text"].get<std::string>().empty());

        // Unsupported protocol version -> -32022
        json bad_ver = {{"_meta", {{"io.modelcontextprotocol/protocolVersion", "1999-01-01"},
                                    {"io.modelcontextprotocol/clientCapabilities", json::object()}}}};
        CHECK(err_code(c.request("tools/list", bad_ver, false)) == -32022);

        // Unknown method & unknown tool
        CHECK(err_code(c.request("no/such/method")) == -32601);
        CHECK(err_code(c.request("tools/call", {{"name", "fx_nope"}, {"arguments", json::object()}})) == -32602);

        CHECK(c.close_and_wait() == 0);
    }

    // 3. Legacy initialize handshake over stdio
    {
        StdioClient c(mcp_exe);
        CHECK(c.ok());
        if (!c.ok()) return;

        json r = c.request("initialize",
                           {{"protocolVersion", "2025-06-18"},
                            {"capabilities", json::object()},
                            {"clientInfo", {{"name", "test_stdio_e2e"}, {"version", "1"}}}},
                           false);
        CHECK(r.contains("result") && r["result"]["protocolVersion"] == "2025-06-18");

        // Notification produces no reply; follow immediately with ping
        CHECK(c.write_raw("{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}\n"));
        r = c.request("ping", json::object(), false);
        CHECK(r.contains("result") && r["result"].is_object() && r["result"].empty());

        r = c.request("tools/list", json::object(), false);
        CHECK(r.contains("result") && r["result"]["tools"].size() == 10);

        CHECK(c.close_and_wait() == 0);
    }
}

void test_live_emulator(const fs::path& mcp_exe, const fs::path& cap_exe) {
    if (!FindWindowW(nullptr, L"fx-580VN X Emulator")) {
        std::printf("  (live stdio E2E skipped: emulator not open)\n");
        return;
    }

    wchar_t tmp_buf[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, tmp_buf);
    const fs::path tmp = fs::path(tmp_buf) / (L"fxMation-stdio-e2e-" + std::to_wstring(GetCurrentProcessId()));
    std::error_code ec;
    fs::create_directories(tmp, ec);
    SetEnvironmentVariableW(L"FX_CAPTURES", tmp.c_str());

    {
        StdioClient c(mcp_exe);
        CHECK(c.ok());
        if (c.ok()) {
            const json st = c.call_tool("fx_status", json::object());
            CHECK(!st.is_null() && st["structuredContent"]["connected"] == true);

            const json pr = c.call_tool("fx_press", {{"keys", {"AC", "1", "+", "2", "="}}, {"screen", false}});
            CHECK(!pr.is_null() && pr["isError"] == false);

            const json sc = c.call_tool("fx_screen", {{"scale", 1}, {"ascii", true}});
            CHECK(!sc.is_null() && sc["isError"] == false && sc["content"].size() == 2);
            const auto want_vram = read_file("tests/fixtures/vram_1plus2.bin");
            if (want_vram.size() == fx::kVramSize && !sc.is_null() && sc["content"].size() >= 2) {
                const std::string text = sc["content"][1]["text"].get<std::string>();
                const size_t nl = text.find('\n');
                const std::string dots = nl != std::string::npos ? text.substr(nl + 1) : std::string();
                CHECK(dots == fx::to_ascii(fx::decode_vram(want_vram.data()), false));
            }

            const json sn = c.call_tool("fx_snapshot", {{"scale", 1}, {"icons", false}});
            CHECK(!sn.is_null() && sn["isError"] == false);
            if (!sn.is_null() && sn["isError"] == false) {
                const std::string p = sn["structuredContent"]["path"].get<std::string>();
                CHECK(fs::exists(fs::path(std::u8string(reinterpret_cast<const char8_t*>(p.c_str()))), ec));
                const json sn2 = c.call_tool("fx_snapshot", {{"path", p}});
                CHECK(!sn2.is_null() && sn2["isError"] == true);
            }

            // Simultaneous LCD + device GIF recordings
            CHECK(c.call_tool("fx_record_device", {{"action", "start"}, {"path", "e2e-dev"}, {"formats", {"gif"}}})["isError"] == false);
            CHECK(c.call_tool("fx_record", {{"action", "start"}, {"path", "e2e-lcd"}, {"formats", {"gif"}}})["isError"] == false);
            CHECK(c.call_tool("fx_press", {{"keys", {"AC", "1", "+", "2", "="}}, {"screen", false}})["isError"] == false);
            std::this_thread::sleep_for(std::chrono::milliseconds(150));
            CHECK(c.call_tool("fx_record_device", {{"action", "stop"}})["isError"] == false);
            CHECK(c.call_tool("fx_record", {{"action", "stop"}})["isError"] == false);
            CHECK(fs::exists(tmp / L"e2e-dev.gif", ec) && fs::exists(tmp / L"e2e-lcd.gif", ec));

            CHECK(c.close_and_wait() == 0);
        }
    }

    if (fs::exists(cap_exe, ec)) {
        const CmdResult cli = run_capture({cap_exe.wstring(), L"snapshot", L"--out", L"cli-snap", L"--scale", L"1", L"--no-icons"});
        CHECK(cli.code == 0 && fs::exists(tmp / L"cli-snap.png", ec));
    }

    SetEnvironmentVariableW(L"FX_CAPTURES", nullptr);
    fs::remove_all(tmp, ec);
}

}  // namespace

int main() {
    const fs::path bin_dir = find_bin_dir();
    CHECK(!bin_dir.empty());
    if (bin_dir.empty()) {
        std::fprintf(stderr, "could not locate fxMation-mcp.exe (set FXMATION_BIN_DIR)\n");
        return test_result("test_stdio_e2e");
    }
    const fs::path mcp_exe = bin_dir / L"fxMation-mcp.exe";
    const fs::path cap_exe = bin_dir / L"fxMation-capture.exe";
    test_cli_and_protocol(mcp_exe);
    test_live_emulator(mcp_exe, cap_exe);
    return test_result("test_stdio_e2e");
}
