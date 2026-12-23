// Unit tests: GIF writer (decoded again here), font, LCD renderer, calculator art (bitmaps,
// calculator icons, whole-calculator frames, on synthetic art), indexed PNG, output paths, timeline
// rendering, the recorder thread on a fake screen, and the fx_snapshot / fx_record(_device) tools.
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

#include "capture/art.h"
#include "capture/font5x7.h"
#include "capture/gif.h"
#include "capture/jpeg.h"
#include "capture/keylog.h"
#include "capture/mp4.h"
#include "capture/recorder.h"
#include "capture/render.h"
#include "common/keys.h"
#include "common/lcd.h"
#include "common/png.h"
#include "mcp/tools.h"
#include "tests/check.h"

namespace fs = std::filesystem;
namespace cap = fx::capture;
using fx::json;

// ---------- GIF decoding (independent of the writer) ----------

static std::vector<uint8_t> lzw_decode(const std::vector<uint8_t>& data, int min_code) {
    const int clear = 1 << min_code, eoi = clear + 1;
    std::vector<std::vector<uint8_t>> dict;
    auto reset = [&] {
        dict.clear();
        for (int i = 0; i < clear; ++i) dict.push_back({uint8_t(i)});
        dict.push_back({});
        dict.push_back({});
    };
    reset();
    int code_size = min_code + 1, prev = -1;
    size_t bitpos = 0;
    std::vector<uint8_t> out;
    for (;;) {
        if (bitpos + code_size > data.size() * 8) { out.push_back(0xEE); break; }  // ran out: corrupt
        int code = 0;
        for (int b = 0; b < code_size; ++b, ++bitpos)
            if (data[bitpos / 8] & (1 << (bitpos % 8))) code |= 1 << b;
        if (code == clear) { reset(); code_size = min_code + 1; prev = -1; continue; }
        if (code == eoi) break;
        if (prev < 0) {
            if (code >= int(dict.size())) { out.push_back(0xEE); break; }
            out.insert(out.end(), dict[code].begin(), dict[code].end());
            prev = code;
            continue;
        }
        std::vector<uint8_t> entry;
        if (code < int(dict.size())) entry = dict[code];
        else if (code == int(dict.size())) { entry = dict[prev]; entry.push_back(dict[prev][0]); }
        else { out.push_back(0xEE); break; }
        out.insert(out.end(), entry.begin(), entry.end());
        if (dict.size() < 4096) {
            std::vector<uint8_t> n = dict[prev];
            n.push_back(entry[0]);
            dict.push_back(n);
        }
        if (int(dict.size()) == (1 << code_size) && code_size < 12) ++code_size;
        prev = code;
    }
    return out;
}

struct GifFrame {
    std::vector<uint8_t> canvas;
    int delay;
};

struct Gif {
    bool ok = false, loops = false;
    int w = 0, h = 0;
    std::vector<uint32_t> palette;
    std::vector<GifFrame> frames;
};

static int u16(const std::vector<uint8_t>& d, size_t p) { return d[p] | (d[p + 1] << 8); }

static Gif parse_gif(const std::vector<uint8_t>& d) {
    Gif g;
    if (d.size() < 13 || std::memcmp(d.data(), "GIF89a", 6) != 0) return g;
    g.w = u16(d, 6);
    g.h = u16(d, 8);
    const int bits = (d[10] & 7) + 1;
    size_t p = 13;
    for (int i = 0; i < (1 << bits); ++i, p += 3) g.palette.push_back(d[p] << 16 | d[p + 1] << 8 | d[p + 2]);
    std::vector<uint8_t> canvas(size_t(g.w) * g.h, 0);
    int delay = -1;
    auto blocks = [&](std::vector<uint8_t>* into) {
        while (p < d.size() && d[p] != 0) {
            const size_t n = d[p];
            if (into) into->insert(into->end(), d.begin() + p + 1, d.begin() + p + 1 + n);
            p += n + 1;
        }
        ++p;
    };
    while (p < d.size()) {
        const uint8_t tag = d[p++];
        if (tag == 0x3B) { g.ok = true; break; }
        if (tag == 0x21) {
            const uint8_t label = d[p++];
            if (label == 0xF9) delay = u16(d, p + 2);
            if (label == 0xFF && std::memcmp(&d[p + 1], "NETSCAPE2.0", 11) == 0) g.loops = true;
            blocks(nullptr);
        } else if (tag == 0x2C) {
            const int x = u16(d, p), y = u16(d, p + 2), w = u16(d, p + 4), h = u16(d, p + 6);
            if (d[p + 8] & 0x80) return g;  // local tables are not expected
            p += 9;
            const int min_code = d[p++];
            std::vector<uint8_t> data;
            blocks(&data);
            const auto px = lzw_decode(data, min_code);
            if (px.size() != size_t(w) * h || x + w > g.w || y + h > g.h) return g;
            for (int r = 0; r < h; ++r)
                std::copy(px.begin() + size_t(r) * w, px.begin() + size_t(r + 1) * w, canvas.begin() + size_t(y + r) * g.w + x);
            g.frames.push_back({canvas, delay});
        } else {
            return g;
        }
    }
    return g;
}

static void test_lzw_roundtrip() {
    uint32_t seed = 12345;
    auto rnd = [&] { seed = seed * 1103515245u + 12345u; return seed >> 16; };
    for (int min_code = 2; min_code <= 8; ++min_code) {
        std::vector<uint8_t> noise(30000), runs(100000), mixed;
        for (auto& v : noise) v = uint8_t(rnd() % (1u << min_code));
        for (size_t i = 0; i < runs.size(); ++i) runs[i] = uint8_t((i / 777) % (size_t{1} << min_code));
        for (int i = 0; i < 5000; ++i) mixed.push_back(uint8_t((i % 7 == 0 ? rnd() : i / 50) % (1u << min_code)));
        for (const auto* v : {&noise, &runs, &mixed}) CHECK(lzw_decode(cap::gif_lzw(*v, min_code), min_code) == *v);
    }
    // Many short random inputs: the end-of-image code must have the width the decoder expects
    // (it was 1 bit short when the last code filled the table up to a power of two).
    for (int min_code : {2, 3, 4, 8})
        for (int len = 1; len <= 700; ++len) {
            std::vector<uint8_t> v(static_cast<size_t>(len));
            for (auto& x : v) x = uint8_t(rnd() % (1u << min_code));
            if (lzw_decode(cap::gif_lzw(v, min_code), min_code) != v) {
                CHECK(!"lzw round trip");
                std::fprintf(stderr, "  min_code %d, %d pixels\n", min_code, len);
                break;
            }
        }
    CHECK(lzw_decode(cap::gif_lzw({}, 2), 2).empty());
    CHECK(lzw_decode(cap::gif_lzw({3}, 2), 2) == std::vector<uint8_t>{3});
}

static void test_gif_writer() {
    const std::vector<uint32_t> pal = {0x000000, 0xFFFFFF, 0xFF0000};
    const int w = 40, h = 30;
    std::vector<uint8_t> a(w * h, 0), b = a, c;
    for (int y = 5; y < 9; ++y)
        for (int x = 10; x < 20; ++x) b[y * w + x] = 2;
    c = b;
    c[29 * w + 39] = 1;  // far corner: the stored patch must cover it
    cap::GifWriter gw(w, h, pal);
    gw.add_frame(a, 50);
    gw.add_frame(b, 7);
    gw.add_frame(b, 3);  // unchanged frame
    gw.add_frame(c, 200);
    CHECK(gw.frames() == 4);
    const Gif g = parse_gif(gw.finish());
    CHECK(g.ok && g.loops && g.w == w && g.h == h);
    CHECK(g.palette.size() == 4 && g.palette[2] == 0xFF0000);
    CHECK(g.frames.size() == 4);
    if (g.frames.size() == 4) {
        CHECK(g.frames[0].canvas == a && g.frames[0].delay == 50);
        CHECK(g.frames[1].canvas == b && g.frames[1].delay == 7);
        CHECK(g.frames[2].canvas == b && g.frames[2].delay == 3);
        CHECK(g.frames[3].canvas == c && g.frames[3].delay == 200);
    }
    bool threw = false;
    try { cap::GifWriter bad(w, h, {0x0}); } catch (const std::exception&) { threw = true; }
    CHECK(threw);

    // A delay above the format's 65535 cs goes on in an unchanged frame.
    cap::GifWriter longer(w, h, pal);
    longer.add_frame(a, 70000);
    const Gif lg = parse_gif(longer.finish());
    CHECK(lg.frames.size() == 2 && lg.frames[0].delay == 65535 && lg.frames[1].delay == 4465);
    CHECK(lg.frames.size() == 2 && lg.frames[1].canvas == a);
}

// ---------- font, renderer, PNG ----------

static std::vector<uint8_t> fixture() { return read_file("tests/fixtures/vram_1plus2.bin"); }

static int count(const cap::Image& img, uint8_t colour, int y0, int y1) {
    int n = 0;
    for (int y = y0; y < y1; ++y)
        for (int x = 0; x < img.w; ++x) n += img.px[size_t(y) * img.w + x] == colour;
    return n;
}

static void test_font() {
    CHECK(cap::glyph('A')[0] == 0x7E);
    CHECK(cap::glyph(' ')[2] == 0);
    CHECK(cap::glyph(0x80) == cap::glyph('?'));
    CHECK(cap::glyph('\n') == cap::glyph('?'));
    CHECK(std::string(cap::icon_label(4)) == "Math" && std::string(cap::icon_label(25)) == "?");
}

static void test_render() {
    const auto vram = fixture();
    CHECK(vram.size() == fx::kVramSize);
    if (vram.size() != fx::kVramSize) return;
    const fx::Lcd lcd = fx::decode_vram(vram.data());

    cap::RenderOptions plain{1, false, false};
    cap::Image img = cap::render_frame(vram.data(), plain);
    CHECK(img.w == 196 && img.h == 67);
    bool same = true;  // scale 1 without strips: exactly the LCD dots inside a 2-dot margin
    for (int y = 0; y < 63; ++y)
        for (int x = 0; x < 192; ++x)
            same = same && ((img.px[(y + 2) * img.w + x + 2] == cap::kDot) == lcd.at(x, y));
    CHECK(same);

    cap::RenderOptions full{3, true, true};
    img = cap::render_frame(vram.data(), full, {"AC", "1", "+", "2", "="});
    const int fs = cap::font_scale(3), strip = 11 * fs;
    CHECK(fs == 2);
    CHECK(img.w == 588 && img.h == 67 * 3 + 2 * strip);
    CHECK(img.w == cap::frame_width(full) && img.h == cap::frame_height(full));
    const int caption_y = img.h - strip;
    CHECK(count(img, cap::kStripBg, caption_y, img.h) > 0);
    CHECK(count(img, cap::kHighlight, caption_y, img.h) > 0);   // newest key "="
    CHECK(count(img, cap::kStripText, caption_y, img.h) > 0);   // older keys
    CHECK(count(img, cap::kHighlight, 0, caption_y) == 0);
    // Icons strip: dark text only if some icon is lit.
    bool any_icon = false;
    for (bool b : lcd.icons) any_icon = any_icon || b;
    CHECK((count(img, cap::kDot, 0, strip) > 0) == any_icon);

    // Many keys: the oldest are dropped and ".." is drawn; the newest is still highlighted.
    std::vector<cap::Caption> many(60, cap::Caption("Square Root"));
    many.back() = "=";
    const cap::Image crowded = cap::render_frame(vram.data(), full, many);
    CHECK(count(crowded, cap::kHighlight, caption_y, crowded.h) == count(img, cap::kHighlight, caption_y, img.h));
    // Text entirely outside the image is clipped (no out-of-range writes).
    cap::Image clipped = cap::render_frame(vram.data(), plain);
    const cap::Image before = clipped;
    cap::draw_text(clipped, clipped.w + 10, 5, "AC", 2, cap::kHighlight);
    cap::draw_text(clipped, -500, 5, "AC", 2, cap::kHighlight);
    cap::draw_text(clipped, 5, clipped.h + 3, "AC", 2, cap::kHighlight);
    CHECK(clipped == before);
    // A caption without keys is just the strip background.
    const cap::Image empty = cap::render_frame(vram.data(), full, {});
    CHECK(count(empty, cap::kStripBg, caption_y, empty.h) == empty.w * strip);
}

