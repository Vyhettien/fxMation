// Unit tests: key table, VRAM decoding, PNG writer. Run from the repo root.
#include <algorithm>
#include <cstring>

#include "common/keys.h"
#include "common/lcd.h"
#include "common/png.h"
#include "tests/check.h"

struct Box { int x0 = 999, y0 = 999, x1 = -1, y1 = -1; };

static Box dark_box(const fx::Lcd& lcd, int ya, int yb) {
    Box b;
    for (int y = ya; y <= yb; ++y)
        for (int x = 0; x < fx::kLcdW; ++x)
            if (lcd.at(x, y)) {
                b.x0 = std::min(b.x0, x); b.x1 = std::max(b.x1, x);
                b.y0 = std::min(b.y0, y); b.y1 = std::max(b.y1, y);
            }
    return b;
}

static uint32_t be32(const uint8_t* p) { return (p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }

static void test_keys() {
    CHECK(fx::all_keys().size() == 50);
    const auto* one = fx::find_key("1");
    CHECK(one && std::strcmp(one->name, "[1]") == 0 && one->ki == 0x01 && one->ko == 0x01);
    CHECK(fx::find_key("[AC]") == fx::find_key("ac"));
    CHECK(fx::find_key("ac") && fx::find_key("ac")->ki == 0x04 && fx::find_key("ac")->ko == 0x10);
    CHECK(fx::find_key("ON") && fx::find_key("ON")->ki == 0 && fx::find_key("ON")->ko == 0);
    CHECK(fx::find_key("×") == fx::find_key("[*]"));
    CHECK(fx::find_key(" sin ") == fx::find_key("[sin]"));
    CHECK(fx::find_key("nope") == nullptr);
    CHECK(fx::find_key("") == nullptr);
}

static void test_decode() {
    const auto vram = read_file("tests/fixtures/vram_1plus2.bin");
    CHECK(vram.size() == fx::kVramSize);
    if (vram.size() != fx::kVramSize) return;
    const fx::Lcd lcd = fx::decode_vram(vram.data());

    // "1+2" is on the input line at the top-left, "3" is the result at the bottom-right.
    const Box input = dark_box(lcd, 0, 20);
    CHECK(input.x0 >= 0 && input.x0 <= 6 && input.y0 == 0 && input.y1 <= 12);
    const Box result = dark_box(lcd, 40, fx::kLcdH - 1);
    CHECK(result.x1 == fx::kLcdW - 1 && result.y0 == 49 && result.y1 == 60);
    CHECK(result.x1 - result.x0 < 12);  // a single digit
    // nothing between the two lines
    CHECK(dark_box(lcd, 13, 38).x1 == -1);

    // icons: bit 0 of the row-0 bytes
    int lit = 0;
    for (bool b : lcd.icons) lit += b;
    const std::string text = fx::icons_text(lcd);
    CHECK((lit == 0) == (text == "(none)"));

    const std::string art = fx::to_ascii(lcd);
    CHECK(art.find('#') != std::string::npos);
    CHECK(art.size() % (fx::kLcdW + 1) == 0);
}

static void test_png() {
    const auto vram = read_file("tests/fixtures/vram_1plus2.bin");
    if (vram.size() != fx::kVramSize) return;
    const fx::Lcd lcd = fx::decode_vram(vram.data());
    for (int scale : {1, 4, 8}) {
        const auto png = fx::lcd_to_png(lcd, scale);
        CHECK(png.size() > 60 && png[0] == 0x89 && png[1] == 'P');
        // walk the chunks and check each CRC
        size_t pos = 8;
        int chunks = 0;
        while (pos + 12 <= png.size()) {
            const uint32_t len = be32(&png[pos]);
            CHECK(pos + 12 + len <= png.size());
            if (pos + 12 + len > png.size()) break;
            CHECK(fx::crc32(&png[pos + 4], len + 4) == be32(&png[pos + 8 + len]));
            if (std::memcmp(&png[pos + 4], "IHDR", 4) == 0) {
                CHECK(be32(&png[pos + 8]) == uint32_t((fx::kLcdW + 4) * scale));
                CHECK(be32(&png[pos + 12]) == uint32_t((fx::kLcdH + 4) * scale));
            }
            pos += 12 + len;
            ++chunks;
        }
        CHECK(chunks == 3 && pos == png.size());
    }
    CHECK(fx::crc32(reinterpret_cast<const uint8_t*>("123456789"), 9) == 0xCBF43926u);
    CHECK(fx::adler32(reinterpret_cast<const uint8_t*>("Wikipedia"), 9) == 0x11E60398u);
    CHECK(fx::base64({'M', 'a'}) == "TWE=");
    CHECK(fx::base64({'M', 'a', 'n'}) == "TWFu");
    CHECK(fx::base64({'M'}) == "TQ==");
}

int main() {
    test_keys();
    test_decode();
    test_png();
    return test_result("test_lcd");
}
