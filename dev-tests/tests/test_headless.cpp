// Headless mode (src/mcp/headless.*): the pure helpers, then hide/show/keep_off_screen on a small
// window this test creates itself, with the hide state in a shared block of the test's own (as two
// processes share it). Never touches the emulator window.
#ifndef NOMINMAX  // MSVC builds already define it on the command line
#define NOMINMAX
#endif
#include <windows.h>

#include <string>

#include "mcp/backend_direct.h"
#include "mcp/emulator_lock.h"
#include "mcp/headless.h"
#include "tests/check.h"

namespace hl = fx::headless;

namespace {

constexpr LONG_PTR kEmulatorExStyle = 0x50100;  // measured on the live emulator

bool same_origin(const RECT& r, POINT p) { return r.left == p.x && r.top == p.y; }

LONG_PTR exstyle(HWND h) { return GetWindowLongPtrW(h, GWL_EXSTYLE); }

void test_pure() {
    const LONG_PTR hidden = hl::hidden_exstyle(kEmulatorExStyle);
    CHECK((hidden & WS_EX_TOOLWINDOW) != 0 && (hidden & WS_EX_APPWINDOW) == 0);
    CHECK((hidden & ~LONG_PTR(WS_EX_TOOLWINDOW)) == (kEmulatorExStyle & ~LONG_PTR(WS_EX_APPWINDOW)));
    CHECK(hl::shown_exstyle(hidden) == kEmulatorExStyle);
    CHECK(hl::hidden_exstyle(hidden) == hidden);  // hiding twice changes nothing

    const RECT a{0, 0, 100, 100};
    CHECK(hl::overlaps(a, RECT{50, 50, 150, 150}));
    CHECK(hl::overlaps(a, RECT{-10, -10, 1, 1}));
    CHECK(!hl::overlaps(a, RECT{100, 0, 200, 100}));  // touching edges share no pixel
    CHECK(!hl::overlaps(a, RECT{0, 100, 100, 200}));
    CHECK(!hl::overlaps(a, RECT{-20000, -20000, -19500, -19000}));

    const RECT work{10, 20, 1910, 1040};
    const RECT saved{300, 400, 700, 1200};
    CHECK(hl::restore_origin(&saved, true, work).x == 300 && hl::restore_origin(&saved, true, work).y == 400);
    CHECK(hl::restore_origin(&saved, false, work).x == 10 && hl::restore_origin(&saved, false, work).y == 20);
    CHECK(hl::restore_origin(nullptr, true, work).x == 10 && hl::restore_origin(nullptr, false, work).y == 20);

    CHECK(hl::looks_hidden(hidden, true, false));
    CHECK(!hl::looks_hidden(hidden, true, true));             // a tool window the user can see
    CHECK(!hl::looks_hidden(kEmulatorExStyle, true, false));  // off-screen, but not hidden by fxMation
    CHECK(!hl::looks_hidden(kEmulatorExStyle, true, true));   // a normal window
    CHECK(hl::looks_hidden(hidden, false, true));             // hide cut off after SW_HIDE
    CHECK(hl::looks_hidden(kEmulatorExStyle, false, true));   // not shown at all

    // On connect, a server that does not hide brings such a window back; a headless one does not.
    CHECK(hl::auto_show_on_connect(false, hidden, true, false));
    CHECK(hl::auto_show_on_connect(false, hidden, false, true));
    CHECK(!hl::auto_show_on_connect(true, hidden, true, false));
    CHECK(!hl::auto_show_on_connect(false, kEmulatorExStyle, true, true));
    CHECK(!hl::auto_show_on_connect(false, hidden, true, true));

    // Real monitors: the off-screen corner is on none, the primary work area is on one.
    const RECT work_area = hl::primary_work_area();
    CHECK(work_area.right > work_area.left && work_area.bottom > work_area.top);
    CHECK(hl::on_monitor(work_area));
    CHECK(!hl::on_monitor(RECT{hl::kOffScreen, hl::kOffScreen, hl::kOffScreen + 400, hl::kOffScreen + 800}));
    CHECK(!hl::on_monitor(RECT{5, 5, 5, 5}));  // empty
    CHECK(!hl::query(nullptr).visible);
}

HWND make_window(POINT at) {
    static const wchar_t* kClass = L"fxMationHeadlessTest";
    static bool registered = false;
    if (!registered) {
        WNDCLASSW wc{};
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = kClass;
        registered = RegisterClassW(&wc) != 0;
    }
    HWND h = CreateWindowExW(DWORD(kEmulatorExStyle), kClass, L"fxMation headless test", WS_OVERLAPPEDWINDOW,
                             at.x, at.y, 160, 120, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (h) ShowWindow(h, SW_SHOWNOACTIVATE);
    return h;
}

void test_window() {
    const RECT work = hl::primary_work_area();
    const POINT home{work.left + 40, work.top + 40};
    HWND h = make_window(home);
    CHECK(h != nullptr);
    if (!h) return;
    const LONG_PTR original = exstyle(h);
    CHECK(hl::query(h).on_screen);

    hl::Window w;
    CHECK(!w.hid(h) && w.hidden_window() == nullptr);
    CHECK(w.hide(h));
    hl::WindowInfo i = hl::query(h);
    CHECK(i.visible && !i.on_screen && i.tool_window && !i.minimized);
    CHECK(same_origin(i.rect, POINT{hl::kOffScreen, hl::kOffScreen}));
    CHECK((exstyle(h) & WS_EX_APPWINDOW) == 0);
    CHECK(w.hid(h) && w.hidden_window() == h);
    CHECK(!w.hide(h));            // already hidden: nothing to do, and the saved look is kept
    CHECK(!w.keep_off_screen(h));

    // Something moves it back on screen: keep_off_screen puts it away again.
    SetWindowPos(h, nullptr, home.x, home.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    CHECK(hl::query(h).on_screen);
    CHECK(w.keep_off_screen(h));
    CHECK(!hl::query(h).on_screen && same_origin(hl::query(h).rect, POINT{hl::kOffScreen, hl::kOffScreen}));

    // Minimized while hidden: restored, and still off-screen.
    ShowWindow(h, SW_SHOWMINNOACTIVE);
    CHECK(hl::query(h).minimized);
    CHECK(w.keep_off_screen(h));
    i = hl::query(h);
    CHECK(!i.minimized && i.visible && !i.on_screen);

    // show(): the original look and place, not twice.
    CHECK(w.show(h));
    i = hl::query(h);
    CHECK(i.on_screen && !i.tool_window && same_origin(i.rect, home));
    CHECK(exstyle(h) == original);
    CHECK(!w.hid(h) && w.hidden_window() == nullptr);
    CHECK(!w.show(h));
    CHECK(!w.keep_off_screen(h));  // not hidden by w any more

    // A window that was minimized when hidden: shown at its normal place.
    ShowWindow(h, SW_SHOWMINNOACTIVE);
    CHECK(w.hide(h));
    CHECK(!hl::query(h).minimized && !hl::query(h).on_screen);
    CHECK(w.show(h));
    CHECK(hl::query(h).on_screen && same_origin(hl::query(h).rect, home));

    // Saved place no longer on any monitor: shown at the primary work area's top-left.
    SetWindowPos(h, nullptr, hl::kOffScreen, hl::kOffScreen, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    CHECK(w.hide(h));  // exstyle changes, place stays
    CHECK(w.show(h));
    i = hl::query(h);
    CHECK(i.on_screen && same_origin(i.rect, POINT{work.left, work.top}));
    CHECK(exstyle(h) == original);

    // Leftover of a server that hid the window and never showed it, once every fxMation process has
    // exited (the shared block is gone, so nothing was saved): a fresh Window brings it back with a
    // taskbar button, at the work area's top-left.
    {
        hl::Window first;
        CHECK(first.hide(h));
    }
    CHECK(!hl::query(h).on_screen && hl::query(h).tool_window);
    fx::with_shared_block([](fx::SharedBlock& b) { b.headless = fx::SharedHeadless{}; });
    hl::Window second;
    CHECK(second.show(h));
    i = hl::query(h);
    CHECK(i.on_screen && !i.tool_window && same_origin(i.rect, POINT{work.left, work.top}));
    CHECK((exstyle(h) & WS_EX_APPWINDOW) != 0);
    // ...and hiding such a leftover again saves a shown look, not the hidden one.
    SetWindowLongPtrW(h, GWL_EXSTYLE, hl::hidden_exstyle(exstyle(h)));
    SetWindowPos(h, nullptr, hl::kOffScreen, hl::kOffScreen, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    hl::Window third;
    third.hide(h);
    CHECK(third.show(h));
    CHECK(!hl::query(h).tool_window && hl::query(h).on_screen);

    // Maximized: hidden at its normal size, maximized again by show().
    ShowWindow(h, SW_SHOWMAXIMIZED);
    CHECK(IsZoomed(h));
    hl::Window fourth;
    CHECK(fourth.hide(h));
    CHECK(!IsZoomed(h) && !hl::query(h).on_screen);
    CHECK(fourth.show(h));
    CHECK(IsZoomed(h) && hl::query(h).on_screen);

    // A window the user maximized and nothing hid: show() leaves it maximized.
    ShowWindow(h, SW_SHOWMAXIMIZED);
    {
        hl::Window untouched;
        CHECK(!untouched.show(h));
        CHECK(IsZoomed(h) && hl::query(h).on_screen && !hl::looks_hidden(h));
    }
    ShowWindow(h, SW_SHOWNOACTIVATE);  // back to its normal size
    CHECK(!IsZoomed(h));
    // ...a window the user minimized and nothing hid: show() only un-minimizes it.
    ShowWindow(h, SW_SHOWMINNOACTIVE);
    {
        hl::Window untouched;
        CHECK(untouched.show(h));
        CHECK(!hl::query(h).minimized && hl::query(h).on_screen && !hl::query(h).tool_window);
    }

    // A hide cut off between SW_HIDE and the show: invisible tool window at its old place.
    SetWindowPos(h, nullptr, home.x, home.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    ShowWindow(h, SW_HIDE);
    SetWindowLongPtrW(h, GWL_EXSTYLE, hl::hidden_exstyle(exstyle(h)));
    CHECK(hl::looks_hidden(h));
    {
        hl::Window fresh;  // e.g. the next server, or --show-window
        CHECK(fresh.show(h));
        i = hl::query(h);
        CHECK(i.visible && i.on_screen && !i.tool_window && same_origin(i.rect, home));
        CHECK((exstyle(h) & WS_EX_APPWINDOW) != 0 && !hl::looks_hidden(h));
    }
    // Hiding such a window saves a shown look (taskbar button), not its tool-window bit.
    ShowWindow(h, SW_HIDE);
    SetWindowLongPtrW(h, GWL_EXSTYLE, hl::hidden_exstyle(exstyle(h)));
    {
        hl::Window fresh;
        CHECK(fresh.hide(h));
        CHECK(!hl::query(h).on_screen && hl::query(h).visible);
        CHECK(fresh.show(h));
        i = hl::query(h);
        CHECK(i.on_screen && !i.tool_window && same_origin(i.rect, home));
        CHECK((exstyle(h) & WS_EX_APPWINDOW) != 0);
    }

    // A closed window: nothing to do, no crash.
    hl::Window fifth;
    CHECK(fifth.hide(h));
    DestroyWindow(h);
    CHECK(!fifth.show(h));
    CHECK(!fifth.keep_off_screen(h));
    CHECK(!fifth.hide(nullptr));
}

// The hide state lives in the shared block, as for objects in two processes (the AI's server and the
// dashboard): what one object hid, another sees, keeps off-screen and shows.
fx::SharedHeadless shared_state() {
    return fx::with_shared_block([](fx::SharedBlock& b) { return b.headless; });
}

void two_objects_share_state() {
    const RECT work = hl::primary_work_area();
    const POINT home{work.left + 60, work.top + 60};
    HWND h = make_window(home);
    CHECK(h != nullptr);
    if (!h) return;
    hl::Window a, b;
    CHECK(a.hide(h));
    CHECK(b.hid(h) && b.hidden_window() == h);
    fx::SharedHeadless s = shared_state();
    CHECK(s.hidden == 1 && s.saved == 1 && s.hider_pid == GetCurrentProcessId());
    CHECK(s.hwnd == uint64_t(reinterpret_cast<uintptr_t>(h)));
    CHECK(!b.hide(h));  // already hidden by a: nothing to do, a's saved look is kept
    CHECK(b.show(h));   // restores the rect a saved
    const hl::WindowInfo i = hl::query(h);
    CHECK(i.on_screen && !i.tool_window && same_origin(i.rect, home));
    CHECK(!a.hid(h) && a.hidden_window() == nullptr);
    s = shared_state();
    CHECK(s.hidden == 0 && s.saved == 0 && s.hider_pid == 0);
    DestroyWindow(h);
}

void keep_off_screen_any_process_object() {
    const RECT work = hl::primary_work_area();
    HWND h = make_window(POINT{work.left + 60, work.top + 60});
    CHECK(h != nullptr);
    if (!h) return;
    hl::Window a, b;
    CHECK(a.hide(h));
    SetWindowPos(h, nullptr, 100, 100, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    CHECK(hl::query(h).on_screen);
    CHECK(b.keep_off_screen(h));
    CHECK(!hl::query(h).on_screen && same_origin(hl::query(h).rect, POINT{hl::kOffScreen, hl::kOffScreen}));
    CHECK(a.show(h));
    CHECK(!b.keep_off_screen(h));  // shown again: no object keeps it off-screen any more
    DestroyWindow(h);
}

// A reader backend (WindowMode::leave: the recorder's, the dashboard's LCD poller) in the hider process
// never touches the window when it is destroyed; the server's backend (WindowMode::show) shows it.
// Neither connects to the emulator: their destructors only run restore_window().
void reader_backend_leaves_window_hidden() {
    const RECT work = hl::primary_work_area();
    HWND h = make_window(POINT{work.left + 60, work.top + 60});
    CHECK(h != nullptr);
    if (!h) return;
    hl::Window w;
    CHECK(w.hide(h));
    { fx::DirectBackend reader(false); }
    CHECK(w.hid(h) && !hl::query(h).on_screen);
    CHECK(shared_state().hider_pid == GetCurrentProcessId());
    { fx::DirectBackend server(false, fx::WindowMode::show); }
    CHECK(!w.hid(h) && hl::query(h).on_screen);
    DestroyWindow(h);
}

void should_auto_show_rules() {
    CHECK(hl::should_auto_show(true, 0, false));      // looks hidden, nobody holds the flag
    CHECK(!hl::should_auto_show(true, 1234, true));   // a live process hid it on purpose
    CHECK(hl::should_auto_show(true, 1234, false));   // the hider died (killed server)
    CHECK(!hl::should_auto_show(false, 0, false));    // on screen: nothing to bring back
}

}  // namespace

int main() {
    SetProcessDPIAware();  // same coordinates as fxMation-mcp
    // A block of its own: never meets a real server's hide state.
    fx::set_lock_names_for_test(L"-t" + std::to_wstring(GetCurrentProcessId()));
    test_pure();
    should_auto_show_rules();
    test_window();
    two_objects_share_state();
    keep_off_screen_any_process_object();
    reader_backend_leaves_window_hidden();
    return test_result("test_headless");
}
