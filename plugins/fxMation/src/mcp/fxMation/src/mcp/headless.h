// Headless mode: keep the emulator window off-screen so an AI can drive it without covering the
// user's screen. Measured on the live emulator:
//  - ShowWindow(SW_HIDE): memory reads still work, but clicked keys are NOT accepted.
//  - Minimized: works, but click() has to restore the window (it would pop up).
//  - Shown but moved far off-screen: keys are accepted at normal speed and the LCD is correct.
// So hiding = tool window (no taskbar button, not in Alt+Tab) moved to (-20000, -20000), still shown.
#pragma once
#include <windows.h>

#include <cstdint>

namespace fx::headless {

constexpr int kOffScreen = -20000;  // top-left corner of a hidden window (far outside any monitor)

// ---- Pure helpers (no window needed; unit-tested) ----

// Extended style of a hidden window: a tool window without the app-window flag.
LONG_PTR hidden_exstyle(LONG_PTR ex);
// Extended style that gives a window its taskbar button back (used when nothing was saved).
LONG_PTR shown_exstyle(LONG_PTR ex);
// Whether two rects share at least one pixel.
bool overlaps(const RECT& a, const RECT& b);
// Where show() puts the window's top-left corner: the given (saved or current) position when there
// is one and it is on a monitor, else the top-left corner of the primary monitor's work area.
POINT restore_origin(const RECT* saved, bool saved_on_monitor, const RECT& primary_work);
// Whether a window looks hidden by fxMation: not shown (a hide cut off between SW_HIDE and the
// show), or a tool window on no monitor (a server that never got to show it again, e.g. killed).
bool looks_hidden(LONG_PTR ex, bool visible, bool on_monitor);
// Whether a server that does not want the window hidden should bring it back when it connects.
bool auto_show_on_connect(bool want_hidden, LONG_PTR ex, bool visible, bool on_monitor);
// Whether a server that does not hide should bring back, on connect, a window that looks hidden:
// only when no live process holds the shared hidden flag (hider_pid 0 = none; a dead hider is a
// killed server). A window a live process (the dashboard, another server) hid stays hidden.
bool should_auto_show(bool looks_hidden, uint32_t hider_pid, bool hider_alive);

// ---- Win32 queries ----

// Whether any part of r is on a monitor (MonitorFromRect with MONITOR_DEFAULTTONULL).
bool on_monitor(const RECT& r);
// Work area of the primary monitor (screen minus taskbar).
RECT primary_work_area();

struct WindowInfo {
    bool visible = false;     // IsWindowVisible
    bool minimized = false;   // IsIconic
    bool on_screen = false;   // shown, not minimized, and some part of it on a monitor
    bool tool_window = false; // WS_EX_TOOLWINDOW: no taskbar button
    RECT rect{};              // GetWindowRect (screen coordinates)
};
WindowInfo query(HWND h);
// looks_hidden() for a real window.
bool looks_hidden(HWND h);

// The process that hid h (fxMation's shared hidden flag is set for h), or 0. It may have exited.
uint32_t hider_pid(HWND h);

// Hides and shows one window, remembering what it looked like before. The state (hidden flag, saved
// look, hider pid) lives in the block every fxMation process shares (emulator_lock.h), under its
// mutex: what one process hid, another sees, keeps off-screen and can show. "fxMation" below means
// any Window object in any process.
class Window {
public:
    // Moves h off-screen as a tool window, still shown, and makes this process the hider. The first
    // call saves h's rect and extended style (hiding twice keeps the first ones). A minimized or
    // maximized window is restored to its normal size first (it flashes once). Returns whether
    // anything changed.
    bool hide(HWND h);
    // Restores the saved extended style and position (or the primary work area's top-left when the
    // saved one is gone or no longer on a monitor) and shows h without activating it (a window that
    // was maximized is maximized again), then clears the shared state. Also brings back a window
    // left hidden with nothing saved (every fxMation process exited): it gets its taskbar button back
    // and keeps its place if that is on a monitor. A window fxMation did not hide that is already on
    // screen is left alone (not un-maximized). Returns whether anything changed.
    bool show(HWND h);
    // If fxMation hid h and something brought it back (restored from minimized, moved), puts it
    // off-screen again. Returns whether it had to.
    bool keep_off_screen(HWND h);
    // Whether fxMation hid h and has not shown it again.
    bool hid(HWND h) const;
    // The window fxMation hid, if any (it may have closed since).
    HWND hidden_window() const;
};

}  // namespace fx::headless
