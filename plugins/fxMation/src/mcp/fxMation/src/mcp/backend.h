// Backend interface: how fxMation-mcp reaches the emulator. Errors are thrown as fx::Error.
#pragma once
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "common/keys.h"

namespace fx {

struct Error : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct Status {
    bool connected = false;
    std::string backend;
    uint32_t pid = 0;
    int cpu_state = -1;   // 0 run, 1 HALT, 2 STOP
    int mailbox = -1;     // byte at 0x48E00 (1 = firmware waiting for a key)
    bool idle = false;    // waiting for a key
    std::string detail;   // free text (window size, scale, ...)
};

struct PressResult {
    bool accepted = false;   // the firmware received this key (KI/KO seen at 0x48E01/02)
    int ms = 0;              // time until idle again
};

// The emulator window as fx_headless reports it.
struct WindowState {
    bool changed = false;             // hide/show: whether the window had to change
    bool on_screen = false;           // shown, not minimized, and partly on a monitor
    bool minimized = false;
    bool headless = false;            // the server keeps the window off-screen (--headless / fx_headless hide)
    bool hidden_by_server = false;    // an fxMation process (this server, another one or the dashboard)
                                      // hid it and none has shown it again (shared state)
    bool launched_by_server = false;  // this server started the emulator (--launch)
    int left = 0, top = 0, width = 0, height = 0;  // window rect, screen pixels
};

class Backend {
public:
    virtual ~Backend() = default;
    virtual std::string name() const = 0;
    virtual Status status() = 0;
    // Press one key and wait (up to timeout_ms) until the firmware is idle again.
    virtual PressResult press(const KeyDef& key, int timeout_ms) = 0;
    // Wait until the firmware waits for a key. Returns false on timeout.
    virtual bool wait_idle(int timeout_ms) = 0;
    // Read simulated data memory. Callers check the allowed ranges.
    virtual std::vector<uint8_t> read_memory(uint32_t addr, uint32_t n) = 0;
    // Press ON (the emulator resets the CPU) and wait for idle.
    virtual bool reset(int timeout_ms) = 0;
    // Headless: move the emulator window off-screen (keys and screen reads keep working), bring it
    // back, or report where it is. Backends without a window throw.
    virtual WindowState hide_window() { throw Error(name() + " backend has no emulator window to hide"); }
    virtual WindowState show_window() { throw Error(name() + " backend has no emulator window to show"); }
    virtual WindowState window_state() { throw Error(name() + " backend has no emulator window"); }
};

}  // namespace fx
