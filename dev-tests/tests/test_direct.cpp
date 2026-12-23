// Live test of the direct backend. Skips (exit 0) when the emulator is not open.
// Presses AC 1 + 2 = and expects the displayed VRAM bytes to equal tests/fixtures/vram_1plus2.bin.
#include <windows.h>

#include <cstring>

#include "common/lcd.h"
#include "mcp/backend_direct.h"
#include "tests/check.h"

int main() {
    if (!FindWindowW(nullptr, L"fx-580VN X Emulator")) {
        std::printf("test_direct: SKIP (emulator not open)\n");
        return 0;
    }
    timeBeginPeriod(1);
    fx::DirectBackend be;
    const fx::Status st = be.status();
    CHECK(st.connected);
    if (!st.connected) {
        std::fprintf(stderr, "status: %s\n", st.detail.c_str());
        return test_result("test_direct");
    }
    try {
        for (const char* k : {"AC", "1", "+", "2", "="}) {
            const fx::KeyDef* key = fx::find_key(k);
            CHECK(key != nullptr);
            const fx::PressResult r = be.press(*key, 5000);
            CHECK(r.accepted);
            std::printf("  %-3s accepted=%d %d ms\n", k, r.accepted, r.ms);
        }
        CHECK(be.wait_idle(3000));
        auto vram = be.read_memory(fx::kVramAddr, fx::kVramSize);
        auto want = read_file("tests/fixtures/vram_1plus2.bin");
        CHECK(vram.size() == want.size());
        // Compare only what the LCD shows: bytes 0-23 of each 32-byte row. The firmware leaves stale data
        // in bytes 24-31 after wide screens (seen 2026-12-12), and nothing displays them.
        for (auto* buf : {&vram, &want})
            for (size_t i = 0; i < buf->size(); ++i)
                if (i % 32 >= 24) (*buf)[i] = 0;
        CHECK(vram == want);
        if (vram != want) std::fprintf(stderr, "screen now:\n%s", fx::to_ascii(fx::decode_vram(vram.data())).c_str());

        // reads across the 0x10000 boundary and in the extended area work
        CHECK(be.read_memory(0xFFFE, 4).size() == 4);
        CHECK(be.read_memory(0x48E00, 1)[0] == 1);  // idle: firmware waits for a key
        bool threw = false;
        try { be.read_memory(0x90000, 1); } catch (const fx::Error&) { threw = true; }
        CHECK(threw);

        // the same key twice in a row must be detected both times (KI/KO already equal before the click)
        for (const char* k : {"7", "7", "7", "AC"}) {
            const fx::PressResult r = be.press(*fx::find_key(k), 5000);
            CHECK(r.accepted);
            std::printf("  %-3s accepted=%d %d ms\n", k, r.accepted, r.ms);
        }
        // a zero timeout succeeds when already idle (3 tries: a periodic firmware wake may interrupt one)
        int zero_ok = 0;
        for (int i = 0; i < 3; ++i) zero_ok += be.wait_idle(0);
        CHECK(zero_ok >= 1);
    } catch (const fx::Error& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        ++g_failures;
    }
    return test_result("test_direct");
}
