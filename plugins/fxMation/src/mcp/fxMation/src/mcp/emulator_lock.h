// Calculator lock shared by every fxMation process (the AI's fxMation-mcp and the dashboard), so key
// presses, resets and window hide/show from two processes take turns instead of interleaving.
//  - A named mutex (Local\fxMation-emulator) serializes them; it is recursive on one thread.
//  - A named shared-memory block (Local\fxMation-emulator-owner) says who holds it and when it was
//    last used, and holds state every process must share (the headless window state).
// A holder that crashes leaves an abandoned mutex: the next process takes it over.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <string>

namespace fx {

constexpr int kLockWaitMs = 10000;  // how long a call waits for the calculator before it fails as busy
// Layout version of SharedBlock. A process that finds another version in the block (written by a build
// with a different layout) refuses every lock call: "calculator lock version mismatch (found <v>,
// expected 1)". 0 is a fresh block; the first lock writes kLockVersion.
constexpr uint32_t kLockVersion = 1;

// Headless window state shared by every process (see headless.*).
struct SharedHeadless {
    uint32_t hidden = 0, saved = 0, maximized = 0, hider_pid = 0;
    uint64_t hwnd = 0;
    RECT rect{};
    int64_t exstyle = 0;
};

// The shared block, layout version 1. Read and written under the mutex (peek_lock() reads without it).
struct SharedBlock {
    uint32_t version;
    char owner[16];       // "mcp" | "dashboard": the last process that took the lock (kept after release)
    uint32_t owner_pid;   // != 0 while held
    uint64_t since_ms;    // GetTickCount64 when it was taken
    uint64_t last_ms;     // GetTickCount64 of the last activity (taken, or a key pressed)
    uint32_t last_pid;    // the process that wrote last_ms (kept after release, unlike owner_pid)
    SharedHeadless headless;
};

// The layout is shared with every process that opens the block, including builds of the local
// fxmation-proxy plugin, which asserts the same literal values. Changing any of them needs a new
// kLockVersion in both plugins.
static_assert(sizeof(SharedHeadless) == 48);
static_assert(offsetof(SharedHeadless, hidden) == 0);
static_assert(offsetof(SharedHeadless, saved) == 4);
static_assert(offsetof(SharedHeadless, maximized) == 8);
static_assert(offsetof(SharedHeadless, hider_pid) == 12);
static_assert(offsetof(SharedHeadless, hwnd) == 16);
static_assert(offsetof(SharedHeadless, rect) == 24);
static_assert(offsetof(SharedHeadless, exstyle) == 40);
static_assert(sizeof(SharedBlock) == 96);
static_assert(offsetof(SharedBlock, version) == 0);
static_assert(offsetof(SharedBlock, owner) == 4);
static_assert(offsetof(SharedBlock, owner_pid) == 20);
static_assert(offsetof(SharedBlock, since_ms) == 24);
static_assert(offsetof(SharedBlock, last_ms) == 32);
static_assert(offsetof(SharedBlock, last_pid) == 40);
static_assert(offsetof(SharedBlock, headless) == 48);

// Name this process writes as the owner: "mcp" (default) or "dashboard". Set it in main().
void set_lock_owner(std::string name);
// Tests: append a suffix to both object names so a test never meets a real server. Call it before
// the first lock in the process.
void set_lock_names_for_test(std::wstring suffix);

// Holds the calculator for its lifetime. Nested locks on one thread are free; only the outermost one
// waits, and writes or clears the holder in the shared block.
class EmulatorLock {
public:
    // Throws fx::Error("the calculator is busy (used by <owner>, pid <N>)") after wait_ms, and
    // fx::Error("calculator lock version mismatch ...") for a block of another layout version.
    explicit EmulatorLock(int wait_ms = kLockWaitMs);
    ~EmulatorLock();  // clears owner_pid, keeps last_ms
    EmulatorLock(const EmulatorLock&) = delete;
    EmulatorLock& operator=(const EmulatorLock&) = delete;

    void touch();  // last_ms = now, last_pid = this process: still busy (after every pressed key)
};

namespace detail {
// The shared block and the mutex guarding it (opened once per process).
SharedBlock& shared_block();
// Takes the mutex for with_shared_block (throws fx::Error when busy), releases it when destroyed.
class BlockGuard {
public:
    BlockGuard();
    ~BlockGuard();
    BlockGuard(const BlockGuard&) = delete;
    BlockGuard& operator=(const BlockGuard&) = delete;
};
}  // namespace detail

// Runs f(SharedBlock&) under the mutex (waits up to kLockWaitMs, then throws fx::Error as busy) and
// returns what f returns.
template <class F>
auto with_shared_block(F&& f) {
    detail::BlockGuard guard;
    return f(detail::shared_block());
}

struct LockInfo {
    // The block's layout version is 0 (fresh) or kLockVersion. When it is another one (a build with a
    // different layout), no other field can be trusted: they all stay at their defaults ("unknown").
    bool version_ok = true;
    uint32_t version = 0;        // as read from the block
    bool held_by_other = false;  // a live process other than this one holds the lock
    std::string owner;           // last owner name written to the block
    uint32_t pid = 0;            // holder pid, 0 when free
    uint64_t last_ms = 0;        // GetTickCount64 of the last activity
    uint32_t last_pid = 0;       // the process that wrote last_ms
};
// Whether the process still runs. A pid we may not open (access denied) exists, so it counts as alive.
bool process_alive(uint32_t pid);

// Reads the block without the mutex (never waits). A block of another layout version gives
// version_ok = false and nothing else.
LockInfo peek_lock();
// Another live process holds the lock, or another live process used it within the last within_ms.
bool other_active(int within_ms = 3000);

}  // namespace fx
