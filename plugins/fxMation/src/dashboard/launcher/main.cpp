// fxMationDashboard.exe: windowless Windows launcher that sits in <plugin>/dashboard/
// so users can double-click it directly instead of digging into bin/.
//
// It launches <plugin>/bin/fxMation-dashboard.exe with CREATE_NO_WINDOW (forwarding any
// command-line arguments), waits for it to start or reuse the background server and open
// the browser, and shows a bilingual error dialog only if something goes wrong.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <filesystem>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr wchar_t kTitle[] = L"fxMation Dashboard";
constexpr DWORD kTimeoutMs = 60000;

fs::path self_path() {
    std::wstring buf(MAX_PATH, L'\0');
    for (;;) {
        const DWORD n = GetModuleFileNameW(nullptr, buf.data(), DWORD(buf.size()));
        if (n < buf.size()) return fs::path(buf.substr(0, n));
        buf.resize(buf.size() * 2);
    }
}

std::wstring quote_arg(const std::wstring& arg) {
    if (!arg.empty() && arg.find_first_of(L" \t\n\v\"") == std::wstring::npos) return arg;
    std::wstring out = L"\"";
    size_t bs = 0;
    for (wchar_t ch : arg) {
        if (ch == L'\\') {
            ++bs;
        } else if (ch == L'"') {
            out.append(bs * 2 + 1, L'\\');
            out.push_back(L'"');
            bs = 0;
        } else {
            out.append(bs, L'\\');
            out.push_back(ch);
            bs = 0;
        }
    }
    out.append(bs * 2, L'\\');
    out.push_back(L'"');
    return out;
}

std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n);
    return out;
}