// ---------- calculator art ----------

// Bytes of row 0 whose bit 0 lights the 20 status icons.
constexpr int kIconBytes[20] = {0x00, 0x01, 0x02, 0x03, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A,
                                0x0B, 0x0C, 0x0D, 0x0F, 0x10, 0x11, 0x12, 0x13, 0x15, 0x16};
constexpr uint32_t kBody = 0x4A4D4A, kKeyWhite = 0xDEDFDE, kKeyGrey = 0x9C9A9C, kFaceLcd = 0xD6E3D6;

static void fill(cap::RgbImage& img, int x0, int y0, int w, int h, uint32_t c) {
    for (int y = y0; y < y0 + h; ++y)
        for (int x = x0; x < x0 + w; ++x) img.px[size_t(y) * img.w + x] = c;
}

static cap::RgbImage solid(int w, int h, uint32_t c) {
    cap::RgbImage img;
    img.w = w;
    img.h = h;
    img.px.assign(size_t(w) * h, c);
    return img;
}

// Stand-in for the built-in art: a plain face with key "1" (its lettering a hole in it), key
// "2" (dark lettering in a body-grey rim over its centre), an
// "Up" key wider than its rectangle in the key table (298,478 49x49) and a blank SHIFT key with its
// label printed above; icon strips where every icon is a solid block in rows 1..6 (of 8) of its columns.
constexpr uint32_t kLabelYellow = 0xFFD763;
static cap::EmulatorArt fake_art() {
    cap::EmulatorArt a;
    a.face = solid(cap::kFaceW, cap::kFaceH, kBody);
    fill(a.face, 130, 256, 384, 126, kFaceLcd);
    fill(a.face, 98, 1003, 76, 52, kKeyWhite);  // "1": rect 96,1001 80x56
    fill(a.face, 128, 1020, 16, 16, kBody);     // its lettering, over the centre
    fill(a.face, 191, 1003, 76, 52, kKeyWhite);  // "2": rect 189,1001 80x56
    fill(a.face, 221, 1021, 16, 16, kBody);      // its lettering over the centre: dark ink with an
    fill(a.face, 223, 1023, 12, 12, 0x202020);   // anti-aliased edge as grey as the body
    fill(a.face, 276, 480, 91, 46, kKeyGrey);   // "Up"
    fill(a.face, 101, 481, 45, 45, kKeyGrey);   // SHIFT: rect 99,479 49x49
    fill(a.face, 102, 455, 41, 12, kLabelYellow);  // its label
    for (int f = 1; f <= 3; ++f) {
        cap::RgbImage& s = a.icons[size_t(f - 1)];
        s = solid(192 * f, f == 1 ? 8 : f == 2 ? 17 : 24, 0xFFFFFF);
        for (int i = 0; i < 20; ++i) {
            const auto c = cap::icon_columns(i);
            fill(s, c[0] * f, f, (c[1] - c[0] + 1) * f, 6 * f, 0);
        }
    }
    return a;
}

static bool throws(const std::vector<uint8_t>& d) {
    try {
        cap::dib_to_rgb(d.data(), d.size());
    } catch (const fx::Error&) {
        return true;
    }
    return false;
}

static void test_dib() {
    auto header = [](int32_t w, int32_t h, int bpp, uint32_t colours, uint32_t compression = 0) {
        std::vector<uint8_t> d(40, 0);
        auto put32 = [&](size_t p, uint32_t v) {
            for (int i = 0; i < 4; ++i) d[p + i] = uint8_t(v >> (8 * i));
        };
        put32(0, 40);
        put32(4, uint32_t(w));
        put32(8, uint32_t(h));
        d[12] = 1;
        d[14] = uint8_t(bpp);
        put32(16, compression);
        put32(32, colours);
        return d;
    };
    auto with = [](std::vector<uint8_t> d, std::vector<uint8_t> more) {
        d.insert(d.end(), more.begin(), more.end());
        return d;
    };
    // 24 bpp, bottom-up (the first row stored is the bottom one), rows padded to 4 bytes; B G R.
    auto d = with(header(2, 2, 24, 0), {3, 2, 1, 6, 5, 4, 0, 0, 12, 11, 10, 15, 14, 13, 0, 0});
    cap::RgbImage img = cap::dib_to_rgb(d.data(), d.size());
    CHECK(img.w == 2 && img.h == 2);
    CHECK(img.at(0, 1) == 0x010203 && img.at(1, 1) == 0x040506 && img.at(0, 0) == 0x0A0B0C && img.at(1, 0) == 0x0D0E0F);
    // 1 bpp, top-down (negative height), 2-colour table: bit 7 is the leftmost pixel.
    d = with(header(3, -2, 1, 2), {0, 0, 0, 0, 255, 255, 255, 0, 0xA0, 0, 0, 0, 0x40, 0, 0, 0});
    img = cap::dib_to_rgb(d.data(), d.size());
    CHECK(img.w == 3 && img.h == 2 && img.at(0, 0) == 0xFFFFFF && img.at(1, 0) == 0 && img.at(2, 0) == 0xFFFFFF);
    CHECK(img.at(0, 1) == 0 && img.at(1, 1) == 0xFFFFFF && img.at(2, 1) == 0);
    // 4 and 8 bpp through a table; 32 bpp ignores the 4th byte.
    d = with(header(2, 1, 4, 3), {0, 0, 0, 0, 0, 0, 255, 0, 0, 255, 0, 0, 0x21, 0, 0, 0});
    img = cap::dib_to_rgb(d.data(), d.size());
    CHECK(img.at(0, 0) == 0x00FF00 && img.at(1, 0) == 0xFF0000);
    d = with(header(1, 1, 8, 2), {0, 0, 0, 0, 9, 8, 7, 0, 1, 0, 0, 0});
    CHECK(cap::dib_to_rgb(d.data(), d.size()).at(0, 0) == 0x070809);
    d = with(header(1, 1, 32, 0), {3, 2, 1, 0xEE});
    CHECK(cap::dib_to_rgb(d.data(), d.size()).at(0, 0) == 0x010203);
    // Refused: index outside the table, truncated rows, compression, 16 bpp, a short header.
    CHECK(throws(with(header(1, 1, 8, 2), {0, 0, 0, 0, 9, 8, 7, 0, 5, 0, 0, 0})));
    CHECK(throws(with(header(2, 2, 24, 0), {1, 2, 3})));
    CHECK(throws(with(header(1, 1, 8, 2, 1), {0, 0, 0, 0, 9, 8, 7, 0, 1, 0, 0, 0})));
    CHECK(throws(with(header(1, 1, 16, 0), {0, 0, 0, 0})));
    CHECK(throws({40, 0, 0}));
    CHECK(throws(with(header(1, INT32_MIN, 24, 0), {0, 0, 0, 0})));  // height out of range, not negated
    CHECK(cap::icon_columns(0)[0] == 0 && cap::icon_columns(19)[1] == 191 && cap::icon_columns(20)[1] < 0);
}

// The calculator's own icons in the LCD view: an 8-dot row above the dots, each icon in its columns.
static void test_render_art() {
    const cap::EmulatorArt art = fake_art();
    std::vector<uint8_t> vram = fixture();
    if (vram.size() != fx::kVramSize) return;
    for (int b : kIconBytes) vram[size_t(b)] = 1;
    std::vector<bool> icon_col(192, false);
    for (int i = 0; i < 20; ++i)
        for (int c = cap::icon_columns(i)[0]; c <= cap::icon_columns(i)[1]; ++c) icon_col[size_t(c)] = true;
    for (int s : {1, 2, 3, 4, 5}) {
        const cap::RenderOptions ro{s, true, false, &art};
        const cap::Image img = cap::render_frame(vram.data(), ro);
        CHECK(img.w == 196 * s && img.h == 76 * s && img.h == cap::frame_height(ro));
        bool icons_ok = true;  // middle row of the icons: dark exactly in the icons' columns
        for (int x = 0; x < 192 * s; ++x)
            icons_ok = icons_ok && ((img.px[size_t(6 * s) * img.w + 2 * s + x] == cap::kDot) == icon_col[size_t(x / s)]);
        CHECK(icons_ok);
        // The dots are those of the view without icons, 9 dots lower (icon row + gap).
        const cap::Image plain = cap::render_frame(vram.data(), {s, false, false});
        bool same = true;
        for (int y = 0; y < 63 * s; ++y)
            for (int x = 0; x < img.w; ++x)
                same = same && img.px[size_t(y + 11 * s) * img.w + x] == plain.px[size_t(y + 2 * s) * img.w + x];
        CHECK(same);
    }
    // No icon lit: the icon row stays empty.
    for (int b : kIconBytes) vram[size_t(b)] = 0;
    const cap::Image none = cap::render_frame(vram.data(), {3, true, false, &art});
    CHECK(count(none, cap::kDot, 0, 11 * 3) == 0);
}

static void test_device() {
    const cap::EmulatorArt art = fake_art();
    const cap::DeviceRenderer dev(art);
    const auto vram = fixture();
    if (vram.size() != fx::kVramSize) return;
    const fx::Lcd lcd = fx::decode_vram(vram.data());
    CHECK(dev.palette().size() <= 256 && dev.width() == 644 && dev.height(false) == 1250 && dev.height(true) == 1302);
    const cap::Image off = dev.render(vram.data(), false, {}, "");
    CHECK(off.w == 644 && off.h == 1250);
    auto colour = [&](const cap::Image& img, int x, int y) { return dev.palette()[img.px[size_t(y) * img.w + x]]; };
    // Outside the LCD (icon row included) the face itself; inside, 2x2 dots on the face's LCD colour.
    bool face_ok = true, lcd_ok = true;
    for (int y = 0; y < 1250; ++y)
        for (int x = 0; x < 644; ++x)
            if (x < 130 || x >= 514 || y < 237 || y >= 382) face_ok = face_ok && colour(off, x, y) == art.face.at(x, y);
    for (int y = 0; y < 63; ++y)
        for (int x = 0; x < 192; ++x)
            for (int p = 0; p < 4; ++p)
                lcd_ok = lcd_ok && (off.px[size_t(256 + 2 * y + p / 2) * 644 + 130 + 2 * x + p % 2] == cap::kDot) == lcd.at(x, y);
    CHECK(face_ok && lcd_ok);
    CHECK(colour(off, 300, 300) == kFaceLcd || off.px[300 * 644 + 300] == cap::kDot);

    // Key shapes: "Up" is found past its rectangle; "1" is started off-centre (its centre is
    // lettering) and the hole of the lettering is filled.
    auto area = [&](const char* name) { return dev.key_area(size_t(fx::find_key(name) - fx::all_keys().data())); };
    const auto up = area("Up"), one = area("1");
    CHECK(up.x == 276 && up.y == 480 && up.w == 91 && up.h == 46);
    CHECK(one.x == 98 && one.y == 1003 && one.w == 76 && one.h == 52);
    CHECK(std::count(one.mask->begin(), one.mask->end(), true) == 76 * 52);
    // "2": its centre is lettering walled in by body-grey; the key is still found around it.
    const auto two = area("2");
    CHECK(two.x == 191 && two.y == 1003 && two.w == 76 && two.h == 52);
    CHECK(std::count(two.mask->begin(), two.mask->end(), true) == 76 * 52);

    // Lit: exactly the key's pixels change, its edge in the accent colour, the inside tinted.
    const cap::Image lit = dev.render(vram.data(), false, {}, "Up");
    int changed = 0, outside = 0;
    for (int y = 0; y < 1250; ++y)
        for (int x = 0; x < 644; ++x) {
            if (lit.px[size_t(y) * 644 + x] == off.px[size_t(y) * 644 + x]) continue;
            ++changed;
            outside += x < up.x || x >= up.x + up.w || y < up.y || y >= up.y + up.h;
        }
    CHECK(changed == 91 * 46 && outside == 0);
    CHECK(lit.px[size_t(up.y) * 644 + up.x + 40] == cap::kHighlight);
    const uint32_t tint = colour(lit, up.x + 45, up.y + 23);
    CHECK(tint != kKeyGrey && tint != dev.palette()[cap::kHighlight]);
    CHECK(dev.render(vram.data(), false, {}, "[Up]") == lit);  // brackets optional
    CHECK(dev.render(vram.data(), false, {}, "no such key") == off);
    // Captions below the face, newest key highlighted.
    const cap::Image with_caps = dev.render(vram.data(), true, {"AC", "1"}, "1");
    CHECK(with_caps.h == 1302 && count(with_caps, cap::kHighlight, 1250, 1302) > 0);
}

