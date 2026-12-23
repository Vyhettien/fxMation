#include "mcp/guide.h"

#include "mcp/config.h"

#include <windows.h>

#include <algorithm>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <system_error>

namespace fx {
namespace {

namespace fs = std::filesystem;

constexpr const wchar_t* kPrefix = L"fxMation-";      // every guide file name starts with it
constexpr const char* kOverview = "fxMation-guide";  // the overview, served as kScheme itself
constexpr const char* kScheme = "fxmation://guide";

// UTF-8 of a wide string. path::string() would go through the ANSI code page and throw (or
// mangle the name) for characters it cannot map, so names are converted here explicitly.
std::string utf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<size_t>(n > 0 ? n : 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

// File bytes without a leading UTF-8 BOM, so clients get the same text whatever the editor saved.
std::string read_text(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in) throw std::runtime_error("cannot read guide " + utf8(p.filename().wstring()));
    std::ostringstream ss;
    ss << in.rdbuf();
    std::string s = ss.str();
    if (s.rfind("\xEF\xBB\xBF", 0) == 0) s.erase(0, 3);
    return s;
}

// First "# " heading of a Markdown file (UTF-8 BOM and trailing CR removed).
std::string first_heading(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("\xEF\xBB\xBF", 0) == 0) line.erase(0, 3);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("# ", 0) == 0) return line.substr(2);
    }
    return {};
}

}  // namespace

fs::path default_guide_dir() {
    const fs::path root = plugin_root();
    return root.empty() ? fs::path() : root / L"src" / L"guide";
}

std::vector<GuideFile> list_guides(const fs::path& dir) {
    std::vector<GuideFile> out;
    std::error_code ec;
    if (dir.empty() || !fs::is_directory(dir, ec)) return out;
    const std::wstring prefix = kPrefix;
    for (const auto& ent : fs::directory_iterator(dir, ec)) {
        if (!ent.is_regular_file(ec) || ent.path().extension() != L".md") continue;
        const std::wstring stem = ent.path().stem().wstring();
        if (stem.size() <= prefix.size() || stem.rfind(prefix, 0) != 0) continue;
        GuideFile g;
        g.name = utf8(stem);
        g.uri = g.name == kOverview ? std::string(kScheme)
                                    : std::string(kScheme) + "/" + utf8(stem.substr(prefix.size()));
        g.title = first_heading(ent.path());
        if (g.title.empty()) g.title = g.name;
        g.path = ent.path();
        out.push_back(std::move(g));
    }
    std::sort(out.begin(), out.end(), [](const GuideFile& a, const GuideFile& b) {
        const bool ao = a.name == kOverview, bo = b.name == kOverview;
        return ao != bo ? ao : a.name < b.name;
    });
    return out;
}

std::optional<std::string> read_guide(const fs::path& dir, const std::string& uri) {
    if (uri.rfind(kScheme, 0) != 0) return std::nullopt;
    for (const auto& g : list_guides(dir))
        if (g.uri == uri) return read_text(g.path);
    return std::nullopt;
}

}  // namespace fx
