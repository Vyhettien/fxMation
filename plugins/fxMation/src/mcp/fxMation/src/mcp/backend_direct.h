// Direct backend: no change to the emulator install.
//  - keys: posted WM_LBUTTONDOWN/UP at the key's position in the window (any window size, Normal or
//    Fit: the emulator always draws the face bitmap scaled to the client width, below the toolbar)
//  - headless: the window can be kept off-screen (headless.h); keys still arrive there
//  - memory: ReadProcessMemory (read-only) through the CSimU8core global in SimU8.dll
#pragma once
#include <windows.h>

#include <atomic>

#include "mcp/backend.h"
#include "mcp/headless.h"

namespace fx {

// The emulator's main window (right title AND owned by "fx-580VN X Emulator.exe"), or null.
HWND find_emulator_window();

// What a DirectBackend does with the emulator window.
enum class WindowMode {
    leave,     // never touch it (screen readers, fxMation-capture, tests)
    show,      // the server's default: on (re)connect, bring back a window left hidden (headless.h)
    headless,  // the server with --headless: keep it off-screen from the first connection
};

class DirectBackend : public Backend {
public:
    explicit DirectBackend(bool launch_if_missing = false, WindowMode mode = WindowMode::leave)
        : launch_(launch_if_missing),
          want_hidden_(mode == WindowMode::headless),
          auto_show_(mode != WindowMode::leave) {}
    ~DirectBackend() override;  // restore_window(): shows the window again if this process hid it

    std::string name() const override { return "direct"; }
    Status status() override;
    PressResult press(const KeyDef& key, int timeout_ms) override;
    bool wait_idle(int timeout_ms) override;
    std::vector<uint8_t> read_memory(uint32_t addr, uint32_t n) override;
    bool reset(int timeout_ms) override;
    WindowState hide_window() override;
    WindowState show_window() override;
    WindowState window_state() override;
    // Server exit: shows the window again if this process is the current hider (one another live
    // process hid stays hidden) and this backend manages the window (not WindowMode::leave, unless
    // hide_window() was called on it), and makes every later hide a no-op. Safe to call more than once and
    // from another thread (console Ctrl+C / close); never throws (a busy lock is reported on stderr).
    void restore_window();

private:
    void ensure_connected();  // finds the window and opens the process; throws if not running
    void disconnect();
    bool is_idle();
    LPARAM click(double fx, double fy);  // posts mouse-move + button-down, returns the lParam used
    uint32_t read_u32(uintptr_t addr);
    void read_raw(uintptr_t addr, void* out, size_t n);

    WindowState make_state(bool changed);

    // Window changes below hold the calculator mutex (with_shared_block, emulator_lock.h), which also
    // guards the shared hide state: it serializes them with other fxMation processes and with this
    // process's other threads (restore_window() may run on the console handler's thread while a key
    // press keeps the window off-screen). Always take it before any other lock.
    bool hide_locked(HWND h);          // headless_.hide unless exiting_
    void keep_off_screen_locked();     // headless_.keep_off_screen(hwnd_) unless exiting_
    void connect_window(HWND h);       // on a new connection: hide (headless) or bring back a leftover

    bool launch_;
    bool want_hidden_;                // hide every emulator window this backend connects to
    bool auto_show_;                  // when not hiding, show a window found hidden on connect
    bool hid_on_connect_ = false;     // the last new connection hid the window
    DWORD launched_pid_ = 0;          // emulator process this backend started
    std::atomic<bool> exiting_{false};  // restore_window() ran: never hide again
    headless::Window headless_;         // stateless: the hide state is shared by every process
    HWND hwnd_ = nullptr;
    HANDLE proc_ = nullptr;
    DWORD pid_ = 0;
    uintptr_t core_ = 0;  // address of the CSimU8core global in the emulator process
};

}  // namespace fx