int fail(const std::wstring& text) {
    MessageBoxW(nullptr, text.c_str(), kTitle, MB_OK | MB_ICONERROR);
    return 1;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR cmd_args, int) {
    const fs::path here = self_path();
    const fs::path plugin = here.parent_path().parent_path();
    const fs::path target = plugin / L"bin" / L"fxMation-dashboard.exe";

    std::error_code ec;
    if (!fs::is_regular_file(target, ec)) {
        const fs::path build_script = plugin / L"setup" / L"build.ps1";
        if (!fs::is_regular_file(build_script, ec)) {
            return fail(
                L"Không tìm thấy bin\\fxMation-dashboard.exe hoặc setup\\build.ps1. "
                L"Hãy để file này trong thư mục dashboard\\ của plugin.\n\n"
                L"bin\\fxMation-dashboard.exe and setup\\build.ps1 were not found. "
                L"Keep this file inside the plugin's dashboard\\ folder.\n\n" +
                target.wstring());
        }
        const int choice = MessageBoxW(
            nullptr,
            L"Chưa có bin\\fxMation-dashboard.exe. Bạn có muốn tự động dựng các tệp bin\\ ngay bây giờ không? "
            L"(Nếu máy chưa có trình biên dịch C++, script sẽ tự tải bản llvm-mingw di động.)\n\n"
            L"bin\\fxMation-dashboard.exe is not built yet. Build the binaries automatically now? "
            L"(If no C++ compiler is installed, portable llvm-mingw will be downloaded automatically.)",
            kTitle,
            MB_YESNO | MB_ICONQUESTION);
        if (choice != IDYES) return 0;

        // Locate built-in Windows PowerShell 5.1 by full system path.
        wchar_t sysdir[MAX_PATH];
        const UINT sys_len = GetSystemDirectoryW(sysdir, MAX_PATH);
        const fs::path ps_exe =
            (sys_len > 0 && sys_len < MAX_PATH)
                ? fs::path(std::wstring(sysdir, sys_len)) / L"WindowsPowerShell" / L"v1.0" / L"powershell.exe"
                : fs::path(L"powershell.exe");
        std::wstring build_cmd = quote_arg(ps_exe.wstring()) +
                                 L" -NoProfile -ExecutionPolicy Bypass -File " + quote_arg(build_script.wstring()) +
                                 L" -InstallCompiler";
        std::vector<wchar_t> mutable_build(build_cmd.begin(), build_cmd.end());
        mutable_build.push_back(L'\0');

        STARTUPINFOW bsi{};
        bsi.cb = sizeof(bsi);
        PROCESS_INFORMATION bpi{};
        const BOOL bok = CreateProcessW(
            nullptr,
            mutable_build.data(),
            nullptr,
            nullptr,
            FALSE,
            0,
            nullptr,
            plugin.c_str(),
            &bsi,
            &bpi);
        if (!bok) {
            return fail(
                L"Không chạy được PowerShell để dựng bin\\ (mã lỗi " + std::to_wstring(GetLastError()) + L").\n"
                L"Could not start PowerShell to build binaries (Windows error " + std::to_wstring(GetLastError()) + L").");
        }
        WaitForSingleObject(bpi.hProcess, INFINITE);
        DWORD bcode = 1;
        GetExitCodeProcess(bpi.hProcess, &bcode);
        CloseHandle(bpi.hThread);
        CloseHandle(bpi.hProcess);
        if (bcode != 0 || !fs::is_regular_file(target, ec)) {
            return fail(
                L"Dựng tự động chưa thành công (mã thoát " + std::to_wstring(bcode) +
                L"). Hãy chạy setup\\build.ps1 trong PowerShell để xem chi tiết.\n\n"
                L"Automatic build failed (exit code " + std::to_wstring(bcode) +
                L"). Run setup\\build.ps1 in PowerShell for details.");
        }
    }

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE read_pipe = nullptr;
    HANDLE write_pipe = nullptr;
    if (!CreatePipe(&read_pipe, &write_pipe, &sa, 0)) {
        return fail(L"Không khởi tạo được pipe đọc lỗi.\nCould not create output pipe.");
    }
    SetHandleInformation(read_pipe, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = write_pipe;
    si.hStdError = write_pipe;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

    std::wstring cmdline = quote_arg(target.wstring()) + L" --plugin " + quote_arg(plugin.wstring());
    if (cmd_args && *cmd_args) {
        cmdline += L" ";
        cmdline += cmd_args;
    }
    std::vector<wchar_t> mutable_cmd(cmdline.begin(), cmdline.end());
    mutable_cmd.push_back(L'\0');

    PROCESS_INFORMATION pi{};
    const BOOL ok = CreateProcessW(
        target.c_str(),
        mutable_cmd.data(),
        nullptr,
        nullptr,
        TRUE,
        CREATE_NO_WINDOW,
        nullptr,
        plugin.c_str(),
        &si,
        &pi);
    CloseHandle(write_pipe);

    if (!ok) {
        const DWORD err = GetLastError();
        CloseHandle(read_pipe);
        return fail(
            L"Không chạy được fxMation-dashboard.exe (mã lỗi Windows " + std::to_wstring(err) + L").\n"
            L"Could not start fxMation-dashboard.exe (Windows error " + std::to_wstring(err) + L").\n\n" +
            target.wstring());
    }

    // Drain stdout/stderr while the child runs so a full pipe never stalls it.
    std::string output;
    char buf[1024];
    const ULONGLONG deadline = GetTickCount64() + kTimeoutMs;
    bool timed_out = false;
    for (;;) {
        DWORD avail = 0;
        if (PeekNamedPipe(read_pipe, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
            DWORD got = 0;
            const DWORD want = avail < sizeof(buf) ? avail : DWORD(sizeof(buf));
            if (ReadFile(read_pipe, buf, want, &got, nullptr) && got > 0) {
                if (output.size() < 8192) output.append(buf, got);
            }
            continue;
        }
        const DWORD wait = WaitForSingleObject(pi.hProcess, 25);
        if (wait == WAIT_OBJECT_0) break;
        if (GetTickCount64() >= deadline) {
            timed_out = true;
            break;
        }
    }
    // Drain any bytes written right before exit.
    for (;;) {
        DWORD avail = 0;
        if (!PeekNamedPipe(read_pipe, nullptr, 0, nullptr, &avail, nullptr) || avail == 0) break;
        DWORD got = 0;
        const DWORD want = avail < sizeof(buf) ? avail : DWORD(sizeof(buf));
        if (!ReadFile(read_pipe, buf, want, &got, nullptr) || got == 0) break;
        if (output.size() < 8192) output.append(buf, got);
    }
    CloseHandle(read_pipe);

    DWORD code = 1;
    if (timed_out) {
        TerminateProcess(pi.hProcess, 1);
    } else {
        GetExitCodeProcess(pi.hProcess, &code);
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);

    if (timed_out) {
        std::wstring msg = L"Dashboard khởi động quá lâu.\nThe dashboard took too long to start.";
        if (!output.empty()) msg += L"\n\n" + utf8_to_wide(output);
        return fail(msg);
    }
    if (code != 0) {
        std::wstring msg = L"Không mở được dashboard (mã thoát " + std::to_wstring(code) + L").\n"
                           L"The dashboard could not be opened (exit code " + std::to_wstring(code) + L").";
        if (!output.empty()) msg += L"\n\n" + utf8_to_wide(output);
        return fail(msg);
    }
    return 0;
}
