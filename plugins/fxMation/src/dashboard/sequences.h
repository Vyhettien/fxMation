// The Keylogger's saved key sequences: named lists of key rows kept as JSON files in the captures
// folder's "sequences" subfolder (the Library lists only pictures and videos, so they never show there).
//
// File: <captures>/sequences/<name>.json = {"version": 1, "name": "<name>", "rows": [["MENU", "9"], ["="]]}.
// A row is one fx_press call when the sequence is played: one row of a JPG key log.
#pragma once
#include <filesystem>
#include <string_view>

#include <nlohmann/json.hpp>

namespace fxd {

// [{name, rows, mtime}] sorted by name (case-insensitive). A missing folder gives []. Files that are links,
// over 256 KB, or not a valid sequence are skipped.
nlohmann::json list_sequences(const std::filesystem::path& captures_root);

// Writes (or replaces) the sequence `name` (a plain file name, checked_plain_name, at most 100 bytes,
// ".json" added). `rows`: an array of 1 to 500 arrays of key names (strings of 1 to 40 bytes, no control
// bytes); empty rows are dropped; 1 to 2000 keys in all. Throws RenameRefused(400) for a bad name or rows,
// std::runtime_error when the file cannot be written. Returns the saved {name, rows, mtime}.
nlohmann::json save_sequence(const std::filesystem::path& captures_root, std::string_view name,
                             const nlohmann::json& rows);

// Moves the sequence `name` to the Recycle Bin (recycle()). Throws RenameRefused(404) when there is no
// such sequence, RenameRefused(400) for a bad name.
void delete_sequence(const std::filesystem::path& captures_root, std::string_view name);

}  // namespace fxd
