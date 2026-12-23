#ifndef NOMINMAX  // MSVC builds already define it on the command line
#define NOMINMAX
#endif
#include <windows.h>

#include "agents.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <ctime>
#include <deque>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <utility>

#include "app.h"
#include "auth.h"
#include "state.h"
#include "captures.h"
#include "engine.h"
#include "http.h"

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace fxd {

namespace {

// Agent output may hold invalid UTF-8 (a cut line, another code page): never let dump() throw on it.
std::string dump(const json& j, int indent = -1) { return j.dump(indent, ' ', false, json::error_handler_t::replace); }

std::string utf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(size_t(n > 0 ? n : 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring wide(std::string_view s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring out(size_t(n > 0 ? n : 0), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n);
    return out;
}

int64_t now_s() { return static_cast<int64_t>(std::time(nullptr)); }

std::string_view trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n'))
        s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) s.remove_suffix(1);
    return s;
}

// The string at j[key], or "" when it is missing or not a string (json::value would throw then).
std::string str(const json& j, const char* key) {
    const auto it = j.find(key);
    return it != j.end() && it->is_string() ? it->get<std::string>() : std::string();
}

// At most max_bytes bytes, cut at a code point boundary.
std::string cut_bytes(std::string_view s, size_t max_bytes) {
    if (s.size() <= max_bytes) return std::string(s);
    size_t n = max_bytes;
    while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) --n;
    return std::string(s.substr(0, n));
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

std::wstring env_w(const wchar_t* name) {
    const DWORD n = GetEnvironmentVariableW(name, nullptr, 0);
    if (n == 0) return {};
    std::wstring buf(n - 1, L'\0');
    GetEnvironmentVariableW(name, buf.data(), n);
    return buf;
}

std::wstring lower(std::wstring s) {
    if (!s.empty()) CharLowerBuffW(s.data(), DWORD(s.size()));
    return s;
}

// ---- Child processes ---------------------------------------------------------------------------

void close_handle(HANDLE& h) {
    if (h && h != INVALID_HANDLE_VALUE) CloseHandle(h);
    h = nullptr;
}

// A started child: its process, the kill-on-close Job holding it and everything it starts, our end
// of its stdin and of its stdout (stderr shares that pipe, so one reader drains both: no deadlock).
struct Spawned {
    HANDLE process = nullptr, job = nullptr, in_write = nullptr, out_read = nullptr;
};

// Starts `cmdline` with the custom environment, no window, in `cwd` (nullptr: ours). It starts
// suspended, joins a new Job with JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE, then resumes, so no grandchild
// can start outside the Job. Only the two pipe ends are inherited (PROC_THREAD_ATTRIBUTE_HANDLE_LIST).
// Throws std::runtime_error.
Spawned spawn_child(std::wstring cmdline, const wchar_t* cwd, const std::wstring& env) {
    Spawned s;
    HANDLE in_read = nullptr, out_write = nullptr;
    auto fail = [&](const std::string& what, DWORD err) {
        close_handle(in_read);
        close_handle(out_write);
        close_handle(s.in_write);
        close_handle(s.out_read);
        close_handle(s.job);
        throw std::runtime_error(what + " (error " + std::to_string(err) + ")");
    };
    s.job = CreateJobObjectW(nullptr, nullptr);
    if (!s.job) fail("cannot create a job object", GetLastError());
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!SetInformationJobObject(s.job, JobObjectExtendedLimitInformation, &limits, sizeof(limits)))
        fail("cannot set up the job object", GetLastError());

    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    if (!CreatePipe(&in_read, &s.in_write, &sa, 0) || !CreatePipe(&s.out_read, &out_write, &sa, 0))
        fail("cannot create pipes", GetLastError());
    // Our ends stay private.
    SetHandleInformation(s.in_write, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(s.out_read, HANDLE_FLAG_INHERIT, 0);

    SIZE_T attr_size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &attr_size);
    std::vector<unsigned char> attr_buf(attr_size);
    auto* attrs = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attr_buf.data());
    if (!InitializeProcThreadAttributeList(attrs, 1, 0, &attr_size)) fail("cannot set up the child", GetLastError());
    HANDLE inherit[2] = {in_read, out_write};
    if (!UpdateProcThreadAttribute(attrs, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherit, sizeof(inherit), nullptr,
                                   nullptr)) {
        const DWORD err = GetLastError();
        DeleteProcThreadAttributeList(attrs);
        fail("cannot set up the child", err);
    }
    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof(si);
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    si.StartupInfo.hStdInput = in_read;
    si.StartupInfo.hStdOutput = out_write;
    si.StartupInfo.hStdError = out_write;
    si.lpAttributeList = attrs;
    PROCESS_INFORMATION pi{};
    const DWORD flags = CREATE_SUSPENDED | CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT | EXTENDED_STARTUPINFO_PRESENT;
    // The first token of cmdline is a quoted absolute path (or cmd.exe for tests): nothing to search.
    const BOOL ok = CreateProcessW(nullptr, cmdline.data(), nullptr, nullptr, TRUE, flags,
                                   const_cast<wchar_t*>(env.c_str()), cwd, &si.StartupInfo, &pi);
    const DWORD err = GetLastError();
    DeleteProcThreadAttributeList(attrs);
    // The child holds its own copies now; ours would keep the pipes open forever.
    close_handle(in_read);
    close_handle(out_write);
    if (!ok) fail("cannot start the agent", err);
    if (!AssignProcessToJobObject(s.job, pi.hProcess)) {
        const DWORD aerr = GetLastError();
        TerminateProcess(pi.hProcess, 1);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        fail("cannot put the agent in a job object", aerr);
    }
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    s.process = pi.hProcess;
    return s;
}

// The outcome of a short command: whether it started, whether it was killed at the time limit, its exit
// code and its output (stdout + stderr).
struct Captured {
    bool started = false, timed_out = false;
    DWORD code = 1;
    std::string out;
};

// Runs a short command (`--version`, `auth status`): the whole process tree is killed when it takes
// longer than timeout_ms.
Captured run_capture_full(const std::wstring& cmdline, DWORD timeout_ms) {
    Captured c;
    Spawned s;
    try {
        s = spawn_child(cmdline, nullptr, child_environment());
    } catch (const std::runtime_error&) {
        return c;
    }
    c.started = true;
    close_handle(s.in_write);  // no input: the child sees end of file
    const ULONGLONG deadline = GetTickCount64() + timeout_ms;
    for (;;) {
        DWORD avail = 0;
        const bool open = PeekNamedPipe(s.out_read, nullptr, 0, nullptr, &avail, nullptr) != 0;
        if (avail > 0) {
            std::string buf(std::min<DWORD>(avail, 65536), '\0');
            DWORD got = 0;
            if (ReadFile(s.out_read, buf.data(), DWORD(buf.size()), &got, nullptr)) c.out.append(buf.data(), got);
            if (c.out.size() > (1u << 20)) break;  // these outputs are short
            continue;
        }
        if (!open) break;  // every writer is gone
        if (GetTickCount64() >= deadline) {
            c.timed_out = true;
            break;
        }
        Sleep(20);
    }
    if (c.timed_out) TerminateJobObject(s.job, 1);
    if (!c.timed_out) {
        // Only the time left: a child that closed its output but does not exit must not double the limit.
        const ULONGLONG now = GetTickCount64();
        const DWORD left = now >= deadline ? 0 : DWORD(deadline - now);
        if (WaitForSingleObject(s.process, left) == WAIT_OBJECT_0) GetExitCodeProcess(s.process, &c.code);
        else {
            c.timed_out = true;
            TerminateJobObject(s.job, 1);
        }
    }
    close_handle(s.out_read);
    close_handle(s.process);
    close_handle(s.job);  // kills anything left
    return c;
}

