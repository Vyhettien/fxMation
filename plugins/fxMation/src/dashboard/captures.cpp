#ifndef NOMINMAX  // MSVC builds already define it on the command line
#define NOMINMAX
#endif
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <shobjidl.h>

#include "captures.h"

#include <algorithm>
#include <ctime>
#include <fstream>
#include <map>
#include <set>
#include <cstdio>
#include <cwchar>
#include <cwctype>
#include <exception>
#include <functional>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using json = nlohmann::json;

#ifndef FOFX_RECYCLEONDELETE
#define FOFX_RECYCLEONDELETE 0x00080000
#endif

namespace fxd {

namespace {

// GUIDs used here, defined locally so no uuid library is needed (llvm-mingw and MSVC alike).
constexpr GUID kClsidFileOperation = {0x3ad05575, 0x8857, 0x4850, {0x92, 0x77, 0x11, 0xb8, 0x5b, 0xdb, 0x8e, 0x09}};
constexpr GUID kIidFileOperation = {0x947aab5f, 0x0a5c, 0x4c13, {0xb4, 0xd6, 0x4b, 0xf7, 0x83, 0x6f, 0xc9, 0xf8}};
constexpr GUID kIidShellItem = {0x43826d1e, 0xe718, 0x42ee, {0xbc, 0x55, 0xa1, 0xe2, 0x61, 0xc3, 0x7b, 0xfe}};
constexpr GUID kIidProgressSink = {0x04b0f1a7, 0x9490, 0x44bc, {0x96, 0xe1, 0x42, 0x96, 0xa3, 0x12, 0x52, 0xe2}};
constexpr GUID kIidUnknown = {0x00000000, 0x0000, 0x0000, {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
constexpr GUID kClsidFileOpenDialog = {0xDC1C5A9C, 0xE88A, 0x4dde, {0xA5, 0xA1, 0x60, 0xF8, 0x2A, 0x20, 0xAE, 0xF7}};
constexpr GUID kIidFileOpenDialog = {0xd57c7288, 0xd4ad, 0x4768, {0xbe, 0x02, 0x9d, 0x96, 0x95, 0x32, 0xd9, 0x60}};

constexpr size_t kMaxRelBytes = 1024;
constexpr int kMaxSegments = 2;  // "file" or "folder/file": the Library lists one folder level

std::string utf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(size_t(n > 0 ? n : 0), '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

// Strict UTF-8 -> UTF-16: nullopt on any invalid sequence.
std::optional<std::wstring> wide_strict(std::string_view s) {
    if (s.empty()) return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), int(s.size()), nullptr, 0);
    if (n <= 0) return std::nullopt;
    std::wstring w(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), int(s.size()), w.data(), n);
    return w;
}

// `real` lies strictly inside `real_root`, comparing whole components (so "C:\caps2" is not inside
// "C:\caps"). Both come from fs::canonical, so they are spelled the same way.
bool inside(const fs::path& real_root, const fs::path& real) {
    auto r = real_root.begin();
    auto f = real.begin();
    for (; r != real_root.end(); ++r, ++f)
        if (f == real.end() || *f != *r) return false;
    return f != real.end();
}

// Unix time in milliseconds.
int64_t unix_ms(const FILETIME& ft) {
    const int64_t t = (int64_t(ft.dwHighDateTime) << 32) | int64_t(ft.dwLowDateTime);  // 100 ns since 1601
    return (t - 116444736000000000LL) / 10000;
}

// A symbolic link or junction (a name surrogate). Other reparse points, such as OneDrive placeholders,
// are ordinary files and folders here.
bool is_link(const WIN32_FIND_DATAW& d) {
    return (d.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && IsReparseTagNameSurrogate(d.dwReserved0);
}

// Runs fn on a new thread with COM initialized as a single-threaded apartment (what the shell's
// IFileOperation and ShellExecute expect), whatever the caller's thread has done with COM. Rethrows
// what fn threw.
void run_sta(const std::function<void()>& fn) {
    std::exception_ptr err;
    std::thread t([&] {
        const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        if (FAILED(hr)) {
            err = std::make_exception_ptr(std::runtime_error("COM could not start"));
            return;
        }
        try {
            fn();
        } catch (...) {
            err = std::current_exception();
        }
        CoUninitialize();  // after fn: every COM object it made is released by then
    });
    t.join();
    if (err) std::rethrow_exception(err);
}

// Owns one COM interface pointer.
template <class T>
class Com {
public:
    Com() = default;
    ~Com() {
        if (p_) p_->Release();
    }
    Com(const Com&) = delete;
    Com& operator=(const Com&) = delete;
    T* operator->() const { return p_; }
    T* get() const { return p_; }
    void** out() { return reinterpret_cast<void**>(&p_); }
    T** put() { return &p_; }

private:
    T* p_ = nullptr;
};

std::string hr_text(HRESULT hr) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "0x%08lX", static_cast<unsigned long>(hr));
    return buf;
}

// Keeps the delete a recycle. Under FOF_NOCONFIRMATION the shell silently destroys an item the Recycle
// Bin cannot take; PreDeleteItem announces that (no TSF_DELETE_RECYCLE_IF_POSSIBLE) and returning an
// error there cancels it. PostDeleteItem is a last-resort check that the item really landed in the bin.
// Lives on the stack of the operation's thread, so reference counting is a formality.
class RecycleSink : public IFileOperationProgressSink {
public:
    bool cancelled = false;  // PreDeleteItem refused a permanent delete
    HRESULT result = S_OK;   // hrDelete of the item
    bool reported = false, recycled = false;

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (IsEqualGUID(riid, kIidUnknown) || IsEqualGUID(riid, kIidProgressSink)) {
            *ppv = static_cast<IFileOperationProgressSink*>(this);
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return 2; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }

    HRESULT STDMETHODCALLTYPE PostDeleteItem(DWORD, IShellItem*, HRESULT hrDelete, IShellItem* newly_created) override {
        reported = true;
        result = hrDelete;
        recycled = newly_created != nullptr;  // the item now in the Recycle Bin; null when destroyed
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE StartOperations() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE FinishOperations(HRESULT) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PreRenameItem(DWORD, IShellItem*, LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PostRenameItem(DWORD, IShellItem*, LPCWSTR, HRESULT, IShellItem*) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PreMoveItem(DWORD, IShellItem*, IShellItem*, LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PostMoveItem(DWORD, IShellItem*, IShellItem*, LPCWSTR, HRESULT, IShellItem*) override {
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE PreCopyItem(DWORD, IShellItem*, IShellItem*, LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PostCopyItem(DWORD, IShellItem*, IShellItem*, LPCWSTR, HRESULT, IShellItem*) override {
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE PreDeleteItem(DWORD flags, IShellItem*) override {
        if (delete_would_recycle(flags)) return S_OK;
        cancelled = true;
        return HRESULT_FROM_WIN32(ERROR_CANCELLED);  // cancels this delete and anything still pending
    }
    HRESULT STDMETHODCALLTYPE PreNewItem(DWORD, IShellItem*, LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PostNewItem(DWORD, IShellItem*, LPCWSTR, LPCWSTR, DWORD, HRESULT, IShellItem*) override {
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE UpdateProgress(UINT, UINT) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE ResetTimer() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE PauseTimer() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE ResumeTimer() override { return S_OK; }
};

}  // namespace

std::string capture_kind(const fs::path& file) {
    std::wstring ext = file.extension().wstring();
    for (wchar_t& c : ext) c = wchar_t(std::towlower(c));
    if (ext == L".png") return "png";
    if (ext == L".gif") return "gif";
    if (ext == L".mp4") return "mp4";
    if (ext == L".jpg") return "jpg";
    return {};
}

std::optional<fs::path> safe_capture_path(const fs::path& root, std::string_view rel) {
    if (rel.empty() || rel.size() > kMaxRelBytes) return std::nullopt;
    // Control bytes and NUL; '\\' and ':' (drive letters, UNC, \\?\, NTFS streams); wildcards.
    for (char c : rel) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u < 0x20 || u == 0x7f || std::string_view("\\:*?\"<>|").find(c) != std::string_view::npos)
            return std::nullopt;
    }
    const auto wide = wide_strict(rel);
    if (!wide) return std::nullopt;

    // Segments split on '/': a leading '/', "//", "." and ".." all give a refused segment.
    fs::path p = root;
    int segments = 0;
    size_t start = 0;
    while (true) {
        const size_t slash = wide->find(L'/', start);
        const std::wstring seg = wide->substr(start, slash == std::wstring::npos ? std::wstring::npos : slash - start);
        // Windows drops trailing dots and spaces, so "a.png." would alias "a.png": refuse.
        if (seg.empty() || seg == L"." || seg == L".." || seg.back() == L'.' || seg.back() == L' ') return std::nullopt;
        if (++segments > kMaxSegments) return std::nullopt;
        p /= seg;
        if (slash == std::wstring::npos) break;
        start = slash + 1;
    }
    if (capture_kind(p).empty()) return std::nullopt;

    std::error_code ec;
    if (!fs::is_regular_file(p, ec)) return std::nullopt;
    const fs::path real = fs::canonical(p, ec);
    if (ec) return std::nullopt;
    const fs::path real_root = fs::canonical(root, ec);
    if (ec) return std::nullopt;
    // Inside the root after every link and junction is resolved, and still a capture file there.
    if (!inside(real_root, real) || capture_kind(real).empty() || !fs::is_regular_file(real, ec)) return std::nullopt;
    return real;
}

json list_captures(const fs::path& root) {
    struct Item {
        int64_t mtime;
        std::string path;
        json entry;
    };
    std::vector<Item> items;
    std::error_code ec;
    if (!fs::is_directory(root, ec)) return json::array();  // nothing saved yet: never created here

    // One folder's entries; subfolders of the root are collected into `subdirs` (one level only).
    std::vector<std::pair<fs::path, std::string>> subdirs;
    auto scan = [&](const fs::path& dir, const std::string& folder) {
        WIN32_FIND_DATAW d;
        HANDLE h = FindFirstFileExW((dir / L"*").c_str(), FindExInfoBasic, &d, FindExSearchNameMatch, nullptr,
                                    FIND_FIRST_EX_LARGE_FETCH);
        if (h == INVALID_HANDLE_VALUE) return;
        do {
            const std::wstring wname = d.cFileName;
            if (wname == L"." || wname == L".." || is_link(d)) continue;
            const std::string name = utf8(wname);
            if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                std::wstring low = wname;
                for (auto& ch_w : low) ch_w = wchar_t(std::towlower(ch_w));
                if (folder.empty() && low != L"sequences" && low != L"_attachments") subdirs.emplace_back(dir / wname, name);
                continue;
            }
            const std::string kind = capture_kind(wname);
            if (kind.empty()) continue;
            const std::string rel = folder.empty() ? name : folder + "/" + name;
            // Only what the page can name back (no trailing dots, valid UTF-16, ...) and that resolves inside.
            if (!safe_capture_path(root, rel)) continue;
            const int64_t mtime = unix_ms(d.ftLastWriteTime);
            const uint64_t bytes = (uint64_t(d.nFileSizeHigh) << 32) | uint64_t(d.nFileSizeLow);
            items.push_back({mtime, rel,
                             {{"path", rel}, {"name", name}, {"folder", folder}, {"kind", kind}, {"bytes", bytes},
                              {"mtime", mtime}}});
        } while (FindNextFileW(h, &d));
        FindClose(h);
    };
    scan(root, "");
    for (const auto& [dir, name] : subdirs) scan(dir, name);

    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) {
        return a.mtime != b.mtime ? a.mtime > b.mtime : a.path < b.path;
    });
    json out = json::array();
    for (Item& i : items) out.push_back(std::move(i.entry));
    return out;
}

json captures_summary(const fs::path& root) {
    // What list_captures() would list is decided by safe_capture_path() (a canonical path per file), too
    // dear to run every few seconds. So the cheap part, the names, sizes and times that FindFirstFile
    // returns anyway, is hashed on every call, and list_captures() runs only when that hash changed.
    uint64_t hash = 1469598103934665603ull;  // FNV-1a, order-independent per entry (sum of entry hashes)
    uint64_t entries = 0;
    std::error_code ec;
    if (fs::is_directory(root, ec)) {
        std::vector<std::pair<fs::path, std::wstring>> subdirs;
        auto scan = [&](const fs::path& dir, const std::wstring& folder) {
            WIN32_FIND_DATAW d;
            HANDLE h = FindFirstFileExW((dir / L"*").c_str(), FindExInfoBasic, &d, FindExSearchNameMatch, nullptr,
                                        FIND_FIRST_EX_LARGE_FETCH);
            if (h == INVALID_HANDLE_VALUE) return;
            do {
                const std::wstring name = d.cFileName;
                if (name == L"." || name == L".." || is_link(d)) continue;
                if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                    std::wstring low = name;
                    for (auto& ch_w : low) ch_w = wchar_t(std::towlower(ch_w));
                    if (folder.empty() && low != L"sequences" && low != L"_attachments") subdirs.emplace_back(dir / name, name);
                    continue;
                }
                if (capture_kind(name).empty()) continue;
                uint64_t e = 1469598103934665603ull;
                auto mix = [&e](uint64_t v) { e = (e ^ v) * 1099511628211ull; };
                for (wchar_t c : folder) mix(uint64_t(c));
                mix(uint64_t(L'/'));
                for (wchar_t c : name) mix(uint64_t(c));
                mix(uint64_t(d.ftLastWriteTime.dwHighDateTime) << 32 | d.ftLastWriteTime.dwLowDateTime);
                mix(uint64_t(d.nFileSizeHigh) << 32 | d.nFileSizeLow);
                hash += e;
                ++entries;
            } while (FindNextFileW(h, &d));
            FindClose(h);
        };
        scan(root, L"");
        for (const auto& [dir, name] : subdirs) scan(dir, name);
    }

    static std::mutex m;
    static fs::path cached_root;
    static uint64_t cached_hash = 0, cached_entries = 0;
    static json cached;
    std::lock_guard<std::mutex> lock(m);
    if (!cached.is_null() && cached_root == root && cached_hash == hash && cached_entries == entries) return cached;
    const json files = list_captures(root);
    int64_t newest = 0;
    for (const json& f : files) newest = std::max<int64_t>(newest, f.value("mtime", int64_t(0)));
    cached = {{"count", files.size()}, {"newest_mtime_ms", newest}};
    cached_root = root;
    cached_hash = hash;
    cached_entries = entries;
    return cached;
}

std::wstring checked_plain_name(std::string_view new_name, size_t max_bytes) {
    if (new_name.empty() || new_name.size() > max_bytes)
        throw RenameRefused(400, "the name must be 1 to " + std::to_string(max_bytes) + " bytes");
    for (char c : new_name) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u < 0x20 || u == 0x7f || std::string_view("\\/:*?\"<>|").find(c) != std::string_view::npos)
            throw RenameRefused(400, "the name may not contain \\ / : * ? \" < > | or control characters");
    }
    const auto wide = wide_strict(new_name);
    if (!wide) throw RenameRefused(400, "the name is not valid UTF-8");
    if (wide->back() == L'.' || wide->back() == L' ') throw RenameRefused(400, "the name may not end in a dot or a space");
    // Device names are reserved with any extension ("con.png", "nul.a.gif" name the device): compare the
    // part before the first dot, trailing spaces dropped as Windows does.
    std::wstring stem = wide->substr(0, wide->find(L'.'));
    while (!stem.empty() && stem.back() == L' ') stem.pop_back();
    for (auto& ch : stem) ch = static_cast<wchar_t>(std::towupper(ch));
    static const wchar_t* const kDevices[] = {L"CON", L"PRN", L"AUX", L"NUL", L"COM1", L"COM2", L"COM3", L"COM4",
                                              L"COM5", L"COM6", L"COM7", L"COM8", L"COM9", L"LPT1", L"LPT2",
                                              L"LPT3", L"LPT4", L"LPT5", L"LPT6", L"LPT7", L"LPT8", L"LPT9"};
    for (const wchar_t* d : kDevices)
        if (stem == d) throw RenameRefused(400, "that name is reserved by Windows");
    if (stem.empty()) throw RenameRefused(400, "the name needs a name before the extension");
    return *wide;
}