// A key's cap drawn alone at the left of a 300-pixel strip.
static cap::Image one_cap(const cap::KeyStrip& s, const cap::Caption& key) {
    cap::Image img;
    img.w = 300;
    img.h = s.height();
    img.px.assign(size_t(img.w) * img.h, cap::kLcdBg);
    s.draw(img, 0, {key});
    return img;
}

// Box around a cap's text (any text shade: white or a label colour) when one key is drawn alone.
struct InkBox {
    int w = 0, h = 0;
};
static InkBox ink_box(const cap::KeyStrip& s, const cap::Caption& key) {
    const cap::Image img = one_cap(s, key);
    int x0 = img.w, y0 = img.h, x1 = -1, y1 = -1;
    for (int y = 0; y < img.h; ++y)
        for (int x = 0; x < img.w; ++x)
            if (img.px[size_t(y) * img.w + x] >= cap::kKeyText)
                x0 = std::min(x0, x), y0 = std::min(y0, y), x1 = std::max(x1, x), y1 = std::max(y1, y);
    return x1 < 0 ? InkBox{} : InkBox{x1 - x0 + 1, y1 - y0 + 1};
}

static bool is_shade_of(uint8_t i, cap::LabelColour c) {
    return i >= cap::label_shade(c, 0) && i <= cap::label_shade(c, cap::kLabelShades - 1);
}

// True if a cap drawn alone has text in the shades of label colour c (and of `accent`, if given)
// and in no other text colour.
static bool only_in(const cap::KeyStrip& s, const cap::Caption& key, cap::LabelColour c,
                    std::optional<cap::LabelColour> accent = {}) {
    int in = 0, in_accent = 0, other = 0;
    for (uint8_t i : one_cap(s, key).px) {
        const bool a = accent && is_shade_of(i, *accent);
        in += is_shade_of(i, c);
        in_accent += a;
        other += i >= cap::kKeyText && !is_shade_of(i, c) && !a;
    }
    return in > 20 && (!accent || in_accent > 20) && other == 0;
}

// Columns [x0, x1] of a cap's text in the shades of label colour c, drawn alone (x1 -1: none).
struct Span {
    int x0 = 1 << 20, x1 = -1;
    int w() const { return x1 - x0 + 1; }
};
static Span span_of(const cap::KeyStrip& s, const cap::Caption& key, cap::LabelColour c) {
    const cap::Image img = one_cap(s, key);
    Span sp;
    for (int y = 0; y < img.h; ++y)
        for (int x = 0; x < img.w; ++x)
            if (is_shade_of(img.px[size_t(y) * img.w + x], c)) sp.x0 = std::min(sp.x0, x), sp.x1 = std::max(sp.x1, x);
    return sp;
}

// Captions as key caps: dark rounded rectangles all 44 high at fs 2, at least 63 wide (a number key's
// 80:56) and wider for longer text, one letter height for all text; a label that is no key gets a cap
// as wide as its text; the newest underlined; only palette() colours.
static void test_key_strip() {
    const auto& pal = cap::palette();
    CHECK(pal.size() == 29 && pal[cap::kKeyCap] == 0x3B4252 && pal[cap::kKeyWhite] == 0xF5F7FA);
    CHECK(cap::label_shade(cap::LabelColour::kYellow, 0) == 13 && pal[cap::label_shade(cap::LabelColour::kYellow, 3)] == 0xFFD763 &&
          pal[cap::label_shade(cap::LabelColour::kPurple, 3)] == 0x9C79FF);
    CHECK(cap::KeyStrip::cap_text("SHIFT") == "SHIFT" && cap::KeyStrip::cap_text("[x^2]") == "x\xC2\xB2" &&
          cap::KeyStrip::cap_text("Up") == "\xE2\x96\xB2" && cap::KeyStrip::cap_text("7") == "7" &&
          cap::KeyStrip::cap_text("KI 0x01 KO 0x02") == "KI 0x01 KO 0x02");

    const cap::KeyStrip strip(2);
    CHECK(strip.height() == 52);
    const int one = strip.cap_width("1"), shift = strip.cap_width("SHIFT"), up = strip.cap_width("Up");
    CHECK(one == 63 && strip.cap_width("=") == 63 && strip.cap_width("sin") == 63 && up == 63);
    CHECK(shift > 63 && strip.cap_width("KI 0x01 KO 0x02") > shift);
    // Without the art no key has a coloured label: such a caption is drawn plain.
    CHECK(strip.has({"sin"}) && strip.has({"KI 0x01 KO 0x02"}) && !strip.has({"sin", cap::KeyLayer::kShift}));
    CHECK(one_cap(strip, {"sin", cap::KeyLayer::kShift}).px == one_cap(strip, "sin").px);

    cap::Image img;
    img.w = 600;
    img.h = 52;
    img.px.assign(size_t(img.w) * img.h, cap::kLcdBg);
    strip.draw(img, 0, {"1", "SHIFT", "Up"});
    auto in_box = [&](int x0, int x1, uint8_t c) {  // pixels of colour c in columns [x0, x1) of the caps' rows
        int n = 0;
        for (int y = 4; y < 48; ++y)
            for (int x = x0; x < x1; ++x) n += img.px[size_t(y) * img.w + x] == c;
        return n;
    };
    const int x_shift = 4 + one + 6, x_up = x_shift + shift + 6;
    // Every cap 44 high (rows 4..47) with rounded corners; white text.
    for (const int x : {4 + one / 2, x_shift + shift / 2, x_up + up / 2})
        CHECK(img.px[3 * 600 + x] == cap::kStripBg && img.px[4 * 600 + x] == cap::kKeyCap &&
              img.px[47 * 600 + x] == cap::kKeyCap && img.px[48 * 600 + x] == cap::kStripBg);
    CHECK(img.px[4 * 600 + 4] == cap::kStripBg && img.px[26 * 600 + 4] == cap::kKeyCap);
    CHECK(img.px[4 * 600 + x_shift] == cap::kStripBg && img.px[26 * 600 + x_shift] == cap::kKeyCap);
    CHECK(in_box(4, 4 + one, cap::kKeyWhite) > 10 && in_box(x_shift, x_shift + shift, cap::kKeyWhite) > 10);
    CHECK(in_box(x_up, x_up + up, cap::kKeyWhite) > 10);
    CHECK(in_box(x_up + up + 1, 600, cap::kStripBg) == (600 - x_up - up - 1) * 44);  // nothing after the caps
    CHECK(img.px[50 * 600 + x_up] == cap::kHighlight && img.px[50 * 600 + x_up + up - 1] == cap::kHighlight);
    CHECK(img.px[50 * 600 + x_up + up + 1] == cap::kStripBg && img.px[50 * 600 + 10] == cap::kStripBg);
    bool indices_ok = true;  // strip and cap colours only
    for (uint8_t i : img.px) indices_ok = indices_ok && i >= cap::kStripBg && i < pal.size();
    CHECK(indices_ok);
    // One letter height (8*fs) with the Windows fonts too: a digit and the capitals of SHIFT alike.
    const InkBox one_ink = ink_box(strip, "1"), shift_ink = ink_box(strip, "SHIFT");
    CHECK(one_ink.h >= 13 && one_ink.h <= 18 && std::abs(one_ink.h - shift_ink.h) <= 2);

    img.w = 200;
    img.px.assign(size_t(img.w) * img.h, cap::kLcdBg);
    strip.draw(img, 0, std::vector<cap::Caption>(20, cap::Caption("1")));  // older keys dropped: ".."
    CHECK(count(img, cap::kStripText, 0, 52) > 0 && count(img, cap::kHighlight, 50, 52) == 2 * one);

    // LCD view, with and without the art: the same caps.
    const cap::KeyStrip lcd_strip(cap::font_scale(3));
    const cap::EmulatorArt art = fake_art();
    const auto vram = fixture();
    CHECK(vram.size() == fx::kVramSize);
    if (vram.size() != fx::kVramSize) return;
    for (const cap::EmulatorArt* a : {&art, static_cast<const cap::EmulatorArt*>(nullptr)}) {
        const cap::RenderOptions ro{3, true, true, a, &lcd_strip};
        const cap::Image frame = cap::render_frame(vram.data(), ro, {"AC", "1"});
        CHECK(frame.h == cap::frame_height(ro) && (a == nullptr || frame.h == 76 * 3 + 52));
        int white = 0;
        const int one_x = 4 + lcd_strip.cap_width("AC") + 6;  // the "1" cap, after AC and the gap
        for (int y = frame.h - 48; y < frame.h - 4; ++y)
            for (int x = one_x; x < one_x + one; ++x) white += frame.px[size_t(y) * frame.w + x] == cap::kKeyWhite;
        CHECK(white > 10);
    }

    // With the art the signs are cut from the face, each kind scaled to the letter
    // height (16 at fs 2): the fake "1" key's 16x16 lettering (the only number key with one) stays
    // 16x16; SHIFT's printed name (41x12, the only name) becomes 55x16 on a cap 22 wider. Keys with
    // nothing on the fake face and the arrows keep the Windows font caps.
    const cap::KeyStrip faked(2, &art);
    const InkBox fake_one = ink_box(faked, "1"), fake_shift = ink_box(faked, "SHIFT");
    CHECK(fake_one.w >= 15 && fake_one.w <= 17 && fake_one.h >= 15 && fake_one.h <= 17);
    CHECK(fake_shift.w >= 52 && fake_shift.w <= 57 && fake_shift.h >= 15 && fake_shift.h <= 17);
    CHECK(faked.cap_width("1") == one && faked.cap_width("SHIFT") >= fake_shift.w + 22 &&
          faked.cap_width("SHIFT") <= fake_shift.w + 24);
    CHECK(one_cap(faked, "7").px == one_cap(strip, "7").px && one_cap(faked, "Up").px == one_cap(strip, "Up").px);

    // Two words over one blank key (like "MENU SETUP"): the white one (30x10) is its name, not the
    // yellow one (35x10) 8 px to its right (ending before ON at 496); a 1-px grey rim over the key is
    // no word. Scaled like the names (median height 12 -> 16): 40x13.
    cap::EmulatorArt two = fake_art();
    fill(two.face, 420, 455, 30, 10, 0xFFFFFF);     // over MENU: rect 427,479 49x49
    fill(two.face, 458, 455, 35, 10, kLabelYellow);  // wider: picking it would show
    fill(two.face, 427, 477, 49, 1, 0x909090);
    const cap::KeyStrip named(2, &two);
    const InkBox menu = ink_box(named, "MENU");
    CHECK(menu.w >= 38 && menu.w <= 42 && menu.h >= 12 && menu.h <= 15);
}