// SearchPathW for name.exe, then name.cmd: the absolute file, or empty.
fs::path find_on_path(const wchar_t* name) {
    for (const wchar_t* ext : {L".exe", L".cmd"}) {
        std::wstring buf(MAX_PATH, L'\0');
        for (;;) {
            const DWORD n = SearchPathW(nullptr, name, ext, DWORD(buf.size()), buf.data(), nullptr);
            if (n == 0) break;
            if (n < buf.size()) return fs::path(buf.substr(0, n));
            buf.resize(n + 1);
        }
    }
    return {};
}

AgentInfo detect_one(const char* name, const wchar_t* wname) {
    AgentInfo a;
    a.name = name;
    const fs::path exe = find_on_path(wname);
    if (exe.empty()) {
        a.reason = std::string(name) + " is not on PATH";
        return a;
    }
    a.exe = utf8(exe.wstring());
    std::optional<std::string> out;
    try {
        out = run_capture(command_line(exe, {L"--version"}), 5000);
    } catch (const std::invalid_argument&) {  // a .cmd path cmd.exe cannot run safely
    }
    if (out) {
        std::string_view v = trim(*out);
        v = v.substr(0, v.find_first_of("\r\n"));
        a.version = cut_bytes(trim(v), 120);
    }
    if (a.version.empty()) a.reason = std::string("`") + name + " --version` failed or took over 5 s";
    return a;
}

// ---- Stream parsing ----------------------------------------------------------------------------

constexpr char kMcpPrefix[] = "mcp__fxMation__";
constexpr size_t kSummaryBytes = 160, kErrorLineBytes = 500;

// Short tool arguments for the page: "[AC] [1] [+]" for a keys list, else compact JSON.
std::string summarize(const json& input) {
    if (!input.is_object() || input.empty()) return {};
    const auto keys = input.find("keys");
    if (keys != input.end() && keys->is_array()) {
        std::string s;
        for (const json& k : *keys) {
            if (!s.empty()) s += ' ';
            s += "[" + (k.is_string() ? k.get<std::string>() : dump(k)) + "]";
        }
        return s.size() > kSummaryBytes ? cut_bytes(s, kSummaryBytes - 3) + "..." : s;
    }
    const std::string s = dump(input);
    return s.size() > kSummaryBytes ? cut_bytes(s, kSummaryBytes - 3) + "..." : s;
}

}  // namespace

std::optional<std::string> run_capture(const std::wstring& cmdline, unsigned long timeout_ms) {
    Captured c = run_capture_full(cmdline, DWORD(timeout_ms));
    if (!c.started || c.timed_out || c.code != 0) return std::nullopt;
    return std::move(c.out);
}

SignInState parse_claude_auth_status(std::string_view output) {
    SignInState s;
    // stderr shares the pipe, so a warning line may come before or after the JSON object: try the whole
    // output, then the span from the first '{' to the last '}'.
    json j = json::parse(trim(output), nullptr, false);
    if (!j.is_object()) {
        const size_t open = output.find('{'), close = output.rfind('}');
        j = open != std::string_view::npos && close != std::string_view::npos && close > open
                ? json::parse(output.substr(open, close - open + 1), nullptr, false)
                : json();
    }
    if (j.is_object()) {
        const auto in = j.find("loggedIn");
        if (in == j.end() || !in->is_boolean()) return s;
        s.signed_in = in->get<bool>();
        // The method only ("claude.ai", "console", ...): no account, e-mail or organization.
        if (*s.signed_in) s.method = cut_bytes(str(j, "authMethod"), 64);
        return s;
    }
    // Plain text (--json ignored): only the unmistakable signed-out wording counts; anything else is unknown.
    std::string text(output);
    for (char& c : text) c = char(std::tolower(static_cast<unsigned char>(c)));
    for (const char* phrase : {"not logged in", "not signed in", "logged out", "signed out", "not authenticated",
                               "no active login"})
        if (text.find(phrase) != std::string::npos) s.signed_in = false;
    return s;
}

SignInState parse_agy_auth_status(unsigned long exit_code, std::string_view output) {
    SignInState s;
    if (exit_code == 1) {
        s.signed_in = false;
        return s;
    }
    if (exit_code != 0) return s;
    s.signed_in = true;
    // "Signed in as <email> (Google OAuth)." -> keep the method inside the last (...) only.
    const std::string_view first = trim(output.substr(0, output.find_first_of("\r\n")));
    const size_t open = first.rfind('('), close = first.rfind(')');
    if (open != std::string_view::npos && close != std::string_view::npos && close > open + 1) {
        s.method = cut_bytes(trim(first.substr(open + 1, close - open - 1)), 64);
    }
    return s;
}

std::vector<ModelInfo> parse_agy_models(std::string_view output) {
    std::vector<ModelInfo> out;
    size_t pos = 0;
    while (pos < output.size()) {
        size_t end = output.find('\n', pos);
        if (end == std::string_view::npos) end = output.size();
        const std::string_view line = trim(output.substr(pos, end - pos));
        pos = end + 1;
        const size_t tab = line.find('\t');
        if (tab == std::string_view::npos) continue;
        const std::string id(trim(line.substr(0, tab)));
        const std::string label(trim(line.substr(tab + 1)));
        if (!id.empty() && valid_model(id)) out.push_back({id, label.empty() ? id : label});
    }
    return out;
}

// ---- Pure helpers ------------------------------------------------------------------------------

size_t utf8_length(std::string_view s) {
    size_t n = 0;
    for (char c : s) n += (static_cast<unsigned char>(c) & 0xC0) != 0x80;
    return n;
}

std::string utf8_truncate(std::string_view s, size_t max_chars) {
    size_t chars = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) {
            if (chars == max_chars) return std::string(s.substr(0, i));
            ++chars;
        }
    }
    return std::string(s);
}

