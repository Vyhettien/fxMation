// Decoding of the emulator's VRAM (simulated data memory 0xF800-0xFFFF, 64 rows x 32 bytes).
//   row 0     : 20 status icons, each is bit 0 of one byte (offsets in kIconOffsets)
//   rows 1..63: 192x63 dot matrix in bytes 0..23, bit 7 = leftmost dot, 1 = dark dot
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace fx {

constexpr uint32_t kVramAddr = 0xF800;
constexpr size_t kVramSize = 0x800;
constexpr int kLcdW = 192, kLcdH = 63, kIconCount = 20;

struct Lcd {
    std::array<uint8_t, kLcdW * kLcdH> px{};  // 1 = dark dot
    std::array<bool, kIconCount> icons{};
    bool at(int x, int y) const { return px[y * kLcdW + x] != 0; }
};

// vram must point to kVramSize bytes.
Lcd decode_vram(const uint8_t* vram);

// Status icon name (UTF-8), index 0..19: S A M STO Math D R G FIX SCI E i ∠ ⇩ ◀ ▼ ▲ ▶ ▌▌ ☀
const char* icon_name(int i);

// Space-separated names of the lit icons, or "(none)".
std::string icons_text(const Lcd& lcd);

// '#' for dark, '.' for light; drops blank rows at the top and bottom when trim is set.
std::string to_ascii(const Lcd& lcd, bool trim = true);

}  // namespace fx
