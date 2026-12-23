// Minimal HTTP/1.1 for the dashboard's loopback server: pure request parsing / response formatting /
// SSE framing / static path checks (unit-tested without sockets), a Winsock server with one thread per
// connection, and a tiny blocking client (used by --status/--stop and the tests).
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace fxd::http {

struct Request {
    std::string method, path;  // path is percent-decoded, without the query
    std::map<std::string, std::string> query, headers;  // header keys lower-case
    std::string body;
};

enum class Parse { ok, incomplete, bad, too_large };

constexpr size_t kMaxHeader = 16 * 1024, kMaxBody = 1 << 20;

// Parses one request from the start of `raw`. ok: `out` is filled and `consumed` = bytes used.
// incomplete: more bytes are needed (the body counts: a request is never ok before its whole body
// arrived). bad: malformed, or a feature this server refuses (chunked bodies, duplicate headers,
// NUL in the path). too_large: headers over kMaxHeader or Content-Length over kMaxBody.
Parse parse_request(std::string_view raw, Request& out, size_t& consumed);

// Percent-decodes `s` ('+' becomes a space when `plus_is_space`); nullopt on a malformed escape.
std::optional<std::string> percent_decode(std::string_view s, bool plus_is_space);

struct Response {
    int status = 200;
    std::string type = "application/json; charset=utf-8", body;  // empty type: no Content-Type header
    std::vector<std::pair<std::string, std::string>> headers;
};

std::string status_text(int status);
// Status line, headers (Content-Length, Connection: close, no-store, nosniff, extra headers with
// CR/LF removed), blank line, body.
std::string serialize(const Response&);
Response json_response(int status, const nlohmann::json&);
Response error_response(int status, std::string_view message);  // {"error": message}

// "event: e\ndata: d\n\n"; data is split into one data line per line (\n, \r\n or \r).
std::string sse_event(std::string_view event, std::string_view data);

// The Range request header against a body of `size` bytes (RFC 9110 single "bytes=" range: "a-b",
// "a-" or "-n"). full: send everything (no header, a malformed one, several ranges or another unit are
// all ignored this way); partial: bytes first..last inclusive (206); unsatisfiable: 416.
struct ByteRange {
    enum Kind { full, partial, unsatisfiable } kind = full;
    uint64_t first = 0, last = 0;
};
ByteRange parse_range(std::string_view header, uint64_t size);

// Content type for a file extension from a fixed table; nullopt when the type is not served.
std::optional<std::string> mime_for(const std::filesystem::path&);

// The file under `root` that `url_path` ("/a/b.js", percent-encoded or not) names, or nullopt when the
// path is unsafe (dot segments, backslashes, drive letters or ':' streams, control bytes, empty
// segments, trailing dots/spaces), escapes `root` (also through links), or is not a regular file.
std::optional<std::filesystem::path> safe_static_path(const std::filesystem::path& root, std::string_view url_path);

namespace detail {
struct Shared;
}

// One accepted client. send() writes one response (then the server closes the connection);
// begin_sse() turns it into an event stream that lasts until a write fails. Every member may be called
// from any thread: writes never interleave, and only the first send() or begin_sse() answers.
class Connection {
public:
    Connection(uintptr_t sock, std::shared_ptr<detail::Shared> shared);
    ~Connection();
    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;

    bool send(const Response&);
    // Like send(), for a file too large to hold in memory: `head` (its body is ignored) with
    // Content-Length `length`, then `length` bytes of `file` from `offset`, read in 64 KB chunks. False
    // when the file cannot be read (the connection then ends short of Content-Length) or a write fails.
    bool send_file(const Response& head, const std::filesystem::path& file, uint64_t offset, uint64_t length);
    bool begin_sse();
    bool sse(std::string_view event, std::string_view data);
    bool sse_comment(std::string_view text);  // ": text\n\n", a heartbeat
    bool responded() const { return responded_; }
    bool streaming() const { return streaming_; }

private:
    bool write_locked(std::string_view bytes);  // write_mutex_ held
    uintptr_t sock_;
    std::shared_ptr<detail::Shared> shared_;
    std::mutex write_mutex_;
    std::atomic<bool> responded_{false}, streaming_{false};  // written under write_mutex_
    bool failed_ = false;                                    // guarded by write_mutex_
};

class Server {
public:
    using Handler = std::function<void(Request&, Connection&)>;
    // Binds 127.0.0.1:port (0 = any free port) and listens; throws std::runtime_error on failure.
    Server(uint16_t port, Handler);
    ~Server();
    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;

    uint16_t port() const { return port_; }
    // Accepts connections until `stop`, then closes every open connection (event streams end) and
    // waits briefly for their threads.
    void run(const std::atomic<bool>& stop);
    // Waits up to ms for every connection thread to end; returns whether they all did.
    bool wait_connections(int ms);

    int open_streams() const;  // event streams open now
    // Milliseconds since the last request ended with nothing open, 0 while any connection is open.
    int64_t idle_ms() const;

private:
    uintptr_t listener_;
    uint16_t port_ = 0;
    std::shared_ptr<detail::Shared> shared_;
};

struct ClientReply {
    int status = 0;  // 0: no connection or no valid reply
    std::map<std::string, std::string> headers;  // keys lower-case
    std::string body;
};

// Sends one request to 127.0.0.1:port and reads the reply until the server closes the connection
// (10 s timeout). Adds Host (127.0.0.1:port), Content-Length and Connection: close unless given.
ClientReply http_request(uint16_t port, std::string_view method, std::string_view path,
                         std::vector<std::pair<std::string, std::string>> headers = {}, std::string_view body = {});

}  // namespace fxd::http
