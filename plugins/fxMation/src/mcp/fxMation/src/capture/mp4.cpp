#include "capture/mp4.h"

#include <algorithm>
#include <cwctype>
#include <system_error>

#include "mcp/backend.h"  // fx::Error

namespace fx::capture {

namespace fs = std::filesystem;

namespace {

constexpr DWORD kStallMs = 30000;  // no progress writing to ffmpeg for this long = hung

std::wstring env(const wchar_t* name) {
    wchar_t buf[32768];
    const DWORD n = GetEnvironmentVariableW(name, buf, 32768);
    return n > 0 && n < 32768 ? std::wstring(buf, n) : std::wstring();
}

bool is_file(const fs::path& p) {
    std::error_code ec;
    return fs::is_regular_file(p, ec);
}

// Quotes one argument for CreateProcess (no embedded quotes are ever passed here).
std::wstring quote(const std::wstring& s) { return L"\"" + s + L"\""; }

// "Natural" order, so that ffmpeg-10.0 sorts after ffmpeg-9.1.
bool natural_less(const std::wstring& a, const std::wstring& b) {
    size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (std::iswdigit(a[i]) && std::iswdigit(b[j])) {
            size_t ie = i, je = j;
            while (ie < a.size() && std::iswdigit(a[ie])) ++ie;
            while (je < b.size() && std::iswdigit(b[je])) ++je;
            const std::wstring na = a.substr(i, ie - i), nb = b.substr(j, je - j);
            const size_t za = na.find_first_not_of(L'0'), zb = nb.find_first_not_of(L'0');
            const std::wstring ta = za == std::wstring::npos ? L"" : na.substr(za);
            const std::wstring tb = zb == std::wstring::npos ? L"" : nb.substr(zb);
            if (ta.size() != tb.size()) return ta.size() < tb.size();
            if (ta != tb) return ta < tb;
            i = ie;
            j = je;
        } else {
            const wchar_t ca = wchar_t(std::towlower(a[i])), cb = wchar_t(std::towlower(b[j]));
            if (ca != cb) return ca < cb;
            ++i;
            ++j;
        }
    }
    return a.size() - i < b.size() - j;
}

}  // namespace

fs::path find_ffmpeg() {
    std::error_code ec;
    if (const std::wstring e = env(L"FX_FFMPEG"); !e.empty()) {
        const fs::path p = fs::absolute(fs::path(e), ec);
        return !ec && is_file(p) ? p : fs::path();
    }
    // PATH only: SearchPathW without lpPath would also look in this exe's folder and the current folder.
    if (const std::wstring path = env(L"PATH"); !path.empty()) {
        wchar_t found[MAX_PATH];
        const DWORD n = SearchPathW(path.c_str(), L"ffmpeg.exe", nullptr, MAX_PATH, found, nullptr);
        if (n > 0 && n < MAX_PATH) return fs::path(std::wstring(found, n));
    }
    const std::wstring home = env(L"USERPROFILE");
    if (home.empty()) return {};
    std::vector<fs::path> hits;
    const fs::directory_iterator end;
    for (fs::directory_iterator d(fs::path(home) / L"tools", ec); !ec && d != end; d.increment(ec)) {
        if (!d->is_directory(ec) || d->path().filename().wstring().rfind(L"ffmpeg-", 0) != 0) continue;
        if (is_file(d->path() / L"bin" / L"ffmpeg.exe")) hits.push_back(d->path() / L"bin" / L"ffmpeg.exe");
        std::error_code sub_ec;
        for (fs::directory_iterator s(d->path(), sub_ec); !sub_ec && s != end; s.increment(sub_ec))
            if (s->is_directory(sub_ec) && is_file(s->path() / L"bin" / L"ffmpeg.exe"))
                hits.push_back(s->path() / L"bin" / L"ffmpeg.exe");
    }
    if (hits.empty()) return {};
    std::sort(hits.begin(), hits.end(), [](const fs::path& a, const fs::path& b) { return natural_less(a.wstring(), b.wstring()); });
    return hits.back();  // highest version
}

