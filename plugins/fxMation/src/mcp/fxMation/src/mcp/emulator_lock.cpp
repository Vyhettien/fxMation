#include "mcp/emulator_lock.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <utility>

#include "mcp/backend.h"

namespace fx {

namespace {

std::string& owner_name() {
    static std::string name = "mcp";
    return name;
}

std::wstring& name_suffix() {
    static std::wstring suffix;
    return suffix;
}

// EmulatorLock nesting on this thread: only the outermost lock waits and writes the holder.
thread_local int t_depth = 0;

struct Objects {
    HANDLE mutex = nullptr;
    SharedBlock* block = nullptr;
};

std::string win_error(const char* what) {
    return std::string("calculator lock: ") + what + " failed (error " + std::to_string(GetLastError()) + ")";
}

Objects open_objects() {
    const std::wstring suffix = name_suffix();
    Objects o;
    o.mutex = CreateMutexW(nullptr, FALSE, (L"Local\\fxMation-emulator" + suffix).c_str());
    if (!o.mutex) throw Error(win_error("CreateMutex"));
    // Backed by the paging file and zero-filled when first created: version 0 means "not set up yet".
    HANDLE mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, DWORD(sizeof(SharedBlock)),
                                        (L"Local\\fxMation-emulator-owner" + suffix).c_str());
    if (!mapping) throw Error(win_error("CreateFileMapping"));
    void* view = MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(SharedBlock));
    if (!view) throw Error(win_error("MapViewOfFile"));
    o.block = static_cast<SharedBlock*>(view);
    return o;  // the handles stay open for the life of the process
}

Objects& objects() {
    static Objects o = open_objects();
    return o;
}

std::string block_owner(const SharedBlock& b) {
    char name[sizeof(b.owner) + 1] = {};
    std::memcpy(name, b.owner, sizeof(b.owner));  // may be mid-write when read without the mutex
    return name;
}

// Takes the mutex (recursive on one thread). A mutex left by a crashed holder counts as taken.
void acquire(int wait_ms) {
    Objects& o = objects();
    const DWORD r = WaitForSingleObject(o.mutex, DWORD(std::max(0, wait_ms)));
    SharedBlock& b = *o.block;
    if (r == WAIT_TIMEOUT)
        throw Error("the calculator is busy (used by " + block_owner(b) + ", pid " + std::to_string(b.owner_pid) + ")");
    if (r == WAIT_FAILED) throw Error(win_error("WaitForSingleObject"));
    if (b.version != 0 && b.version != kLockVersion) {
        // Another layout: none of the fields can be trusted, so refuse (and do not keep the mutex).
        const uint32_t found = b.version;
        ReleaseMutex(o.mutex);
        throw Error("calculator lock version mismatch (found " + std::to_string(found) + ", expected " +
                    std::to_string(kLockVersion) + ")");
    }
    if (r == WAIT_ABANDONED) {
        std::fprintf(stderr, "[fxMation] took over the calculator lock from a crashed process\n");
        b.owner_pid = 0;  // the dead holder no longer holds it
    }
    b.version = kLockVersion;  // a fresh block (0) gets the layout version
}

void release() { ReleaseMutex(objects().mutex); }

}  // namespace

bool process_alive(uint32_t pid) {
    HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (!h) return GetLastError() == ERROR_ACCESS_DENIED;
    const bool alive = WaitForSingleObject(h, 0) == WAIT_TIMEOUT;
    CloseHandle(h);
    return alive;
}

void set_lock_owner(std::string name) { owner_name() = std::move(name); }

void set_lock_names_for_test(std::wstring suffix) { name_suffix() = std::move(suffix); }

EmulatorLock::EmulatorLock(int wait_ms) {
    if (t_depth > 0) {
        ++t_depth;
        return;
    }
    acquire(wait_ms);
    SharedBlock& b = *objects().block;
    const std::string& name = owner_name();
    std::memset(b.owner, 0, sizeof(b.owner));
    std::memcpy(b.owner, name.data(), std::min(name.size(), sizeof(b.owner) - 1));
    b.owner_pid = b.last_pid = GetCurrentProcessId();
    b.since_ms = b.last_ms = GetTickCount64();
    t_depth = 1;
}

EmulatorLock::~EmulatorLock() {
    if (--t_depth > 0) return;
    objects().block->owner_pid = 0;
    release();
}

void EmulatorLock::touch() {
    SharedBlock& b = *objects().block;
    b.last_ms = GetTickCount64();
    b.last_pid = GetCurrentProcessId();
}

namespace detail {

SharedBlock& shared_block() { return *objects().block; }

BlockGuard::BlockGuard() { acquire(kLockWaitMs); }

BlockGuard::~BlockGuard() { release(); }

}  // namespace detail

LockInfo peek_lock() {
    const SharedBlock& b = *objects().block;
    LockInfo info;
    info.version = b.version;
    if (info.version != 0 && info.version != kLockVersion) {
        info.version_ok = false;  // another layout: the other fields would be garbage
        return info;
    }
    info.owner = block_owner(b);
    info.pid = b.owner_pid;
    info.last_ms = b.last_ms;
    info.last_pid = b.last_pid;
    info.held_by_other = info.pid != 0 && info.pid != GetCurrentProcessId() && process_alive(info.pid);
    return info;
}

bool other_active(int within_ms) {
    const LockInfo info = peek_lock();
    if (!info.version_ok) return false;
    if (info.held_by_other) return true;
    // Recent activity counts only from another process that still runs: an exited one is done.
    return info.last_pid != 0 && info.last_pid != GetCurrentProcessId() && process_alive(info.last_pid) &&
           GetTickCount64() - info.last_ms <= uint64_t(std::max(0, within_ms));
}

}  // namespace fx
