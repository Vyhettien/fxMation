// The Settings tab's file access (spec 5.5): read config/fx-settings.json (the file fxMation-mcp loads)
// with everything the form needs, and change one setting at a time with the same rules as load_config,
// keeping the file's key order and its "$" note keys.
#pragma once
#include <filesystem>
#include <optional>
#include <string>

#include <nlohmann/json.hpp>

namespace fxd {

// {file, found, error, settings, defaults, choices, notes, writable}
//   file, found, error, settings: as fx::config_report(fx::load_config(file)); settings are the
//     effective values (the defaults where the file says nothing or is invalid)
//   defaults: fx::default_settings(); choices: fx::setting_choices() ({"setup.angle_unit": [...]})
//   notes: {help: {"<dotted path>": "<the $ note of that setting>"} (from the file, else from
//     fx-settings-default.json beside it), mcp: when the AI sees a change, captures_dir: that it needs a
//     server restart, readonly: why the file cannot be written (only when writable is false)}
//   writable: patch_setting() can write the file (false when it has comments or is not valid JSON)
nlohmann::json settings_payload(const std::filesystem::path& file);

// Sets one setting (`path` as fx::validate_setting takes it) in `file` and writes the file atomically
// (temporary file in the same folder, then MoveFileExW REPLACE_EXISTING), keeping key order, "$" notes,
// a UTF-8 BOM and CRLF line ends. A missing file is created from fx-settings-default.json beside it
// (else the built-in defaults). Returns the reason, with the file untouched (byte-identical), when the
// value is invalid, the path unknown, the file has comments (load_config accepts them, a rewrite would
// lose them) or is not valid JSON. Throws std::runtime_error when the file cannot be read or written.
std::optional<std::string> patch_setting(const std::filesystem::path& file, const std::string& path,
                                         const nlohmann::json& value);

}  // namespace fxd
