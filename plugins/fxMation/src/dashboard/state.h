// The single-instance state file of the dashboard server: {pid, port, token, started}.
// Path: FX_DASHBOARD_STATE when set (tests), else %LOCALAPPDATA%\fxMation\dashboard.json.
#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

namespace fxd {

struct ServerState {
    uint32_t pid = 0;
    uint16_t port = 0;
    std::string token;
    int64_t started = 0;  // Unix time, seconds
};

std::filesystem::path state_path();
// nullopt when the file is missing, unreadable or not a valid state.
std::optional<ServerState> read_state(const std::filesystem::path&);
// Writes atomically (temporary file + rename); creates the folder. Throws on failure.
void write_state(const std::filesystem::path&, const ServerState&);
// Removes the file only if it still names `token`, so a newer server's file is kept.
void remove_state_if(const std::filesystem::path&, const std::string& token);
// The server in the state file, when its pid is alive and GET /api/ping with its token answers 200.
std::optional<ServerState> live_server();

// http://127.0.0.1:<port>/?t=<token>
std::string server_url(const ServerState&);

}  // namespace fxd
