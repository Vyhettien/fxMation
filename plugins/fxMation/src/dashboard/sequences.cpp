// See sequences.h.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "sequences.h"

#include <algorithm>
#include <chrono>
#include <cwctype>
#include <fstream>
#include <sstream>
#include <string>

#include "captures.h"

namespace fs = std::filesystem;
using nlohmann::json;

namespace fxd {

namespace {

constexpr size_t kMaxNameBytes = 100;
constexpr size_t kMaxKeyBytes = 40;
constexpr size_t kMaxRows = 500;
constexpr size_t kMaxKeys = 2000;
constexpr uintmax_t kMaxFileBytes = 256 * 1024;

std::string utf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(size_t(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

// The rows, checked and with empty rows dropped; throws RenameRefused(400) with the reason.
json clean_rows(const json& rows) {
    if (!rows.is_array()) throw RenameRefused(400, "rows must be an array of key rows");
    json out = json::array();
    size_t keys = 0;
    for (const json& row : rows) {
        if (!row.is_array()) throw RenameRefused(400, "each row must be an array of key names");
        json r = json::array();
        for (const json& k : row) {
            if (!k.is_string()) throw RenameRefused(400, "each key must be a string");
            const std::string& s = k.get_ref<const std::string&>();
            if (s.empty() || s.size() > kMaxKeyBytes) throw RenameRefused(400, "a key name must be 1 to 40 bytes");
            for (char c : s)
                if (static_cast<unsigned char>(c) < 0x20 || c == 0x7f)
                    throw RenameRefused(400, "a key name may not contain control characters");
            r.push_back(s);
            ++keys;
        }
        if (!r.empty()) out.push_back(std::move(r));
    }
    if (out.empty()) throw RenameRefused(400, "the sequence has no keys");
    if (out.size() > kMaxRows) throw RenameRefused(400, "at most 500 rows");
    if (keys > kMaxKeys) throw RenameRefused(400, "at most 2000 keys");
    return out;
}

int64_t mtime_ms(const fs::path& p) {
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &a)) return 0;
    const uint64_t t = (uint64_t(a.ftLastWriteTime.dwHighDateTime) << 32) | a.ftLastWriteTime.dwLowDateTime;
    return int64_t(t / 10000) - 11644473600000LL;  // 100 ns since 1601 -> ms since 1970
}

bool is_link(const fs::path& p) {
    const DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_REPARSE_POINT);
}

}  // namespace

json list_sequences(const fs::path& root) {
    const fs::path dir = root / L"sequences";
    std::error_code ec;
    json out = json::array();
    if (!fs::is_directory(dir, ec) || is_link(dir)) return out;
    std::vector<std::pair<std::wstring, json>> items;
    for (const auto& e : fs::directory_iterator(dir, ec)) {
        const fs::path p = e.path();
        if (p.extension() != L".json" || is_link(p) || !e.is_regular_file(ec)) continue;
        if (e.file_size(ec) > kMaxFileBytes || ec) continue;
        try {
            std::ifstream in(p, std::ios::binary);
            json j = json::parse(in);
            const std::wstring wname = p.stem().wstring();
            checked_plain_name(utf8(wname), kMaxNameBytes);
            json rows = clean_rows(j.at("rows"));
            std::wstring key = wname;
            for (auto& c : key) c = static_cast<wchar_t>(std::towlower(c));
            items.emplace_back(key, json{{"name", utf8(wname)}, {"rows", std::move(rows)}, {"mtime", mtime_ms(p)}});
        } catch (...) {
            continue;  // not a sequence this page wrote: left alone, not listed
        }
    }
    std::sort(items.begin(), items.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (auto& [k, v] : items) out.push_back(std::move(v));
    return out;
}

json save_sequence(const fs::path& root, std::string_view name, const json& rows) {
    const std::wstring wname = checked_plain_name(name, kMaxNameBytes);
    json clean = clean_rows(rows);
    const fs::path dir = root / L"sequences";
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec || !fs::is_directory(dir, ec) || is_link(dir))
        throw std::runtime_error("cannot create the sequences folder");
    const fs::path file = dir / (wname + L".json");
    if (is_link(file)) throw RenameRefused(400, "that name is a link, not a sequence file");
    const fs::path tmp = dir / (wname + L".json.tmp");
    const json doc = {{"version", 1}, {"name", std::string(name)}, {"rows", clean}};
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        out << doc.dump(2) << '\n';
        if (!out) throw std::runtime_error("cannot write the sequence file");
    }
    // Replaces an older save of the same name in one step.
    if (!MoveFileExW(tmp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        const DWORD err = GetLastError();
        fs::remove(tmp, ec);
        throw std::runtime_error("cannot save the sequence (Windows error " + std::to_string(err) + ")");
    }
    return {{"name", std::string(name)}, {"rows", std::move(clean)}, {"mtime", mtime_ms(file)}};
}

void delete_sequence(const fs::path& root, std::string_view name) {
    const std::wstring wname = checked_plain_name(name, kMaxNameBytes);
    const fs::path file = root / L"sequences" / (wname + L".json");
    std::error_code ec;
    if (is_link(file) || !fs::is_regular_file(file, ec)) throw RenameRefused(404, "no saved sequence has that name");
    recycle(file);
}

}  // namespace fxd