// The fake face with coloured labels above three keys, as on the calculator:
// sin (rect 329,706 68x40): yellow 20x10, a red 8x10 letter in blue brackets (Base-N's [D]);
// ENG (172,772): a yellow 8x10 sign in purple brackets (complex angle), a yellow 12x6 arrow, a purple
// 6x12 i; x^2 (250,640): yellow 12x10 and a blue 24x10 word (DEC).
constexpr uint32_t kLabelRed = 0xFF797B, kLabelBlue = 0x5AAEFF, kLabelPurple = 0x9C79FF;
static cap::EmulatorArt coloured_art() {
    cap::EmulatorArt a = fake_art();
    fill(a.face, 332, 688, 20, 10, kLabelYellow);
    fill(a.face, 371, 689, 3, 8, kLabelBlue);
    fill(a.face, 375, 688, 8, 10, kLabelRed);
    fill(a.face, 384, 689, 3, 8, kLabelBlue);
    fill(a.face, 174, 755, 3, 8, kLabelPurple);
    fill(a.face, 178, 754, 8, 10, kLabelYellow);
    fill(a.face, 186, 755, 3, 8, kLabelPurple);
    fill(a.face, 200, 756, 12, 6, kLabelYellow);
    fill(a.face, 227, 752, 6, 12, kLabelPurple);
    fill(a.face, 253, 622, 12, 10, kLabelYellow);
    fill(a.face, 288, 622, 24, 10, kLabelBlue);
    return a;
}

// Combined caps: the labels cut from the face by colour, each in its own colour at the names' scale;
// a bracketed letter keeps its brackets in their colour, as printed.
static void test_coloured_caps() {
    using L = cap::KeyLayer;
    using C = cap::LabelColour;
    const cap::EmulatorArt art = coloured_art();
    const cap::KeyStrip ks(2, &art);
    CHECK(ks.has({"sin", L::kShift}) && ks.has({"sin", L::kAlpha}) && ks.has({"sin", L::kBaseN}));
    CHECK(!ks.has({"sin", L::kComplex}) && !ks.has({"sin", L::kComplexShift}) && !ks.has({"1", L::kShift}));
    CHECK(ks.has({"ENG", L::kShift}) && ks.has({"ENG", L::kComplexShift}) && ks.has({"ENG", L::kComplex}));
    CHECK(!ks.has({"ENG", L::kAlpha}) && !ks.has({"ENG", L::kBaseN}));
    CHECK(ks.has({"x^2", L::kShift}) && ks.has({"x^2", L::kBaseN}) && !ks.has({"x^2", L::kAlpha}));
    CHECK(!ks.has({"SHIFT", L::kShift}));  // its yellow name is its plain cap
    CHECK(only_in(ks, {"sin", L::kShift}, C::kYellow) && only_in(ks, {"sin", L::kAlpha}, C::kRed));
    CHECK(only_in(ks, {"sin", L::kBaseN}, C::kRed, C::kBlue) && only_in(ks, {"x^2", L::kBaseN}, C::kBlue));
    CHECK(only_in(ks, {"ENG", L::kComplex}, C::kPurple) && only_in(ks, {"ENG", L::kComplexShift}, C::kYellow, C::kPurple));
    CHECK(only_in(ks, {"ENG", L::kShift}, C::kYellow));
    // The brackets left and right of their letter.
    const Span letter = span_of(ks, {"sin", L::kBaseN}, C::kRed), brackets = span_of(ks, {"sin", L::kBaseN}, C::kBlue);
    const Span angle_sign = span_of(ks, {"ENG", L::kComplexShift}, C::kYellow);
    const Span angle_brackets = span_of(ks, {"ENG", L::kComplexShift}, C::kPurple);
    CHECK(brackets.x0 < letter.x0 && brackets.x1 > letter.x1);
    CHECK(angle_brackets.x0 < angle_sign.x0 && angle_brackets.x1 > angle_sign.x1);
    // Sizes at 16/12: yellow 20x10 -> 27x13; the red letter 8x10 -> 11x13, in Base-N with its brackets
    // (16x10 in all) -> 21x13; the angle 8x10 -> 11 wide, 20 with its brackets; the arrow 12x6 -> 16x8;
    // caps at least 63 wide.
    const InkBox sin_shift = ink_box(ks, {"sin", L::kShift}), sin_alpha = ink_box(ks, {"sin", L::kAlpha});
    const InkBox sin_basen = ink_box(ks, {"sin", L::kBaseN});
    CHECK(sin_shift.w >= 25 && sin_shift.w <= 29 && sin_shift.h >= 12 && sin_shift.h <= 15);
    CHECK(sin_alpha.w >= 10 && sin_alpha.w <= 13 && std::abs(letter.w() - sin_alpha.w) <= 1);
    CHECK(sin_basen.w >= 20 && sin_basen.w <= 23 && std::abs(sin_basen.h - sin_alpha.h) <= 1);
    const InkBox angle = ink_box(ks, {"ENG", L::kComplexShift}), arrow = ink_box(ks, {"ENG", L::kShift});
    CHECK(angle_sign.w() >= 10 && angle_sign.w() <= 13 && angle.w >= 19 && angle.w <= 22);
    CHECK(arrow.w >= 15 && arrow.w <= 18 && arrow.h >= 7 && arrow.h <= 10);
    CHECK(ks.cap_width({"sin", L::kShift}) == 63 && ks.cap_width({"x^2", L::kBaseN}) == 63);
}

static std::vector<uint8_t> vram_with(int stripes);  // a screen with that many stripes, below

// What each key did, from the screen before it (S or A lit, the mode byte); a combined key replaces
// the SHIFT or ALPHA just before it; plain where the strip has no such cap.
static void test_key_captions() {
    using L = cap::KeyLayer;
    const cap::EmulatorArt art = coloured_art();
    const cap::KeyStrip strip(2, &art);
    std::vector<uint8_t> plain = vram_with(0), s = plain, a = plain;
    s[0x00] = 1;  // S icon
    a[0x01] = 1;  // A icon
    cap::Timeline tl;
    tl.frames = {{0.0, plain}, {1.0, s}, {2.0, plain}, {3.0, a}, {4.0, plain}, {5.0, plain, cap::kModeBaseN},
                 {7.0, plain, cap::kModeComplex}, {8.0, s, cap::kModeComplex}, {9.0, s}};
    tl.keys = {{0.5, "SHIFT"}, {1.5, "sin"}, {2.0, "sin"}, {2.5, "ALPHA"}, {3.5, "sin"}, {4.5, "1"}, {5.5, "sin"},
               {6.0, "x^2"}, {6.5, "1"}, {7.5, "ENG"}, {7.7, "SHIFT"}, {8.5, "ENG"}, {9.5, "1"}};
    const auto kc = cap::key_captions(tl, strip);
    std::vector<cap::Caption> got;
    std::vector<bool> merged;
    for (const auto& k : kc) got.push_back(k.caption), merged.push_back(k.merges);
    // The key at 2.0 sees the screen from before 2.0 (S still lit); SHIFT+ENG in complex mode is the
    // angle; "1" has no labels.
    CHECK(got == std::vector<cap::Caption>({"SHIFT", {"sin", L::kShift}, {"sin", L::kShift}, "ALPHA", {"sin", L::kAlpha},
                                            "1", {"sin", L::kBaseN}, {"x^2", L::kBaseN}, "1", {"ENG", L::kComplex},
                                            "SHIFT", {"ENG", L::kComplexShift}, "1"}));
    CHECK(merged ==
          std::vector<bool>({false, true, false, false, true, false, false, false, false, false, false, true, false}));
    // Over time: the SHIFT cap turns into the combined one when the second key comes.
    CHECK(cap::captions_after(kc, 1) == std::vector<cap::Caption>({"SHIFT"}));
    CHECK(cap::captions_after(kc, 2) == std::vector<cap::Caption>({{"sin", L::kShift}}));
    CHECK(cap::captions_after(kc, 5) ==
          std::vector<cap::Caption>({{"sin", L::kShift}, {"sin", L::kShift}, {"sin", L::kAlpha}}));
    // At most `keep`, the newest: the same as the end of all of them.
    const std::vector<cap::Caption> all = cap::captions_after(kc, kc.size());
    CHECK(all.size() == 10 && all[8] == cap::Caption("ENG", L::kComplexShift));
    for (size_t keep = 1; keep <= all.size(); ++keep)
        CHECK(cap::captions_after(kc, kc.size(), keep) == std::vector<cap::Caption>(all.end() - std::ptrdiff_t(keep), all.end()));
    cap::Image img = one_cap(strip, {"sin", L::kShift});
    strip.draw(img, 0, cap::captions_after(kc, 2));
    CHECK(img == one_cap(strip, {"sin", L::kShift}));  // one cap, yellow
    // Without the pictures there are no coloured caps: every key plain, nothing merged.
    const cap::KeyStrip fonts(2);
    bool all_plain = true;
    for (const auto& k : cap::key_captions(tl, fonts)) all_plain = all_plain && k.caption.layer == L::kPlain && !k.merges;
    CHECK(all_plain && cap::captions_after(cap::key_captions(tl, fonts), 2).size() == 2);
}

static uint32_t be32(const std::vector<uint8_t>& d, size_t p) {
    return uint32_t(d[p]) << 24 | uint32_t(d[p + 1]) << 16 | uint32_t(d[p + 2]) << 8 | d[p + 3];
}

static void test_png() {
    cap::Image img;
    img.w = 7;
    img.h = 3;
    for (int i = 0; i < 21; ++i) img.px.push_back(uint8_t(i % 5));
    const auto png = cap::image_to_png(img);
    CHECK(png.size() > 8 && png[1] == 'P' && png[2] == 'N' && png[3] == 'G');
    size_t p = 8;
    std::vector<uint8_t> idat, plte;
    int depth = 0, type = -1;
    bool crc_ok = true;
    while (p + 8 <= png.size()) {
        const uint32_t len = be32(png, p);
        const std::string tag(png.begin() + p + 4, png.begin() + p + 8);
        crc_ok = crc_ok && fx::crc32(&png[p + 4], len + 4) == be32(png, p + 8 + len);
        if (tag == "IHDR") { CHECK(be32(png, p + 8) == 7 && be32(png, p + 12) == 3); depth = png[p + 16]; type = png[p + 17]; }
        if (tag == "PLTE") plte.assign(png.begin() + p + 8, png.begin() + p + 8 + len);
        if (tag == "IDAT") idat.insert(idat.end(), png.begin() + p + 8, png.begin() + p + 8 + len);
        p += 12 + len;
    }
    CHECK(crc_ok && depth == 4 && type == 3 && plte.size() == 16 * 3);  // the first 16 colours
    // Unpack the stored zlib blocks and the 4-bit rows.
    std::vector<uint8_t> raw;
    size_t q = 2;
    for (bool last = false; !last && q < idat.size();) {
        last = idat[q] & 1;
        const int len = idat[q + 1] | idat[q + 2] << 8;
        raw.insert(raw.end(), idat.begin() + q + 5, idat.begin() + q + 5 + len);
        q += 5 + len;
    }
    std::vector<uint8_t> px;
    const int stride = 4;
    CHECK(raw.size() == size_t(3 * (stride + 1)));
    for (int y = 0; y < 3 && raw.size() == size_t(3 * (stride + 1)); ++y)
        for (int x = 0; x < 7; ++x) {
            const uint8_t byte = raw[y * (stride + 1) + 1 + x / 2];
            px.push_back(x % 2 ? byte & 0x0F : byte >> 4);
        }
    CHECK(px == img.px);

    // A label colour (index 16 and up) takes 8 bits per pixel and the whole palette.
    cap::Image wide = img;
    wide.px[3] = cap::label_shade(cap::LabelColour::kBlue, 2);
    const auto png8 = cap::image_to_png(wide);
    CHECK(png8.size() > 41 && png8[24] == 8 && png8[25] == 3 && be32(png8, 33) == cap::palette().size() * 3 &&
          std::string(png8.begin() + 37, png8.begin() + 41) == "PLTE");

    const auto rgb = cap::image_to_rgb(img, 8, 4);
    CHECK(rgb.size() == 8 * 4 * 3);
    const uint32_t bg = cap::palette()[cap::kLcdBg], dot = cap::palette()[cap::kDot];
    CHECK(rgb[(0 * 8 + 1) * 3] == uint8_t(dot >> 16));  // pixel (1,0) is index 1
    CHECK(rgb[(3 * 8 + 7) * 3 + 2] == uint8_t(bg));      // padding uses the LCD background
}

