#ifndef NOMINMAX  // MSVC builds already define it on the command line
#define NOMINMAX
#endif
#include <windows.h>
#include <shlobj.h>

#include "state.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <stdexcept>

#include <nlohmann/json.hpp>

#include "http.h"

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace fxd {

namespace {

std::wstring env_w(const wchar_t* name) {
    const DWORD n = GetEnvironmentVariableW(name, nullptr, 0);
    if (n == 0) return {};
    std::wstring buf(n - 1, L'\0');
    GetEnvironmentVariableW(name, buf.data(), n);
    return buf;
}

fs::path local_app_data() {
    PWSTR p = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &p))) {
        fs::path out = p;
        CoTaskMemFree(p);
        return out;
    }
    CoTaskMemFree(p);
    const std::wstring env = env_w(L"LOCALAPPDATA");
    if (env.empty()) throw std::runtime_error("cannot find the LocalAppData folder");
    return env;
}

bool pid_alive(uint32_t pid) {
    HANDLE h = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return false;
    const bool alive = WaitForSingleObject(h, 0) == WAIT_TIMEOUT;
    CloseHandle(h);
    return alive;
}

}  // namespace

fs::path state_path() {
    const std::wstring env = env_w(L"FX_DASHBOARD_STATE");
    // Absolute, so every process (the launcher and its detached server, which runs elsewhere) means one file.
    if (!env.empty()) return fs::absolute(fs::path(env)).lexically_normal();
    return local_app_data() / L"fxMation" / L"dashboard.json";
}

std::optional<ServerState> read_state(const fs::path& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return std::nullopt;
    const std::string text{std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
    const json j = json::parse(text, nullptr, false);
    if (!j.is_object()) return std::nullopt;
    const auto pid = j.find("pid"), port = j.find("port"), token = j.find("token"), started = j.find("started");
    if (pid == j.end() || !pid->is_number_unsigned() || port == j.end() || !port->is_number_unsigned() ||
        token == j.end() || !token->is_string())
        return std::nullopt;
    ServerState s;
    const uint64_t pid_v = pid->get<uint64_t>(), port_v = port->get<uint64_t>();
    if (pid_v == 0 || pid_v > 0xFFFFFFFFull || port_v == 0 || port_v > 65535) return std::nullopt;
    s.pid = static_cast<uint32_t>(pid_v);
    s.port = static_cast<uint16_t>(port_v);
    s.token = token->get<std::string>();
    if (s.token.size() != 64 || s.token.find_first_not_of("0123456789abcdef") != std::string::npos) return std::nullopt;
    if (started != j.end() && started->is_number_integer()) s.started = started->get<int64_t>();
    return s;
}

void write_state(const fs::path& path, const ServerState& s) {
    if (path.has_parent_path()) fs::create_directories(path.parent_path());
    const json j = {{"pid", s.pid}, {"port", s.port}, {"token", s.token}, {"started", s.started}};
    fs::path tmp = path;
    tmp += L".tmp" + std::to_wstring(GetCurrentProcessId());
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        f << j.dump(2) << "\n";
        if (!f) throw std::runtime_error("cannot write the state file");
    }
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        const DWORD err = GetLastError();
        std::error_code ec;
        fs::remove(tmp, ec);
        throw std::runtime_error("cannot write the state file (error " + std::to_string(err) + ")");
    }
}

void remove_state_if(const fs::path& path, const std::string& token) {
    const auto s = read_state(path);
    if (!s || s->token != token) return;
    std::error_code ec;
    fs::remove(path, ec);
}

std::optional<ServerState> live_server() {
    const auto s = read_state(state_path());
    if (!s || !pid_alive(s->pid)) return std::nullopt;
    const http::ClientReply r = http::http_request(s->port, "GET", "/api/ping", {{"X-FX-Token", s->token}});
    if (r.status != 200) return std::nullopt;
    // The answer must come from the process the file names, not something else on a reused port.
    const json j = json::parse(r.body, nullptr, false);
    if (!j.is_object() || j.value("pid", uint64_t{0}) != s->pid) return std::nullopt;
    return s;
}

std::string server_url(const ServerState& s) {
    return "http://127.0.0.1:" + std::to_string(s.port) + "/?t=" + s.token;
}

}  // namespace fxd