namespace {
bool alnum(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'); }
bool hex(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
}  // namespace

// Both values follow a flag on claude's command line, and claude's --resume takes an optional value:
// a value that could read as a flag ("--dangerously-...", "-p") must never pass. So the model starts
// with a letter or digit, and the resume id is a canonical UUID.
bool valid_model(std::string_view s) {
    if (s.empty()) return true;
    if (s.size() > 64 || !alnum(s[0])) return false;
    for (char c : s)
        if (!alnum(c) && c != '.' && c != '_' && c != '-') return false;
    return true;
}

bool valid_resume(std::string_view s) {
    if (s.empty()) return true;
    if (s.size() != 36) return false;
    for (size_t i = 0; i < s.size(); ++i) {
        const bool dash = i == 8 || i == 13 || i == 18 || i == 23;
        if (dash ? s[i] != '-' : !hex(s[i])) return false;
    }
    return true;
}

namespace {
// Variables a Claude Code session (CLI or desktop app) sets for its own children. The agent's claude
// must not bind to the session that launched the dashboard (run as nested, share its session id,
// talk to its messaging socket, or switch to SDK tool naming), so they are dropped: exact names and
// name prefixes, upper-case (names are compared without case, as Windows does). User configuration
// such as CLAUDE_CODE_USE_*, CLAUDE_CODE_GIT_BASH_PATH, ANTHROPIC_* and PATH is kept.
struct SessionEnvVar {
    const wchar_t* name;
    bool prefix;  // every variable whose name starts with `name`
};
constexpr SessionEnvVar kSessionEnv[] = {
    {L"CLAUDECODE", false},          {L"CLAUDE_CODE_ENTRYPOINT", false},  {L"CLAUDE_CODE_SSE_PORT", false},
    {L"CLAUDE_CODE_SESSION_ID", false}, {L"CLAUDE_CODE_MESSAGING_", true}, {L"CLAUDE_AGENT_SDK_", true},
};

bool dropped_from_child(const std::wstring& upper_name) {
    for (const SessionEnvVar& v : kSessionEnv)
        if (v.prefix ? upper_name.rfind(v.name, 0) == 0 : upper_name == v.name) return true;
    return false;
}
}  // namespace

std::wstring child_environment() {
    std::wstring out;
    if (wchar_t* block = GetEnvironmentStringsW()) {
        for (const wchar_t* p = block; *p;) {
            const std::wstring entry = p;
            p += entry.size() + 1;
            // "=C:=C:\dir" entries start with '=': the name ends at the next one.
            std::wstring name = entry.substr(0, entry.find(L'=', 1));
            CharUpperBuffW(name.data(), DWORD(name.size()));
            if (dropped_from_child(name)) continue;
            out += entry;
            out.push_back(L'\0');
        }
        FreeEnvironmentStringsW(block);
    }
    if (out.empty()) out.push_back(L'\0');
    out.push_back(L'\0');
    return out;
}

std::wstring command_line(const fs::path& exe, const std::vector<std::wstring>& args) {
    const std::wstring ext = lower(exe.extension().wstring());
    if (ext == L".cmd" || ext == L".bat") {
        // cmd.exe /s strips the outer quotes and runs the rest as typed: every part is quoted, so
        // & | < > ^ ( ) are plain text; % ! " and line breaks would still act, so they are refused.
        auto checked = [](const std::wstring& s) {
            if (s.find_first_of(L"\"%!\r\n") != std::wstring::npos)
                throw std::invalid_argument("an argument cmd.exe cannot pass safely");
            return L"\"" + s + L"\"";
        };
        std::wstring comspec = env_w(L"ComSpec");
        if (comspec.empty()) {
            wchar_t sys[MAX_PATH];
            const UINT n = GetSystemDirectoryW(sys, MAX_PATH);
            comspec = std::wstring(sys, n) + L"\\cmd.exe";
        }
        std::wstring line = quote_arg(comspec) + L" /d /s /c \"" + checked(exe.wstring());
        for (const auto& a : args) line += L" " + checked(a);
        return line + L"\"";
    }
    std::wstring line = quote_arg(exe.wstring());
    for (const auto& a : args) line += L" " + quote_arg(a);
    return line;
}

namespace {

constexpr DWORD kSignInProbeMs = 10000;
constexpr char kClaudeLoginHint[] = "claude auth login";
constexpr char kAgyLoginHint[] = "agy login";

// Detection cache and the sign-in probe, guarded by one mutex (one detection at a time; the others wait
// for its result).
std::mutex g_detect_mutex;
std::vector<AgentInfo> g_detect_cache;
std::chrono::steady_clock::time_point g_detect_when;
SignInProbe g_sign_in_probe;  // tests only; empty = the real one

// `claude auth status --json` with its own 10 s limit. It exits non-zero when signed out, so the output
// is read whatever the exit code; a start failure, a timeout or output without "loggedIn" is unknown.
SignInState real_claude_sign_in(const std::string& exe) {
    if (exe.empty()) return {};
    Captured c;
    try {
        c = run_capture_full(command_line(fs::path(wide(exe)), {L"auth", L"status", L"--json"}), kSignInProbeMs);
    } catch (const std::invalid_argument&) {  // a .cmd path cmd.exe cannot run safely
        return {};
    }
    if (!c.started || c.timed_out) return {};
    return parse_claude_auth_status(c.out);
}

SignInState real_agy_sign_in(const std::string& exe) {
    if (exe.empty()) return {};
    Captured c;
    try {
        c = run_capture_full(command_line(fs::path(wide(exe)), {L"login", L"--status"}), kSignInProbeMs);
    } catch (const std::invalid_argument&) {
        return {};
    }
    if (!c.started || c.timed_out) return {};
    return parse_agy_auth_status(c.code, c.out);
}

std::vector<ModelInfo> real_agy_models(const std::string& exe) {
    if (exe.empty()) return {};
    Captured c;
    try {
        c = run_capture_full(command_line(fs::path(wide(exe)), {L"models"}), kSignInProbeMs);
    } catch (const std::invalid_argument&) {
        return {};
    }
    if (!c.started || c.timed_out) return {};
    return parse_agy_models(c.out);
}

}  // namespace

void set_sign_in_probe_for_test(SignInProbe probe) {
    std::lock_guard<std::mutex> lock(g_detect_mutex);
    g_sign_in_probe = std::move(probe);
    g_detect_cache.clear();
}

namespace {

constexpr int64_t kAgyModelsCacheTtlS = 24 * 3600;

fs::path agy_models_cache_path() {
    const fs::path st = state_path();
    return st.empty() ? fs::path() : st.parent_path() / L"dashboard_agy_models.json";
}

std::vector<ModelInfo> cached_agy_models(const std::string& exe, const std::string& version, bool force_refresh) {
    const fs::path cache_file = agy_models_cache_path();
    const int64_t now_epoch = static_cast<int64_t>(std::time(nullptr));
    if (!force_refresh && !cache_file.empty()) {
        std::ifstream in(cache_file, std::ios::binary);
        if (in) {
            const json saved = json::parse(in, nullptr, false);
            if (saved.is_object() && saved.value("version", std::string{}) == version &&
                now_epoch - saved.value("saved_at", int64_t(0)) < kAgyModelsCacheTtlS &&
                saved.contains("models") && saved["models"].is_array()) {
                std::vector<ModelInfo> out;
                for (const json& m : saved["models"]) {
                    if (!m.is_object()) continue;
                    const std::string id = m.value("id", std::string{});
                    const std::string label = m.value("label", std::string{});
                    if (!id.empty() && valid_model(id)) out.push_back({id, label.empty() ? id : label});
                }
                if (!out.empty()) return out;
            }
        }
    }
    auto models = real_agy_models(exe);
    if (!models.empty() && !cache_file.empty()) {
        std::error_code ec;
        fs::create_directories(cache_file.parent_path(), ec);
        json arr = json::array();
        for (const auto& m : models) arr.push_back({{"id", m.id}, {"label", m.label}});
        const json doc = {{"version", version}, {"saved_at", now_epoch}, {"models", std::move(arr)}};
        std::ofstream out(cache_file, std::ios::binary | std::ios::trunc);
        if (out) out << doc.dump(2);
    }
    return models;
}

}  // namespace

void warm_agent_cache() {
    std::thread([] {
        try {
            detect_agents(false);
        } catch (...) {
        }
    }).detach();
}

std::vector<AgentInfo> detect_agents(bool refresh) {
    SignInProbe injected_probe;
    {
        std::lock_guard<std::mutex> lock(g_detect_mutex);
        const auto now = std::chrono::steady_clock::now();
        if (!refresh && !g_detect_cache.empty() && now - g_detect_when < std::chrono::minutes(5)) return g_detect_cache;
        injected_probe = g_sign_in_probe;
    }

    // Probe claude and agy concurrently so the slowest CLI sets total latency instead of their sum.
    AgentInfo claude;
    AgentInfo agy;
    std::thread t_claude([&] {
        claude = detect_one("claude", L"claude");
        claude.available = !claude.version.empty();
        claude.login_hint = kClaudeLoginHint;
        claude.models = {{"sonnet", "Claude Sonnet"}, {"opus", "Claude Opus"}, {"haiku", "Claude Haiku"}};
        SignInState sign_in;
        if (injected_probe) sign_in = injected_probe(claude.exe);
        else if (claude.available) sign_in = real_claude_sign_in(claude.exe);
        claude.signed_in = sign_in.signed_in;
        claude.auth_method = sign_in.method;
    });
    std::thread t_agy([&] {
        agy = detect_one("agy", L"agy");
        agy.available = !agy.version.empty();
        agy.login_hint = kAgyLoginHint;
        if (!injected_probe && agy.available) {
            SignInState agy_sign;
            std::vector<ModelInfo> models;
            std::thread t_sign([&] { agy_sign = real_agy_sign_in(agy.exe); });
            std::thread t_models([&] { models = cached_agy_models(agy.exe, agy.version, refresh); });
            t_sign.join();
            t_models.join();
            agy.signed_in = agy_sign.signed_in;
            agy.auth_method = agy_sign.method;
            agy.models = std::move(models);
        }
    });
    t_claude.join();
    t_agy.join();

    std::lock_guard<std::mutex> lock(g_detect_mutex);
    g_detect_cache = {claude, agy};
    g_detect_when = std::chrono::steady_clock::now();
    return g_detect_cache;
}

std::vector<std::wstring> claude_args(const std::wstring& mcp_config, const std::string& model, const std::string& resume,
                                      const std::string& effort) {
    std::vector<std::wstring> a = {L"-p",          L"--output-format", L"stream-json", L"--verbose",
                                   L"--strict-mcp-config", L"--mcp-config", mcp_config, L"--allowedTools"};
    // The fxMation tools by name, from the list the page uses too: a wildcard would also admit
    // fx_read_memory.
    for (std::string_view tool : kAllowedTools) a.push_back(wide(kMcpPrefix) + wide(tool));
    for (const wchar_t* t : {L"Read", L"Glob", L"Grep"}) a.push_back(t);
    // Deny beats allow: a user's own permissions.allow rules (Bash(...), WebFetch, ...) must not widen
    // what the agent may do here.
    a.push_back(L"--disallowedTools");
    for (const wchar_t* t : kDeniedTools) a.push_back(t);
    // Print mode cannot ask; dontAsk denies whatever the lists do not allow, even when the user's
    // default mode is "auto" (a classifier that may approve other tools).
    a.push_back(L"--permission-mode");
    a.push_back(L"dontAsk");
    if (!model.empty()) {
        a.push_back(L"--model");
        a.push_back(wide(model));
    }
    if (!effort.empty() && effort != "xhigh") {
        a.push_back(L"--effort");
        a.push_back(wide(effort));
    }
    if (!resume.empty()) {
        a.push_back(L"--resume");
        a.push_back(wide(resume));
    }
    return a;
}

std::vector<std::wstring> agy_args(const std::wstring& prompt, const std::wstring& workdir, const std::string& model,
                                   const std::string& resume, const std::string& effort) {
    // Headless agy checks exact target strings like mcp "fxmation_fxMation/fx_record": list every
    // allowed fxMation tool explicitly (never fx_read_memory) in a session-only --settings JSON.
    json allow = json::array();
    for (std::string_view tool : kAllowedTools) {
        allow.push_back("mcp(fxmation_fxMation/" + std::string(tool) + ")");
        allow.push_back("mcp(fxMation/" + std::string(tool) + ")");
    }
    const std::wstring settings = wide(dump({{"permissions", {{"allow", std::move(allow)}}}}));
    std::vector<std::wstring> a = {L"-p",
                                   prompt,
                                   L"--output-format",
                                   L"stream-json",
                                   L"--mode",
                                   L"auto",
                                   L"--settings",
                                   settings};
    if (!model.empty()) {
        a.push_back(L"--model");
        a.push_back(wide(model));
    }
    if (!effort.empty()) {
        a.push_back(L"--effort");
        a.push_back(wide(effort));
    }
    if (!resume.empty()) {
        a.push_back(L"--conversation");
        a.push_back(wide(resume));
    }
    if (!workdir.empty()) {
        a.push_back(L"--add-dir");
        a.push_back(workdir);
    }
    return a;
}

std::string mcp_config_json(const fs::path& mcp_exe) {
    const std::string exe = utf8(fs::absolute(mcp_exe).lexically_normal().wstring());
    json server = {{"command", exe}, {"args", json::array()}};
    json servers = json::object();
    servers["fxMation"] = std::move(server);
    json j = json::object();
    j["mcpServers"] = std::move(servers);
    return dump(j);
}

std::vector<json> parse_claude_line(std::string_view raw) {
    std::vector<json> out;
    const std::string_view line = trim(raw);
    if (line.empty()) return out;
    const json j = json::parse(line, nullptr, false);
    if (j.is_discarded()) {
        // stderr shares the pipe: a warning or a crash message. Shown as it is.
        out.push_back({{"type", "error"}, {"text", cut_bytes(line, kErrorLineBytes)}});
        return out;
    }
    if (!j.is_object()) return out;
    const std::string type = str(j, "type");
    if (type == "assistant") {
        const auto msg = j.find("message");
        if (msg == j.end() || !msg->is_object()) return out;
        const auto content = msg->find("content");
        if (content == msg->end() || !content->is_array()) return out;
        for (const json& c : *content) {
            if (!c.is_object()) continue;
            const std::string ctype = str(c, "type");
            if (ctype == "text") {
                const std::string text = str(c, "text");
                if (!text.empty()) out.push_back({{"type", "text"}, {"text", text}});
            } else if (ctype == "tool_use") {
                std::string name = str(c, "name");
                if (name.rfind(kMcpPrefix, 0) == 0) name.erase(0, sizeof(kMcpPrefix) - 1);
                const auto input = c.find("input");
                out.push_back({{"type", "tool"}, {"name", name}, {"summary", input == c.end() ? "" : summarize(*input)}});
            }
        }
    } else if (type == "result") {
        const auto err = j.find("is_error");
        const std::string subtype = str(j, "subtype");
        const bool is_error = err != j.end() && err->is_boolean() ? err->get<bool>() : subtype != "success";
        const std::string text = str(j, "result");
        if (is_error)
            out.push_back({{"type", "error"}, {"text", text.empty() ? "the run failed (" + subtype + ")" : text}});
        json r = {{"type", "result"}, {"text", text}, {"conversation_id", str(j, "session_id")}, {"is_error", is_error}};
        const auto cost = j.find("total_cost_usd");
        if (cost != j.end() && cost->is_number()) r["cost"] = cost->get<double>();
        out.push_back(std::move(r));
    }
    return out;
}

std::vector<json> parse_agy_line(std::string_view raw) {
    std::vector<json> out;
    const std::string_view line = trim(raw);
    if (line.empty()) return out;
    const json j = json::parse(line, nullptr, false);
    if (j.is_discarded() || !j.is_object()) {
        out.push_back({{"type", "text"}, {"text", std::string(line)}});
        return out;
    }
    const std::string ev = str(j, "event");
    if (ev == "init") {
        const std::string conv = str(j, "conversation_id");
        if (!conv.empty()) out.push_back({{"type", "session"}, {"conversation_id", conv}});
        return out;
    }
    if (ev == "step_update") {
        const auto su = j.find("step_update");
        if (su == j.end() || !su->is_object()) return out;
        const std::string delta = str(*su, "text_delta");
        if (!delta.empty()) {
            out.push_back({{"type", "text"}, {"text", delta}, {"delta", true}});
            return out;
        }
        std::string tool = str(*su, "tool_name");
        if (tool.empty()) tool = str(*su, "name");
        const std::string step_type = str(*su, "step_type");
        if (!tool.empty()) {
            if (tool.rfind(kMcpPrefix, 0) == 0) tool.erase(0, sizeof(kMcpPrefix) - 1);
            out.push_back({{"type", "tool"}, {"name", tool}, {"summary", step_type}});
        } else if (!step_type.empty() && step_type != "user_input" && step_type != "agent_response") {
            out.push_back({{"type", "tool"}, {"name", step_type}, {"summary", ""}});
        }
        return out;
    }
    if (ev == "result") {
        const auto res = j.find("result");
        if (res == j.end() || !res->is_object()) return out;
        const std::string status = str(*res, "status");
        const bool is_error = status == "ERROR" || status == "FAILED" || status == "error" || status == "failed";
        const std::string text = str(*res, "response");
        if (is_error)
            out.push_back({{"type", "error"}, {"text", text.empty() ? "the run failed (" + status + ")" : text}});
        out.push_back({{"type", "result"},
                       {"text", text},
                       {"conversation_id", str(*res, "conversation_id")},
                       {"is_error", is_error}});
        return out;
    }
    return out;
}

// ---- RunManager --------------------------------------------------------------------------------

namespace {
constexpr size_t kMaxStoredEvents = 20000;  // replay buffer per run; live events always go out
constexpr size_t kMaxLineBytes = 16u << 20; // one stream-json line (tool results carry images)
constexpr DWORD kDrainMs = 2000;            // after the agent exits, how long its output may still come
}  // namespace

struct RunManager::Run {
    std::string id, agent, model, prompt;
    int64_t started = 0;
    std::chrono::steady_clock::time_point started_at = std::chrono::steady_clock::now();
    std::string status = "running";
    std::vector<std::pair<std::string, std::string>> events;  // stored for replay
    bool events_capped = false;
    std::map<int, Sink> subs;
    std::string result_text, last_text, conversation_id;
    std::optional<double> cost;
    bool result_seen = false, result_error = false;
    bool cancelled = false;
    fs::path config;
    // Guarded by m_: cancel() uses the job; the run thread closes it in finish().
    HANDLE job = nullptr;
    // The run thread's own.
    HANDLE process = nullptr, in_write = nullptr, out_read = nullptr;
};

RunManager::RunManager(fs::path history_file, fs::path workdir, fs::path mcp_exe, std::wstring agent_command_override)
    : history_file_(std::move(history_file)),
      mcp_exe_(std::move(mcp_exe)),
      workdir_(std::move(workdir)),
      override_(std::move(agent_command_override)) {
    std::ifstream f(history_file_, std::ios::binary);
    if (f) {
        const std::string text{std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
        const json j = json::parse(text, nullptr, false);
        if (j.is_array()) {
            for (const json& e : j)
                if (e.is_object() && history_.size() < kHistoryMax) history_.push_back(e);
        } else {
            std::fprintf(stderr, "fxMation-dashboard: the AI history file is not valid; starting a new one\n");
        }
    }
    // A config left by a dashboard that crashed during a run (normal ends delete theirs).
    std::error_code ec;
    const auto old = fs::file_time_type::clock::now() - std::chrono::hours(24);
    for (fs::directory_iterator it(fs::temp_directory_path(ec), ec), end; !ec && it != end; it.increment(ec)) {
        const std::wstring name = it->path().filename().wstring();
        std::error_code e2;
        if (name.rfind(L"fxmation-mcp-", 0) == 0 && it->path().extension() == L".json" &&
            fs::last_write_time(it->path(), e2) < old && !e2)
            fs::remove(it->path(), e2);
    }
}

RunManager::~RunManager() { shutdown(); }

fs::path RunManager::workdir() const {
    std::lock_guard<std::mutex> lock(m_);
    return workdir_;
}

void RunManager::set_workdir(fs::path dir) {
    std::lock_guard<std::mutex> lock(m_);
    workdir_ = std::move(dir);
}

std::string RunManager::start(const std::string& agent, const std::string& prompt, const std::string& model,
                              const std::string& resume, const std::string& effort) {
    if (agent != "claude" && agent != "agy") throw ApiError(400, "agent must be claude or agy");
    const size_t len = utf8_length(prompt);
    if (len < 1 || len > kMaxPromptChars) throw ApiError(400, "the prompt must have 1 to 32000 characters");
    if (!valid_model(model))
        throw ApiError(400, "model: up to 64 letters, digits, '.', '_' or '-', starting with a letter or digit");
    if (!valid_resume(resume)) throw ApiError(400, "conversation_id must be a conversation UUID");
    if (!effort.empty() && effort != "low" && effort != "medium" && effort != "high" && effort != "xhigh")
        throw ApiError(400, "effort must be low, medium, high, or xhigh");
    const size_t agent_idx = agent == "agy" ? 1 : 0;
    fs::path agent_exe;
    bool probe_injected = false;
    {
        std::lock_guard<std::mutex> lock(g_detect_mutex);
        probe_injected = static_cast<bool>(g_sign_in_probe);
    }
    // A test command override skips detection, unless a test injected a sign-in probe to be honoured.
    if (override_.empty() || probe_injected) {
        const auto agents = detect_agents();
        const AgentInfo& info = agents[agent_idx];
        if (override_.empty() && !info.available)
            throw ApiError(400, agent + " is not available: " + info.reason);
        if (info.signed_in == false) {
            const std::string hint = info.login_hint.empty() ? (agent + " login") : info.login_hint;
            throw ApiError(409, agent + " is signed out: run `" + hint + "` in a terminal, then rescan");
        }
    }
    if (override_.empty()) {
        const auto agents = detect_agents();
        agent_exe = fs::path(wide(agents[agent_idx].exe));
        if (agent == "claude") {
            std::error_code ec;
            if (!fs::is_regular_file(mcp_exe_, ec))
                throw ApiError(500, "fxMation-mcp.exe is missing: " + utf8(mcp_exe_.wstring()));
        }
    }

    std::thread previous;
    {
        std::lock_guard<std::mutex> lock(m_);
        if (stopped_) throw ApiError(503, "the server is stopping");
        if (active_) throw ApiError(409, "an AI run is already going; cancel it or wait for it to end");
        active_ = true;  // reserved: a second start() now gets 409
        previous = std::move(thread_);
    }
    if (previous.joinable()) previous.join();  // it has already ended (active_ was false)

    // From here on every failure must give the slot back (active_) and release what was created.
    auto run = std::make_shared<Run>();
    Spawned child;
    bool registered = false;
    auto release_all = [&] {
        if (registered) {
            std::lock_guard<std::mutex> lock(m_);
            runs_.erase(run->id);
            order_.erase(std::remove(order_.begin(), order_.end(), run->id), order_.end());
            running_id_.clear();
        }
        if (child.job) TerminateJobObject(child.job, 1);
        close_handle(child.job);
        close_handle(child.process);
        close_handle(child.in_write);
        close_handle(child.out_read);
        if (!run->config.empty()) {
            std::error_code rec;
            fs::remove(run->config, rec);
        }
        std::lock_guard<std::mutex> lock(m_);
        active_ = false;
    };
    try {
        run->id = auth::new_token().substr(0, 16);
        run->agent = agent;
        run->model = model;
        run->prompt = prompt;
        run->started = now_s();
        const fs::path wd = workdir();
        std::error_code ec;
        fs::create_directories(wd, ec);
        if (!fs::is_directory(wd)) throw std::runtime_error("cannot create the working folder " + utf8(wd.wstring()));
        if (agent == "claude" || !override_.empty()) {
            std::error_code tec;
            const fs::path tmp = fs::temp_directory_path(tec);
            if (tec) throw std::runtime_error("no temp folder: " + tec.message());
            run->config = tmp / ("fxmation-mcp-" + run->id + ".json");
            std::ofstream cfg(run->config, std::ios::binary | std::ios::trunc);
            cfg << mcp_config_json(mcp_exe_);
            if (!cfg) throw std::runtime_error("cannot write the MCP config");
        }
        std::wstring cmd;
        if (override_.empty()) {
            if (agent == "agy")
                cmd = command_line(agent_exe, agy_args(wide(prompt), wd.wstring(), model, resume, effort));
            else
                cmd = command_line(agent_exe, claude_args(run->config.wstring(), model, resume, effort));
        } else {
            cmd = override_;
            const std::wstring quoted = L"\"" + run->config.wstring() + L"\"";
            for (size_t p = cmd.find(L"{config}"); p != std::wstring::npos; p = cmd.find(L"{config}", p + quoted.size()))
                cmd.replace(p, 8, quoted);
        }
        child = spawn_child(cmd, wd.c_str(), child_environment());
        run->job = child.job;
        run->process = child.process;
        run->in_write = child.in_write;
        run->out_read = child.out_read;

        std::lock_guard<std::mutex> lock(m_);
        runs_[run->id] = run;
        order_.push_back(run->id);
        running_id_ = run->id;
        registered = true;
        if (stopped_) {  // shutdown() came while it started: it ends at once
            run->cancelled = true;
            TerminateJobObject(run->job, 1);
        }
        thread_ = std::thread(&RunManager::run_thread, this, run);
    } catch (const std::exception& e) {
        // registered is true only if the thread could not start; m_ is not held here (the guard unwound).
        release_all();
        throw ApiError(500, "could not start " + agent + ": " + e.what());
    }
    return run->id;
}

void RunManager::run_thread(std::shared_ptr<Run> run) {
    // The prompt goes in on its own thread for claude (agy takes -p <prompt>, so close stdin at once).
    std::thread writer([run] {
        if (run->agent != "agy") {
            const char* p = run->prompt.data();
            size_t left = run->prompt.size();
            while (left > 0) {
                DWORD wrote = 0;
                if (!WriteFile(run->in_write, p, DWORD(std::min<size_t>(left, 1u << 16)), &wrote, nullptr)) break;
                p += wrote;
                left -= wrote;
            }
        }
        close_handle(run->in_write);  // end of input
    });

    HANDLE reader_done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    std::thread reader([this, run, reader_done] {
        std::string pending;
        bool skipping = false;  // inside a line over kMaxLineBytes
        auto handle_line = [&](std::string_view line) {
            const auto events = run->agent == "agy" ? parse_agy_line(line) : parse_claude_line(line);
            if (events.empty()) return;
            std::lock_guard<std::mutex> lock(m_);
            for (const json& e : events) {
                const std::string type = e.value("type", "");
                if (type == "session") {
                    if (const std::string c = e.value("conversation_id", ""); !c.empty()) run->conversation_id = c;
                    continue;
                }
                if (type == "text") {
                    if (e.value("delta", false)) run->last_text += e.value("text", "");
                    else run->last_text = e.value("text", "");
                }
                if (type == "result") {
                    run->result_seen = true;
                    run->result_error = e.value("is_error", false);
                    run->result_text = e.value("text", "");
                    if (const std::string c = e.value("conversation_id", ""); !c.empty()) run->conversation_id = c;
                    if (e.contains("cost")) run->cost = e["cost"].get<double>();
                }
                publish_locked(*run, type, dump(e));
            }
        };
        std::string buf(65536, '\0');
        for (;;) {
            DWORD got = 0;
            if (!ReadFile(run->out_read, buf.data(), DWORD(buf.size()), &got, nullptr) || got == 0) break;
            size_t start = 0;
            for (size_t i = 0; i < got; ++i) {
                if (buf[i] != '\n') continue;
                if (!skipping) {
                    pending.append(buf, start, i - start);
                    handle_line(pending);
                }
                pending.clear();
                skipping = false;
                start = i + 1;
            }
            if (!skipping) pending.append(buf, start, got - start);
            if (pending.size() > kMaxLineBytes) {
                pending.clear();
                skipping = true;
                std::lock_guard<std::mutex> lock(m_);
                publish_locked(*run, "error", dump({{"type", "error"}, {"text", "a line from the agent was too long and was skipped"}}));
            }
        }
        if (!skipping && !pending.empty()) handle_line(pending);
        SetEvent(reader_done);
    });

    WaitForSingleObject(run->process, INFINITE);
    // Output still in the pipe comes first; a grandchild that kept the pipe open is killed after a
    // short wait, so its end of the pipe closes.
    if (WaitForSingleObject(reader_done, kDrainMs) != WAIT_OBJECT_0) {
        std::lock_guard<std::mutex> lock(m_);
        TerminateJobObject(run->job, 1);
    }
    reader.join();
    {
        // Nothing of the run may outlive it (an MCP server the agent left behind, a stuck writer).
        std::lock_guard<std::mutex> lock(m_);
        TerminateJobObject(run->job, 1);
    }
    writer.join();
    CloseHandle(reader_done);
    DWORD code = 1;
    GetExitCodeProcess(run->process, &code);
    close_handle(run->process);
    close_handle(run->out_read);
    finish(run, code);
}

void RunManager::finish(const std::shared_ptr<Run>& run, unsigned long exit_code) {
    std::error_code ec;
    fs::remove(run->config, ec);

    std::lock_guard<std::mutex> lock(m_);
    close_handle(run->job);
    if (run->cancelled) run->status = "cancelled";
    else if (run->result_seen && !run->result_error) run->status = "done";
    else run->status = "error";
    if (run->status == "error" && !run->result_seen)
        publish_locked(*run, "error", dump({{"type", "error"},
                                            {"text", "the agent exited (code " + std::to_string(exit_code) +
                                                         ") without a result"}}));
    publish_locked(*run, "end", dump(json::object({{"status", run->status}})));
    run->subs.clear();  // they have their "end"

    const std::string& final_text = run->result_seen ? run->result_text : run->last_text;
    json entry = {{"id", run->id},
                  {"agent", run->agent},
                  {"model", run->model},
                  {"prompt", utf8_truncate(run->prompt, kHistoryPromptChars)},
                  {"started", run->started},
                  {"ended", now_s()},
                  {"duration_ms", std::chrono::duration_cast<std::chrono::milliseconds>(
                                      std::chrono::steady_clock::now() - run->started_at)
                                      .count()},
                  {"status", run->status},
                  {"text", utf8_truncate(final_text, kHistoryTextChars)},
                  {"text_full", cut_bytes(final_text, kHistoryFullBytes)},
                  {"conversation_id", run->conversation_id},
                  {"cost", run->cost ? json(*run->cost) : json(nullptr)}};
    history_.insert(history_.begin(), std::move(entry));
    while (history_.size() > kHistoryMax) history_.erase(history_.end() - 1);
    write_history_locked(history_);

    while (order_.size() > kHistoryMax) {
        runs_.erase(order_.front());
        order_.erase(order_.begin());
    }
    running_id_.clear();
    active_ = false;  // last: start() may now join this thread
}

void RunManager::publish_locked(Run& run, const std::string& event, const std::string& data) {
    if (run.events.size() < kMaxStoredEvents || event == "end") {
        run.events.emplace_back(event, data);
    } else if (!run.events_capped) {
        run.events_capped = true;
        run.events.emplace_back("error", dump({{"type", "error"}, {"text", "too many events: a late viewer misses the rest"}}));
    }
    for (auto it = run.subs.begin(); it != run.subs.end();) {
        if (it->second(event, data)) ++it;
        else it = run.subs.erase(it);
    }
}

bool RunManager::write_history_locked(const json& history) {
    try {
        if (history_file_.has_parent_path()) fs::create_directories(history_file_.parent_path());
        fs::path tmp = history_file_;
        tmp += L".tmp" + std::to_wstring(GetCurrentProcessId());
        {
            std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
            f << dump(history, 2) << "\n";
            if (!f) throw std::runtime_error("cannot write");
        }
        if (!MoveFileExW(tmp.c_str(), history_file_.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            std::error_code ec;
            fs::remove(tmp, ec);
            throw std::runtime_error("cannot replace (error " + std::to_string(GetLastError()) + ")");
        }
    } catch (const std::exception& e) {
        // The run is over either way; the history in memory stays right.
        std::fprintf(stderr, "fxMation-dashboard: AI history not saved: %s\n", e.what());
        return false;
    }
    return true;
}

bool RunManager::cancel(const std::string& id) {
    std::lock_guard<std::mutex> lock(m_);
    const auto it = runs_.find(id);
    if (it == runs_.end()) throw ApiError(404, "no such AI run");
    Run& run = *it->second;
    if (run.status != "running" || !run.job || run.cancelled) return false;
    run.cancelled = true;
    TerminateJobObject(run.job, 1);  // the agent, its MCP server and anything else it started
    return true;
}

int RunManager::subscribe(const std::string& id, Sink sink) {
    std::lock_guard<std::mutex> lock(m_);
    if (stopped_) throw ApiError(503, "the server is stopping");
    const auto it = runs_.find(id);
    if (it == runs_.end()) throw ApiError(404, "no such AI run");
    Run& run = *it->second;
    const int sub = next_sub_++;
    for (const auto& [event, data] : run.events)
        if (!sink(event, data)) return sub;
    if (run.status == "running") run.subs.emplace(sub, std::move(sink));
    return sub;
}

void RunManager::unsubscribe(const std::string& id, int sub) {
    std::lock_guard<std::mutex> lock(m_);
    const auto it = runs_.find(id);
    if (it != runs_.end()) it->second->subs.erase(sub);
}

json RunManager::history() const {
    std::lock_guard<std::mutex> lock(m_);
    return history_;
}

void RunManager::remove_history(const std::string& id) {
    std::lock_guard<std::mutex> lock(m_);
    if (id == running_id_) throw ApiError(409, "that AI run is still going; cancel it first");
    const auto it = std::find_if(history_.begin(), history_.end(), [&](const json& e) { return str(e, "id") == id; });
    if (it == history_.end()) throw ApiError(404, "no such AI run in the history");
    // Saved first: when the file cannot be written the entry stays, so the page never shows a delete
    // that comes back after a restart.
    json next = history_;
    next.erase(next.begin() + (it - history_.begin()));
    if (!write_history_locked(next)) throw ApiError(500, "the AI history file could not be written; nothing was deleted");
    history_ = std::move(next);
    runs_.erase(id);
    order_.erase(std::remove(order_.begin(), order_.end(), id), order_.end());
}

size_t RunManager::clear_history() {
    std::lock_guard<std::mutex> lock(m_);
    const size_t removed = history_.size();
    if (!write_history_locked(json::array()))
        throw ApiError(500, "the AI history file could not be written; nothing was deleted");
    history_ = json::array();
    for (auto it = runs_.begin(); it != runs_.end();) {
        if (it->first == running_id_) {
            ++it;
            continue;
        }
        order_.erase(std::remove(order_.begin(), order_.end(), it->first), order_.end());
        it = runs_.erase(it);
    }
    return removed;
}

json RunManager::history_entry(const std::string& id) const {
    std::lock_guard<std::mutex> lock(m_);
    for (const json& e : history_)
        if (str(e, "id") == id) return e;
    throw ApiError(404, "no such AI run in the history");
}

std::string RunManager::running() const {
    std::lock_guard<std::mutex> lock(m_);
    return running_id_;
}

void RunManager::shutdown() {
    std::thread last;
    {
        std::lock_guard<std::mutex> lock(m_);
        stopped_ = true;
        if (!running_id_.empty()) {
            Run& run = *runs_[running_id_];
            if (run.job && !run.cancelled) {
                run.cancelled = true;
                TerminateJobObject(run.job, 1);
            }
        }
        last = std::move(thread_);
    }
    if (last.joinable()) last.join();  // history written, streams ended
}

// ---- Routes ------------------------------------------------------------------------------------

namespace {

// Events waiting for one AI stream, in order (every text and tool event matters: nothing is
// coalesced). The manager only queues here, under its lock; the stream's own thread writes.
struct OrderedQueue {
    std::mutex m;
    std::condition_variable cv;
    std::deque<std::pair<std::string, std::string>> pending;
    bool dead = false;  // a write failed: the client is gone

    bool push(std::string_view event, std::string_view data) {
        std::lock_guard<std::mutex> lock(m);
        if (dead) return false;
        pending.emplace_back(std::string(event), std::string(data));
        cv.notify_one();
        return true;
    }
};

http::Response ai_events(RunManager& runs, const std::string& id, http::Connection& conn) {
    auto q = std::make_shared<OrderedQueue>();
    const int sub = runs.subscribe(id, [q](std::string_view ev, std::string_view data) { return q->push(ev, data); });
    if (conn.begin_sse()) {
        using Clock = std::chrono::steady_clock;
        auto last_write = Clock::now();
        bool ended = false;
        std::unique_lock<std::mutex> lock(q->m);
        while (!ended) {
            const bool ready = q->cv.wait_until(lock, last_write + std::chrono::milliseconds(kSseHeartbeatMs),
                                                [&] { return !q->pending.empty(); });
            auto batch = std::move(q->pending);
            q->pending.clear();
            lock.unlock();
            bool ok = ready || conn.sse_comment("keep-alive");
            for (const auto& [ev, data] : batch) {
                if (ok) ok = conn.sse(ev, data);
                if (ev == "end") ended = true;
            }
            last_write = Clock::now();
            lock.lock();
            if (!ok) {
                q->dead = true;
                break;
            }
        }
    }
    runs.unsubscribe(id, sub);
    return {};
}

json agents_json(const std::vector<AgentInfo>& agents) {
    json out = json::array();
    for (const AgentInfo& a : agents) {
        json models = json::array();
        for (const ModelInfo& m : a.models) models.push_back({{"id", m.id}, {"label", m.label}});
        out.push_back({{"name", a.name},
                       {"exe", a.exe},
                       {"version", a.version},
                       {"available", a.available},
                       {"reason", a.reason},
                       {"signed_in", a.signed_in ? json(*a.signed_in) : json(nullptr)},
                       {"auth_method", a.auth_method},
                       {"login_hint", a.login_hint},
                       {"models", std::move(models)}});
    }
    return out;
}

// An optional string field: absent or null is "", another type is 400.
std::string optional_string(const json& body, const char* key) {
    const auto it = body.find(key);
    if (it == body.end() || it->is_null()) return {};
    if (!it->is_string()) throw ApiError(400, std::string(key) + " must be a string");
    return it->get<std::string>();
}

// "/api/ai/<id>/<action>" -> id, when action matches.
std::optional<std::string> run_path(const std::string& path, std::string_view action) {
    constexpr std::string_view kBase = "/api/ai/";
    if (path.rfind(kBase, 0) != 0) return std::nullopt;
    const std::string rest = path.substr(kBase.size());
    const size_t slash = rest.find('/');
    if (slash == std::string::npos || slash == 0 || rest.substr(slash + 1) != action) return std::nullopt;
    return rest.substr(0, slash);
}

}  // namespace

void add_ai_routes(App& app, std::shared_ptr<RunManager> runs) {
    app.route("GET", "/api/agents", [runs](http::Request& req, http::Connection&) {
        const auto r = req.query.find("refresh");
        const std::string running = runs->running();
        return http::json_response(200, {{"agents", agents_json(detect_agents(r != req.query.end() && r->second == "1"))},
                                         {"running", running.empty() ? json(nullptr) : json(running)}});
    });
    // The list leaves out text_full (up to 200 KB per run); ?id= serves one run with it.
    app.route("GET", "/api/ai/history", [runs](http::Request& req, http::Connection&) {
        if (const auto it = req.query.find("id"); it != req.query.end())
            return http::json_response(200, {{"entry", runs->history_entry(it->second)}});
        json list = runs->history();
        for (json& e : list) e.erase("text_full");
        return http::json_response(200, {{"runs", std::move(list)}});
    });
    // Before the "/api/ai/*" prefix routes below, which would answer 404 to these paths.
    app.route("DELETE", "/api/ai/history", [runs](http::Request& req, http::Connection&) {
        const auto it = req.query.find("id");
        if (it == req.query.end() || it->second.empty()) throw ApiError(400, "id is required");
        runs->remove_history(it->second);
        return http::json_response(200, {{"ok", true}});
    });
    app.route("POST", "/api/ai/history/clear", [runs](http::Request&, http::Connection&) {
        return http::json_response(200, {{"ok", true}, {"removed", runs->clear_history()}});
    });
    app.route("POST", "/api/ai/upload", [runs](http::Request& req, http::Connection&) {
        constexpr uintmax_t kMaxUploadBytes = 20u << 20;  // 20 MB across chunks
        const auto name_it = req.query.find("name");
        if (name_it == req.query.end() || name_it->second.empty()) throw ApiError(400, "name is required");
        std::wstring safe_name;
        try {
            safe_name = checked_plain_name(name_it->second, 180);
        } catch (const RenameRefused& e) {
            throw ApiError(e.status, e.what());
        }
        const std::wstring ext = lower(fs::path(safe_name).extension().wstring());
        static const wchar_t* const kAllowedExt[] = {
            L".png", L".jpg", L".jpeg", L".webp", L".gif", L".bmp",
            L".pdf", L".docx", L".doc",
            L".txt", L".md", L".csv", L".json", L".tex", L".py", L".html", L".xml", L".log",
        };
        bool ok_ext = false;
        for (const wchar_t* e : kAllowedExt)
            if (ext == e) ok_ext = true;
        if (!ok_ext) throw ApiError(400, "unsupported file type");

        const auto id_it = req.query.find("id");
        const auto app_it = req.query.find("append");
        const bool append = app_it != req.query.end() && app_it->second == "1";
        std::string id;
        if (id_it != req.query.end() && !id_it->second.empty()) {
            id = id_it->second;
            if (id.size() != 16 || id.find_first_not_of("0123456789abcdef") != std::string::npos)
                throw ApiError(400, "invalid upload id");
        } else {
            if (append) throw ApiError(400, "id is required when append=1");
            id = auth::new_token().substr(0, 16);
        }

        const fs::path dir = runs->workdir() / L"_attachments";
        std::error_code ec;
        fs::create_directories(dir, ec);
        if (ec) throw ApiError(500, "cannot create attachments folder");
        const fs::path target = dir / (wide(id) + L"-" + safe_name);
        const uintmax_t existing = (append && fs::is_regular_file(target, ec)) ? fs::file_size(target, ec) : 0;
        if (existing + req.body.size() > kMaxUploadBytes) throw ApiError(413, "file exceeds 20 MB limit");
        std::ofstream out(target, std::ios::binary | (append ? std::ios::app : std::ios::trunc));
        if (!req.body.empty()) out.write(req.body.data(), std::streamsize(req.body.size()));
        if (!out) throw ApiError(500, "could not write attachment");
        const fs::path abs = fs::absolute(target, ec);
        return http::json_response(200, {{"ok", true},
                                         {"id", id},
                                         {"name", utf8(safe_name)},
                                         {"path", utf8((ec ? target : abs).lexically_normal().wstring())},
                                         {"bytes", existing + req.body.size()}});
    });
    app.route("POST", "/api/ai/run", [runs](http::Request& req, http::Connection&) {
        const json body = json::parse(req.body, nullptr, false);
        if (body.is_discarded() || !body.is_object()) throw ApiError(400, "the body must be a JSON object");
        const auto agent = body.find("agent"), prompt = body.find("prompt");
        if (agent == body.end() || !agent->is_string()) throw ApiError(400, "agent must be a string");
        if (prompt == body.end() || !prompt->is_string()) throw ApiError(400, "prompt must be a string");
        const std::string id = runs->start(agent->get<std::string>(), prompt->get<std::string>(),
                                           optional_string(body, "model"), optional_string(body, "conversation_id"),
                                           optional_string(body, "effort"));
        return http::json_response(200, {{"id", id}});
    });
    app.route("POST", "/api/ai/*", [runs](http::Request& req, http::Connection&) {
        const auto id = run_path(req.path, "cancel");
        if (!id) throw ApiError(404, "no such API");
        return http::json_response(200, {{"ok", runs->cancel(*id)}});
    });
    app.route("GET", "/api/ai/*", [runs](http::Request& req, http::Connection& c) {
        const auto id = run_path(req.path, "events");
        if (!id) throw ApiError(404, "no such API");
        return ai_events(*runs, *id, c);
    });
}

}  // namespace fxd
