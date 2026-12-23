// The AI guides served as fxmation://guide resources: the Markdown files in <plugin>/src/guide.
// They are read from disk on every request, so the .md files stay the only copy of the text.
#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace fx {

struct GuideFile {
    std::string uri;    // fxmation://guide for fxMation-guide.md, fxmation://guide/<rest> for fxMation-<rest>.md
    std::string name;   // file name without .md, e.g. "fxMation-mode-table"
    std::string title;  // text of the first "# " heading, or name when the file has none
    std::filesystem::path path;
};

// <folder of this exe>/../src/guide: the plugin keeps bin/ and src/guide/ side by side.
std::filesystem::path default_guide_dir();

// The guides in dir: fxMation-guide.md first, then the others by file name. Empty when dir is
// empty or does not exist.
std::vector<GuideFile> list_guides(const std::filesystem::path& dir);

// Text of the guide whose uri this is; nullopt when no guide in dir has it. Only files that
// list_guides returns are ever read, so a uri cannot reach any other file.
std::optional<std::string> read_guide(const std::filesystem::path& dir, const std::string& uri);

}  // namespace fx
