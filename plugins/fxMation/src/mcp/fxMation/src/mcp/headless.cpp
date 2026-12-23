#include "mcp/headless.h"

#include "mcp/emulator_lock.h"

namespace fx::headless {

LONG_PTR hidden_exstyle(LONG_PTR ex) { return (ex | WS_EX_TOOLWINDOW) & ~LONG_PTR(WS_EX_APPWINDOW); }

LONG_PTR shown_exstyle(LONG_PTR ex) { return (ex & ~LONG_PTR(WS_EX_TOOLWINDOW)) | WS_EX_APPWINDOW; }

bool overlaps(const RECT& a, const RECT& b) {
    return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;
}

POINT restore_origin(const RECT* saved, bool saved_on_monitor, const RECT& primary_work) {
    if (saved && saved_on_monitor) return {saved->left, saved->top};
    return {primary_work.left, primary_work.top};
}

bool looks_hidden(LONG_PTR ex, bool visible, bool on_monitor) {
    return !visible || ((ex & WS_EX_TOOLWINDOW) != 0 && !on_monitor);
}

bool auto_show_on_connect(bool want_hidden, LONG_PTR ex, bool visible, bool on_monitor) {
    return !want_hidden && looks_hidden(ex, visible, on_monitor);
}

bool should_auto_show(bool looks_hidden, uint32_t hider_pid, bool hider_alive) {
    return looks_hidden && (hider_pid == 0 || !hider_alive);
}

bool on_monitor(const RECT& r) {
    if (r.right <= r.left || r.bottom <= r.top) return false;  // MonitorFromRect would still pick one
    return MonitorFromRect(&r, MONITOR_DEFAULTTONULL) != nullptr;
}

RECT primary_work_area() {
    RECT work{0, 0, 0, 0};
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi)) work = mi.rcWork;
    return work;
}

WindowInfo query(HWND h) {
    WindowInfo w;
    if (!h || !IsWindow(h)) return w;
    w.visible = IsWindowVisible(h) != FALSE;
    w.minimized = IsIconic(h) != FALSE;
    w.tool_window = (GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) != 0;
    GetWindowRect(h, &w.rect);
    w.on_screen = w.visible && !w.minimized && on_monitor(w.rect);
    return w;
}

bool looks_hidden(HWND h) {
    if (!h || !IsWindow(h)) return false;
    const WindowInfo w = query(h);
    return looks_hidden(GetWindowLongPtrW(h, GWL_EXSTYLE), w.visible, on_monitor(w.rect));
}

namespace {

// Restores a minimized or maximized window to its normal size and position without activating it:
// keys need a normal window, and a maximized one cannot be moved. Returns whether it was maximized.
bool unminimize_unmaximize(HWND h, bool& changed) {
    if (IsIconic(h)) {
        ShowWindow(h, SW_SHOWNOACTIVATE);
        changed = true;
    }
    if (IsZoomed(h)) {  // also when it was maximized before it was minimized
        ShowWindow(h, SW_SHOWNOACTIVATE);
        changed = true;
        return true;
    }
    return false;
}

// Changing whether a window has a taskbar button only takes effect while it is hidden.
void apply(HWND h, LONG_PTR exstyle, HWND z_after, POINT at, UINT flags, int show_cmd) {
    ShowWindow(h, SW_HIDE);
    SetWindowLongPtrW(h, GWL_EXSTYLE, exstyle);
    SetWindowPos(h, z_after, at.x, at.y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | flags);
    ShowWindow(h, show_cmd);
}

// Window handles are the same in every process (and fit in 32 bits), so the block stores them as numbers.
uint64_t handle_key(HWND h) { return uint64_t(reinterpret_cast<uintptr_t>(h)); }
HWND handle_of(uint64_t key) { return reinterpret_cast<HWND>(uintptr_t(key)); }

bool hidden_for(const SharedHeadless& s, HWND h) { return s.hidden != 0 && h && s.hwnd == handle_key(h); }

}  // namespace

uint32_t hider_pid(HWND h) {
    return with_shared_block([&](SharedBlock& b) { return hidden_for(b.headless, h) ? b.headless.hider_pid : 0u; });
}