Mp4Writer::Mp4Writer(const fs::path& ffmpeg_in, const fs::path& out, int w, int h, int fps) : w_(w), h_(h) {
    if (w <= 0 || h <= 0 || w % 2 || h % 2) throw Error("mp4: frame size must be even");
    std::error_code ec;
    const fs::path ffmpeg = fs::absolute(ffmpeg_in, ec);
    if (ec) throw Error("mp4: bad ffmpeg path");
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE child_in = nullptr;
    auto fail = [&](const std::string& msg) {  // the destructor does not run when the constructor throws
        if (child_in) CloseHandle(child_in);
        if (in_) CloseHandle(in_);
        if (log_) CloseHandle(log_);
        in_ = log_ = nullptr;
        throw Error(msg);
    };

    // Log file for ffmpeg's messages; deleted when the last handle closes.
    wchar_t tmp_dir[MAX_PATH], tmp_file[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp_dir);
    if (!GetTempFileNameW(tmp_dir, L"fxm", 0, tmp_file)) fail("mp4: cannot create a temp file");
    log_ = CreateFileW(tmp_file, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                       &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (log_ == INVALID_HANDLE_VALUE) {
        log_ = nullptr;
        DeleteFileW(tmp_file);
        fail("mp4: cannot open the temp log file");
    }
    if (!CreatePipe(&child_in, &in_, &sa, 1 << 20)) fail("mp4: CreatePipe failed");
    SetHandleInformation(in_, HANDLE_FLAG_INHERIT, 0);  // our end stays private

    std::wstring cmd = quote(ffmpeg.wstring()) +
                       L" -hide_banner -loglevel error -f rawvideo -pix_fmt rgb24 -video_size " +
                       std::to_wstring(w) + L"x" + std::to_wstring(h) + L" -framerate " + std::to_wstring(fps) +
                       L" -i pipe:0 -c:v libx264 -preset veryfast -tune animation -crf 18 -pix_fmt yuv420p"
                       L" -movflags +faststart -n " + quote(out.wstring());

    // Hand ffmpeg exactly these handles, nothing else this process holds (such as the JSON-RPC
    // pipes), so it can never keep our client's pipes open.
    SIZE_T attr_size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &attr_size);
    std::vector<uint8_t> attr_buf(attr_size);
    auto* attrs = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attr_buf.data());
    HANDLE inherit[2] = {child_in, log_};
    const bool attrs_ready = InitializeProcThreadAttributeList(attrs, 1, 0, &attr_size);
    bool ok = attrs_ready && UpdateProcThreadAttribute(attrs, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherit,
                                                       sizeof(inherit), nullptr, nullptr);
    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof(si);
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    si.StartupInfo.hStdInput = child_in;
    si.StartupInfo.hStdOutput = log_;
    si.StartupInfo.hStdError = log_;
    si.lpAttributeList = attrs;
    PROCESS_INFORMATION pi{};
    // lpApplicationName = the resolved file, so CreateProcess does not search for a different one.
    ok = ok && CreateProcessW(ffmpeg.c_str(), cmd.data(), nullptr, nullptr, TRUE,
                              EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW, nullptr, nullptr,
                              &si.StartupInfo, &pi);
    const DWORD err = GetLastError();
    if (attrs_ready) DeleteProcThreadAttributeList(attrs);
    if (!ok) fail("mp4: cannot start ffmpeg (error " + std::to_string(err) + ")");
    CloseHandle(child_in);
    child_in = nullptr;
    CloseHandle(pi.hThread);
    proc_ = pi.hProcess;
    // Non-blocking writes, so a hung ffmpeg cannot block us forever (see write()).
    DWORD mode = PIPE_READMODE_BYTE | PIPE_NOWAIT;
    nonblocking_ = SetNamedPipeHandleState(in_, &mode, nullptr, nullptr) != 0;
}

Mp4Writer::~Mp4Writer() {
    if (!done_ && proc_) {  // abandoned (an exception elsewhere): stop ffmpeg
        close_input();
        if (WaitForSingleObject(proc_, 5000) != WAIT_OBJECT_0) TerminateProcess(proc_, 1);
    }
    close_input();
    if (proc_) CloseHandle(proc_);
    if (log_) CloseHandle(log_);
}

void Mp4Writer::close_input() {
    if (in_) CloseHandle(in_);
    in_ = nullptr;
}

std::string Mp4Writer::log_tail() {
    if (!log_) return {};
    LARGE_INTEGER size{};
    GetFileSizeEx(log_, &size);
    const LONGLONG n = std::min<LONGLONG>(size.QuadPart, 600);
    LARGE_INTEGER pos{};
    pos.QuadPart = size.QuadPart - n;
    SetFilePointerEx(log_, pos, nullptr, FILE_BEGIN);
    std::string s(size_t(n), '\0');
    DWORD got = 0;
    if (n > 0) ReadFile(log_, s.data(), DWORD(n), &got, nullptr);
    s.resize(got);
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
    return s;
}

void Mp4Writer::abort_with(const std::string& what) {
    close_input();
    if (WaitForSingleObject(proc_, 5000) != WAIT_OBJECT_0) TerminateProcess(proc_, 1);  // no orphan
    done_ = true;
    const std::string tail = log_tail();
    throw Error("mp4: " + what + (tail.empty() ? std::string() : ": " + tail));
}

void Mp4Writer::write(const std::vector<uint8_t>& rgb) {
    if (done_ || !in_) throw Error("mp4: writer already finished");
    if (rgb.size() != size_t(w_) * h_ * 3) throw Error("mp4: frame size mismatch");
    size_t pos = 0;
    DWORD last_progress = GetTickCount();
    while (pos < rgb.size()) {
        DWORD put = 0;
        const DWORD chunk = DWORD(std::min<size_t>(rgb.size() - pos, 64 * 1024));
        if (!WriteFile(in_, rgb.data() + pos, chunk, &put, nullptr)) abort_with("ffmpeg stopped reading frames");
        if (put > 0) {
            pos += put;
            last_progress = GetTickCount();
            continue;
        }
        // Pipe full (non-blocking mode): wait for ffmpeg, but not forever.
        if (WaitForSingleObject(proc_, 0) == WAIT_OBJECT_0) abort_with("ffmpeg exited early");
        if (GetTickCount() - last_progress > kStallMs) abort_with("ffmpeg stopped reading frames for 30 s");
        Sleep(nonblocking_ ? 2 : 0);
    }
}

void Mp4Writer::finish() {
    if (done_) return;
    done_ = true;
    close_input();
    if (WaitForSingleObject(proc_, 120000) != WAIT_OBJECT_0) {
        TerminateProcess(proc_, 1);
        throw Error("mp4: ffmpeg did not finish within 120 s");
    }
    DWORD code = 1;
    GetExitCodeProcess(proc_, &code);
    if (code != 0) {
        const std::string tail = log_tail();
        throw Error("mp4: ffmpeg failed (exit " + std::to_string(code) + ")" + (tail.empty() ? "" : ": " + tail));
    }
}

}  // namespace fx::capture