// ---------- paths and files ----------

static fs::path g_tmp;

static void set_env(const wchar_t* name, const fs::path& value) {
    SetEnvironmentVariableW(name, value.empty() ? nullptr : value.c_str());
}

static void test_default_captures_dir() {
    // An exe in a "build" folder (any case) saves next to it; anywhere else goes to Documents.
    CHECK(cap::default_captures_dir("C:/r/dev-tests/build", "D:/Docs") == fs::path("C:/r/dev-tests/captures"));
    CHECK(cap::default_captures_dir("C:/r/dev-tests/BUILD", "D:/Docs") == fs::path("C:/r/dev-tests/captures"));
    CHECK(cap::default_captures_dir("C:/p/bin", "D:/Docs") == fs::path("D:/Docs/fxMation/captures"));
}

static void test_paths() {
    set_env(L"FX_CAPTURES", g_tmp / "caps");
    CHECK(cap::captures_dir() == g_tmp / "caps");
    const fs::path a = cap::output_base("", "snap", {".png"});
    CHECK(a.parent_path() == g_tmp / "caps" && fs::is_directory(a.parent_path()));
    CHECK(a.filename().string().rfind("snap-", 0) == 0 && a.filename().string().size() == 20);
    fs::path f = a;
    f += ".png";
    cap::write_new_file(f, {1, 2, 3});
    const fs::path b = cap::output_base("", "snap", {".png"});  // same second: gets a -2 suffix
    CHECK(b != a);

    bool threw = false;
    try { cap::write_new_file(f, {9}); } catch (const fx::Error&) { threw = true; }
    CHECK(threw && read_file(f.string()) == std::vector<uint8_t>({1, 2, 3}));  // never overwritten

    CHECK(cap::output_base("sub/run1.GIF", "fxMation", {".gif", ".mp4"}) == g_tmp / "caps" / "sub" / "run1");
    CHECK(fs::is_directory(g_tmp / "caps" / "sub"));
    CHECK(cap::output_base(cap::utf8(g_tmp / "abs" / "x"), "fxMation", {".gif"}) == g_tmp / "abs" / "x");
    auto throws = [](const std::string& p, std::vector<std::string> exts) {
        try { cap::output_base(p, "x", exts); } catch (const fx::Error&) { return true; }
        return false;
    };
    CHECK(throws("pic.jpg", {".png"}));
    CHECK(throws(cap::utf8(f.filename()), {".png"}));  // exists
    CHECK(throws("folder/", {".png"}));
    CHECK(cap::key_label(0x04, 0x10) == "AC");
    CHECK(cap::key_label(0x00, 0x00) == "ON");
    CHECK(cap::key_label(0x7F, 0x7F) == "KI 0x7F KO 0x7F");
}

// ---------- timeline rendering ----------

static std::vector<uint8_t> vram_with(int stripes) {
    std::vector<uint8_t> v(fx::kVramSize, 0);
    for (int s = 0; s < stripes; ++s) v[32 * (10 + s) + 3] = 0xFF;
    return v;
}

static std::vector<int> gif_delays(const fs::path& p) {
    std::vector<int> d;
    for (const auto& f : parse_gif(read_file(p.string())).frames) d.push_back(f.delay);
    return d;
}

static void test_write_outputs() {
    cap::Timeline tl;
    tl.frames = {{0.0, vram_with(0)}, {0.5, vram_with(1)}, {0.51, vram_with(2)}, {1.2, vram_with(3)}};
    tl.keys = {{0.4, "1"}, {1.0, "="}};
    tl.end = 2.0;
    cap::OutputOptions o;
    o.render = {1, true, true};
    o.base = g_tmp / "timeline";
    o.gif = true;
    o.mp4 = !cap::find_ffmpeg().empty();
    o.key_hold_ms = 0;  // real time
    const cap::OutputResult r = cap::write_outputs(tl, o);
    CHECK(r.errors.empty());
    for (const auto& e : r.errors) std::fprintf(stderr, "  write_outputs: %s\n", e.c_str());
    CHECK(r.files.size() == (o.mp4 ? 2u : 1u));
    CHECK(r.keys == 2 && r.seconds == 2.0);
    const Gif g = parse_gif(read_file((g_tmp / "timeline.gif").string()));
    // Captions are always key caps, so the frame is that tall.
    const cap::KeyStrip caps(cap::font_scale(o.render.scale));
    cap::RenderOptions with_caps = o.render;
    with_caps.key_strip = &caps;
    CHECK(g.ok && g.w == cap::frame_width(with_caps) && g.h == cap::frame_height(with_caps));
    CHECK(g.h > cap::frame_height(o.render));  // taller than the plain-text captions
    // Changes at 0, 0.4 (key), 0.5, 0.51 (shown 20 ms, the minimum), 1.0 (key), 1.2; last held 2 s.
    CHECK(int(g.frames.size()) == r.images && r.images == 6);
    CHECK(gif_delays(g_tmp / "timeline.gif") == std::vector<int>({40, 10, 2, 49, 20, 200}));
    if (o.mp4) CHECK(fs::file_size(g_tmp / "timeline.mp4") > 500);
    else std::printf("  (ffmpeg not found: mp4 output not tested)\n");

    // Without a GIF the screens are counted just the same.
    cap::OutputOptions no_gif = o;
    no_gif.gif = false;
    no_gif.base = g_tmp / "no-gif";
    const cap::OutputResult m = cap::write_outputs(tl, no_gif);
    CHECK(m.errors.empty() && m.images == 6);

    // Second write to the same base (e.g. another recorder took the name meanwhile): nothing is
    // overwritten, the files go to the next free name and a note says so.
    const auto gif_before = read_file((g_tmp / "timeline.gif").string());
    const cap::OutputResult again = cap::write_outputs(tl, o);
    CHECK(again.errors.empty() && again.files.size() == r.files.size() && again.notes.size() == 1);
    CHECK(!again.files.empty() && again.files[0] == g_tmp / "timeline-2.gif");
    CHECK(read_file((g_tmp / "timeline.gif").string()) == gif_before);
    // The output folder was deleted during the recording: it is created again.
    o.base = g_tmp / "gone" / "rec";
    o.mp4 = false;
    CHECK(cap::write_outputs(tl, o).files.size() == 1 && fs::exists(g_tmp / "gone" / "rec.gif"));
    o.mp4 = !cap::find_ffmpeg().empty();
    cap::Timeline none;
    CHECK(!cap::write_outputs(none, o).errors.empty());

    // Keys 50 ms apart: with key_hold 0.4 s the screen before each key stays 0.4 s in playback.
    cap::Timeline fast;
    fast.frames = {{0.0, vram_with(0)}, {0.41, vram_with(1)}, {0.46, vram_with(2)}};
    fast.keys = {{0.4, "1"}, {0.45, "2"}};
    fast.end = 0.5;
    o.base = g_tmp / "fast";
    o.mp4 = false;
    o.key_hold_ms = 400;
    CHECK(cap::write_outputs(fast, o).images == 5);
    // [A] 0.40 s, [A + "1"] 20 ms, [B + "1"] stretched to 0.38 s, [B + "1 2"] 20 ms, [C] final.
    CHECK(gif_delays(g_tmp / "fast.gif") == std::vector<int>({40, 2, 38, 2, 200}));
    o.base = g_tmp / "fast-real";
    o.key_hold_ms = 0;
    CHECK(cap::write_outputs(fast, o).images == 5);
    CHECK(gif_delays(g_tmp / "fast-real.gif") == std::vector<int>({40, 2, 4, 2, 200}));

    // An fx_press call ended at 0.42 s (after key "1"): its last screen [B + "1"] is a result and stays
    // result_hold (1.5 s) before key "2"; the other screens keep the key_hold timing.
    fast.results = {0.42};
    o.key_hold_ms = 400;
    o.result_hold_ms = 1500;
    o.base = g_tmp / "fast-result";
    CHECK(cap::write_outputs(fast, o).images == 5);
    CHECK(gif_delays(g_tmp / "fast-result.gif") == std::vector<int>({40, 2, 150, 2, 200}));
    // A call that ends after the last key holds the final screen too (2.5 s > the 2 s GIF minimum).
    fast.results = {0.42, 0.47};
    o.result_hold_ms = 2500;
    o.base = g_tmp / "fast-result-end";
    CHECK(cap::write_outputs(fast, o).images == 5);
    CHECK(gif_delays(g_tmp / "fast-result-end.gif") == std::vector<int>({40, 2, 250, 2, 250}));
    // result_hold 0: results are timed like any other key.
    o.result_hold_ms = 0;
    o.base = g_tmp / "fast-result-off";
    CHECK(cap::write_outputs(fast, o).images == 5);
    CHECK(gif_delays(g_tmp / "fast-result-off.gif") == std::vector<int>({40, 2, 38, 2, 200}));
    // A real wait longer than result_hold is kept: [A] waits 0.4 s, the result before key "2" 3 s.
    cap::Timeline slow = fast;
    slow.keys = {{0.4, "1"}, {3.45, "2"}};
    slow.frames = {{0.0, vram_with(0)}, {0.41, vram_with(1)}, {3.46, vram_with(2)}};
    slow.results = {0.42};
    slow.end = 3.5;
    o.result_hold_ms = 1500;
    o.base = g_tmp / "slow-result";
    const cap::OutputResult sr = cap::write_outputs(slow, o);
    CHECK(sr.images == 5);
    CHECK(gif_delays(g_tmp / "slow-result.gif") == std::vector<int>({40, 2, 150, 2, 200}));
    CHECK(std::abs(sr.video_seconds - (0.4 + 0.02 + 1.5 + 0.02 + 2.0)) < 1e-6);  // GIF delays
    // Real time (key_hold 0) keeps the 3 s wait.
    o.key_hold_ms = 0;
    o.base = g_tmp / "slow-real";
    CHECK(cap::write_outputs(slow, o).images == 5);
    CHECK(gif_delays(g_tmp / "slow-real.gif") == std::vector<int>({40, 2, 304, 2, 200}));
    o.key_hold_ms = 400;
    // Stopped 6.5 s after the last change (e.g. after another recorder saved first): nothing more.
    slow.end = 10.0;
    o.base = g_tmp / "slow-late-stop";
    const cap::OutputResult late = cap::write_outputs(slow, o);
    CHECK(std::abs(late.video_seconds - sr.video_seconds) < 1e-6);
    CHECK(gif_delays(g_tmp / "slow-late-stop.gif") == std::vector<int>({40, 2, 150, 2, 200}));
    slow.end = 3.5;

    // The cursor blinks every 0.5 s while the caller thinks 4.6 s before the next key: the key's 0.4 s
    // shows the first changes, later ones are dropped but the last screen before the next key, which
    // gets half the key's time. [A] 0.4; [A "1"] 0.02; [B "1"] 0.38; [C "1"] (last blink) 0.2;
    // [C "1 2"] 0.02; [D] final.
    cap::Timeline blink;
    blink.frames = {{0.0, vram_with(0)}, {0.41, vram_with(1)}, {0.9, vram_with(2)}, {1.4, vram_with(1)},
                    {1.9, vram_with(2)}, {5.01, vram_with(3)}};
    blink.keys = {{0.4, "1"}, {5.0, "2"}};
    blink.end = 6.0;
    o.base = g_tmp / "blink";
    o.result_hold_ms = 0;  // no result: the 3.1 s on the last blink is not kept
    CHECK(cap::write_outputs(blink, o).images == 6);
    CHECK(gif_delays(g_tmp / "blink.gif") == std::vector<int>({40, 2, 38, 20, 2, 200}));
    o.result_hold_ms = 1500;

    // fxMation-capture has no result marks: a screen someone looked at for >= result_hold before the next
    // key plays result_hold (3.09 s -> 1.5 s), a shorter one (0.99 s) only the key's time.
    // [A] 0.2; [A "1"] 0.02; [B "1"] 0.18; [B "1 2"] 0.02; [C "1 2"] 1.5; [C "1 2 3"] 0.02; [D] final.
    cap::Timeline cli;
    cli.frames = {{0.0, vram_with(0)}, {0.41, vram_with(1)}, {1.41, vram_with(2)}, {4.51, vram_with(3)}};
    cli.keys = {{0.4, "1"}, {1.4, "2"}, {4.5, "3"}};
    cli.end = 5.0;
    o.key_hold_ms = 200;
    o.base = g_tmp / "cli";
    CHECK(cap::write_outputs(cli, o).images == 7);
    CHECK(gif_delays(g_tmp / "cli.gif") == std::vector<int>({20, 2, 18, 2, 150, 2, 200}));
    o.key_hold_ms = 400;

    // Whole calculator: the newest key is lit for its first 0.25 s of playback, then shown unlit.
    // [A] 0.40; [A + "1" lit] 0.02; [B + "1"] 0.38 = 0.23 lit + 0.15 unlit; [B + "1 2" lit] 0.02;
    // [C + "1 2"] 0.38 = 0.23 lit + final unlit.
    const cap::EmulatorArt art = fake_art();
    fast.results.clear();
    o.device = true;
    o.render.art = &art;
    o.base = g_tmp / "device";
    const cap::OutputResult dr = cap::write_outputs(fast, o);
    CHECK(dr.errors.empty() && dr.images == 7);
    const Gif dg = parse_gif(read_file((g_tmp / "device.gif").string()));
    CHECK(dg.ok && dg.w == 644 && dg.h == 1302);
    CHECK(gif_delays(g_tmp / "device.gif") == std::vector<int>({40, 2, 23, 15, 2, 23, 200}));
    // Real time, stopped 50 ms after the last change: the last image is held 2 s anyway, so it is
    // still split into its lit 0.25 s and an unlit end (the GIF must not end on a lit key).
    cap::Timeline quick;
    quick.frames = {{0.0, vram_with(0)}, {0.5, vram_with(1)}};
    quick.keys = {{0.49, "1"}};
    quick.end = 0.55;
    o.key_hold_ms = 0;
    o.result_hold_ms = 0;
    o.base = g_tmp / "device-quick";
    CHECK(cap::write_outputs(quick, o).images == 4);
    CHECK(gif_delays(g_tmp / "device-quick.gif") == std::vector<int>({49, 2, 23, 200}));
    const Gif qg = parse_gif(read_file((g_tmp / "device-quick.gif").string()));
    CHECK(qg.ok && qg.frames.size() == 4 && qg.frames.back().canvas != qg.frames[2].canvas);
    o.render.art = nullptr;  // no pictures: refused
    o.base = g_tmp / "device-none";
    CHECK(!cap::write_outputs(fast, o).errors.empty() && !fs::exists(g_tmp / "device-none.gif"));
}

