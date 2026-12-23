#include "mcp/config.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <vector>

namespace fx {

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

std::string to_utf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(size_t(n > 0 ? n : 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

std::wstring from_utf8(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(n > 0 ? n : 0), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}

// %VAR% expanded by Windows; an unknown variable stays as written (and then fails as a path).
std::wstring expand_env(const std::wstring& s) {
    const DWORD n = ExpandEnvironmentStringsW(s.c_str(), nullptr, 0);
    if (n == 0) return s;
    std::wstring out(n, L'\0');
    const DWORD m = ExpandEnvironmentStringsW(s.c_str(), out.data(), n);
    if (m == 0 || m > n) return s;
    out.resize(m - 1);  // m counts the terminating NUL
    return out;
}

}  // namespace

// Allowed values of the string settings, by dotted path. A string setting not listed takes any text.
const std::map<std::string, std::vector<std::string>>& setting_choices() {
    static const std::map<std::string, std::vector<std::string>> c = [] {
        std::map<std::string, std::vector<std::string>> m;
        const std::vector<std::string> on_off = {"On", "Off"};
        m["language.calculator_menu"] = {"en", "vi"};
        m["language.captions"] = {"en", "vi"};
        m["setup.input_output"] = {"MathI/MathO", "MathI/DecimalO", "LineI/LineO", "LineI/DecimalO"};
        m["setup.angle_unit"] = {"Degree", "Radian", "Gradian"};
        std::vector<std::string> fmt = {"Norm 1", "Norm 2"};
        for (int i = 0; i <= 9; ++i) fmt.push_back("Fix " + std::to_string(i));
        for (int i = 0; i <= 9; ++i) fmt.push_back("Sci " + std::to_string(i));
        m["setup.number_format"] = fmt;
        m["setup.engineer_symbol"] = on_off;
        m["setup.fraction_result"] = {"d/c", "ab/c"};
        m["setup.complex"] = {"a+bi", "r\xE2\x88\xA0\xCE\xB8"};  // r∠θ
        m["setup.statistics_frequency"] = on_off;
        m["setup.equation_complex_roots"] = on_off;
        m["setup.table"] = {"f(x),g(x)", "f(x)"};
        m["setup.recurring_decimal"] = on_off;
        m["setup.decimal_mark"] = {"Dot", "Comma"};
        m["setup.digit_separator"] = on_off;
        return m;
    }();
    return c;
}

namespace {

// load_config's checks use the exported table.
const std::map<std::string, std::vector<std::string>>& choices() { return setting_choices(); }

// The calculator variables a preset may fill.
const std::set<std::string>& variables() {
    static const std::set<std::string> v = {"A", "B", "C", "D", "E", "F", "x", "y", "z", "M"};
    return v;
}

std::string join(const std::vector<std::string>& items) {
    std::string s;
    for (const auto& i : items) s += (s.empty() ? "" : ", ") + i;
    return s;
}

// Checks value (from the file) against def (its default) and writes it into out. Returns the first
// problem, or "" when the value is fine.
std::string merge(const json& value, const json& def, const std::string& path, json& out) {
    if (path == "recall.preset") {
        if (!value.is_object()) return path + " must be an object of variable: number";
        for (auto it = value.begin(); it != value.end(); ++it) {
            if (it.key().rfind('$', 0) == 0) continue;
            if (!variables().count(it.key()))
                return path + "." + it.key() + " is not a calculator variable (A-F, x, y, z, M)";
            if (!it.value().is_number()) return path + "." + it.key() + " must be a number";
            out[it.key()] = it.value();
        }
        return {};
    }
    if (def.is_object()) {
        if (!value.is_object()) return (path.empty() ? std::string("the file") : path) + " must be an object";
        for (auto it = value.begin(); it != value.end(); ++it) {
            if (it.key().rfind('$', 0) == 0) continue;  // "$comment" and the like
            const std::string sub = path.empty() ? it.key() : path + "." + it.key();
            if (!def.contains(it.key())) return "unknown setting " + sub;
            const std::string e = merge(it.value(), def[it.key()], sub, out[it.key()]);
            if (!e.empty()) return e;
        }
        return {};
    }
    if (def.is_boolean()) {
        if (!value.is_boolean()) return path + " must be true or false";
    } else if (def.is_string()) {
        if (!value.is_string()) return path + " must be a string";
        const auto c = choices().find(path);
        if (c != choices().end()) {
            const auto& list = c->second;
            if (std::find(list.begin(), list.end(), value.get<std::string>()) == list.end())
                return path + " must be one of: " + join(list);
        }
    }
    out = value;
    return {};
}

}  // namespace

fs::path plugin_root() {
    // The exe path may be longer than MAX_PATH: grow the buffer until it fits.
    std::wstring buf(MAX_PATH, L'\0');
    for (;;) {
        const DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
        if (n == 0) return {};
        if (n < buf.size()) {
            buf.resize(n);
            break;
        }
        if (buf.size() >= 32768) return {};
        buf.resize(buf.size() * 2);
    }
    return fs::path(buf).parent_path().parent_path();
}

fs::path default_config_path() {
    const fs::path root = plugin_root();
    return root.empty() ? fs::path() : root / L"config" / L"fx-settings.json";
}

namespace {

std::wstring env_var_w(const wchar_t* name) {
    const DWORD n = GetEnvironmentVariableW(name, nullptr, 0);
    if (n == 0) return {};
    std::wstring buf(n - 1, L'\0');
    GetEnvironmentVariableW(name, buf.data(), n);
    return buf;
}

bool copy_file_atomic(const fs::path& src, const fs::path& dst) {
    std::error_code ec;
    if (!fs::is_regular_file(src, ec)) return false;
    if (dst.has_parent_path()) fs::create_directories(dst.parent_path(), ec);
    if (ec) return false;
    std::ifstream in(src, std::ios::binary);
    if (!in) return false;
    std::string bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    if (in.bad()) return false;
    const fs::path tmp = dst.wstring() + L".tmp-" + std::to_wstring(GetCurrentProcessId());
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out.write(bytes.data(), std::streamsize(bytes.size()));
        out.close();
        if (!out) {
            fs::remove(tmp, ec);
            return false;
        }
    }
    if (!MoveFileExW(tmp.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        fs::remove(tmp, ec);
        return false;
    }
    return true;
}

bool same_file_path(const fs::path& a, const fs::path& b) {
    std::error_code ec;
    if (fs::exists(a, ec) && fs::exists(b, ec)) {
        const bool eq = fs::equivalent(a, b, ec);
        if (!ec) return eq;
    }
    return a.lexically_normal() == b.lexically_normal();
}

}  // namespace

fs::path shared_config_path() {
    std::wstring home = env_var_w(L"FXMATION_HOME");
    if (!home.empty()) return fs::path(home) / L"fx-settings.json";
    std::wstring profile = env_var_w(L"USERPROFILE");
    if (profile.empty()) return {};
    return fs::path(profile) / L".fxmation" / L"fx-settings.json";
}

void reconcile_settings(const fs::path& plugin_file) {
    const fs::path shared = shared_config_path();
    if (plugin_file.empty() || shared.empty() || same_file_path(plugin_file, shared)) return;
    std::error_code ec;
    const bool has_plugin = fs::is_regular_file(plugin_file, ec);
    const bool has_shared = fs::is_regular_file(shared, ec);
    if (!has_plugin && has_shared) {
        copy_file_atomic(shared, plugin_file);
        return;
    }
    if (has_plugin && !has_shared) {
        if (load_config(plugin_file).error.empty()) copy_file_atomic(plugin_file, shared);
        return;
    }
    if (!has_plugin || !has_shared) return;
    const auto tp = fs::last_write_time(plugin_file, ec);
    if (ec) return;
    const auto ts = fs::last_write_time(shared, ec);
    if (ec) return;
    if (ts > tp) {
        if (load_config(shared).error.empty()) copy_file_atomic(shared, plugin_file);
    } else if (tp > ts) {
        if (load_config(plugin_file).error.empty()) copy_file_atomic(plugin_file, shared);
    }
}

void mirror_settings_to_shared(const fs::path& plugin_file) {
    const fs::path shared = shared_config_path();
    if (plugin_file.empty() || shared.empty() || same_file_path(plugin_file, shared)) return;
    copy_file_atomic(plugin_file, shared);
}

json default_settings() {
    return {
        {"captures_dir", ""},
        {"language", {{"calculator_menu", "en"}, {"captions", "vi"}}},
        {"setup",
         {{"enforce", true},
          {"restore", true},
          {"input_output", "MathI/MathO"},
          {"angle_unit", "Degree"},
          {"number_format", "Norm 1"},
          {"engineer_symbol", "Off"},
          {"fraction_result", "d/c"},
          {"complex", "a+bi"},
          {"statistics_frequency", "Off"},
          {"equation_complex_roots", "On"},
          {"table", "f(x),g(x)"},
          {"recurring_decimal", "On"},
          {"decimal_mark", "Dot"},
          {"digit_separator", "Off"}}},
        {"recall", {{"clear_before", false}, {"report", false}, {"preset", json::object()}}},
    };
}

std::optional<std::string> validate_setting(const std::string& dotted_path, const json& value) {
    const std::string unknown = "unknown setting " + dotted_path;
    const json defaults = default_settings();
    const json* def = &defaults;
    for (size_t start = 0;;) {
        const size_t dot = dotted_path.find('.', start);
        const std::string seg = dotted_path.substr(start, dot == std::string::npos ? std::string::npos : dot - start);
        // '$' keys are notes, never settings; recall.preset's variables are set as one object.
        if (seg.empty() || seg[0] == '$' || !def->is_object() || !def->contains(seg)) return unknown;
        def = &def->at(seg);
        if (dot == std::string::npos) break;
        start = dot + 1;
    }
    if (def->is_object() && dotted_path != "recall.preset") return unknown + " (a group: set one of its settings)";
    // A refused choice names the value, so the page can show what was wrong.
    const auto c = choices().find(dotted_path);
    if (c != choices().end() && value.is_string()) {
        const auto& list = c->second;
        if (std::find(list.begin(), list.end(), value.get<std::string>()) == list.end())
            return "\"" + value.get<std::string>() + "\" is not allowed: " + dotted_path + " must be one of: " + join(list);
    }
    json out;
    const std::string e = merge(value, *def, dotted_path, out);  // the same checks as load_config
    if (!e.empty()) return e;
    return std::nullopt;
}

Config load_config(const fs::path& file) {
    Config c;
    c.file = file;
    c.settings = default_settings();
    std::error_code ec;
    if (file.empty() || !fs::exists(file, ec)) return c;
    c.found = true;

    std::ifstream in(file, std::ios::binary);
    if (!in) {
        c.error = "cannot read the file";
        return c;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    // Comments are allowed: people edit this file by hand. nlohmann skips a UTF-8 BOM.
    const json parsed = json::parse(ss.str(), nullptr, /*allow_exceptions=*/false, /*ignore_comments=*/true);
    if (parsed.is_discarded()) {
        c.error = "not valid JSON";
        return c;
    }
    const json defaults = default_settings();
    json merged = defaults;
    const std::string e = merge(parsed, defaults, "", merged);
    if (!e.empty()) {
        c.error = e;
        return c;
    }
    c.settings = merged;

    const std::string dir = merged["captures_dir"].get<std::string>();
    if (!dir.empty()) {
        fs::path p(expand_env(from_utf8(dir)));
        if (p.is_relative()) p = file.parent_path().parent_path() / p;
        c.captures_dir = p.lexically_normal();
    }
    return c;
}

json config_report(const Config& c) {
    return {
        {"file", to_utf8(c.file.wstring())},
        {"found", c.found},
        {"error", c.error.empty() ? json(nullptr) : json(c.error)},
        {"settings", c.settings},
    };
}

std::string keylog_label(const Config& c) {
    const nlohmann::json& s = c.settings;
    const bool en = s.contains("language") && s["language"].contains("captions") && s["language"]["captions"] == "en";
    return en ? "Problem" : "\xC4\x90\xE1\xBB\x81 b\xC3\xA0i";  // "Đề bài"
}

}  // namespace fx