bool Window::hid(HWND h) const {
    return with_shared_block([&](SharedBlock& b) { return hidden_for(b.headless, h); });
}

HWND Window::hidden_window() const {
    return with_shared_block([](SharedBlock& b) { return b.headless.hidden ? handle_of(b.headless.hwnd) : nullptr; });
}

bool Window::hide(HWND h) {
    if (!h || !IsWindow(h)) return false;
    return with_shared_block([&](SharedBlock& b) {
        SharedHeadless& s = b.headless;
        if (s.hwnd != handle_key(h)) {  // another window (the emulator was restarted): forget the old one
            s = SharedHeadless{};
            s.hwnd = handle_key(h);
        }
        bool changed = false;
        const bool was_maximized = unminimize_unmaximize(h, changed);
        const LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
        RECT rc{};
        GetWindowRect(h, &rc);
        const bool visible_part = on_monitor(rc);
        if (!s.saved) {
            // The tool-window bit is set only by an earlier hide that was never undone: show() then
            // gives the taskbar button back (and, when the saved place is on no monitor, uses the
            // primary one).
            s.exstyle = (ex & WS_EX_TOOLWINDOW) != 0 ? shown_exstyle(ex) : ex;
            s.rect = rc;
            s.maximized = was_maximized ? 1 : 0;
            s.saved = 1;
        }
        s.hidden = 1;
        s.hider_pid = GetCurrentProcessId();  // the last process to hide is the one that shows on exit
        if (IsWindowVisible(h) && !visible_part && ex == hidden_exstyle(ex)) return changed;
        apply(h, hidden_exstyle(ex), nullptr, POINT{kOffScreen, kOffScreen}, SWP_NOZORDER, SW_SHOWNOACTIVATE);
        return true;
    });
}

bool Window::show(HWND h) {
    if (!h || !IsWindow(h)) return false;
    return with_shared_block([&](SharedBlock& b) {
        SharedHeadless& s = b.headless;
        const bool ours = s.saved && s.hwnd == handle_key(h);
        bool changed = false;
        // Un-minimize first: a minimized window would otherwise be restored to its normal position
        // after the move below (for a hidden window that position is off-screen). A window fxMation
        // did not hide is only un-minimized: the user may have maximized it.
        if (ours) {
            unminimize_unmaximize(h, changed);
        } else if (IsIconic(h)) {
            ShowWindow(h, SW_SHOWNOACTIVATE);
            changed = true;
        }
        const WindowInfo w = query(h);
        if (!ours && w.on_screen && !w.tool_window) return changed;  // nothing to bring back
        const LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
        const LONG_PTR target_ex = ours ? LONG_PTR(s.exstyle) : (w.tool_window ? shown_exstyle(ex) : ex);
        const RECT place = ours ? s.rect : w.rect;
        const POINT at = restore_origin(&place, on_monitor(place), primary_work_area());
        // A window that was maximized is maximized again (this activates it: Windows has no
        // "maximize without activating").
        apply(h, target_ex, HWND_TOP, at, 0, ours && s.maximized ? SW_SHOWMAXIMIZED : SW_SHOWNOACTIVATE);
        if (s.hwnd == handle_key(h)) s.hidden = s.saved = s.maximized = s.hider_pid = 0;
        return true;
    });
}

bool Window::keep_off_screen(HWND h) {
    if (!h || !IsWindow(h)) return false;
    return with_shared_block([&](SharedBlock& b) {
        if (!hidden_for(b.headless, h)) return false;
        bool changed = false;
        unminimize_unmaximize(h, changed);  // restores to the normal position, which is off-screen
        const WindowInfo w = query(h);
        const LONG_PTR ex = GetWindowLongPtrW(h, GWL_EXSTYLE);
        if (w.visible && !on_monitor(w.rect) && ex == hidden_exstyle(ex)) return changed;
        apply(h, hidden_exstyle(ex), nullptr, POINT{kOffScreen, kOffScreen}, SWP_NOZORDER, SW_SHOWNOACTIVATE);
        return true;
    });
}

}  // namespace fx::headless