// ---------- recorder and tools on a fake emulator ----------

// Screen that changes every few reads; the KI/KO pair switches to AC after a while.
class FakeReader : public fx::Backend {
public:
    int reads = 0;
    std::string name() const override { return "fake-reader"; }
    fx::Status status() override { return {}; }
    fx::PressResult press(const fx::KeyDef&, int) override { return {}; }
    bool wait_idle(int) override { return true; }
    bool reset(int) override { return true; }
    std::vector<uint8_t> read_memory(uint32_t addr, uint32_t n) override {
        if (addr == fx::kVramAddr) return vram_with(std::min(++reads / 4, 20));
        std::vector<uint8_t> m(n, 0);
        if (addr == 0x48E00 && reads > 10) { m[0] = 1; m[1] = 0x04; m[2] = 0x10; }
        return m;
    }
};

class FailingReader : public FakeReader {
public:
    std::vector<uint8_t> read_memory(uint32_t, uint32_t) override { throw fx::Error("emulator window not found"); }
};

// Key log picture: steps from the result marks (or from waits), combined keys merged within a step,
// each step's screen the last one before the next step; layout, title, wrapping; JPEG.
static void test_keylog() {
    using L = cap::KeyLayer;
    cap::Timeline tl;
    tl.frames = {{0.0, vram_with(0)}, {0.5, vram_with(1)}, {1.0, vram_with(2)},
                 {2.05, vram_with(3)}, {3.15, vram_with(4)}, {3.25, vram_with(5)}};
    tl.keys = {{0.4, "1"}, {0.6, "+"}, {0.8, "="}, {2.0, "SHIFT"}, {2.1, "sin"}, {3.0, "SHIFT"}, {3.2, "cos"}};
    tl.results = {0.9, 2.3, 3.1, 3.3};
    tl.end = 4.0;
    std::vector<cap::KeyCaption> kc;
    for (const auto& k : tl.keys) kc.push_back({cap::Caption(k.label)});
    kc[4] = {cap::Caption("sin", L::kShift), true};
    kc[6] = {cap::Caption("cos", L::kShift), true};
    std::vector<cap::KeylogStep> steps = cap::keylog_steps(tl, kc, 1.5);
    CHECK(steps.size() == 4);
    if (steps.size() == 4) {
        CHECK(steps[0].keys == std::vector<cap::Caption>({"1", "+", "="}));
        CHECK(steps[1].keys == std::vector<cap::Caption>({{"sin", L::kShift}}));  // merged
        CHECK(steps[2].keys == std::vector<cap::Caption>({"SHIFT"}));             // not across calls
        CHECK(steps[3].keys == std::vector<cap::Caption>({{"cos", L::kShift}}));
        // The last screen before the next step's first key (the one at 1.0 came after the call
        // returned at 0.9: a long calculation), or the last one.
        CHECK(steps[0].frame == 2 && steps[1].frame == 3 && steps[2].frame == 4 && steps[3].frame == 5);
    }
    // Without result marks (fxMation-capture): a wait of result_hold or more before a key starts a step.
    cap::Timeline cli = tl;
    cli.results.clear();
    CHECK(cap::keylog_steps(cli, kc, 1.5).size() == 1);
    CHECK(cap::keylog_steps(cli, kc, 0).size() == 1);
    const std::vector<cap::KeylogStep> two = cap::keylog_steps(cli, kc, 1.0);  // the 1.2 s wait before SHIFT
    CHECK(two.size() == 2 && two[0].frame == 2 && two[1].frame == 5 &&
          two[1].keys == std::vector<cap::Caption>({{"sin", L::kShift}, {"cos", L::kShift}}));
    CHECK(cap::keylog_steps(cap::Timeline{}, {}, 1.5).empty());

    // Layout (font scale 2): pad 16, caps column as wide as the longest step, 20 to the screen,
    // steps 26 apart (gap, line, gap); here every step is one line of caps, lower than its screen.
    const cap::KeyStrip strip(2);
    cap::RenderOptions lcd;
    lcd.scale = 2;
    const int lw = cap::frame_width(lcd), lh = cap::frame_height(lcd), pad = 16, ch = strip.cap_height();
    const cap::RgbPixels pic = cap::render_keylog(tl, steps, strip, lcd, "");
    const int column = strip.cap_width("1") + strip.cap_width("+") + strip.cap_width("=") + 2 * 6;
    CHECK(ch == 44 && pic.w == pad + column + 20 + lw + pad && pic.h == 2 * pad + 4 * lh + 3 * 26);
    const std::vector<uint32_t>& pal = cap::palette();
    auto same = [&](const cap::RgbPixels& in, const cap::Image& want, int x0, int y0) {
        for (int y = 0; y < want.h; ++y)
            for (int x = 0; x < want.w; ++x) {
                const uint32_t c = pal[want.px[size_t(y) * want.w + x]];
                const uint8_t* p = &in.rgb[(size_t(y0 + y) * in.w + x0 + x) * 3];
                if (p[0] != uint8_t(c >> 16) || p[1] != uint8_t(c >> 8) || p[2] != uint8_t(c)) return false;
            }
        return true;
    };
    for (size_t s = 0; s < steps.size(); ++s)
        CHECK(same(pic, cap::render_frame(tl.frames[steps[s].frame].vram.data(), lcd), pic.w - pad - lw,
                   pad + int(s) * (lh + 26)));
    cap::Image sin_cap;
    sin_cap.w = strip.cap_width({"sin", L::kShift});
    sin_cap.h = ch;
    sin_cap.px.assign(size_t(sin_cap.w) * ch, cap::kStripBg);
    strip.draw_cap(sin_cap, 0, 0, {"sin", L::kShift});
    CHECK(same(pic, sin_cap, pad, pad + lh + 26 + (lh - ch) / 2));  // step 2's cap, centred on its screen

    // A title (Vietnamese) on top; the rest unchanged below it.
    const cap::RgbPixels titled = cap::render_keylog(tl, steps, strip, lcd, "C\xC3\xA2u 3 \xE2\x80\x93 Ph\xE1\xBA\xA7n I");
    CHECK(titled.w == pic.w && titled.h > pic.h + 12);
    const int shift = titled.h - pic.h;
    int light = 0;
    for (int y = 0; y < shift + pad; ++y)
        for (int x = 0; x < titled.w; ++x) light += titled.rgb[(size_t(y) * titled.w + x) * 3] > 200;
    CHECK(light > 50);
    CHECK(std::equal(pic.rgb.begin() + std::ptrdiff_t(pad) * pic.w * 3, pic.rgb.end(),
                     titled.rgb.begin() + std::ptrdiff_t(shift + pad) * titled.w * 3));

    // A long step wraps at 440 font pixels: 12 digit caps (63 + 6 wide) per line.
    cap::Timeline many = tl;
    many.keys.clear();
    std::vector<cap::KeyCaption> digits;
    for (int i = 0; i < 60; ++i) {
        many.keys.push_back({0.01 * i, "1"});
        digits.push_back({cap::Caption("1")});
    }
    many.results = {1.0};
    const std::vector<cap::KeylogStep> one = cap::keylog_steps(many, digits, 1.5);
    const cap::RgbPixels wrapped = cap::render_keylog(many, one, strip, lcd, "");
    const int per_line = (880 + 6) / (strip.cap_width("1") + 6), lines = (60 + per_line - 1) / per_line;
    CHECK(one.size() == 1 && per_line == 12 && wrapped.w == pad + 880 + 20 + lw + pad);
    CHECK(wrapped.h == 2 * pad + std::max(lines * ch + (lines - 1) * 8, lh));
    bool threw = false;
    try {
        cap::render_keylog(tl, {}, strip, lcd, "");
    } catch (const fx::Error&) {
        threw = true;
    }
    CHECK(threw);

    // JPEG: a valid file that decodes to nearly the same picture; thin coloured lines keep their
    // colour (no colour subsampling).
    const std::vector<uint8_t> jpg = cap::rgb_to_jpeg(pic.rgb, pic.w, pic.h);
    CHECK(jpg.size() > 4 && jpg[0] == 0xFF && jpg[1] == 0xD8 && jpg[jpg.size() - 2] == 0xFF && jpg.back() == 0xD9);
    const cap::RgbPixels back = cap::decode_image(jpg);
    CHECK(back.w == pic.w && back.h == pic.h && back.rgb.size() == pic.rgb.size());
    if (back.rgb.size() == pic.rgb.size()) {
        double diff = 0;
        for (size_t i = 0; i < pic.rgb.size(); ++i) diff += std::abs(int(pic.rgb[i]) - int(back.rgb[i]));
        CHECK(diff / double(pic.rgb.size()) < 2.0);
    }
    std::vector<uint8_t> stripes(32 * 16 * 3);
    for (size_t i = 0; i < stripes.size(); i += 3) {
        const bool yellow = (i / 3) % 32 % 4 == 1;
        stripes[i] = yellow ? 0xFF : 0x22;
        stripes[i + 1] = yellow ? 0xD7 : 0x26;
        stripes[i + 2] = yellow ? 0x63 : 0x2E;
    }
    const cap::RgbPixels sb = cap::decode_image(cap::rgb_to_jpeg(stripes, 32, 16));
    const uint8_t* yp = &sb.rgb[(8 * 32 + 5) * 3];
    CHECK(sb.w == 32 && yp[0] > 200 && yp[1] > 170 && yp[2] < 140);
    threw = false;
    try {
        cap::rgb_to_jpeg(stripes, 32, 17);
    } catch (const fx::Error&) {
        threw = true;
    }
    CHECK(threw);

    // write_outputs: "jpg" alone writes only the picture (the screens still counted); with a GIF
    // both, under the next free name; no keys, no picture.
    cap::OutputOptions o;
    o.render = {1, true, true};
    o.gif = o.mp4 = false;
    o.jpg = true;
    o.title = "C\xC3\xA2u 1";
    o.base = g_tmp / "keylog";
    const cap::OutputResult r = cap::write_outputs(tl, o);
    for (const auto& e : r.errors) std::fprintf(stderr, "  keylog: %s\n", e.c_str());
    CHECK(r.errors.empty() && r.files == std::vector<fs::path>({g_tmp / "keylog.png"}) && r.images == 6 &&
          r.video_seconds == 0);
    const cap::RgbPixels file = cap::decode_image(read_file((g_tmp / "keylog.png").string()));
    const cap::RgbPixels want =
        cap::render_keylog(tl, cap::keylog_steps(tl, cap::key_captions(tl, strip), 1.5), strip, lcd, o.title);
    CHECK(file.w == want.w && file.h == want.h);
    o.gif = true;
    const cap::OutputResult both = cap::write_outputs(tl, o);
    CHECK(both.errors.empty() && both.files == std::vector<fs::path>({g_tmp / "keylog-2.png", g_tmp / "keylog-2.gif"}));
    cap::Timeline quiet = tl;
    quiet.keys.clear();
    o.gif = false;
    o.base = g_tmp / "quiet";
    const cap::OutputResult q = cap::write_outputs(quiet, o);
    CHECK(q.files.empty() && q.errors.size() == 1 && q.errors[0].rfind("png: no keys", 0) == 0);
    // A video that fails (an "ffmpeg" that is not one) gives no video length; the picture is kept.
    wchar_t sys[MAX_PATH];
    GetSystemDirectoryW(sys, MAX_PATH);
    set_env(L"FX_FFMPEG", fs::path(sys) / L"where.exe");
    o.mp4 = true;
    o.base = g_tmp / "bad-mp4";
    const cap::OutputResult bad = cap::write_outputs(tl, o);
    set_env(L"FX_FFMPEG", {});
    CHECK(bad.files == std::vector<fs::path>({g_tmp / "bad-mp4.png"}) && !bad.errors.empty() && bad.video_seconds == 0);
}

