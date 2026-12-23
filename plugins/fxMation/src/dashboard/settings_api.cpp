#ifndef NOMINMAX  // MSVC builds already define it on the command line
#define NOMINMAX
#endif
#include <windows.h>

#include "settings_api.h"

#include <atomic>
#include <fstream>
#include <iterator>
#include <mutex>
#include <stdexcept>

#include "mcp/config.h"

namespace fs = std::filesystem;
using json = nlohmann::json;
using ojson = nlohmann::ordered_json;  // keeps the file's key order

namespace fxd {

namespace {

constexpr char kBom[] = "\xEF\xBB\xBF";
constexpr char kCommentsReason[] =
    "the settings file has comments (// or /* */): the dashboard does not rewrite it, so they are never lost. "
    "Edit it by hand, or remove the comments to edit it here";
constexpr char kInvalidReason[] = "the settings file is not valid JSON: fix it by hand first";

std::string utf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(size_t(n > 0 ? n : 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

std::optional<std::string> read_all(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) return std::nullopt;
    std::string s{std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
    if (f.bad()) return std::nullopt;
    return s;
}

enum class Parsed { ok, comments, invalid };

// Strict JSON first (no comments); a text that parses only with comments ignored has comments.
Parsed parse_settings(const std::string& text, ojson& out) {
    out = ojson::parse(text, nullptr, /*allow_exceptions=*/false, /*ignore_comments=*/false);
    if (!out.is_discarded()) return Parsed::ok;
    const ojson relaxed = ojson::parse(text, nullptr, false, true);
    return relaxed.is_discarded() ? Parsed::invalid : Parsed::comments;
}

// The "$<key>" notes of `j` whose <key> is a setting in `defaults`, by dotted path.
void collect_notes(const ojson& j, const json& defaults, const std::string& prefix, json& help) {
    if (!j.is_object() || !defaults.is_object()) return;
    for (auto it = j.begin(); it != j.end(); ++it) {
        const std::string& k = it.key();
        if (k.size() > 1 && k[0] == '$') {
            const std::string target = k.substr(1);
            if (defaults.contains(target) && it.value().is_string()) help[prefix + target] = it.value().get<std::string>();
        } else if (it.value().is_object() && defaults.contains(k) && defaults[k].is_object() && prefix + k != "recall.preset") {
            collect_notes(it.value(), defaults[k], prefix + k + ".", help);
        }
    }
}

// The text a missing settings file starts from: fx-settings-default.json beside it (with its notes),
// else the built-in defaults.
std::string starting_text(const fs::path& file) {
    if (const auto t = read_all(file.parent_path() / L"fx-settings-default.json")) {
        ojson d;
        if (parse_settings(*t, d) == Parsed::ok && d.is_object()) return *t;
    }
    return ojson::parse(fx::default_settings().dump()).dump(2) + "\n";
}

// Writes `bytes` to `file` atomically: a temporary file in the same folder, then one rename over it.
void write_atomic(const fs::path& file, const std::string& bytes) {
    static std::atomic<unsigned> counter{0};
    fs::path tmp = file;
    tmp += L".tmp-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(++counter);
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        f.write(bytes.data(), std::streamsize(bytes.size()));
        f.close();
        if (!f) {
            std::error_code ec;
            fs::remove(tmp, ec);
            throw std::runtime_error("cannot write " + utf8(tmp.wstring()));
        }
    }
    if (!MoveFileExW(tmp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        const DWORD err = GetLastError();
        std::error_code ec;
        fs::remove(tmp, ec);
        throw std::runtime_error("cannot replace " + utf8(file.wstring()) + " (error " + std::to_string(err) + ")");
    }
}

}  // namespace

json settings_payload(const fs::path& file) {
    const fx::Config c = fx::load_config(file);
    const json defaults = fx::default_settings();
    json out = fx::config_report(c);  // file, found, error, settings
    out["defaults"] = defaults;
    json choices = json::object();
    for (const auto& [path, values] : fx::setting_choices()) choices[path] = values;
    out["choices"] = choices;

    // Help text: the notes of fx-settings-default.json, overridden by the file's own.
    json help = json::object();
    for (const fs::path& src : {file.parent_path() / L"fx-settings-default.json", file}) {
        const auto text = read_all(src);
        if (!text) continue;
        const ojson j = ojson::parse(*text, nullptr, false, true);
        if (!j.is_discarded()) collect_notes(j, defaults, "", help);
    }
    json notes = {
        {"help", help},
        {"mcp", "fxMation-mcp reads this file when it starts: a new AI session picks up a change."},
        {"captures_dir",
         "A change to captures_dir takes effect after the dashboard server restarts (Restart server); until then "
         "the Library shows the folder in use now."},
    };
    bool writable = true;
    if (c.found) {
        ojson parsed;
        const auto text = read_all(file);
        const Parsed p = text ? parse_settings(*text, parsed) : Parsed::invalid;
        if (!text) {
            writable = false;
            notes["readonly"] = "the settings file cannot be read";
        } else if (p == Parsed::comments) {
            writable = false;
            notes["readonly"] = kCommentsReason;
        } else if (p == Parsed::invalid) {
            writable = false;
            notes["readonly"] = kInvalidReason;
        }
    }
    out["notes"] = notes;
    out["writable"] = writable;
    return out;
}

std::optional<std::string> patch_setting(const fs::path& file, const std::string& path, const json& value) {
    if (auto reason = fx::validate_setting(path, value)) return reason;

    static std::mutex write_mutex;  // two requests never interleave their read-modify-write
    std::lock_guard<std::mutex> lock(write_mutex);

    std::error_code ec;
    std::string text;
    const bool exists = fs::exists(file, ec);
    if (ec) throw std::runtime_error("cannot check " + utf8(file.wstring()) + ": " + ec.message());
    if (exists) {
        const auto t = read_all(file);
        if (!t) throw std::runtime_error("cannot read " + utf8(file.wstring()));
        text = *t;
    } else {
        text = starting_text(file);
    }
    const bool bom = text.rfind(kBom, 0) == 0;
    const bool crlf = text.find("\r\n") != std::string::npos;

    ojson doc;
    switch (parse_settings(text, doc)) {
        case Parsed::comments: return std::string(kCommentsReason);
        case Parsed::invalid: return std::string(kInvalidReason);
        case Parsed::ok: break;
    }
    if (!doc.is_object()) return std::string("the settings file must hold a JSON object: fix it by hand first");

    // Walk to the parent object, creating groups the file leaves out (they keep their default values).
    ojson* node = &doc;
    size_t start = 0;
    for (size_t dot; (dot = path.find('.', start)) != std::string::npos; start = dot + 1) {
        ojson& child = (*node)[path.substr(start, dot - start)];
        if (child.is_null()) child = ojson::object();
        if (!child.is_object()) return path.substr(0, dot) + " is not an object in the settings file: fix it by hand first";
        node = &child;
    }
    (*node)[path.substr(start)] = ojson::parse(value.dump());

    std::string body = doc.dump(2) + "\n";
    if (crlf) {
        std::string converted;
        converted.reserve(body.size() + body.size() / 16);
        for (char ch : body) {
            if (ch == '\n') converted += '\r';
            converted += ch;
        }
        body.swap(converted);
    }
    if (bom) body.insert(0, kBom);
    if (file.has_parent_path()) fs::create_directories(file.parent_path());
    write_atomic(file, body);
    // Mirror edits to ~/.fxmation/fx-settings.json only for the live plugin settings file (never test temp files).
    {
        std::error_code mec;
        const fs::path def = fx::default_config_path();
        if (!def.empty() && fs::exists(def, mec) && fs::equivalent(file, def, mec) && !mec)
            fx::mirror_settings_to_shared(file);
    }
    return std::nullopt;
}

}  // namespace fxd
