#include "mcp/backend_direct.h"

#include <psapi.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cwctype>
#include <string>

#include "mcp/emulator_lock.h"

namespace fx {

namespace {

constexpr wchar_t kWindowTitle[] = L"fx-580VN X Emulator";
constexpr wchar_t kExePath[] =
    L"C:\\Program Files (x86)\\CASIO\\ClassWiz Emulator Subscription\\fx-580VN X Emulator\\fx-580VN X Emulator.exe";
constexpr wchar_t kExeDir[] =
    L"C:\\Program Files (x86)\\CASIO\\ClassWiz Emulator Subscription\\fx-580VN X Emulator";

// Layout of the CSimU8core global inside SimU8.dll v2.0.100.0.
constexpr uintptr_t kCoreRva = 0x16CE20;
constexpr uintptr_t kOffData = 0x4C, kOffDataLimit = 0x50;  // addresses < 0x10000, indexed by address
constexpr uintptr_t kOffExt = 0x68, kOffExtSize = 0x6C;     // addresses >= 0x10000, index = addr - 0x10000
constexpr uintptr_t kOffCpuState = 0xB9;                    // 0 run, 1 HALT, 2 STOP

constexpr uint32_t kMailbox = 0x48E00;  // command byte the firmware leaves for the exe
constexpr double kFaceWidth = 644.0;    // width of the face bitmap the key rects refer to
constexpr int kHoldMs = 80;             // how long the mouse button stays down
constexpr int kAcceptWindowMs = 1000;   // how long to wait for the firmware to receive a clicked key
constexpr int kIdleStableMs = 20;       // idle must hold this long to count

using Clock = std::chrono::steady_clock;
int ms_since(Clock::time_point t0) {
    return int(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t0).count());
}

std::wstring lower(std::wstring s) {
    for (auto& c : s) c = wchar_t(std::towlower(c));
    return s;
}

HWND find_toolbar(HWND parent) {
    HWND found = nullptr;
    EnumChildWindows(
        parent,
        [](HWND h, LPARAM lp) -> BOOL {
            wchar_t cls[64];
            GetClassNameW(h, cls, 64);
            if (std::wstring(cls) == L"ToolbarWindow32" && IsWindowVisible(h)) {
                *reinterpret_cast<HWND*>(lp) = h;
                return FALSE;
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&found));
    return found;
}

}  // namespace

// The emulator's main window: right title AND owned by "fx-580VN X Emulator.exe".
// (An Explorer window on the install folder has the same title.)
HWND find_emulator_window() {
    struct Ctx { HWND found = nullptr; } ctx;
    EnumWindows(
        [](HWND h, LPARAM lp) -> BOOL {
            wchar_t title[128];
            if (GetWindowTextW(h, title, 128) == 0 || std::wstring(title) != kWindowTitle) return TRUE;
            DWORD pid = 0;
            GetWindowThreadProcessId(h, &pid);
            HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            if (!p) return TRUE;
            wchar_t path[MAX_PATH];
            DWORD len = MAX_PATH;
            const bool ok = QueryFullProcessImageNameW(p, 0, path, &len);
            CloseHandle(p);
            const std::wstring suffix = L"\\fx-580vn x emulator.exe";
            const std::wstring img = ok ? lower(std::wstring(path, len)) : L"";
            if (img.size() >= suffix.size() && img.compare(img.size() - suffix.size(), suffix.size(), suffix) == 0) {
                reinterpret_cast<Ctx*>(lp)->found = h;
                return FALSE;
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&ctx));
    return ctx.found;
}

DirectBackend::~DirectBackend() {
    restore_window();  // never leave the user an emulator they cannot see or close
    disconnect();
}

void DirectBackend::restore_window() {
    exiting_ = true;  // first: a hide waiting for the lock must not run after the show below
    // A reader backend (WindowMode::leave: the recorder's, a screen poller) shares the hider's pid but
    // never manages the window: ending a recording must not show what the server hid. It only shows
    // a window it was itself asked to hide (hide_window()).
    if (!auto_show_ && !want_hidden_) return;
    try {
        // Not the hider (read without the lock, like peek_lock): nothing to show, so a process that
        // never hid (fxMation-capture, screen readers) never waits for the calculator at exit. Only
        // this process writes its own pid there.
        if (detail::shared_block().headless.hider_pid != GetCurrentProcessId()) return;
        with_shared_block([&](SharedBlock&) {
            // Only the current hider shows the window: one another live process (the dashboard, another
            // server) hid stays hidden until someone asks to show it.
            HWND h = headless_.hidden_window();
            if (h && IsWindow(h) && headless::hider_pid(h) == GetCurrentProcessId()) headless_.show(h);
        });
    } catch (const Error& e) {  // runs in the destructor and the console handler: report, never throw
        std::fprintf(stderr, "[fxMation] could not show the emulator window again: %s\n", e.what());
    }
}

bool DirectBackend::hide_locked(HWND h) {
    return with_shared_block([&](SharedBlock&) { return !exiting_ && headless_.hide(h); });
}

void DirectBackend::keep_off_screen_locked() {
    with_shared_block([&](SharedBlock&) {
        if (!exiting_) headless_.keep_off_screen(hwnd_);
    });
}

void DirectBackend::connect_window(HWND h) {
    if (want_hidden_) {
        // Hide an emulator that was already open (or keep a just-launched one hidden).
        if (hide_locked(h)) hid_on_connect_ = true;
        return;
    }
    if (!auto_show_) return;
    // A server killed while the window was hidden (TerminateProcess skips every restore) leaves it
    // off-screen without a taskbar button: bring it back. Only here, on a new connection, and only
    // when no live process holds the shared hidden flag (the dashboard may have hidden it on purpose).
    with_shared_block([&](SharedBlock&) {
        const uint32_t hider = headless::hider_pid(h);
        if (headless::should_auto_show(headless::looks_hidden(h), hider, hider != 0 && process_alive(hider)))
            headless_.show(h);
    });
}

void DirectBackend::disconnect() {
    if (proc_) CloseHandle(proc_);
    proc_ = nullptr;
    hwnd_ = nullptr;
    pid_ = 0;
    core_ = 0;
}

void DirectBackend::ensure_connected() {
    if (proc_ && IsWindow(hwnd_) && WaitForSingleObject(proc_, 0) == WAIT_TIMEOUT) return;
    disconnect();
    SetProcessDPIAware();  // window coordinates in physical pixels, same as the emulator's

    HWND h = find_emulator_window();
    if (!h && launch_) {
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        if (want_hidden_) {
            // Headless: ask for the first window off-screen and not activated. The emulator may place
            // its window itself; it is then hidden as soon as it shows (a brief flash).
            si.dwFlags = STARTF_USEPOSITION | STARTF_USESHOWWINDOW;
            si.dwX = si.dwY = DWORD(headless::kOffScreen);
            si.wShowWindow = SW_SHOWNOACTIVATE;
        }
        PROCESS_INFORMATION pi{};
        std::wstring cmd = L"\"" + std::wstring(kExePath) + L"\"";
        if (!CreateProcessW(kExePath, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, kExeDir, &si, &pi))
            throw Error("could not start the emulator (error " + std::to_string(GetLastError()) + ")");
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        launched_pid_ = pi.dwProcessId;
        const auto t0 = Clock::now();
        const int poll_ms = want_hidden_ ? 20 : 300;  // headless: hide the new window at once
        while (ms_since(t0) < 20000 && !(h && IsWindowVisible(h))) {
            Sleep(poll_ms);
            h = find_emulator_window();
        }
        if (h && want_hidden_) hid_on_connect_ = hide_locked(h);
        if (h) Sleep(2500);  // let the firmware boot to its first key wait
    }
    if (!h)
        throw Error("emulator window not found: open the fx-580VN X Emulator first "
                    "(or start fxMation-mcp with --launch)");

    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    HANDLE p = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION | SYNCHRONIZE, FALSE, pid);
    if (!p) throw Error("OpenProcess failed (error " + std::to_string(GetLastError()) + ")");

    HMODULE mods[512];
    DWORD need = 0;
    // With the proxy installed, the real simulator (and its CSimU8core global) is SimU8_orig.dll.
    uintptr_t simu8 = 0, simu8_orig = 0;
    if (EnumProcessModulesEx(p, mods, sizeof(mods), &need, LIST_MODULES_32BIT)) {
        const DWORD count = std::min<DWORD>(need / sizeof(HMODULE), 512);
        for (DWORD i = 0; i < count; ++i) {
            wchar_t base[MAX_PATH];
            if (!GetModuleBaseNameW(p, mods[i], base, MAX_PATH)) continue;
            const std::wstring b = lower(base);
            if (b == L"simu8.dll") simu8 = reinterpret_cast<uintptr_t>(mods[i]);
            if (b == L"simu8_orig.dll") simu8_orig = reinterpret_cast<uintptr_t>(mods[i]);
        }
    }
    if (simu8_orig) simu8 = simu8_orig;
    if (!simu8) {
        CloseHandle(p);
        throw Error("SimU8.dll not loaded in the emulator process yet");
    }
    hwnd_ = h;
    proc_ = p;
    pid_ = pid;
    core_ = simu8 + kCoreRva;
    // Sanity check: segment 0 is 64 KB and the extended area 512 KB in the known SimU8.dll build.
    if (read_u32(core_ + kOffDataLimit) != 0x10000 || read_u32(core_ + kOffExtSize) != 0x80000) {
        disconnect();
        throw Error("unexpected SimU8.dll memory layout (different emulator version?)");
    }
    connect_window(hwnd_);
}

void DirectBackend::read_raw(uintptr_t addr, void* out, size_t n) {
    SIZE_T got = 0;
    if (!ReadProcessMemory(proc_, reinterpret_cast<LPCVOID>(addr), out, n, &got) || got != n) {
        const DWORD err = GetLastError();
        disconnect();  // the emulator may have closed; reconnect on the next call
        throw Error("ReadProcessMemory failed (error " + std::to_string(err) + ")");
    }
}

uint32_t DirectBackend::read_u32(uintptr_t addr) {
    uint32_t v = 0;
    read_raw(addr, &v, 4);
    return v;
}

std::vector<uint8_t> DirectBackend::read_memory(uint32_t addr, uint32_t n) {
    ensure_connected();
    std::vector<uint8_t> out(n);
    uint32_t done = 0;
    while (done < n) {
        const uint32_t a = addr + done;
        uint32_t chunk = n - done;
        if (a < 0x10000) {
            chunk = std::min(chunk, 0x10000 - a);  // a read must not cross 0x10000
            const uint32_t limit = read_u32(core_ + kOffDataLimit);
            if (a + chunk > limit) throw Error("address out of range");
            read_raw(read_u32(core_ + kOffData) + a, out.data() + done, chunk);
        } else {
            const uint32_t size = read_u32(core_ + kOffExtSize);
            if (a - 0x10000 + uint64_t(chunk) > size) throw Error("address out of range");
            read_raw(read_u32(core_ + kOffExt) + (a - 0x10000), out.data() + done, chunk);
        }
        done += chunk;
    }
    return out;
}

bool DirectBackend::is_idle() {
    uint8_t state = 0;
    read_raw(core_ + kOffCpuState, &state, 1);
    if (state != 2) return false;
    return read_memory(kMailbox, 1)[0] == 1;
}

bool DirectBackend::wait_idle(int timeout_ms) {
    ensure_connected();
    // timeout_ms bounds when idle must START; it then has to hold for kIdleStableMs.
    const auto t0 = Clock::now();
    bool was_idle = false;
    Clock::time_point since;
    for (;;) {
        if (is_idle()) {
            if (!was_idle) {
                if (ms_since(t0) > timeout_ms) return false;
                since = Clock::now();
            }
            was_idle = true;
            if (ms_since(since) >= kIdleStableMs) return true;
        } else {
            was_idle = false;
            if (ms_since(t0) > timeout_ms) return false;
        }
        Sleep(1);
    }
}

LPARAM DirectBackend::click(double fx_, double fy_) {
    // fx_, fy_: point in face-bitmap coordinates (644 wide). Convert to client pixels.
    RECT rc{};
    GetClientRect(hwnd_, &rc);
    if (rc.right == 0 || IsIconic(hwnd_)) {  // minimized: restore without taking focus
        ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
        keep_off_screen_locked();  // headless: restored off-screen, never on the user's screen
        Sleep(800);
        GetClientRect(hwnd_, &rc);
    } else {
        keep_off_screen_locked();  // headless: put back off-screen if something moved it
    }
    if (rc.right == 0) throw Error("emulator window has no client area");
    int top = 0;
    if (HWND tb = find_toolbar(hwnd_)) {
        RECT tr{};
        GetWindowRect(tb, &tr);
        top = tr.bottom - tr.top;
    }
    const double s = rc.right / kFaceWidth;
    const int x = int(fx_ * s), y = int(fy_ * s) + top;
    const LPARAM lp = MAKELPARAM(x, y);
    PostMessageW(hwnd_, WM_MOUSEMOVE, 0, lp);
    PostMessageW(hwnd_, WM_LBUTTONDOWN, MK_LBUTTON, lp);
    return lp;
}

PressResult DirectBackend::press(const KeyDef& key, int timeout_ms) {
    ensure_connected();
    PressResult r;
    // How we know the key arrived (measured on the live emulator): when the exe hands a key to the
    // firmware it writes KI/KO to 0x48E01/02 (a key-wait timeout writes 0/0), and while the firmware
    // handles the key the mailbox byte 0x48E00 is not 1. A periodic idle wake leaves both untouched.
    // When the firmware is busy (long calculation) the exe only accepts AC and writes no KI/KO,
    // so then we just wait for idle.
    const bool was_idle = is_idle();
    const auto before = read_memory(kMailbox, 3);
    const bool stale_same_key = before[1] == key.ki && before[2] == key.ko;
    const auto t0 = Clock::now();
    const LPARAM lp = click(key.x + key.w / 2.0, key.y + key.h / 2.0);
    bool released = false;
    while (ms_since(t0) < kAcceptWindowMs) {
        if (!released && ms_since(t0) >= kHoldMs) {
            PostMessageW(hwnd_, WM_LBUTTONUP, 0, lp);
            released = true;
        }
        const auto m = read_memory(kMailbox, 3);
        if (m[1] == key.ki && m[2] == key.ko && (m[0] != 1 || !stale_same_key)) r.accepted = true;
        if (released && (r.accepted || !was_idle)) break;
        Sleep(1);
    }
    if (!released) PostMessageW(hwnd_, WM_LBUTTONUP, 0, lp);
    if (was_idle && !r.accepted)
        throw Error(std::string("key ") + key.name + " was not accepted by the emulator within " +
                    std::to_string(kAcceptWindowMs) + " ms (is a dialog open in the emulator?)");
    const bool idle = wait_idle(std::max(0, timeout_ms - ms_since(t0)));
    r.ms = ms_since(t0);
    if (!idle) throw Error(std::string("timeout: firmware still busy ") + std::to_string(r.ms) +
                           " ms after key " + key.name);
    return r;
}

bool DirectBackend::reset(int timeout_ms) {
    const KeyDef* on = find_key("ON");
    if (!on) throw Error("ON key missing from key table");
    ensure_connected();
    const auto t0 = Clock::now();
    const LPARAM lp = click(on->x + on->w / 2.0, on->y + on->h / 2.0);
    Sleep(kHoldMs);
    PostMessageW(hwnd_, WM_LBUTTONUP, 0, lp);
    Sleep(300);  // the exe resets the CPU; give the firmware time to leave the old idle state
    return wait_idle(std::max(0, timeout_ms - ms_since(t0)));
}

Status DirectBackend::status() {
    Status s;
    s.backend = name();
    try {
        ensure_connected();
        s.connected = true;
        s.pid = pid_;
        uint8_t state = 0;
        read_raw(core_ + kOffCpuState, &state, 1);
        s.cpu_state = state;
        s.mailbox = read_memory(kMailbox, 1)[0];
        s.idle = state == 2 && s.mailbox == 1;
        RECT rc{};
        GetClientRect(hwnd_, &rc);
        s.detail = "client " + std::to_string(rc.right) + "x" + std::to_string(rc.bottom) +
                   ", scale " + std::to_string(rc.right / kFaceWidth).substr(0, 5);
        const headless::WindowInfo w = headless::query(hwnd_);
        if (w.minimized) s.detail += ", window minimized";
        else if (!w.on_screen) s.detail += ", window off-screen (headless; fx_headless show brings it back)";
    } catch (const Error& e) {
        s.connected = false;
        s.detail = e.what();
    }
    return s;
}

WindowState DirectBackend::make_state(bool changed) {
    const headless::WindowInfo w = headless::query(hwnd_);
    WindowState s;
    s.changed = changed;
    s.on_screen = w.on_screen;
    s.minimized = w.minimized;
    s.headless = want_hidden_;
    s.hidden_by_server = headless_.hid(hwnd_);  // by any fxMation process (shared state)
    s.launched_by_server = launched_pid_ != 0 && launched_pid_ == pid_;
    s.left = w.rect.left;
    s.top = w.rect.top;
    s.width = w.rect.right - w.rect.left;
    s.height = w.rect.bottom - w.rect.top;
    return s;
}

WindowState DirectBackend::hide_window() {
    const bool before = want_hidden_;
    want_hidden_ = true;  // set first: a --launch start or a reconnect then hides the window at once
    hid_on_connect_ = false;
    try {
        ensure_connected();
    } catch (...) {
        want_hidden_ = before;
        throw;
    }
    const bool changed = hide_locked(hwnd_) || hid_on_connect_;
    return make_state(changed);
}

WindowState DirectBackend::show_window() {
    want_hidden_ = false;
    ensure_connected();
    const bool changed = headless_.show(hwnd_);  // whichever process hid it
    return make_state(changed);
}

WindowState DirectBackend::window_state() {
    ensure_connected();
    return make_state(false);
}

}  // namespace fx