// The problem statement heads the key log in a panel with a label ("Đề bài" / "Problem"): the picture
// widens for a long statement (up to twice its width) before the text wraps, keeps line breaks, and
// leaves the rows below unchanged (screens still right-aligned).
static void test_keylog_problem() {
    cap::Timeline tl;
    tl.frames = {{0.0, vram_with(0)}, {0.5, vram_with(1)}, {1.0, vram_with(2)}};
    tl.keys = {{0.4, "1"}, {0.6, "+"}, {0.8, "="}};
    tl.results = {0.9};
    tl.end = 2.0;
    std::vector<cap::KeyCaption> kc;
    for (const auto& k : tl.keys) kc.push_back({cap::Caption(k.label)});
    const std::vector<cap::KeylogStep> steps = cap::keylog_steps(tl, kc, 1.5);
    const cap::KeyStrip strip(2);
    cap::RenderOptions lcd;
    lcd.scale = 2;
    const int lw = cap::frame_width(lcd), lh = cap::frame_height(lcd), pad = 16;
    const std::string label = "\xC4\x90\xE1\xBB\x81 b\xC3\xA0i";  // "Đề bài"

    const cap::RgbPixels bare = cap::render_keylog(tl, steps, strip, lcd, "", "");
    const cap::RgbPixels shorty = cap::render_keylog(tl, steps, strip, lcd, "x\xC2\xB2 - 4x + 3 = 0", "");
    const cap::RgbPixels labelled = cap::render_keylog(tl, steps, strip, lcd, "x\xC2\xB2 - 4x + 3 = 0", label);
    // A short statement keeps the width; the label adds a line above it.
    CHECK(shorty.w == bare.w && labelled.w == bare.w && labelled.h > shorty.h + 10 && shorty.h > bare.h);
    // The panel: its own colour just inside the top-left corner of the header.
    const uint32_t panel = cap::palette()[cap::kKeyCapEdge];
    const uint8_t* corner = &labelled.rgb[(size_t(pad + 2) * labelled.w + pad + 2) * 3];
    CHECK(corner[0] == uint8_t(panel >> 16) && corner[1] == uint8_t(panel >> 8) && corner[2] == uint8_t(panel));

    // A medium statement widens the picture to fit on one line; a very long one stops at twice the
    // width and wraps (taller than the medium one).
    const std::string medium = "Gi\xE1\xBA\xA3i ph\xC6\xB0\xC6\xA1ng tr\xC3\xACnh x\xC2\xB2 - 4x + 3 = 0 v\xC3\xA0 cho bi\xE1\xBA\xBFt t\xE1\xBB\x95ng hai nghi\xE1\xBB\x87m";
    std::string longer;
    for (int i = 0; i < 12; ++i) longer += medium + ". ";
    const cap::RgbPixels mid = cap::render_keylog(tl, steps, strip, lcd, medium, label);
    const cap::RgbPixels big = cap::render_keylog(tl, steps, strip, lcd, longer, label);
    CHECK(mid.w > bare.w && mid.w < 2 * bare.w && mid.h == labelled.h);
    CHECK(big.w == 2 * bare.w && big.h > mid.h + 40);

    // Line breaks are kept: three lines are taller than one.
    const cap::RgbPixels lines = cap::render_keylog(tl, steps, strip, lcd, "A. 1\nB. 2\nC. 3", label);
    const cap::RgbPixels line = cap::render_keylog(tl, steps, strip, lcd, "A. 1", label);
    CHECK(lines.w == bare.w && lines.h > line.h + 30);

    // Below the header nothing moves: the step's screen is right-aligned, at the same offset.
    const std::vector<uint32_t>& pal = cap::palette();
    auto same = [&](const cap::RgbPixels& in, const cap::Image& want, int x0, int y0) {
        for (int y = 0; y < want.h; ++y)
            for (int x = 0; x < want.w; ++x) {
                const uint32_t c = pal[want.px[size_t(y) * want.w + x]];
                const uint8_t* p = &in.rgb[(size_t(y0 + y) * in.w + x0 + x) * 3];
                if (p[0] != uint8_t(c >> 16) || p[1] != uint8_t(c >> 8) || p[2] != uint8_t(c)) return false;
            }
        return true;
    };
    const cap::Image screen = cap::render_frame(tl.frames[steps[0].frame].vram.data(), lcd);
    CHECK(same(bare, screen, bare.w - pad - lw, pad));
    CHECK(same(big, screen, big.w - pad - lw, pad + (big.h - bare.h)));
    CHECK(lh == screen.h);

    // write_outputs passes the label through.
    cap::OutputOptions o;
    o.render = {1, true, true};
    o.gif = o.mp4 = false;
    o.jpg = true;
    o.title = medium;
    o.title_label = label;
    o.base = g_tmp / "keylog-problem";
    const cap::OutputResult r = cap::write_outputs(tl, o);
    CHECK(r.errors.empty() && r.files.size() == 1);
    const cap::RgbPixels want =  // the key log is drawn at font scale 2 and dot scale 2, as in test_keylog
        cap::render_keylog(tl, cap::keylog_steps(tl, cap::key_captions(tl, strip), 1.5), strip, lcd, medium, label);
    if (!r.files.empty()) {
        const cap::RgbPixels file = cap::decode_image(read_file(r.files[0].string()));
        CHECK(file.w == want.w && file.h == want.h);
    }
}

static void test_recorder() {
    cap::Recorder rec([] { return std::make_unique<FakeReader>(); });
    cap::StartOptions so;
    so.out.render = {1, false, true};
    so.out.base = g_tmp / "rec1";
    so.poll_ms = 5;
    so.detect_keys = true;
    bool threw = false;
    try { rec.stop(); } catch (const fx::Error&) { threw = true; }
    CHECK(threw);
    rec.start(so);
    threw = false;
    try { rec.start(so); } catch (const fx::Error&) { threw = true; }
    CHECK(threw);
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
    rec.note_key("manual");
    CHECK(rec.capturing());
    rec.add_frame(vram_with(30), 0);  // a screen the poller never produces
    rec.add_frame(vram_with(30), 0);  // unchanged: ignored
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    const auto info = rec.info();
    CHECK(info.active && info.capturing && info.frames >= 3 && info.seconds > 0.2);
    const cap::OutputResult r = rec.stop();
    CHECK(r.files.size() == 1 && r.errors.empty() && r.images >= 3);
    CHECK(r.keys == 2);  // AC from memory + the manual note
    CHECK(!rec.info().active && !rec.capturing());
    rec.add_frame(vram_with(31), 0);  // not recording: ignored, no crash
    CHECK(parse_gif(read_file((g_tmp / "rec1.gif").string())).ok);

    // Time limit: capturing stops by itself, stop() still saves.
    so.out.base = g_tmp / "rec2";
    so.max_seconds = 1;
    rec.start(so);
    std::this_thread::sleep_for(std::chrono::milliseconds(1300));
    CHECK(rec.info().active && !rec.info().capturing && !rec.info().note.empty());
    const cap::OutputResult r2 = rec.stop();
    CHECK(r2.files.size() == 1 && r2.seconds <= 1.0);

    cap::Recorder broken([] { return std::make_unique<FailingReader>(); });
    threw = false;
    try { broken.start(so); } catch (const fx::Error&) { threw = true; }
    CHECK(threw && !broken.info().active);
}

class FakeBackend : public fx::Backend {
public:
    std::vector<std::string> pressed;
    std::string name() const override { return "fake"; }
    fx::Status status() override { fx::Status s; s.connected = true; s.backend = "fake"; return s; }
    fx::PressResult press(const fx::KeyDef& k, int) override { pressed.push_back(k.name); return {true, 1}; }
    bool wait_idle(int) override { return true; }
    std::vector<uint8_t> read_memory(uint32_t addr, uint32_t n) override {
        // Like a real reset: the LCD is blank for a moment after reset() (read from two threads).
        if (addr == fx::kVramAddr && n == fx::kVramSize)
            return now_ms() < blank_until_ms.load() ? std::vector<uint8_t>(n, 0) : fixture();
        return std::vector<uint8_t>(n, 0);
    }
    bool reset(int) override {
        blank_until_ms = now_ms() + 120;
        return true;
    }
    std::atomic<long long> blank_until_ms{0};
    static long long now_ms() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }
};

