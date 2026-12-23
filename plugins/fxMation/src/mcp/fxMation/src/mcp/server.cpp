#include "mcp/server.h"

#include <algorithm>

namespace fx {

namespace {

constexpr char kMetaVersion[] = "io.modelcontextprotocol/protocolVersion";
constexpr char kMetaCaps[] = "io.modelcontextprotocol/clientCapabilities";
const char* const kLegacyVersions[] = {"2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05"};

// Thrown inside dispatch to produce a JSON-RPC error response.
struct RpcError {
    int code;
    std::string message;
    json data;
};

std::string dump(const json& j) { return j.dump(-1, ' ', false, json::error_handler_t::replace); }

std::string error_line(const json& id, int code, const std::string& message, const json& data = nullptr) {
    json err = {{"code", code}, {"message", message}};
    if (!data.is_null()) err["data"] = data;
    return dump({{"jsonrpc", "2.0"}, {"id", id}, {"error", err}});
}

json capabilities() { return {{"tools", {{"listChanged", false}}}, {"resources", json::object()}}; }

}  // namespace

std::optional<std::string> McpServer::handle(const std::string& raw) {
    std::string line = raw;
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
    if (line.find_first_not_of(" \t") == std::string::npos) return std::nullopt;

    json msg;
    try {
        msg = json::parse(line);
    } catch (const json::parse_error&) {
        return error_line(nullptr, -32700, "Parse error");
    }
    if (!msg.is_object() || !msg.contains("jsonrpc") || msg["jsonrpc"] != "2.0")
        return error_line(nullptr, -32600, "Invalid Request (batches are not supported)");

    const bool has_id = msg.contains("id");
    if (!msg.contains("method") || !msg["method"].is_string()) {
        if (msg.contains("result") || msg.contains("error")) return std::nullopt;  // a response to us
        return error_line(has_id ? msg["id"] : json(nullptr), -32600, "Invalid Request");
    }
    const std::string method = msg["method"];
    const json params = msg.value("params", json::object());

    if (!has_id) return std::nullopt;  // notification (initialized, cancelled, ...): nothing to send
    const json id = msg["id"];
    if (!id.is_string() && !id.is_number_integer()) return error_line(nullptr, -32600, "Invalid Request id");
    if (!params.is_object()) return error_line(id, -32602, "params must be an object");

    try {
        // Which protocol era is this request in?
        bool modern = false;
        const json meta = params.value("_meta", json::object());
        if (meta.is_object() && meta.contains(kMetaVersion)) {
            const json v = meta[kMetaVersion];
            if (!v.is_string()) throw RpcError{-32602, std::string("_meta.") + kMetaVersion + " must be a string", nullptr};
            if (v != kCurrentVersion)
                throw RpcError{-32022, "Unsupported protocol version",
                               {{"supported", {kCurrentVersion}}, {"requested", v}}};  // older ones only via initialize
            if (!meta.contains(kMetaCaps) || !meta[kMetaCaps].is_object())
                throw RpcError{-32602, std::string("missing _meta.") + kMetaCaps, nullptr};
            modern = true;
        } else if (method != "initialize" && method != "ping" && method != "server/discover" && !legacy_) {
            throw RpcError{-32602, std::string("missing _meta.") + kMetaVersion +
                                       " (send it on every request, or call initialize first)",
                           nullptr};
        }
        json result = dispatch(method, params);
        if (modern || method == "server/discover") result["resultType"] = "complete";
        return dump({{"jsonrpc", "2.0"}, {"id", id}, {"result", result}});
    } catch (const RpcError& e) {
        return error_line(id, e.code, e.message, e.data);
    } catch (const UnknownTool& e) {
        return error_line(id, -32602, std::string("Unknown tool: ") + e.what());
    } catch (const std::exception& e) {
        return error_line(id, -32603, std::string("Internal error: ") + e.what());
    }
}

json McpServer::dispatch(const std::string& method, const json& params) {
    if (method == "initialize") {
        // Older clients: negotiate a version we know, else offer our newest legacy one.
        std::string want;
        if (params.contains("protocolVersion") && params["protocolVersion"].is_string())
            want = params["protocolVersion"].get<std::string>();
        std::string chosen = kLegacyVersions[0];
        for (const char* v : kLegacyVersions)
            if (want == v) chosen = v;
        legacy_ = true;
        return {{"protocolVersion", chosen},
                {"capabilities", capabilities()},
                {"serverInfo", {{"name", kServerName}, {"version", kServerVersion}}},
                {"instructions", host_.instructions()}};
    }
    if (method == "ping") return json::object();
    if (method == "server/discover") {
        return {{"supportedVersions", {kCurrentVersion}},
                {"capabilities", capabilities()},
                {"instructions", host_.instructions()},
                {"_meta", {{"io.modelcontextprotocol/serverInfo", {{"name", kServerName}, {"version", kServerVersion}}}}},
                {"ttlMs", 3600000},
                {"cacheScope", "public"}};
    }
    if (method == "tools/list") return {{"tools", host_.list_tools()}};
    if (method == "tools/call") {
        if (!params.contains("name") || !params["name"].is_string()) throw RpcError{-32602, "tools/call needs a name", nullptr};
        json args = params.value("arguments", json::object());
        if (!args.is_object()) throw RpcError{-32602, "arguments must be an object", nullptr};
        return host_.call_tool(params["name"], args);
    }
    if (method == "resources/list") return {{"resources", host_.list_resources()}};
    if (method == "resources/read") {
        if (!params.contains("uri") || !params["uri"].is_string()) throw RpcError{-32602, "resources/read needs a uri", nullptr};
        auto r = host_.read_resource(params["uri"]);
        if (!r) throw RpcError{-32602, "Resource not found", {{"uri", params["uri"]}}};
        return *r;
    }
    throw RpcError{-32601, "Method not found: " + method, nullptr};
}

}  // namespace fx
