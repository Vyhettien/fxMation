#ifndef NOMINMAX  // MSVC builds already define it on the command line
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>

#include "auth.h"

#include <stdexcept>

namespace fxd::auth {

namespace {

const std::string* header(const http::Request& r, const char* name) {
    const auto it = r.headers.find(name);
    return it == r.headers.end() ? nullptr : &it->second;
}

std::string_view trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
    return s;
}

}  // namespace

std::string new_token() {
    unsigned char bytes[32];
    if (!BCRYPT_SUCCESS(BCryptGenRandom(nullptr, bytes, sizeof(bytes), BCRYPT_USE_SYSTEM_PREFERRED_RNG)))
        throw std::runtime_error("BCryptGenRandom failed");
    static const char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(64);
    for (unsigned char b : bytes) {
        out.push_back(kHex[b >> 4]);
        out.push_back(kHex[b & 15]);
    }
    SecureZeroMemory(bytes, sizeof(bytes));
    return out;
}

bool equal_ct(std::string_view a, std::string_view b) {
    // The token length is public (always 64); only its bytes are secret.
    if (a.size() != b.size()) return false;
    volatile unsigned char diff = 0;
    for (size_t i = 0; i < a.size(); ++i)
        diff = static_cast<unsigned char>(diff | (static_cast<unsigned char>(a[i]) ^ static_cast<unsigned char>(b[i])));
    return diff == 0;
}

bool host_ok(const http::Request& r, uint16_t port) {
    const std::string* h = header(r, "host");
    return h && *h == "127.0.0.1:" + std::to_string(port);
}

bool authenticated(const http::Request& r, const std::string& token) {
    if (token.empty()) return false;
    bool ok = false;
    if (const std::string* t = header(r, "x-fx-token")) ok |= equal_ct(*t, token);
    if (const std::string* c = header(r, "cookie")) {
        // "a=b; fx_session=<token>; c=d": every fx_session pair is checked.
        std::string_view rest = *c;
        while (!rest.empty()) {
            const size_t semi = rest.find(';');
            const std::string_view pair = trim(rest.substr(0, semi));
            rest = semi == std::string_view::npos ? std::string_view{} : rest.substr(semi + 1);
            const size_t eq = pair.find('=');
            if (eq != std::string_view::npos && trim(pair.substr(0, eq)) == kCookie)
                ok |= equal_ct(trim(pair.substr(eq + 1)), token);
        }
    }
    return ok;
}

bool mutation_ok(const http::Request& r, uint16_t port) {
    const std::string* marker = header(r, "x-fx-request");
    if (!marker || *marker != "1") return false;
    if (const std::string* o = header(r, "origin"); o && *o != "http://127.0.0.1:" + std::to_string(port)) return false;
    if (const std::string* s = header(r, "sec-fetch-site"); s && *s != "same-origin" && *s != "none") return false;
    return true;
}

std::string session_cookie(const std::string& token) {
    return std::string(kCookie) + "=" + token + "; HttpOnly; SameSite=Strict; Path=/";
}

}  // namespace fxd::auth