static void test_find_ffmpeg() {
    const fs::path self = [] {
        wchar_t buf[MAX_PATH];
        GetModuleFileNameW(nullptr, buf, MAX_PATH);
        return fs::path(buf);
    }();
    set_env(L"FX_FFMPEG", self);  // any existing file is accepted as given
    CHECK(cap::find_ffmpeg() == self);
    set_env(L"FX_FFMPEG", g_tmp / "no-such-ffmpeg.exe");
    CHECK(cap::find_ffmpeg().empty());
    // A relative FX_FFMPEG is made absolute against the current folder.
    const fs::path cwd = fs::current_path();
    fs::current_path(self.parent_path());
    set_env(L"FX_FFMPEG", self.filename());
    CHECK(cap::find_ffmpeg() == self);
    fs::current_path(cwd);
    set_env(L"FX_FFMPEG", {});
    // Without FX_FFMPEG an ffmpeg.exe in the current folder is not used (only PATH folders are).
    const fs::path decoy_dir = g_tmp / "decoy";
    fs::create_directories(decoy_dir);
    cap::write_new_file(decoy_dir / "ffmpeg.exe", {'M', 'Z'});
    fs::current_path(decoy_dir);
    const fs::path found = cap::find_ffmpeg();
    fs::current_path(cwd);
    CHECK(found != decoy_dir / "ffmpeg.exe");
}

static void test_tools() {
    FakeBackend be;
    fx::FxTools tools(be, [] { return std::make_unique<FakeReader>(); });
    const json list = tools.list_tools();
    bool snap = false, record = false, device = false, headless = false;
    for (const auto& t : list) {
        snap = snap || t["name"] == "fx_snapshot";
        record = record || t["name"] == "fx_record";
        device = device || t["name"] == "fx_record_device";
        if (t["name"] == "fx_headless") {
            headless = t["inputSchema"]["required"] == json::array({"action"}) &&
                       t["annotations"]["readOnlyHint"] == false && t["annotations"]["idempotentHint"] == true;
        }
    }
    CHECK(list.size() == 10 && snap && record && device && headless);
    // fx_headless on a backend without an emulator window: a tool error, not a crash.
    for (const char* action : {"hide", "show", "status"}) {
        const json h = tools.call_tool("fx_headless", {{"action", action}});
        CHECK(h["isError"] == true && h["content"][0]["text"].get<std::string>().find("window") != std::string::npos);
    }
    CHECK(tools.call_tool("fx_headless", {{"action", "toggle"}})["isError"] == true);
    CHECK(tools.call_tool("fx_headless", json::object())["isError"] == true);
    // The art is built in: it loads even with FX_EMULATOR_DIR pointing at no emulator.
    set_env(L"FX_EMULATOR_DIR", g_tmp / "no-emulator");
    CHECK(cap::emulator_art() != nullptr);
    CHECK(cap::emulator_art()->face.w == cap::kFaceW && cap::emulator_art()->face.h == cap::kFaceH);

    const fs::path png = g_tmp / "tool-snap.png";
    json r = tools.call_tool("fx_snapshot", {{"path", png.string()}, {"scale", 2}, {"image", true}});
    CHECK(r["isError"] == false && fs::exists(png));
    CHECK(r["structuredContent"]["width"] == 392 && r["content"].size() == 2);
    cap::RenderOptions snap_opt{2, true, false};
    snap_opt.art = cap::emulator_art();
    CHECK(read_file(png.string()) == cap::image_to_png(cap::render_frame(fixture().data(), snap_opt)));
    CHECK(tools.call_tool("fx_snapshot", {{"path", png.string()}})["isError"] == true);  // exists
    CHECK(tools.call_tool("fx_snapshot", {{"path", "x.jpg"}})["isError"] == true);
    CHECK(tools.call_tool("fx_snapshot", {{"path", 5}})["isError"] == true);
    CHECK(tools.call_tool("fx_snapshot", {{"scale", 9}})["isError"] == true);
    r = tools.call_tool("fx_snapshot", json::object());  // default name in FX_CAPTURES
    CHECK(r["isError"] == false && fs::exists(fs::path(std::u8string(
        reinterpret_cast<const char8_t*>(r["structuredContent"]["path"].get<std::string>().c_str())))));

    CHECK(tools.call_tool("fx_record", json::object())["isError"] == true);  // action missing
    CHECK(tools.call_tool("fx_record", {{"action", "dance"}})["isError"] == true);
    CHECK(tools.call_tool("fx_record", {{"action", "stop"}})["isError"] == true);
    CHECK(tools.call_tool("fx_record", {{"action", "start"}, {"formats", {"avi"}}})["isError"] == true);
    CHECK(tools.call_tool("fx_record", {{"action", "status"}})["structuredContent"]["recording"] == false);
    const fs::path base = g_tmp / "tool-rec";
    r = tools.call_tool("fx_record", {{"action", "start"}, {"formats", {"gif"}}, {"path", base.string()}, {"scale", 1}});
    CHECK(r["isError"] == false);
    CHECK(tools.call_tool("fx_record", {{"action", "start"}, {"formats", {"gif"}}})["isError"] == true);
    CHECK(tools.call_tool("fx_press", {{"keys", {"AC", "1"}}, {"screen", false}})["isError"] == false);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    r = tools.call_tool("fx_record", {{"action", "status"}});
    CHECK(r["structuredContent"]["recording"] == true && r["structuredContent"]["keys"] == 2);
    r = tools.call_tool("fx_record", {{"action", "stop"}});
    CHECK(r["isError"] == false && r["structuredContent"]["files"].size() == 1 && r["structuredContent"]["keys"] == 2);
    CHECK(fs::exists(g_tmp / "tool-rec.gif"));
    // The stop result reports the video length.
    const json& sc = r["structuredContent"];
    CHECK(sc["video_seconds"].get<double>() > 0 && !sc.contains("warning"));
    const std::string stop_text = r["content"][0]["text"];
    CHECK(stop_text.find("\nvideo length ") != std::string::npos);
    // Every client sees the rules: in the instructions and in both recording tools.
    CHECK(tools.instructions().find("one fx_press per result") != std::string::npos);
    for (const auto& t : tools.list_tools())
        if (t["name"] == "fx_record" || t["name"] == "fx_record_device")
            CHECK(t["description"].get<std::string>().find("no idle time") != std::string::npos);
    CHECK(be.pressed == std::vector<std::string>({"[AC]", "[1]"}));

    // Key log picture: "jpg" alone records no video; one row per fx_press call, under the problem (at most 2000 characters).
    CHECK(tools.call_tool("fx_record", {{"action", "start"}, {"formats", {"gif", "mp4", "jpg", "gif"}}})["isError"] == true);
    CHECK(tools.call_tool("fx_record", {{"action", "start"}, {"formats", {"jpg"}}, {"title", std::string(2001, 'x')}})["isError"] == true);
    const fs::path kl = g_tmp / "tool-keylog";
    r = tools.call_tool("fx_record", {{"action", "start"}, {"formats", {"png"}}, {"path", kl.string()},
                                      {"title", "C\xC3\xA2u 1"}});
    CHECK(r["isError"] == false);
    CHECK(tools.call_tool("fx_reset", json::object())["isError"] == false);  // a row of its own
    CHECK(tools.call_tool("fx_press", {{"keys", {"AC", "2"}}, {"screen", false}})["isError"] == false);
    CHECK(tools.call_tool("fx_press", {{"keys", {"+", "3", "="}}, {"screen", false}})["isError"] == false);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    r = tools.call_tool("fx_record", {{"action", "stop"}});
    CHECK(r["isError"] == false && r["structuredContent"]["files"].size() == 1 && fs::exists(g_tmp / "tool-keylog.png"));
    CHECK(r["content"][0]["text"].get<std::string>().find("video length") == std::string::npos);
    const cap::RgbPixels klp = cap::decode_image(read_file((g_tmp / "tool-keylog.png").string()));
    cap::RenderOptions kl_lcd;
    kl_lcd.scale = 2;
    CHECK(klp.h > 2 * 16 + 3 * cap::frame_height(kl_lcd) + 2 * 26);  // three rows and the title

    // Both recorders run at once and get the same keys (the built-in face needs nothing installed).
    set_env(L"FX_EMULATOR_DIR", {});
    const bool art_ok = cap::emulator_art() != nullptr;
    CHECK(art_ok);
    if (!art_ok) return;
    const fs::path dev_base = g_tmp / "tool-dev", lcd_base = g_tmp / "tool-lcd";
    CHECK(tools.call_tool("fx_record_device", {{"action", "start"}, {"formats", {"gif"}}, {"path", dev_base.string()}})["isError"] == false);
    CHECK(tools.call_tool("fx_record", {{"action", "start"}, {"formats", {"gif"}}, {"path", lcd_base.string()}})["isError"] == false);
    CHECK(tools.call_tool("fx_press", {{"keys", {"1", "+", "2"}}, {"screen", false}})["isError"] == false);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    r = tools.call_tool("fx_record_device", {{"action", "status"}});
    CHECK(r["structuredContent"]["recording"] == true && r["structuredContent"]["keys"] == 3);
    r = tools.call_tool("fx_record_device", {{"action", "stop"}});
    CHECK(r["isError"] == false && r["structuredContent"]["keys"] == 3);
    CHECK(tools.call_tool("fx_record", {{"action", "stop"}})["structuredContent"]["keys"] == 3);
    const Gif dg = parse_gif(read_file((g_tmp / "tool-dev.gif").string()));
    CHECK(dg.ok && dg.w == 644 && dg.h == 1302);
    const Gif lg = parse_gif(read_file((g_tmp / "tool-lcd.gif").string()));
    CHECK(lg.ok && lg.w == 588 && lg.h == 76 * 3 + 52);  // calculator's icons, captions as key pictures

    // The whole calculator's strip: the same plain caps below the procedural face.
    const cap::DeviceRenderer real(*cap::emulator_art());
    const cap::Image dev_frame = real.render(vram_with(0).data(), true, {"SHIFT", "1"}, "1");
    CHECK(count(dev_frame, cap::kKeyCap, 1250, 1302) > 1000 && count(dev_frame, cap::kKeyWhite, 1250, 1302) > 50);

    // Every one of the 50 keys gets a cap with clear text in KeyStrip on the procedural face, whether
    // its lettering is cut from the face or (a blank face) set in a Windows font.
    const cap::KeyStrip own(2, cap::emulator_art());
    int signs = 0;
    for (const fx::KeyDef& k : fx::all_keys()) {
        cap::Image a;
        a.w = 300;
        a.h = 52;
        a.px.assign(size_t(a.w) * a.h, cap::kLcdBg);
        own.draw(a, 0, {k.name});
        const int min_px = (std::string_view(k.name) == "[.]") ? 4 : 10;
        signs += count(a, cap::kKeyWhite, 0, 52) > min_px;
    }
    CHECK(signs == 50);
}

int main() {
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    g_tmp = fs::path(tmp) / ("fxMation-test-capture-" + std::to_string(GetCurrentProcessId()));
    fs::create_directories(g_tmp);
    test_lzw_roundtrip();
    test_gif_writer();
    test_font();
    test_render();
    test_dib();
    test_render_art();
    test_device();
    test_key_strip();
    test_coloured_caps();
    test_key_captions();
    test_png();
    test_default_captures_dir();
    test_paths();
    test_write_outputs();
    test_keylog();
    test_keylog_problem();
    test_recorder();
    test_find_ffmpeg();
    test_tools();
    set_env(L"FX_CAPTURES", {});
    std::error_code ec;
    fs::remove_all(g_tmp, ec);  // our own temp folder
    return test_result("test_capture");
}
