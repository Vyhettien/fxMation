// MCP protocol layer: JSON-RPC 2.0 messages, one per line. Transport-independent so it can be tested.
// Dual-era:
//   - 2026-07-28: no handshake; every request carries params._meta with
//     io.modelcontextprotocol/protocolVersion and io.modelcontextprotocol/clientCapabilities;
//     server/discover; results carry resultType "complete".
//   - older clients (<= 2025-11-25): initialize / notifications/initialized / ping, no _meta needed.
#pragma once
#include <optional>
#include <stdexcept>
#include <string>

#include <nlohmann/json.hpp>

namespace fx {

using json = nlohmann::json;

struct UnknownTool : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// What the server exposes. Tool errors go into the result (isError), not exceptions,
// except UnknownTool which becomes a protocol error.
class ToolHost {
public:
    virtual ~ToolHost() = default;
    virtual json list_tools() = 0;
    virtual json call_tool(const std::string& name, const json& args) = 0;  // returns CallToolResult
    virtual json list_resources() = 0;
    virtual std::optional<json> read_resource(const std::string& uri) = 0;  // ReadResourceResult
    virtual std::string instructions() = 0;
};

constexpr char kServerName[] = "fxMation-mcp";
constexpr char kServerVersion[] = "0.12.23";
constexpr char kCurrentVersion[] = "2026-07-28";

class McpServer {
public:
    explicit McpServer(ToolHost& host) : host_(host) {}
    // Handles one incoming line; returns the response line (without newline), or nothing for
    // notifications, responses and blank lines.
    std::optional<std::string> handle(const std::string& line);
    bool legacy() const { return legacy_; }

private:
    json dispatch(const std::string& method, const json& params);
    ToolHost& host_;
    bool legacy_ = false;  // an initialize handshake happened
};

}  // namespace fx
