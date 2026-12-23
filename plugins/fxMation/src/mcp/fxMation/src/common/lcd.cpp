#include "common/lcd.h"

namespace fx {

// Byte offsets in VRAM row 0 that hold the 20 status icons (bit 0 of each byte).
static constexpr uint8_t kIconOffsets[kIconCount] = {0x00, 0x01, 0x02, 0x03, 0x05, 0x06, 0x07,
                                                     0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0F,
                                                     0x10, 0x11, 0x12, 0x13, 0x15, 0x16};
static const char* const kIconNames[kIconCount] = {"S",   "A",   "M", "STO", "Math", "D", "R",
                                                   "G",   "FIX", "SCI", "E", "i",  "∠", "⇩",
                                                   "◀", "▼", "▲", "▶", "▌▌", "☀"};

Lcd decode_vram(const uint8_t* vram) {
    Lcd lcd;
    for (int i = 0; i < kIconCount; ++i) lcd.icons[i] = (vram[kIconOffsets[i]] & 1) != 0;
    for (int y = 0; y < kLcdH; ++y) {
        const uint8_t* row = vram + (y + 1) * 32;
        for (int x = 0; x < kLcdW; ++x)
            lcd.px[y * kLcdW + x] = (row[x >> 3] >> (7 - (x & 7))) & 1;
    }
    return lcd;
}

const char* icon_name(int i) { return (i >= 0 && i < kIconCount) ? kIconNames[i] : "?"; }

std::string icons_text(const Lcd& lcd) {
    std::string out;
    for (int i = 0; i < kIconCount; ++i) {
        if (!lcd.icons[i]) continue;
        if (!out.empty()) out += ' ';
        out += kIconNames[i];
    }
    return out.empty() ? "(none)" : out;
}

std::string to_ascii(const Lcd& lcd, bool trim) {
    auto blank = [&](int y) {
        for (int x = 0; x < kLcdW; ++x)
            if (lcd.at(x, y)) return false;
        return true;
    };
    int y0 = 0, y1 = kLcdH - 1;
    if (trim) {
        while (y0 <= y1 && blank(y0)) ++y0;
        while (y1 >= y0 && blank(y1)) --y1;
    }
    std::string out;
    for (int y = y0; y <= y1; ++y) {
        for (int x = 0; x < kLcdW; ++x) out += lcd.at(x, y) ? '#' : '.';
        out += '\n';
    }
    return out;
}

}  // namespace fx
