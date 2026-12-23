// Cross-process calculator lock (mcp/emulator_lock.*): threads and processes take turns, the busy
// message names the holder, a crashed holder's lock is taken over, peek/other_active report it, the
// object names and block layout match the literals the local proxy plugin also checks, and a block of
// another layout version is refused.
// Child modes (the test starts this exe again; the last argument is the object name suffix):
//   --hold <ms> <suffix>      take the lock as "dashboard", hold it <ms> (touching it every 200 ms),
//                             release it, stay alive kLinger ms more, exit
//   --hold-and-die <suffix>   take the lock, then TerminateProcess(self) without releasing it
#include <windows.h>

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>

#include "mcp/backend.h"
#include "mcp/emulator_lock.h"
#include "mcp/tools.h"
#include "tests/check.h"

namespace {

// Backend without an emulator: counts presses (fx_press with screen:false reads no memory).
class CountingBackend : public fx::Backend {
public:
    int presses = 0;
    std::string name() const override { return "counting"; }
    fx::Status status() override { return {}; }
    fx::PressResult press(const fx::KeyDef&, int) override {
        ++presses;
        return {true, 1};
    }
    bool wait_idle(int) override { return true; }
    std::vector<uint8_t> read_memory(uint32_t, uint32_t n) override { return std::vector<uint8_t>(n, 0); }
    bool reset(int) override { return true; }
};

std::wstring g_suffix;  // object name suffix shared with the child processes
constexpr DWORD kLinger = 1500;  // how long a --hold child stays alive after its release

struct Child {
    PROCESS_INFORMATION pi{};
    ~Child() {
        if (pi.hProcess) {
            WaitForSingleObject(pi.hProcess, 10000);
            CloseHandle(pi.hProcess);
            CloseHandle(pi.hThread);
        }
    }
    void wait_exit() const { WaitForSingleObject(pi.hProcess, 10000); }
};

// Start this exe again with the given child-mode arguments (the suffix is appended).
bool spawn(const std::wstring& args, Child& child) {
    wchar_t self[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    std::wstring cmd = L"\"" + std::wstring(self) + L"\" " + args + L" " + g_suffix;
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    return CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &child.pi) != 0;
}

// Wait (up to 5 s) until another process holds the lock.
bool wait_held_by_other() {
    for (int i = 0; i < 500; ++i) {
        if (fx::peek_lock().held_by_other) return true;
        Sleep(10);
    }
    return false;
}

void no_overlap() {
    std::atomic<int> inside{0};
    std::atomic<int> worst{0};
    auto worker = [&] {
        for (int i = 0; i < 50; ++i) {
            fx::EmulatorLock lock;
            const int now = ++inside;
            if (now > worst) worst = now;
            std::this_thread::sleep_for(std::chrono::microseconds(200));
            --inside;
        }
    };
    std::thread a(worker), b(worker);
    a.join();
    b.join();
    CHECK(worst.load() == 1);
}

void busy_message() {
    Child child;
    CHECK(spawn(L"--hold 1500", child));
    CHECK(wait_held_by_other());
    std::string what;
    try {
        fx::EmulatorLock lock(200);
    } catch (const fx::Error& e) {
        what = e.what();
    }
    CHECK(what == "the calculator is busy (used by dashboard, pid " + std::to_string(child.pi.dwProcessId) + ")");
    child.wait_exit();
}

void abandoned_mutex_is_taken() {
    Child child;
    CHECK(spawn(L"--hold-and-die", child));
    child.wait_exit();
    DWORD code = 0;
    GetExitCodeProcess(child.pi.hProcess, &code);
    CHECK(code == 7);  // the child died holding the lock (exit code of its TerminateProcess)
    CHECK(!fx::peek_lock().held_by_other);  // a dead holder's pid does not count
    bool taken = false;
    try {
        fx::EmulatorLock lock(2000);
        taken = true;
    } catch (const fx::Error&) {
    }
    CHECK(taken);
    CHECK(!fx::peek_lock().held_by_other);
}

void peek_and_active() {
    Child child;
    CHECK(spawn(L"--hold 1500", child));
    CHECK(wait_held_by_other());
    const fx::LockInfo info = fx::peek_lock();
    CHECK(info.held_by_other);
    CHECK(info.owner == "dashboard");
    CHECK(info.pid == child.pi.dwProcessId);
    CHECK(fx::other_active());
    // Released, but the child still runs: its activity stays recent for within_ms.
    bool released = false;
    for (int i = 0; i < 500 && !released; ++i) {
        released = !fx::peek_lock().held_by_other;
        if (!released) Sleep(10);
    }
    CHECK(released);
    CHECK(WaitForSingleObject(child.pi.hProcess, 0) == WAIT_TIMEOUT);  // alive (lingering)
    CHECK(fx::peek_lock().last_pid == child.pi.dwProcessId);
    CHECK(fx::other_active());
    Sleep(300);  // the child's last touch is now >= 300 ms old
    CHECK(fx::other_active());
    CHECK(!fx::other_active(100));
    child.wait_exit();
    CHECK(!fx::other_active());  // an exited process is not active, however recent
}

// Threads of one process never count as "other", whatever owner name each used.
void same_process_is_not_other() {
    std::atomic<int> stage{0};
    std::thread holder([&] {
        fx::set_lock_owner("dashboard");
        fx::EmulatorLock lock;
        lock.touch();
        stage = 1;
        while (stage.load() != 2) Sleep(5);
    });
    while (stage.load() != 1) Sleep(5);
    fx::set_lock_owner("mcp");  // the holder thread already wrote its name into the block
    CHECK(fx::peek_lock().owner == "dashboard");
    CHECK(!fx::peek_lock().held_by_other);
    CHECK(!fx::other_active());
    stage = 2;
    holder.join();
    CHECK(fx::peek_lock().last_pid == GetCurrentProcessId());
    CHECK(!fx::other_active());
}

// fx_press waits for another process's turn to end before pressing, then is the holder itself.
void tools_wait_their_turn() {
    Child child;
    CHECK(spawn(L"--hold 1500", child));
    CHECK(wait_held_by_other());
    CountingBackend be;
    fx::FxTools tools(be);
    const auto t0 = std::chrono::steady_clock::now();
    const fx::json r = tools.call_tool("fx_press", {{"keys", {"1", "+", "2"}}, {"screen", false}});
    const auto waited = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    CHECK(!r.value("isError", false));
    CHECK(be.presses == 3);
    CHECK(waited >= 500);  // the child held the lock for ~1.5 s after we saw it
    const fx::LockInfo info = fx::peek_lock();
    CHECK(info.owner == "mcp");
    CHECK(info.pid == 0);
    child.wait_exit();
}

void recursive() {
    bool done = false;
    {
        fx::EmulatorLock outer(200);
        fx::EmulatorLock inner(200);
        const uint32_t version = fx::with_shared_block([](fx::SharedBlock& b) { return b.version; });
        CHECK(version == 1);
        CHECK(fx::peek_lock().pid == GetCurrentProcessId());
        CHECK(!fx::peek_lock().held_by_other);  // our own process is not "other"
        done = true;
    }
    CHECK(done);
    CHECK(fx::peek_lock().pid == 0);  // the outermost release clears the holder
}

// A block written by a process with another layout (version neither 0 = fresh nor 1) is refused by
// every lock call, and the mutex is released again (a second thread gets the same error, not "busy").
void version_mismatch() {
    const std::string expected = "calculator lock version mismatch (found 2, expected 1)";
    fx::detail::shared_block().version = 2;
    auto lock_error = [] {
        try {
            fx::EmulatorLock lock(200);
        } catch (const fx::Error& e) {
            return std::string(e.what());
        }
        return std::string("no error");
    };
    CHECK(lock_error() == expected);
    std::string guarded;
    try {
        fx::with_shared_block([](fx::SharedBlock&) { return 0; });
    } catch (const fx::Error& e) {
        guarded = e.what();
    }
    CHECK(guarded == expected);
    std::string other_thread;
    std::thread t([&] { other_thread = lock_error(); });
    t.join();
    CHECK(other_thread == expected);  // not "the calculator is busy": the mutex was released
    CHECK(fx::peek_lock().pid == 0);

    fx::detail::shared_block().version = 0;  // fresh block: the first lock sets the version
    CHECK(lock_error() == "no error");
    CHECK(fx::detail::shared_block().version == 1);
}

// A block written with another layout version: peek_lock() reports version_ok = false and nothing else
// (no stale owner or pid), and other_active() does not call that "busy".
void peek_version_unknown() {
    fx::SharedBlock& b = fx::detail::shared_block();
    const fx::SharedBlock saved = b;
    b.version = 9;
    std::memcpy(b.owner, "garbage-owner!!", 16);
    b.owner_pid = 4;  // a live system pid, as stale data could hold
    b.last_pid = 4;
    b.last_ms = GetTickCount64();
    const fx::LockInfo info = fx::peek_lock();
    CHECK(!info.version_ok && info.version == 9);
    CHECK(info.owner.empty() && info.pid == 0 && !info.held_by_other);
    CHECK(!fx::other_active(60000));
    b = saved;
    CHECK(fx::peek_lock().version_ok);
}

// The object names and the block layout as literals: the local proxy plugin checks the same values,
// so a process of either plugin finds and reads the other's lock (same names, same bytes).
void layout_literals() {
    HANDLE m = OpenMutexW(SYNCHRONIZE, FALSE, (L"Local\\fxMation-emulator" + g_suffix).c_str());
    CHECK(m != nullptr);
    if (m) CloseHandle(m);
    HANDLE map = OpenFileMappingW(FILE_MAP_READ, FALSE, (L"Local\\fxMation-emulator-owner" + g_suffix).c_str());
    CHECK(map != nullptr);
    if (!map) return;
    const auto* raw = static_cast<const uint8_t*>(MapViewOfFile(map, FILE_MAP_READ, 0, 0, 96));
    CHECK(raw != nullptr);
    if (!raw) {
        CloseHandle(map);
        return;
    }
    auto u32 = [&](size_t off) {
        uint32_t v;
        std::memcpy(&v, raw + off, 4);
        return v;
    };
    auto u64 = [&](size_t off) {
        uint64_t v;
        std::memcpy(&v, raw + off, 8);
        return v;
    };
    const uint32_t me = GetCurrentProcessId();
    {
        fx::set_lock_owner("mcp");
        fx::EmulatorLock lock;
        lock.touch();
        CHECK(u32(0) == 1);                                                  // version
        CHECK(std::string(reinterpret_cast<const char*>(raw + 4)) == "mcp");  // owner[16]
        CHECK(u32(20) == me);                                                // owner_pid
        CHECK(u64(24) != 0 && u64(32) >= u64(24));                           // since_ms, last_ms
        CHECK(u32(40) == me);                                                // last_pid
        fx::with_shared_block([](fx::SharedBlock& b) {
            b.headless.hidden = 1;
            b.headless.saved = 2;
            b.headless.maximized = 3;
            b.headless.hider_pid = 0x11223344;
            b.headless.hwnd = 0x0102030405060708ull;
            b.headless.rect = RECT{-5, 6, 7, 8};
            b.headless.exstyle = 0x50100;
            return 0;
        });
        CHECK(u32(48) == 1 && u32(52) == 2 && u32(56) == 3 && u32(60) == 0x11223344);
        CHECK(u64(64) == 0x0102030405060708ull);
        CHECK(int32_t(u32(72)) == -5 && u32(76) == 6 && u32(80) == 7 && u32(84) == 8);
        CHECK(int64_t(u64(88)) == 0x50100);
        fx::with_shared_block([](fx::SharedBlock& b) {
            b.headless = fx::SharedHeadless{};
            return 0;
        });
    }
    CHECK(u32(20) == 0);  // released
    UnmapViewOfFile(raw);
    CloseHandle(map);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 4 && std::strcmp(argv[1], "--hold") == 0) {
        fx::set_lock_names_for_test(std::wstring(argv[3], argv[3] + std::strlen(argv[3])));
        fx::set_lock_owner("dashboard");
        {
            fx::EmulatorLock lock;
            for (int left = std::atoi(argv[2]); left > 0; left -= 200) {
                Sleep(DWORD(left < 200 ? left : 200));
                lock.touch();
            }
        }
        Sleep(kLinger);
        return 0;
    }
    if (argc == 3 && std::strcmp(argv[1], "--hold-and-die") == 0) {
        fx::set_lock_names_for_test(std::wstring(argv[2], argv[2] + std::strlen(argv[2])));
        fx::set_lock_owner("dashboard");
        fx::EmulatorLock lock;
        TerminateProcess(GetCurrentProcess(), 7);
        return 1;  // not reached
    }

    g_suffix = L"-t" + std::to_wstring(GetCurrentProcessId());
    fx::set_lock_names_for_test(g_suffix);
    no_overlap();
    busy_message();
    abandoned_mutex_is_taken();
    peek_and_active();
    same_process_is_not_other();
    tools_wait_their_turn();
    recursive();
    layout_literals();
    version_mismatch();
    peek_version_unknown();
    return test_result("test_emulator_lock");
}
