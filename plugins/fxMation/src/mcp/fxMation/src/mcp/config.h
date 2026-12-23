// The plugin settings file <plugin>/config/fx-settings.json. The server itself uses only
// "captures_dir"; the effective settings are served as the fxmation://config resource so the AI follows
// the rest (calculator setup to enforce, languages, variables). A missing or invalid file never stops
// the server: it runs on the defaults and reports the problem in --check, on stderr and in the resource.
#pragma once
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace fx {

// Every setting with its default value; also the list of known keys (an unknown key is an error, so a
// typo never goes unnoticed). Keys starting with '$' (e.g. "$comment") are allowed anywhere and ignored.
nlohmann::json default_settings();

// Allowed values of the string settings, by dotted path ("setup.angle_unit"). A string setting not
// listed takes any text. load_config checks against exactly this table.
const std::map<std::string, std::vector<std::string>>& setting_choices();

// Checks one setting as load_config would: the reason it is refused, or nullopt when `value` is valid
// for `dotted_path`. Paths name one setting ("setup.angle_unit", "captures_dir"), or "recall.preset" as a
// whole; a group ("setup"), a '$' note key or any other path is an unknown setting.
std::optional<std::string> validate_setting(const std::string& dotted_path, const nlohmann::json& value);

struct Config {
    std::filesystem::path file;  // the settings file looked for (empty: none)
    bool found = false;          // the file exists
    std::string error;           // non-empty: the file exists but is ignored, with the reason
    // Effective settings: default_settings() with the file's values on top (the defaults alone when
    // the file is missing or invalid).
    nlohmann::json settings = default_settings();
    // "captures_dir" resolved: %VAR% expanded, relative paths taken from the plugin folder (the parent
    // of config\). Empty when not set.
    std::filesystem::path captures_dir;
};

// <folder of this exe>/.. : the plugin keeps bin/, config/ and src/ side by side. Empty if unknown.
std::filesystem::path plugin_root();

// plugin_root()/config/fx-settings.json.
std::filesystem::path default_config_path();

// Persistent shared settings file outside the plugin folder so plugin updates and dual Claude/Antigravity
// installs keep the user's choices: %FXMATION_HOME%/fx-settings.json, else %USERPROFILE%/.fxmation/fx-settings.json.
std::filesystem::path shared_config_path();

// Keeps `plugin_file` and `shared_config_path()` in step (never throws; ignores errors silently):
//   - If the shared file is missing and plugin_file exists (valid), mirrors plugin_file -> shared.
//   - If the shared file exists and plugin_file is missing or older than shared, mirrors shared -> plugin_file.
//   - If plugin_file is newer than shared, mirrors plugin_file -> shared.
void reconcile_settings(const std::filesystem::path& plugin_file);

// Mirrors `plugin_file` to `shared_config_path()` after an edit (no-op if shared path is empty or same file).
void mirror_settings_to_shared(const std::filesystem::path& plugin_file);

// Reads and checks file. Never throws: problems end up in Config::error.
Config load_config(const std::filesystem::path& file);

// The label over the problem statement in a key log picture, in language.captions: "Đề bài" (vi,
// the default) or "Problem" (en).
std::string keylog_label(const Config& c);

// The fxmation://config resource: file, found, error (null when none) and settings. The caller adds
// the captures folder the server really writes to.
nlohmann::json config_report(const Config& c);

}  // namespace fx
