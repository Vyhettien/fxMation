// Access rules of the dashboard server (spec 5.2). Pure functions over a parsed request, except
// new_token() which draws random bytes.
//   - Host must be exactly 127.0.0.1:<port> (blocks DNS rebinding).
//   - A session is the fx_session cookie or the X-FX-Token header, compared in constant time.
//   - Mutations also need X-FX-Request: 1 and a same-origin Origin when one is sent (blocks CSRF).
#pragma once
#include <cstdint>
#include <string>
#include <string_view>

#include "http.h"

namespace fxd::auth {

constexpr char kCookie[] = "fx_session";

// 32 random bytes (BCryptGenRandom) as 64 lower-case hex chars; throws std::runtime_error on failure.
std::string new_token();

// Compares in time that depends only on the lengths, never on where the bytes differ.
bool equal_ct(std::string_view a, std::string_view b);

bool host_ok(const http::Request&, uint16_t port);
// The fx_session cookie or the X-FX-Token header equals `token` (never true for an empty token).
bool authenticated(const http::Request&, const std::string& token);
// X-FX-Request: 1; Origin, when present, is http://127.0.0.1:<port>; Sec-Fetch-Site, when present,
// is same-origin or none.
bool mutation_ok(const http::Request&, uint16_t port);

// "fx_session=<token>; HttpOnly; SameSite=Strict; Path=/"
std::string session_cookie(const std::string& token);

}  // namespace fxd::auth