std::string rename_capture(const fs::path& root, const fs::path& file, std::string_view new_name) {
    const fs::path target = file.parent_path() / checked_plain_name(new_name, 200);
    if (capture_kind(target) != capture_kind(file))
        throw RenameRefused(400, "the extension must stay ." + capture_kind(file));

    if (target.filename() != file.filename()) {
        // No MOVEFILE_REPLACE_EXISTING: an existing file is never overwritten (a case-only change of the
        // same file is still allowed by Windows).
        if (!MoveFileExW(file.c_str(), target.c_str(), 0)) {
            const DWORD err = GetLastError();
            if (err == ERROR_ALREADY_EXISTS || err == ERROR_FILE_EXISTS)
                throw RenameRefused(409, "a file with that name already exists");
            throw std::runtime_error("could not rename " + utf8(file.filename().wstring()) + " (Windows error " +
                                     std::to_string(err) + ")");
        }
    }
    std::error_code ec;
    const fs::path real_root = fs::canonical(root, ec);
    const fs::path rel = fs::relative(target, ec ? root : real_root, ec);
    return utf8(rel.generic_wstring());
}

void open_capture(const fs::path& file, bool reveal) {
    run_sta([&] {
        HINSTANCE r;
        if (reveal) {
            // Explorer by its full path (never one found in the current folder), the file selected.
            wchar_t win[MAX_PATH];
            const UINT n = GetWindowsDirectoryW(win, MAX_PATH);
            if (n == 0 || n >= MAX_PATH) throw std::runtime_error("cannot find the Windows folder");
            const std::wstring explorer = std::wstring(win, n) + L"\\explorer.exe";
            const std::wstring args = L"/select,\"" + file.wstring() + L"\"";
            r = ShellExecuteW(nullptr, L"open", explorer.c_str(), args.c_str(), nullptr, SW_SHOWNORMAL);
        } else {
            r = ShellExecuteW(nullptr, L"open", file.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
        const auto code = reinterpret_cast<INT_PTR>(r);
        if (code <= 32)
            throw std::runtime_error("could not open " + utf8(file.filename().wstring()) + " (ShellExecute error " +
                                     std::to_string(code) + ")");
    });
}

bool delete_would_recycle(unsigned long transfer_flags) {
    return (transfer_flags & TSF_DELETE_RECYCLE_IF_POSSIBLE) != 0;
}

void recycle(const fs::path& file) {
    const std::string name = utf8(file.filename().wstring());
    std::error_code ec;
    if (!fs::exists(file, ec) || (!fs::is_regular_file(file, ec) && !fs::is_directory(file, ec)))
        throw std::runtime_error("no such file or folder: " + name);
    run_sta([&] {
        // A drive without a Recycle Bin (network share, NAS, ...) would make every delete permanent:
        // refuse before starting. A volume that cannot be named is refused the same way.
        std::wstring volume(32768, L'\0');
        if (!GetVolumePathNameW(file.c_str(), volume.data(), DWORD(volume.size())))
            throw NotRecyclable("not deleted: cannot tell whether the drive of " + name + " has a Recycle Bin");
        volume.resize(wcslen(volume.c_str()));
        SHQUERYRBINFO bin{};
        bin.cbSize = sizeof(bin);
        if (FAILED(SHQueryRecycleBinW(volume.c_str(), &bin)))
            throw NotRecyclable("not deleted: the drive of " + name + " has no Recycle Bin");

        RecycleSink sink;  // declared first: it outlives the operation that holds a pointer to it
        Com<IFileOperation> op;
        HRESULT hr = CoCreateInstance(kClsidFileOperation, nullptr, CLSCTX_ALL, kIidFileOperation, op.out());
        if (FAILED(hr)) throw std::runtime_error("the shell file operation is not available (" + hr_text(hr) + ")");
        // To the Recycle Bin, and no UI at all: this process has no window, a dialog would hang the request.
        hr = op->SetOperationFlags(FOFX_RECYCLEONDELETE | FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT |
                                   FOF_NOERRORUI | FOF_NOCONFIRMMKDIR);
        if (FAILED(hr)) throw std::runtime_error("cannot set up the delete (" + hr_text(hr) + ")");
        Com<IShellItem> item;
        hr = SHCreateItemFromParsingName(file.c_str(), nullptr, kIidShellItem, item.out());
        if (FAILED(hr)) throw std::runtime_error("cannot find " + name + " (" + hr_text(hr) + ")");
        // Without the sink nothing would stop a permanent delete: never run without it.
        DWORD cookie = 0;
        hr = op->Advise(&sink, &cookie);
        if (FAILED(hr)) throw std::runtime_error("cannot watch the delete (" + hr_text(hr) + ")");
        hr = op->DeleteItem(item.get(), nullptr);
        if (SUCCEEDED(hr)) hr = op->PerformOperations();
        BOOL aborted = FALSE;
        op->GetAnyOperationsAborted(&aborted);
        op->Unadvise(cookie);
        if (sink.cancelled) throw NotRecyclable("not deleted: the Recycle Bin cannot take " + name);
        if (FAILED(hr) || aborted || FAILED(sink.result))
            throw std::runtime_error("could not move " + name + " to the Recycle Bin (" +
                                     hr_text(FAILED(hr) ? hr : sink.result) + ")");
        if (sink.reported && !sink.recycled)
            throw std::runtime_error(name + " was deleted for good: the Recycle Bin did not take it");
    });
    if (fs::exists(file, ec)) throw std::runtime_error(name + " is still there after moving it to the Recycle Bin");
}

namespace {

bool is_reserved_internal_folder(const std::wstring& w) {
    std::wstring low = w;
    for (auto& c : low) c = wchar_t(std::towlower(c));
    return low == L"sequences" || low == L"_attachments";
}

bool is_link_path(const fs::path& p) {
    const DWORD attrs = GetFileAttributesW(p.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES) return false;
    if (!(attrs & FILE_ATTRIBUTE_REPARSE_POINT)) return false;
    WIN32_FIND_DATAW d{};
    HANDLE h = FindFirstFileW(p.c_str(), &d);
    if (h == INVALID_HANDLE_VALUE) return true;
    FindClose(h);
    return IsReparseTagNameSurrogate(d.dwReserved0);
}

std::wstring lower_w(std::wstring s) {
    for (auto& c : s) c = wchar_t(std::towlower(c));
    return s;
}

std::wstring expand_env_w(const std::wstring& s) {
    const DWORD n = ExpandEnvironmentStringsW(s.c_str(), nullptr, 0);
    if (n == 0) return s;
    std::wstring out(n, L'\0');
    const DWORD m = ExpandEnvironmentStringsW(s.c_str(), out.data(), n);
    if (m == 0 || m > n) return s;
    out.resize(m - 1);
    return out;
}

fs::path unique_destination(const fs::path& dir, const fs::path& filename) {
    std::error_code ec;
    fs::path cand = dir / filename;
    if (!fs::exists(cand, ec)) return cand;
    const std::wstring stem = filename.stem().wstring();
    const std::wstring ext = filename.extension().wstring();
    for (int i = 2; i < 10000; ++i) {
        cand = dir / (stem + L"-" + std::to_wstring(i) + ext);
        if (!fs::exists(cand, ec)) return cand;
    }
    throw std::runtime_error("too many files with the same name in target folder");
}

std::string date_folder_from_ms(int64_t mtime_ms) {
    const time_t sec = static_cast<time_t>(mtime_ms / 1000);
    tm local_tm{};
    if (localtime_s(&local_tm, &sec) != 0) return "Undated";
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d", local_tm.tm_year + 1900, local_tm.tm_mon + 1, local_tm.tm_mday);
    return buf;
}

std::string upper_ascii(std::string s) {
    for (char& c : s) {
        if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
    }
    return s;
}

std::string prefix_folder_from_name(const std::string& filename) {
    const size_t dot = filename.rfind('.');
    const std::string stem = (dot == std::string::npos || dot == 0) ? filename : filename.substr(0, dot);
    std::string candidate;
    const size_t under = stem.find('_');
    if (under != std::string::npos && under > 0) {
        candidate = stem.substr(0, under);
    } else {
        const size_t dash = stem.find('-');
        if (dash != std::string::npos && dash > 0) {
            const size_t dash2 = stem.find('-', dash + 1);
            const std::string mid = (dash2 == std::string::npos) ? stem.substr(dash + 1) : stem.substr(dash + 1, dash2 - dash - 1);
            bool mid_short_digits = !mid.empty() && mid.size() <= 3 &&
                                    std::all_of(mid.begin(), mid.end(), [](unsigned char c) { return c >= '0' && c <= '9'; });
            if (mid_short_digits && dash2 != std::string::npos)
                candidate = stem.substr(0, dash2);
            else
                candidate = stem.substr(0, dash);
        }
    }
    while (!candidate.empty() && (candidate.back() == ' ' || candidate.back() == '.')) candidate.pop_back();
    while (!candidate.empty() && candidate.front() == ' ') candidate.erase(candidate.begin());
    if (candidate.empty()) return "Khac";
    try {
        (void)safe_folder_name(candidate);
        return candidate;
    } catch (const RenameRefused&) {
        return "Khac";
    }
}

}  // namespace

std::wstring safe_folder_name(std::string_view name) {
    std::wstring w = checked_plain_name(name, 100);
    if (is_reserved_internal_folder(w))
        throw RenameRefused(400, "that folder name is reserved by fxMation");
    return w;
}

json list_folders(const fs::path& root) {
    json out = json::array();
    std::error_code ec;
    if (!fs::is_directory(root, ec)) return out;

    struct FolderRow {
        std::string name;
        std::wstring sort_key;
        int count = 0;
        uint64_t bytes = 0;
        int64_t mtime = 0;
    };
    std::vector<FolderRow> rows;

    WIN32_FIND_DATAW d{};
    HANDLE h = FindFirstFileExW((root / L"*").c_str(), FindExInfoBasic, &d, FindExSearchNameMatch, nullptr,
                                FIND_FIRST_EX_LARGE_FETCH);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        const std::wstring wname = d.cFileName;
        if (wname == L"." || wname == L".." || is_link(d)) continue;
        if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        if (is_reserved_internal_folder(wname)) continue;
        const std::string name = utf8(wname);
        try {
            (void)safe_folder_name(name);
        } catch (const RenameRefused&) {
            continue;
        }
        FolderRow row;
        row.name = name;
        row.sort_key = lower_w(wname);
        row.mtime = unix_ms(d.ftLastWriteTime);

        const fs::path sub = root / wname;
        WIN32_FIND_DATAW fd{};
        HANDLE fh = FindFirstFileExW((sub / L"*").c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr,
                                     FIND_FIRST_EX_LARGE_FETCH);
        if (fh != INVALID_HANDLE_VALUE) {
            do {
                const std::wstring fn = fd.cFileName;
                if (fn == L"." || fn == L".." || is_link(fd) || (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
                if (capture_kind(fn).empty()) continue;
                ++row.count;
                row.bytes += (uint64_t(fd.nFileSizeHigh) << 32) | uint64_t(fd.nFileSizeLow);
                row.mtime = std::max<int64_t>(row.mtime, unix_ms(fd.ftLastWriteTime));
            } while (FindNextFileW(fh, &fd));
            FindClose(fh);
        }
        rows.push_back(std::move(row));
    } while (FindNextFileW(h, &d));
    FindClose(h);

    std::sort(rows.begin(), rows.end(), [](const FolderRow& a, const FolderRow& b) { return a.sort_key < b.sort_key; });
    for (const auto& r : rows) {
        out.push_back({{"name", r.name}, {"count", r.count}, {"bytes", r.bytes}, {"mtime", r.mtime}});
    }
    return out;
}

std::string create_folder(const fs::path& root, std::string_view name) {
    const std::wstring wname = safe_folder_name(name);
    std::error_code ec;
    fs::create_directories(root, ec);
    if (ec) throw std::runtime_error("cannot create captures root: " + ec.message());
    const fs::path target = root / wname;
    if (fs::exists(target, ec)) throw RenameRefused(409, "a folder with that name already exists");
    if (!fs::create_directory(target, ec) || ec)
        throw std::runtime_error("could not create folder " + utf8(wname) + ": " + ec.message());
    return utf8(wname);
}

std::string rename_folder(const fs::path& root, std::string_view old_name, std::string_view new_name) {
    const std::wstring wold = safe_folder_name(old_name);
    const std::wstring wnew = safe_folder_name(new_name);
    const fs::path src = root / wold;
    std::error_code ec;
    if (is_link_path(src) || !fs::is_directory(src, ec)) throw RenameRefused(404, "folder not found");
    const fs::path real_root = fs::canonical(root, ec);
    const fs::path real_src = fs::canonical(src, ec);
    if (ec || !inside(real_root, real_src)) throw RenameRefused(400, "invalid folder path");

    const fs::path dst = real_root / wnew;
    if (wold != wnew) {
        if (!MoveFileExW(real_src.c_str(), dst.c_str(), 0)) {
            const DWORD err = GetLastError();
            if (err == ERROR_ALREADY_EXISTS || err == ERROR_FILE_EXISTS)
                throw RenameRefused(409, "a folder with that name already exists");
            throw std::runtime_error("could not rename folder (Windows error " + std::to_string(err) + ")");
        }
    }
    return utf8(wnew);
}

void recycle_folder(const fs::path& root, std::string_view name) {
    const std::wstring wname = safe_folder_name(name);
    const fs::path target = root / wname;
    std::error_code ec;
    if (is_link_path(target) || !fs::is_directory(target, ec)) throw RenameRefused(404, "folder not found");
    const fs::path real_root = fs::canonical(root, ec);
    const fs::path real_target = fs::canonical(target, ec);
    if (ec || !inside(real_root, real_target)) throw RenameRefused(400, "invalid folder path");
    recycle(real_target);
}

json move_captures(const fs::path& root, const std::vector<std::string>& rel_paths, std::string_view target_folder,
                   bool create_if_missing) {
    std::error_code ec;
    fs::create_directories(root, ec);
    const fs::path real_root = fs::canonical(root, ec);
    if (ec) throw std::runtime_error("captures root is not accessible");

    std::wstring wfolder;
    std::string norm_folder;
    fs::path dest_dir = real_root;
    if (!target_folder.empty()) {
        wfolder = safe_folder_name(target_folder);
        norm_folder = utf8(wfolder);
        dest_dir = real_root / wfolder;
        if (is_link_path(dest_dir)) throw RenameRefused(400, "target folder cannot be a link");
        if (!fs::is_directory(dest_dir, ec)) {
            if (!create_if_missing) throw RenameRefused(404, "target folder does not exist");
            if (!fs::create_directory(dest_dir, ec) || ec)
                throw std::runtime_error("could not create target folder: " + ec.message());
        }
        const fs::path real_dest = fs::canonical(dest_dir, ec);
        if (ec || !inside(real_root, real_dest)) throw RenameRefused(400, "target folder escapes captures root");
        dest_dir = real_dest;
    }

    json moved = json::array();
    json skipped = json::array();
    json errors = json::array();
    for (const std::string& rel : rel_paths) {
        const auto src_opt = safe_capture_path(real_root, rel);
        if (!src_opt) {
            errors.push_back({{"path", rel}, {"error", "invalid or missing capture"}});
            continue;
        }
        const fs::path& src = *src_opt;
        if (lower_w(src.parent_path().wstring()) == lower_w(dest_dir.wstring())) {
            skipped.push_back(rel);
            continue;
        }
        try {
            const fs::path dst = unique_destination(dest_dir, src.filename());
            if (!MoveFileExW(src.c_str(), dst.c_str(), MOVEFILE_COPY_ALLOWED)) {
                const DWORD err = GetLastError();
                errors.push_back({{"path", rel}, {"error", "Windows error " + std::to_string(err)}});
                continue;
            }
            const fs::path new_rel = fs::relative(dst, real_root, ec);
            moved.push_back({{"from", rel}, {"to", utf8(new_rel.generic_wstring())}});
        } catch (const std::exception& e) {
            errors.push_back({{"path", rel}, {"error", e.what()}});
        }
    }
    return {{"folder", norm_folder}, {"moved", std::move(moved)}, {"skipped", std::move(skipped)},
            {"errors", std::move(errors)}};
}

json organize_captures(const fs::path& root, std::string_view mode, const std::vector<std::string>& rel_paths,
                       bool include_subfolders, bool dry_run) {
    if (mode != "by_date" && mode != "by_kind" && mode != "by_prefix")
        throw RenameRefused(400, "mode must be by_date, by_kind, or by_prefix");

    const json all = list_captures(root);
    std::set<std::string> filter(rel_paths.begin(), rel_paths.end());

    struct PlanItem {
        std::string from;
        std::string name;
        std::string target_folder;
    };
    std::vector<PlanItem> plan;
    std::map<std::string, int> folder_counts;

    for (const json& item : all) {
        const std::string rel = item.value("path", std::string{});
        const std::string cur_folder = item.value("folder", std::string{});
        if (!filter.empty()) {
            if (!filter.count(rel)) continue;
        } else if (!include_subfolders && !cur_folder.empty()) {
            continue;
        }
        const std::string name = item.value("name", std::string{});
        std::string target;
        if (mode == "by_date") target = date_folder_from_ms(item.value("mtime", int64_t(0)));
        else if (mode == "by_kind") target = upper_ascii(item.value("kind", std::string{}));
        else target = prefix_folder_from_name(name);

        if (target.empty() || lower_w(*wide_strict(cur_folder)) == lower_w(*wide_strict(target))) continue;
        plan.push_back({rel, name, target});
        folder_counts[target]++;
    }

    if (dry_run) {
        json planned = json::array();
        for (const auto& p : plan) {
            planned.push_back({{"from", p.from}, {"to", p.target_folder + "/" + p.name}, {"folder", p.target_folder}});
        }
        json counts = json::object();
        for (const auto& [k, v] : folder_counts) counts[k] = v;
        return {{"dry_run", true}, {"mode", std::string(mode)}, {"total", plan.size()},
                {"folder_counts", std::move(counts)}, {"plan", std::move(planned)}};
    }

    std::map<std::string, std::vector<std::string>> by_folder;
    for (const auto& p : plan) by_folder[p.target_folder].push_back(p.from);

    json moved = json::array();
    json errors = json::array();
    json folders_created = json::array();
    std::error_code ec;
    for (const auto& [folder, paths] : by_folder) {
        const bool existed = fs::is_directory(root / safe_folder_name(folder), ec);
        const json res = move_captures(root, paths, folder, true);
        if (!existed && !res["moved"].empty()) folders_created.push_back(folder);
        for (const json& m : res["moved"]) moved.push_back(m);
        for (const json& e : res["errors"]) errors.push_back(e);
    }
    return {{"dry_run", false}, {"mode", std::string(mode)}, {"total", moved.size()},
            {"folders_created", std::move(folders_created)}, {"moved", std::move(moved)},
            {"errors", std::move(errors)}};
}

std::optional<fs::path> pick_folder_dialog() {
    std::optional<fs::path> result;
    run_sta([&] {
        Com<IFileOpenDialog> dlg;
        HRESULT hr = CoCreateInstance(kClsidFileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, kIidFileOpenDialog, dlg.out());
        if (FAILED(hr)) throw std::runtime_error("cannot open Windows folder dialog (" + hr_text(hr) + ")");
        DWORD opts = 0;
        if (SUCCEEDED(dlg->GetOptions(&opts))) {
            dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
        }
        dlg->SetTitle(L"fxMation - Chon thu muc / Select folder");
        hr = dlg->Show(nullptr);
        if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED)) return;
        if (FAILED(hr)) throw std::runtime_error("folder dialog failed (" + hr_text(hr) + ")");
        Com<IShellItem> item;
        hr = dlg->GetResult(item.put());
        if (FAILED(hr)) return;
        PWSTR raw = nullptr;
        hr = item->GetDisplayName(SIGDN_FILESYSPATH, &raw);
        if (SUCCEEDED(hr) && raw) {
            result = fs::path(raw);
            CoTaskMemFree(raw);
        }
    });
    return result;
}

WorkspaceStore::WorkspaceStore(fs::path default_root, fs::path persist_file, OnChange on_change)
    : default_root_(std::move(default_root)),
      active_root_(default_root_),
      persist_file_(std::move(persist_file)),
      on_change_(std::move(on_change)) {
    std::lock_guard<std::mutex> lock(m_);
    load_locked();
}

fs::path WorkspaceStore::active() const {
    std::lock_guard<std::mutex> lock(m_);
    return active_root_;
}

fs::path WorkspaceStore::default_root() const {
    std::lock_guard<std::mutex> lock(m_);
    return default_root_;
}

bool WorkspaceStore::is_default() const {
    std::lock_guard<std::mutex> lock(m_);
    return lower_w(active_root_.lexically_normal().wstring()) == lower_w(default_root_.lexically_normal().wstring());
}

void WorkspaceStore::load_locked() {
    if (persist_file_.empty()) return;
    std::ifstream in(persist_file_, std::ios::binary);
    if (!in) return;
    const json doc = json::parse(in, nullptr, false);
    if (!doc.is_object()) return;
    std::error_code ec;
    if (doc.contains("recent") && doc["recent"].is_array()) {
        for (const json& item : doc["recent"]) {
            if (!item.is_string()) continue;
            const auto w = wide_strict(item.get<std::string>());
            if (!w || w->empty()) continue;
            const fs::path p = fs::path(*w).lexically_normal();
            if (!is_link_path(p) && fs::is_directory(p, ec)) add_recent_locked(p);
        }
    }
    if (doc.contains("active") && doc["active"].is_string()) {
        const auto w = wide_strict(doc["active"].get<std::string>());
        if (w && !w->empty()) {
            const fs::path p = fs::path(*w).lexically_normal();
            if (!is_link_path(p) && fs::is_directory(p, ec)) active_root_ = p;
        }
    }
}

void WorkspaceStore::save_locked() const {
    if (persist_file_.empty()) return;
    std::error_code ec;
    if (persist_file_.has_parent_path()) fs::create_directories(persist_file_.parent_path(), ec);
    json recent_arr = json::array();
    for (const auto& p : recent_) recent_arr.push_back(utf8(p.wstring()));
    const json doc = {{"active", utf8(active_root_.wstring())}, {"recent", std::move(recent_arr)}};
    std::ofstream out(persist_file_, std::ios::binary | std::ios::trunc);
    if (out) out << doc.dump(2) << "\n";
}

void WorkspaceStore::add_recent_locked(const fs::path& p) {
    const std::wstring key = lower_w(p.lexically_normal().wstring());
    if (key == lower_w(default_root_.lexically_normal().wstring())) return;
    recent_.erase(std::remove_if(recent_.begin(), recent_.end(),
                                 [&](const fs::path& x) { return lower_w(x.lexically_normal().wstring()) == key; }),
                  recent_.end());
    recent_.insert(recent_.begin(), p.lexically_normal());
    if (recent_.size() > 12) recent_.resize(12);
}

json WorkspaceStore::to_json_locked() const {
    std::error_code ec;
    json rec = json::array();
    for (const auto& p : recent_) {
        const std::wstring leaf = p.filename().empty() ? p.wstring() : p.filename().wstring();
        rec.push_back({{"path", utf8(p.wstring())}, {"name", utf8(leaf)}, {"exists", fs::is_directory(p, ec)}});
    }
    const bool def = lower_w(active_root_.lexically_normal().wstring()) == lower_w(default_root_.lexically_normal().wstring());
    return {{"active", utf8(active_root_.wstring())},
            {"default_root", utf8(default_root_.wstring())},
            {"is_default", def},
            {"recent", std::move(rec)}};
}

json WorkspaceStore::to_json() const {
    std::lock_guard<std::mutex> lock(m_);
    return to_json_locked();
}

json WorkspaceStore::select(std::string_view raw_path) {
    while (!raw_path.empty() && (raw_path.front() == ' ' || raw_path.front() == '"' || raw_path.front() == '\''))
        raw_path.remove_prefix(1);
    while (!raw_path.empty() && (raw_path.back() == ' ' || raw_path.back() == '"' || raw_path.back() == '\''))
        raw_path.remove_suffix(1);
    if (raw_path.empty()) throw RenameRefused(400, "path is required");
    const auto w = wide_strict(raw_path);
    if (!w) throw RenameRefused(400, "path is not valid UTF-8");
    const fs::path expanded = fs::path(expand_env_w(*w));
    if (!expanded.is_absolute()) throw RenameRefused(400, "path must be an absolute folder path");
    if (is_link_path(expanded)) throw RenameRefused(400, "links and junctions are not accepted; pick the real folder");
    std::error_code ec;
    if (!fs::is_directory(expanded, ec)) throw RenameRefused(404, "folder not found");
    const fs::path real = fs::canonical(expanded, ec);
    if (ec) throw RenameRefused(400, "cannot access folder");

    fs::path chosen;
    json out;
    {
        std::lock_guard<std::mutex> lock(m_);
        active_root_ = real;
        add_recent_locked(real);
        save_locked();
        chosen = active_root_;
        out = to_json_locked();
    }
    if (on_change_) on_change_(chosen);
    return out;
}

json WorkspaceStore::reset_default() {
    fs::path chosen;
    json out;
    {
        std::lock_guard<std::mutex> lock(m_);
        active_root_ = default_root_;
        save_locked();
        chosen = active_root_;
        out = to_json_locked();
    }
    if (on_change_) on_change_(chosen);
    return out;
}

json WorkspaceStore::remove_recent(std::string_view raw_path) {
    const auto w = wide_strict(raw_path);
    if (!w || w->empty()) throw RenameRefused(400, "path is required");
    const std::wstring key = lower_w(fs::path(*w).lexically_normal().wstring());
    fs::path changed_to;
    bool switched = false;
    json out;
    {
        std::lock_guard<std::mutex> lock(m_);
        recent_.erase(std::remove_if(recent_.begin(), recent_.end(),
                                     [&](const fs::path& x) { return lower_w(x.lexically_normal().wstring()) == key; }),
                      recent_.end());
        if (lower_w(active_root_.lexically_normal().wstring()) == key) {
            active_root_ = default_root_;
            changed_to = active_root_;
            switched = true;
        }
        save_locked();
        out = to_json_locked();
    }
    if (switched && on_change_) on_change_(changed_to);
    return out;
}

}  // namespace fxd
