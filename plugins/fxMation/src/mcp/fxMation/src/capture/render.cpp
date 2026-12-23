#include "capture/render.h"

#ifndef NOMINMAX  // MSVC builds already define it on the command line
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <map>
#include <mutex>
#include <stdexcept>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "capture/font5x7.h"
#include "common/keys.h"
#include "common/lcd.h"
#include "common/png.h"

namespace fx::capture {

namespace {

constexpr int kMarginDots = 2;  // light border around the dot matrix, same as fx_screen's PNG
constexpr int kIconRowDots = 8, kIconGapDots = 1;  // calculator icons: 8 dots high, 1 dot above the matrix
constexpr uint32_t kDeviceDot = 0x101410;           // dot colour on the face, as the emulator draws it
constexpr uint32_t kLitAccent = 0xFFB547;           // a pressed key is blended halfway towards this
constexpr int kLitPercent = 50;
constexpr int kShapeTolerance = 28;                 // max channel difference within the body around a key
constexpr int kLitEdge = 2;                         // pixels of solid accent along a lit key's edge
constexpr uint32_t kCapColour = 0x3B4252;           // key caps in the strip
// Inks of the labels printed above the keys on the face, by LabelColour (measured on the fx-580VN X
// face): SHIFT yellow, ALPHA red, Base-N blue, complex purple.
constexpr uint32_t kLabelInk[kLabelColours] = {0xFFD763, 0xFF797B, 0x5AAEFF, 0x9C79FF};

struct KeyShape {
    int x = 0, y = 0, w = 0, h = 0;  // bounding box on the face
    std::vector<bool> mask;          // w*h: part of the key
};

int strip_height(int fs) { return 11 * fs; }  // 7*fs glyph + 2*fs above and below

void fill_rect(Image& img, int x0, int y0, int w, int h, uint8_t c) {
    const int xs = std::max(0, x0), x1 = std::min(img.w, x0 + w), y1 = std::min(img.h, y0 + h);
    if (x1 <= xs) return;  // entirely left or right of the image
    for (int y = std::max(0, y0); y < y1; ++y)
        std::fill(img.px.begin() + size_t(y) * img.w + xs, img.px.begin() + size_t(y) * img.w + x1, c);
}

int channel(uint32_t c, int shift) { return int(c >> shift & 0xFF); }

bool dark(uint32_t c) {
    return channel(c, 16) * 299 + channel(c, 8) * 587 + channel(c, 0) * 114 < 128 * 1000;
}

int max_diff(uint32_t a, uint32_t b) {
    int m = 0;
    for (int s = 0; s <= 16; s += 8) m = std::max(m, std::abs(channel(a, s) - channel(b, s)));
    return m;
}

int dist2(uint32_t a, uint32_t b) {
    int d = 0;
    for (int s = 0; s <= 16; s += 8) d += (channel(a, s) - channel(b, s)) * (channel(a, s) - channel(b, s));
    return d;
}

uint32_t blend(uint32_t c, uint32_t to, int percent) {
    uint32_t out = 0;
    for (int s = 0; s <= 16; s += 8)
        out |= uint32_t(channel(c, s) + (channel(to, s) - channel(c, s)) * percent / 100) << s;
    return out;
}

// Lit icons from a strip of the emulator (192*f wide), drawn `scale` pixels per LCD column and
// `rows` pixels high with the top-left corner at (x0, y0).
void draw_icons(Image& img, int x0, int y0, const Lcd& lcd, const RgbImage& strip, int scale, int rows) {
    const int f = strip.w / kLcdW;
    for (int i = 0; i < kIconCount; ++i) {
        if (!lcd.icons[size_t(i)]) continue;
        const auto [first, last] = icon_columns(i);
        for (int tx = first * scale; tx < (last + 1) * scale; ++tx)
            for (int ty = 0; ty < rows; ++ty) {
                const int x = x0 + tx, y = y0 + ty;
                if (x < 0 || y < 0 || x >= img.w || y >= img.h) continue;
                if (dark(strip.at(tx * f / scale, ty * strip.h / rows))) img.px[size_t(y) * img.w + x] = kDot;
            }
    }
}

// The strip that resamples best to `scale` pixels per dot: x3 for multiples of 3 and odd scales above
// 2, x2 for even ones, x1 for scale 1.
const RgbImage& icon_strip(const EmulatorArt& art, int scale) {
    if (scale == 1) return art.icons[0];
    return scale % 2 == 0 && scale % 3 != 0 ? art.icons[1] : art.icons[2];
}

// Key strip: keys from the newest backwards while they fit, the newest highlighted, ".." for dropped ones.
void draw_captions(Image& img, int y, const std::vector<Caption>& caps, int fs) {
    std::vector<std::string> keys;
    for (const Caption& c : caps) keys.push_back(c.label);
    const int sh = strip_height(fs);
    fill_rect(img, 0, y, img.w, sh, kStripBg);
    const int gap = 12 * fs, pad = 2 * fs, avail = img.w - 2 * pad;
    size_t first = keys.size();
    int width = 0;
    while (first > 0) {
        const int w = text_width(keys[first - 1], fs) + (width ? gap : 0);
        const int reserve = first > 1 ? text_width("..", fs) + gap : 0;
        if (width + w + reserve > avail) break;
        width += w;
        --first;
    }
    int x = pad;
    if (first > 0) {
        draw_text(img, x, y + 2 * fs, "..", fs, kStripText);
        x += text_width("..", fs) + gap;
    }
    for (size_t i = first; i < keys.size(); ++i) {
        draw_text(img, x, y + 2 * fs, keys[i], fs, i + 1 == keys.size() ? kHighlight : kStripText);
        x += text_width(keys[i], fs) + gap;
    }
}

// Colours of a histogram, most frequent first (ties by colour value, so the order is stable).
std::vector<uint32_t> by_frequency(const std::unordered_map<uint32_t, size_t>& count) {
    std::vector<std::pair<uint32_t, size_t>> v(count.begin(), count.end());
    std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) {
        return a.second != b.second ? a.second > b.second : a.first < b.first;
    });
    std::vector<uint32_t> out;
    for (const auto& e : v) out.push_back(e.first);
    return out;
}

// The key under a rectangle of the key table, which is often smaller than the key drawn on the face
// (the arrow keys). Key colour: the most common one in the middle half of the rectangle (its centre
// may be lettering). Body colours: the rectangle's corners that differ from it. The key is what
// connects to the centre without crossing the body. It is searched in the rectangle grown by
// half its size on each side where the key fills at least a quarter of that edge (a label touching
// the key at one point does not count), and the holes its lettering leaves are filled. The search
// starts from the key colour nearest to the centre. If that is
// under a quarter of the rectangle, or no corner differs from the key colour, the rectangle itself.
KeyShape find_key_shape(const RgbImage& face, int rx, int ry, int rw, int rh) {
    KeyShape whole{rx, ry, rw, rh, std::vector<bool>(size_t(rw) * rh, true)};
    std::unordered_map<uint32_t, size_t> middle;
    for (int y = ry + rh / 4; y < ry + rh / 4 + std::max(1, rh / 2); ++y)
        for (int x = rx + rw / 4; x < rx + rw / 4 + std::max(1, rw / 2); ++x) ++middle[face.at(x, y)];
    const uint32_t key_colour = by_frequency(middle).front();
    std::vector<uint32_t> body;
    for (const auto& [cx, cy] : {std::pair{rx, ry}, {rx + rw - 1, ry}, {rx, ry + rh - 1}, {rx + rw - 1, ry + rh - 1}})
        if (max_diff(face.at(cx, cy), key_colour) > kShapeTolerance) body.push_back(face.at(cx, cy));
    if (body.empty()) return whole;
    auto is_body = [&](int x, int y) {
        return std::any_of(body.begin(), body.end(), [&](uint32_t b) { return max_diff(face.at(x, y), b) <= kShapeTolerance; });
    };

    // Start: the pixel of the key colour nearest to the centre, else the nearest non-body one. Not
    // simply the centre: it may be dark lettering whose anti-aliased edge is as grey as the body,
    // which would wall the flood in.
    int sx = -1, sy = -1;
    long best = -1;
    for (const bool keyed : {true, false}) {
        for (int y = ry; y < ry + rh; ++y)
            for (int x = rx; x < rx + rw; ++x) {
                const long d = long(x - rx - rw / 2) * (x - rx - rw / 2) + long(y - ry - rh / 2) * (y - ry - rh / 2);
                if ((best >= 0 && d >= best) || is_body(x, y)) continue;
                if (keyed && max_diff(face.at(x, y), key_colour) > kShapeTolerance) continue;
                best = d, sx = x, sy = y;
            }
        if (best >= 0) break;
    }
    if (best < 0) return whole;

    struct Box { int x, y, w, h; };
    // 4-connected flood inside box b from `todo`; `accept(x, y)` (box coordinates) decides who joins.
    auto flood = [](const Box& b, std::vector<bool>& in, std::vector<std::pair<int, int>> todo, auto accept) {
        for (const auto& [x, y] : todo) in[size_t(y) * b.w + x] = true;
        while (!todo.empty()) {
            const auto [x, y] = todo.back();
            todo.pop_back();
            const int nx[4] = {x - 1, x + 1, x, x}, ny[4] = {y, y, y - 1, y + 1};
            for (int n = 0; n < 4; ++n) {
                if (nx[n] < 0 || ny[n] < 0 || nx[n] >= b.w || ny[n] >= b.h || in[size_t(ny[n]) * b.w + nx[n]]) continue;
                if (!accept(nx[n], ny[n])) continue;
                in[size_t(ny[n]) * b.w + nx[n]] = true;
                todo.push_back({nx[n], ny[n]});
            }
        }
    };
    auto key_in = [&](const Box& b) {
        std::vector<bool> key(size_t(b.w) * b.h, false);
        flood(b, key, {{sx - b.x, sy - b.y}}, [&](int x, int y) { return !is_body(b.x + x, b.y + y); });
        return key;
    };

    // Grow the box on the sides where the key runs on past the rectangle: at least a quarter of the
    // line just outside that edge continues the key.
    const Box r{rx, ry, rw, rh};
    const std::vector<bool> in_rect = key_in(r);
    auto runs_on = [&](bool vertical, int at, int out) {  // at: edge line in the rect; out: face line outside
        if (out < 0 || out >= (vertical ? face.w : face.h)) return false;
        int n = 0;
        for (int i = 0; i < (vertical ? rh : rw); ++i) {
            const bool key = in_rect[vertical ? size_t(i) * rw + at : size_t(at) * rw + i];
            n += key && !(vertical ? is_body(out, ry + i) : is_body(rx + i, out));
        }
        return 4 * n >= (vertical ? rh : rw);
    };
    const int left = runs_on(true, 0, rx - 1) ? rw / 2 : 0, right = runs_on(true, rw - 1, rx + rw) ? rw / 2 : 0;
    const int top = runs_on(false, 0, ry - 1) ? rh / 2 : 0, bottom = runs_on(false, rh - 1, ry + rh) ? rh / 2 : 0;
    Box b{std::max(0, rx - left), std::max(0, ry - top), 0, 0};
    b.w = std::min(face.w, rx + rw + right) - b.x;
    b.h = std::min(face.h, ry + rh + bottom) - b.y;
    const std::vector<bool> key = left || right || top || bottom ? key_in(b) : in_rect;

    // Fill the holes: everything not reachable from the box's border without crossing the key.
    std::vector<bool> outside(key.size(), false);
    std::vector<std::pair<int, int>> edge;
    for (int y = 0; y < b.h; ++y)
        for (int x = 0; x < b.w; ++x)
            if ((x == 0 || y == 0 || x == b.w - 1 || y == b.h - 1) && !key[size_t(y) * b.w + x]) edge.push_back({x, y});
    flood(b, outside, edge, [&](int x, int y) { return !key[size_t(y) * b.w + x]; });

    // Bounding box of the filled key.
    int x0 = b.w, y0 = b.h, x1 = -1, y1 = -1;
    size_t n = 0;
    for (int y = 0; y < b.h; ++y)
        for (int x = 0; x < b.w; ++x)
            if (!outside[size_t(y) * b.w + x]) {
                ++n;
                x0 = std::min(x0, x), y0 = std::min(y0, y), x1 = std::max(x1, x), y1 = std::max(y1, y);
            }
    if (n * 4 < size_t(rw) * rh) return whole;
    KeyShape s{b.x + x0, b.y + y0, x1 - x0 + 1, y1 - y0 + 1, {}};
    s.mask.resize(size_t(s.w) * s.h);
    for (int y = 0; y < s.h; ++y)
        for (int x = 0; x < s.w; ++x) s.mask[size_t(y) * s.w + x] = !outside[size_t(y0 + y) * b.w + x0 + x];
    return s;
}

// Pixels of a mask within `width` pixels of its edge (or of the box around it).
std::vector<bool> mask_edge(const KeyShape& s, int width) {
    std::vector<bool> edge(s.mask.size(), false);
    auto in = [&](int x, int y) { return x >= 0 && y >= 0 && x < s.w && y < s.h && s.mask[size_t(y) * s.w + x]; };
    for (int y = 0; y < s.h; ++y)
        for (int x = 0; x < s.w; ++x) {
            if (!in(x, y)) continue;
            for (int dy = -width; dy <= width && !edge[size_t(y) * s.w + x]; ++dy)
                for (int dx = -width; dx <= width; ++dx)
                    if (dx * dx + dy * dy <= width * width && !in(x + dx, y + dy)) {
                        edge[size_t(y) * s.w + x] = true;
                        break;
                    }
        }
    return edge;
}

}  // namespace

const std::vector<uint32_t>& palette() {
    static const std::vector<uint32_t> p = [] {
        std::vector<uint32_t> v = {
            0xCBD5C0,  // kLcdBg: grey-green LCD
            0x1D2321,  // kDot
            0x22262E,  // kStripBg
            0xD8DEE9,  // kStripText
            0xFFB547,  // kHighlight: newest key
            kCapColour,  // kKeyCap
            0x2E3440,  // kKeyCapEdge: halfway between the strip and the cap
        };
        for (int k = 1; k <= kKeyTextShades; ++k)  // kKeyText .. kKeyWhite: cap colour towards white
            v.push_back(blend(kCapColour, 0xF5F7FA, k * 100 / kKeyTextShades));
        for (uint32_t ink : kLabelInk)  // label_shade(): cap colour towards each label ink
            for (int k = 1; k <= kLabelShades; ++k) v.push_back(blend(kCapColour, ink, k * 100 / kLabelShades));
        return v;
    }();
    return p;
}

const char* icon_label(int i) {
    static const char* kLabels[20] = {"S",  "A",  "M",   "STO", "Math", "D", "R", "G", "FIX", "SCI",
                                      "E",  "i",  "ang", "dn",  "<",    "v", "^", ">", "||",  "*"};
    return i >= 0 && i < 20 ? kLabels[i] : "?";
}

int font_scale(int scale) { return std::max(1, scale * 2 / 3); }

int frame_width(const RenderOptions& opt) { return (kLcdW + 2 * kMarginDots) * std::clamp(opt.scale, 1, 8); }

int frame_height(const RenderOptions& opt) {
    const int scale = std::clamp(opt.scale, 1, 8), fs = font_scale(scale);
    const int icons = !opt.icons ? 0 : opt.art ? (kIconRowDots + kIconGapDots) * scale : strip_height(fs);
    const int captions = !opt.captions ? 0 : opt.key_strip ? opt.key_strip->height() : strip_height(fs);
    return (kLcdH + 2 * kMarginDots) * scale + icons + captions;
}

int text_width(const std::string& s, int fs) { return s.empty() ? 0 : int(s.size()) * 6 * fs - fs; }

void draw_text(Image& img, int x, int y, const std::string& s, int fs, uint8_t colour) {
    for (unsigned char ch : s) {
        const uint8_t* g = glyph(ch);
        for (int col = 0; col < kGlyphW; ++col)
            for (int row = 0; row < kGlyphH; ++row)
                if (g[col] & (1 << row)) fill_rect(img, x + col * fs, y + row * fs, fs, fs, colour);
        x += 6 * fs;
    }
}

Image render_frame(const uint8_t* vram, const RenderOptions& opt, const std::vector<Caption>& keys) {
    const int scale = std::clamp(opt.scale, 1, 8), fs = font_scale(scale), sh = strip_height(fs);
    Image img;
    img.w = frame_width(opt);
    img.h = frame_height(opt);
    img.px.assign(size_t(img.w) * img.h, kLcdBg);
    const Lcd lcd = decode_vram(vram);

    int y = 0;
    if (opt.icons && opt.art) {  // the calculator's icons in their places, above the dots
        draw_icons(img, kMarginDots * scale, kMarginDots * scale, lcd, icon_strip(*opt.art, scale), scale,
                   kIconRowDots * scale);
        y += (kIconRowDots + kIconGapDots) * scale;
    } else if (opt.icons) {  // lit icons left to right, in the LCD's own order
        int x = kMarginDots * scale;
        for (int i = 0; i < kIconCount; ++i) {
            if (!lcd.icons[i]) continue;
            const std::string label = icon_label(i);
            if (x + text_width(label, fs) > img.w) break;
            draw_text(img, x, y + 2 * fs, label, fs, kDot);
            x += text_width(label, fs) + 6 * fs;
        }
        y += sh;
    }

    const int top = y + kMarginDots * scale, left = kMarginDots * scale;
    for (int dy = 0; dy < kLcdH; ++dy)
        for (int dx = 0; dx < kLcdW; ++dx)
            if (lcd.at(dx, dy)) fill_rect(img, left + dx * scale, top + dy * scale, scale, scale, kDot);
    y += (kLcdH + 2 * kMarginDots) * scale;

    if (opt.captions && opt.key_strip) opt.key_strip->draw(img, y, keys);
    else if (opt.captions) draw_captions(img, y, keys, fs);
    return img;
}

namespace {

constexpr int kCapFs = 22;     // cap height in font pixels; the strip is KeyStrip::height()
constexpr int kLetterFs = 8;   // a digit or a capital on any cap, in font pixels
constexpr int kMinCapW = 80, kMinCapH = 56;  // the narrowest cap has a number key's proportions
constexpr int kSuper = 4;      // text is drawn this many times larger, then averaged down

enum class CapFont { kWord, kSign, kItalic, kSymbol };

// Text on the cap of each key: the blank keys by name, the others with the sign printed on them.
struct CapLabel {
    const char* key;    // keylog name
    const char* text;   // UTF-8
    CapFont font;
    const char* plain;  // ASCII, when no font has the glyphs
};
constexpr CapLabel kCapLabels[] = {
    {"[SHIFT]", "SHIFT", CapFont::kWord, "SHIFT"},
    {"[ALPHA]", "ALPHA", CapFont::kWord, "ALPHA"},
    {"[MENU]", "MENU", CapFont::kWord, "MENU"},
    {"[ON]", "ON", CapFont::kWord, "ON"},
    {"[Up]", "\xE2\x96\xB2", CapFont::kSymbol, "Up"},           // ▲
    {"[Down]", "\xE2\x96\xBC", CapFont::kSymbol, "Down"},       // ▼
    {"[Left]", "\xE2\x97\x80", CapFont::kSymbol, "Left"},       // ◀
    {"[Right]", "\xE2\x96\xB6", CapFont::kSymbol, "Right"},     // ▶
    {"[OPTN]", "OPTN", CapFont::kWord, "OPTN"},
    {"[CALC]", "CALC", CapFont::kWord, "CALC"},
    {"[Integral]", "\xE2\x88\xAB", CapFont::kSign, "Int"},       // ∫
    {"[x]", "x", CapFont::kItalic, "x"},
    {"[d/c]", "\xE2\x96\xA1/\xE2\x96\xA1", CapFont::kSign, "a/b"},  // □/□
    {"[Square Root]", "\xE2\x88\x9A", CapFont::kSign, "sqrt"},   // √
    {"[x^2]", "x\xC2\xB2", CapFont::kItalic, "x^2"},             // x²
    {"[^]", "x\xE2\x81\xBF", CapFont::kItalic, "x^"},            // xⁿ
    {"[log(a,b)]", "log\xE2\x82\x90" "b", CapFont::kSign, "log"},  // logₐb
    {"[ln]", "ln", CapFont::kWord, "ln"},
    {"[(-)]", "(\xE2\x88\x92)", CapFont::kWord, "(-)"},          // (−)
    {"[''\"]", "\xC2\xB0\xE2\x80\xB2\xE2\x80\xB3", CapFont::kSign, "DMS"},  // °′″
    {"[x^-1]", "x\xE2\x81\xBB\xC2\xB9", CapFont::kItalic, "x^-1"},  // x⁻¹
    {"[sin]", "sin", CapFont::kWord, "sin"},
    {"[cos]", "cos", CapFont::kWord, "cos"},
    {"[tan]", "tan", CapFont::kWord, "tan"},
    {"[STO]", "STO", CapFont::kWord, "STO"},
    {"[ENG]", "ENG", CapFont::kWord, "ENG"},
    {"[(]", "(", CapFont::kWord, "("},
    {"[)]", ")", CapFont::kWord, ")"},
    {"[S<>D]", "S\xE2\x87\x94" "D", CapFont::kSign, "S<>D"},      // S⇔D
    {"[M+]", "M+", CapFont::kWord, "M+"},
    {"[DEL]", "DEL", CapFont::kWord, "DEL"},
    {"[AC]", "AC", CapFont::kWord, "AC"},
    {"[*]", "\xC3\x97", CapFont::kWord, "*"},                    // ×
    {"[/]", "\xC3\xB7", CapFont::kWord, "/"},                    // ÷
    {"[-]", "\xE2\x88\x92", CapFont::kWord, "-"},                // −
    {"[.]", ".", CapFont::kWord, "."},
    {"[*10^x]", "\xC3\x97" "10\xCB\xA3", CapFont::kSign, "x10^x"},  // ×10ˣ
    {"[Ans]", "Ans", CapFont::kWord, "Ans"},
};

const CapLabel* cap_label(std::string_view key) {
    for (const CapLabel& l : kCapLabels)
        if (key == l.key) return &l;
    return nullptr;
}

std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(std::max(0, n)), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}

// Ink coverage (0..255), cropped to the ink.
struct Coverage {
    int w = 0, h = 0;
    std::vector<uint8_t> a;
};

// Text drawn white on black with a Windows font, px pixels per em. Empty when the font is not
// installed (Windows would substitute another) or lacks a glyph of the text.
Coverage gdi_text(const std::wstring& text, const wchar_t* face, int weight, bool italic, int px) {
    Coverage out;
    if (text.empty()) return out;
    HDC dc = CreateCompatibleDC(nullptr);
    if (!dc) return out;
    HFONT font = CreateFontW(-px, 0, 0, 0, weight, italic, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_ONLY_PRECIS,
                             CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, face);
    HGDIOBJ old_font = font ? SelectObject(dc, font) : nullptr;
    wchar_t got[LF_FACESIZE] = {};
    std::vector<WORD> glyphs(text.size());
    SIZE size{};
    const bool usable = font && GetTextFaceW(dc, LF_FACESIZE, got) > 0 && _wcsicmp(got, face) == 0 &&
                        GetGlyphIndicesW(dc, text.c_str(), int(text.size()), glyphs.data(),
                                         GGI_MARK_NONEXISTING_GLYPHS) != GDI_ERROR &&
                        std::none_of(glyphs.begin(), glyphs.end(), [](WORD g) { return g == 0xFFFF; }) &&
                        GetTextExtentPoint32W(dc, text.c_str(), int(text.size()), &size);
    if (usable) {
        const int w = size.cx + 2 * px, h = size.cy + px;  // room for italic overhang and tall signs
        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = w;
        bi.bmiHeader.biHeight = -h;  // top-down
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr;
        HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (bmp && bits) {
            HGDIOBJ old_bmp = SelectObject(dc, bmp);
            std::memset(bits, 0, size_t(w) * h * 4);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, RGB(255, 255, 255));
            TextOutW(dc, px, px / 2, text.c_str(), int(text.size()));
            GdiFlush();
            const auto* p = static_cast<const uint32_t*>(bits);
            auto ink = [&](int x, int y) { return uint8_t(p[size_t(y) * w + x] >> 8 & 0xFF); };  // green
            int x0 = w, y0 = h, x1 = 0, y1 = 0;
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                    if (ink(x, y)) x0 = std::min(x0, x), y0 = std::min(y0, y), x1 = std::max(x1, x + 1), y1 = std::max(y1, y + 1);
            if (x1 > x0) {
                out.w = x1 - x0;
                out.h = y1 - y0;
                out.a.resize(size_t(out.w) * out.h);
                for (int y = 0; y < out.h; ++y)
                    for (int x = 0; x < out.w; ++x) out.a[size_t(y) * out.w + x] = ink(x0 + x, y0 + y);
            }
            SelectObject(dc, old_bmp);
        }
        if (bmp) DeleteObject(bmp);
    }
    if (old_font) SelectObject(dc, old_font);
    if (font) DeleteObject(font);
    DeleteDC(dc);
    return out;
}

// Averages c down to w x h (each output pixel the mean of the source pixels it covers).
Coverage shrink(const Coverage& c, int w, int h) {
    Coverage out;
    out.w = std::max(1, w);
    out.h = std::max(1, h);
    out.a.resize(size_t(out.w) * out.h);
    for (int oy = 0; oy < out.h; ++oy)
        for (int ox = 0; ox < out.w; ++ox) {
            const int sx0 = ox * c.w / out.w, sx1 = std::max(sx0 + 1, (ox + 1) * c.w / out.w);
            const int sy0 = oy * c.h / out.h, sy1 = std::max(sy0 + 1, (oy + 1) * c.h / out.h);
            unsigned sum = 0;
            for (int y = sy0; y < sy1; ++y)
                for (int x = sx0; x < sx1; ++x) sum += c.a[size_t(y) * c.w + x];
            out.a[size_t(oy) * out.w + ox] = uint8_t(sum / unsigned((sx1 - sx0) * (sy1 - sy0)));
        }
    return out;
}

// The text of a cap with capitals about `letter` pixels high: drawn kSuper times larger, then averaged
// down, so its edges are smooth; never taller than max_h. Tries the label's font, then the symbol and
// math fonts, then its ASCII form, and finally the 5x7 font.
Coverage cap_ink(const std::string& text, CapFont font, const char* plain, int letter, int max_h, int fs) {
    if (text == ".") {  // crisp small square decimal period so GDI does not render a 1-px speck
        const int sz = std::max(2, 2 * fs);
        return {sz, sz, std::vector<uint8_t>(size_t(sz) * sz, 255)};
    }
    const int em = std::max(6, letter * 10 / 7);  // capitals are about 0.7 em
    struct Try {
        std::wstring text;
        const wchar_t* face;
        int weight;
        bool italic;
    };
    const std::wstring wt = widen(text);
    std::vector<Try> tries;
    switch (font) {
    case CapFont::kWord: tries.push_back({wt, L"Segoe UI", FW_SEMIBOLD, false}); break;
    case CapFont::kSign: tries.push_back({wt, L"Cambria Math", FW_NORMAL, false}); break;
    case CapFont::kItalic: tries.push_back({wt, L"Cambria", FW_NORMAL, true}); break;
    case CapFont::kSymbol: tries.push_back({wt, L"Segoe UI Symbol", FW_NORMAL, false}); break;
    }
    tries.push_back({wt, L"Segoe UI Symbol", FW_NORMAL, false});
    tries.push_back({wt, L"Cambria Math", FW_NORMAL, false});
    if (plain && text != plain) tries.push_back({widen(plain), L"Segoe UI", FW_SEMIBOLD, false});
    for (const Try& t : tries) {
        const Coverage big = gdi_text(t.text, t.face, t.weight, t.italic, em * kSuper);
        if (big.w == 0) continue;
        double s = 1.0 / kSuper;
        if (big.h * s > max_h) s = double(max_h) / big.h;
        return shrink(big, int(std::lround(big.w * s)), int(std::lround(big.h * s)));
    }
    // No usable Windows font: the built-in 5x7 font.
    const std::string ascii = plain ? plain : text;
    Image tmp;
    tmp.w = std::max(1, text_width(ascii, fs));
    tmp.h = 7 * fs;
    tmp.px.assign(size_t(tmp.w) * tmp.h, 0);
    draw_text(tmp, 0, 0, ascii, fs, 1);
    Coverage c;
    c.w = tmp.w;
    c.h = tmp.h;
    for (uint8_t v : tmp.px) c.a.push_back(v ? 255 : 0);
    return c;
}

// ---- The calculator's own lettering, cut from the emulator face ----

constexpr int kLabelEdge = 3;    // pixels along a key's edge left out of its sign (shading)
constexpr int kLabelBand = 30;   // rows above a blank key searched for the name printed there
constexpr int kLabelReach = 30;  // ... and columns on either side of it
constexpr int kWordGap = 8;      // letters of one colour closer than this form one word
constexpr int kWordColour = 64;  // max channel difference between letters of one word
constexpr int kMinWordH = 4;     // a word is at least this high (not a speck or a rim of shading)
constexpr int kFaintInk = 32;    // coverage (of 255) below this is shading, not ink

bool is_arrow(std::string_view name) {
    return name == "[Up]" || name == "[Down]" || name == "[Left]" || name == "[Right]";
}
bool is_blank(std::string_view name) {
    return name == "[SHIFT]" || name == "[ALPHA]" || name == "[MENU]" || name == "[ON]";
}

int luma(uint32_t c) { return (int(c >> 16 & 0xFF) * 299 + int(c >> 8 & 0xFF) * 587 + int(c & 0xFF) * 114) / 1000; }
int saturation(uint32_t c) {
    const int r = int(c >> 16 & 0xFF), g = int(c >> 8 & 0xFF), b = int(c & 0xFF);
    return std::max({r, g, b}) - std::min({r, g, b});
}

// Ink in the face box (x0, y0, w, h) among the pixels keep(x, y) accepts (box coordinates): how far
// each one's brightness goes from colour `from` towards the farthest of them. Cropped to the ink;
// empty when nothing stands out.
template <typename Keep>
Coverage ink_of(const RgbImage& face, int x0, int y0, int w, int h, uint32_t from, Keep keep) {
    const int base = luma(from);
    int farthest = 0;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (keep(x, y)) farthest = std::max(farthest, std::abs(luma(face.at(x0 + x, y0 + y)) - base));
    Coverage out;
    if (farthest <= kShapeTolerance) return out;
    std::vector<uint8_t> a(size_t(w) * h, 0);
    int bx0 = w, by0 = h, bx1 = -1, by1 = -1;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (!keep(x, y)) continue;
            const int v = std::abs(luma(face.at(x0 + x, y0 + y)) - base) * 255 / farthest;
            if (v < kFaintInk) continue;
            a[size_t(y) * w + x] = uint8_t(v);
            bx0 = std::min(bx0, x), by0 = std::min(by0, y), bx1 = std::max(bx1, x), by1 = std::max(by1, y);
        }
    if (bx1 < 0) return out;
    out.w = bx1 - bx0 + 1;
    out.h = by1 - by0 + 1;
    out.a.resize(size_t(out.w) * out.h);
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) out.a[size_t(y) * out.w + x] = a[size_t(by0 + y) * w + bx0 + x];
    return out;
}

// The sign printed on a key: what differs from the key colour inside its shape, less the shaded edge.
Coverage key_sign(const RgbImage& face, const KeyDef& k) {
    const int rx = std::clamp(k.x, 0, face.w), ry = std::clamp(k.y, 0, face.h);
    const int rw = std::clamp(k.x + k.w, 0, face.w) - rx, rh = std::clamp(k.y + k.h, 0, face.h) - ry;
    if (rw <= 0 || rh <= 0) return {};
    const KeyShape s = find_key_shape(face, rx, ry, rw, rh);
    const std::vector<bool> edge = mask_edge(s, kLabelEdge);
    const int bottom = s.h - std::max(kLabelEdge, s.h / 9);  // exclude the thicker 3D bottom bevel
    auto inner = [&](int x, int y) {
        return y < bottom && s.mask[size_t(y) * s.w + x] && !edge[size_t(y) * s.w + x];
    };
    std::unordered_map<uint32_t, size_t> count;
    for (int y = 0; y < s.h; ++y)
        for (int x = 0; x < s.w; ++x)
            if (inner(x, y)) ++count[face.at(s.x + x, s.y + y)];
    if (count.empty()) return {};
    return ink_of(face, s.x, s.y, s.w, s.h, by_frequency(count).front(), inner);
}

// The name printed above a blank key (SHIFT, ALPHA, MENU, ON). Letters are 8-connected pixels unlike
// the body there; letters of one colour close together are a word. Of the words over the key's
// columns the least colourful one is its name: "MENU" in white, not "SETUP" in the SHIFT colour.
Coverage printed_name(const RgbImage& face, const KeyDef& k) {
    const int y0 = std::clamp(k.y - kLabelBand, 0, face.h), y1 = std::clamp(k.y, 0, face.h);
    const int x0 = std::clamp(k.x - kLabelReach, 0, face.w), x1 = std::clamp(k.x + k.w + kLabelReach, 0, face.w);
    const int w = x1 - x0, h = y1 - y0;
    if (w <= 0 || h <= 0) return {};
    std::unordered_map<uint32_t, size_t> count;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) ++count[face.at(x, y)];
    const uint32_t body = by_frequency(count).front();
    auto ink = [&](int x, int y) { return max_diff(face.at(x0 + x, y0 + y), body) > kShapeTolerance; };

    struct Part { int x0, y0, x1, y1; uint32_t colour; int word; };  // [x0, x1) x [y0, y1)
    std::vector<Part> parts;
    std::vector<int> part_of(size_t(w) * h, -1);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            if (part_of[size_t(y) * w + x] >= 0 || !ink(x, y)) continue;
            const int id = int(parts.size());
            Part p{x, y, x + 1, y + 1, face.at(x0 + x, y0 + y), -1};
            std::vector<std::pair<int, int>> todo{{x, y}};
            part_of[size_t(y) * w + x] = id;
            while (!todo.empty()) {
                const auto [cx, cy] = todo.back();
                todo.pop_back();
                const uint32_t c = face.at(x0 + cx, y0 + cy);
                if (max_diff(c, body) > max_diff(p.colour, body)) p.colour = c;
                p.x0 = std::min(p.x0, cx), p.y0 = std::min(p.y0, cy), p.x1 = std::max(p.x1, cx + 1), p.y1 = std::max(p.y1, cy + 1);
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int nx = cx + dx, ny = cy + dy;
                        if (nx < 0 || ny < 0 || nx >= w || ny >= h || part_of[size_t(ny) * w + nx] >= 0 || !ink(nx, ny)) continue;
                        part_of[size_t(ny) * w + nx] = id;
                        todo.push_back({nx, ny});
                    }
            }
            parts.push_back(p);
        }

    // Words, left to right.
    std::vector<size_t> order(parts.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return parts[a].x0 < parts[b].x0; });
    std::vector<Part> words;  // word: its box and the colour of its first letter
    for (size_t i : order) {
        Part& p = parts[i];
        for (size_t j = 0; j < words.size() && p.word < 0; ++j) {
            Part& wd = words[j];
            if (max_diff(p.colour, wd.colour) <= kWordColour && p.x0 - wd.x1 < kWordGap && p.y0 < wd.y1 && wd.y0 < p.y1) {
                p.word = int(j);
                wd.x0 = std::min(wd.x0, p.x0), wd.y0 = std::min(wd.y0, p.y0), wd.x1 = std::max(wd.x1, p.x1), wd.y1 = std::max(wd.y1, p.y1);
            }
        }
        if (p.word < 0) {
            p.word = int(words.size());
            words.push_back(p);
        }
    }
    int best = -1;
    for (size_t j = 0; j < words.size(); ++j) {
        const Part& wd = words[j];
        if (x0 + wd.x1 <= k.x || x0 + wd.x0 >= k.x + k.w || wd.y1 - wd.y0 < kMinWordH) continue;
        if (best < 0 || saturation(wd.colour) < saturation(words[size_t(best)].colour)) best = int(j);
    }
    if (best < 0) return {};
    // The word's box and one pixel around it (soft edges), without other words' letters.
    const Part& wd = words[size_t(best)];
    const int bx = std::max(0, wd.x0 - 1), by = std::max(0, wd.y0 - 1);
    const int bw = std::min(w, wd.x1 + 1) - bx, bh = std::min(h, wd.y1 + 1) - by;
    return ink_of(face, x0 + bx, y0 + by, bw, bh, body, [&](int x, int y) {
        const int id = part_of[size_t(by + y) * w + bx + x];
        return id < 0 || parts[size_t(id)].word == best;
    });
}

// ---- Labels printed in colour above the keys (SHIFT, ALPHA, Base-N and complex functions) ----

constexpr int kLabelReachX = 14;    // columns beyond the key's, on either side, searched for its labels
constexpr int kLabelMinShare = 38;  // of 255: less of the way from the body to a label ink is no label
constexpr int kLabelSolid = 128;    // a label part has a pixel at least this far towards its ink
constexpr double kLabelOffLine = 45;  // max RGB distance from the line between the body and the ink
constexpr int kBracketGap = 2;      // brackets end and start at most this far from the word inside
constexpr int kSpeck = 2;           // parts of at most this many pixels are specks

bool is_modifier(std::string_view name) { return name == "[SHIFT]" || name == "[ALPHA]"; }

// How far colour p lies along the line from `body` to `ink` (255 = at the ink; may be outside
// 0..255), and its RGB distance from that line.
std::pair<int, double> along(uint32_t p, uint32_t body, uint32_t ink) {
    double dd = 0, qd = 0;
    for (int s = 0; s <= 16; s += 8) {
        const double d = channel(ink, s) - channel(body, s), q = channel(p, s) - channel(body, s);
        dd += d * d;
        qd += q * d;
    }
    const double t = dd > 0 ? qd / dd : 0;
    double off = 0;
    for (int s = 0; s <= 16; s += 8) {
        const double e = (channel(p, s) - channel(body, s)) - t * (channel(ink, s) - channel(body, s));
        off += e * e;
    }
    return {int(std::lround(t * 255)), std::sqrt(off)};
}

// Two coverages of one size (b may be empty: w 0) cropped together to the box of their values of at
// least `faint`, so that they stay aligned; both empty if there are none.
void crop_together(Coverage& a, Coverage& b, int faint) {
    int x0 = a.w, y0 = a.h, x1 = -1, y1 = -1;
    for (const Coverage* c : {&a, &b}) {
        if (c->w != a.w || c->h != a.h) continue;  // the empty b
        for (int y = 0; y < c->h; ++y)
            for (int x = 0; x < c->w; ++x)
                if (c->a[size_t(y) * c->w + x] >= faint)
                    x0 = std::min(x0, x), y0 = std::min(y0, y), x1 = std::max(x1, x), y1 = std::max(y1, y);
    }
    for (Coverage* c : {&b, &a}) {  // b first: its size is compared with a's
        if (c != &a && (c->w != a.w || c->h != a.h)) continue;
        Coverage out;
        if (x1 >= 0) {
            out.w = x1 - x0 + 1;
            out.h = y1 - y0 + 1;
            out.a.resize(size_t(out.w) * out.h);
            for (int y = 0; y < out.h; ++y)
                for (int x = 0; x < out.w; ++x) out.a[size_t(y) * out.w + x] = c->a[size_t(y0 + y) * c->w + x0 + x];
        }
        *c = std::move(out);
    }
}

// A label cut from the face: its word in `colour`, and for a word in brackets (Base-N's A-F, complex
// mode's angle) the brackets in `accent_colour` (else accent.w 0), both in one frame so that they
// scale together. word_h: the height of the word alone.
struct Label {
    Coverage ink, accent;
    LabelColour colour = LabelColour::kYellow, accent_colour = LabelColour::kYellow;
    int word_h = 0;
};

// Height of the rows of c that have a value of at least kFaintInk (0 if none).
int ink_height(const Coverage& c) {
    int y0 = c.h, y1 = -1;
    for (int y = 0; y < c.h; ++y)
        for (int x = 0; x < c.w; ++x)
            if (c.a[size_t(y) * c.w + x] >= kFaintInk) y0 = std::min(y0, y), y1 = std::max(y1, y);
    return y1 < 0 ? 0 : y1 - y0 + 1;
}

// The labels printed in colour above a key, by KeyLayer (empty where it has none; kPlain unused).
// Each pixel of the band above the key is taken as a blend of the body colour and the nearest label
// ink (kLabelInk). Touching pixels of one ink form parts; a speck of another ink inside a part joins
// it, and parts without a solid pixel (the soft rim of a white name) or cut by the band's top (the row
// above) are dropped. Parts of one ink closer than kWordGap form words; a word is the key's if its
// middle is over the key and it is at least kMinWordH high. A yellow or red word with a blue or purple
// part right before and right after it (touching it, not yet a bracket of another word) is bracketed
// (Base-N's [A], complex mode's [angle]); those parts are brackets, no words. kShift: the yellow
// words outside purple brackets; kComplexShift: those inside, with their brackets; kAlpha: the red
// words alone; kBaseN: the blue words, else the red ones in blue brackets, with their brackets (as
// printed); kComplex: the purple words. SHIFT and ALPHA themselves have none (their names are their
// own caps).
std::array<Label, kKeyLayers> coloured_labels(const RgbImage& face, const KeyDef& k) {
    std::array<Label, kKeyLayers> out;
    if (is_modifier(k.name)) return out;
    const int y0 = std::clamp(k.y - kLabelBand, 0, face.h), y1 = std::clamp(k.y, 0, face.h);
    const int x0 = std::clamp(k.x - kLabelReachX, 0, face.w), x1 = std::clamp(k.x + k.w + kLabelReachX, 0, face.w);
    const int w = x1 - x0, h = y1 - y0;
    if (w <= 0 || h <= 0) return out;
    std::unordered_map<uint32_t, size_t> count;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) ++count[face.at(x, y)];
    const uint32_t body = by_frequency(count).front();

    // The ink of each pixel (-1: none) and how far towards it (0..255).
    const size_t n = size_t(w) * h;
    std::vector<int> ink(n, -1);
    std::vector<uint8_t> amount(n, 0);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const uint32_t p = face.at(x0 + x, y0 + y);
            double best = kLabelOffLine;
            for (int c = 0; c < kLabelColours; ++c) {
                const auto [t, off] = along(p, body, kLabelInk[c]);
                if (t < kLabelMinShare || off > best) continue;
                best = off;
                ink[size_t(y) * w + x] = c;
                amount[size_t(y) * w + x] = uint8_t(std::min(t, 255));
            }
        }

    struct Part { int x0, y0, x1, y1, ink, size; bool solid, bracket; int word; };  // [x0, x1) x [y0, y1)
    std::vector<Part> parts;
    std::vector<int> part_of(n, -1);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const size_t i = size_t(y) * w + x;
            if (part_of[i] >= 0 || ink[i] < 0) continue;
            const int id = int(parts.size());
            Part p{x, y, x + 1, y + 1, ink[i], 0, false, false, -1};
            std::vector<std::pair<int, int>> todo{{x, y}};
            part_of[i] = id;
            while (!todo.empty()) {
                const auto [cx, cy] = todo.back();
                todo.pop_back();
                ++p.size;
                p.solid = p.solid || amount[size_t(cy) * w + cx] >= kLabelSolid;
                p.x0 = std::min(p.x0, cx), p.y0 = std::min(p.y0, cy), p.x1 = std::max(p.x1, cx + 1), p.y1 = std::max(p.y1, cy + 1);
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int nx = cx + dx, ny = cy + dy;
                        if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
                        const size_t j = size_t(ny) * w + nx;
                        if (part_of[j] >= 0 || ink[j] != p.ink) continue;
                        part_of[j] = id;
                        todo.push_back({nx, ny});
                    }
            }
            parts.push_back(p);
        }
    // Specks join a bigger part of another ink they touch (anti-aliasing inside a letter), or go.
    std::vector<int> speck_of(n, -1);
    for (size_t i = 0; i < n; ++i)
        if (part_of[i] >= 0 && parts[size_t(part_of[i])].size <= kSpeck) speck_of[i] = part_of[i];
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const size_t i = size_t(y) * w + x;
            if (speck_of[i] < 0) continue;
            int join = -1;
            for (int dy = -1; dy <= 1 && join < 0; ++dy)
                for (int dx = -1; dx <= 1 && join < 0; ++dx) {
                    const int nx = x + dx, ny = y + dy;
                    if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
                    const int q = part_of[size_t(ny) * w + nx];
                    if (q >= 0 && parts[size_t(q)].size > kSpeck) join = q;
                }
            part_of[i] = join;
            if (join < 0) continue;
            Part& p = parts[size_t(join)];
            amount[i] = uint8_t(std::clamp(along(face.at(x0 + x, y0 + y), body, kLabelInk[p.ink]).first, 0, 255));
            p.x0 = std::min(p.x0, x), p.y0 = std::min(p.y0, y), p.x1 = std::max(p.x1, x + 1), p.y1 = std::max(p.y1, y + 1);
        }
    auto kept = [&](const Part& p) { return p.size > kSpeck && p.solid && p.y0 > 0; };

    // inside: ink of the brackets around it; left, right: their parts
    struct Word { int x0, y0, x1, y1, ink, inside = -1, left = -1, right = -1; };
    std::vector<Word> words;
    // Words of one ink from its parts that are no brackets, left to right.
    auto make_words = [&](int c) {
        std::vector<int> ids;
        for (size_t i = 0; i < parts.size(); ++i)
            if (parts[i].ink == c && kept(parts[i]) && !parts[i].bracket) ids.push_back(int(i));
        std::sort(ids.begin(), ids.end(), [&](int a, int b) { return parts[size_t(a)].x0 < parts[size_t(b)].x0; });
        int current = -1;
        for (int id : ids) {
            Part& p = parts[size_t(id)];
            if (current >= 0 && p.x0 - words[size_t(current)].x1 < kWordGap) {
                Word& wd = words[size_t(current)];
                wd.x0 = std::min(wd.x0, p.x0), wd.y0 = std::min(wd.y0, p.y0), wd.x1 = std::max(wd.x1, p.x1), wd.y1 = std::max(wd.y1, p.y1);
            } else {
                current = int(words.size());
                words.push_back({p.x0, p.y0, p.x1, p.y1, c});
            }
            p.word = current;
        }
    };
    const int yellow = int(LabelColour::kYellow), red = int(LabelColour::kRed);
    const int blue = int(LabelColour::kBlue), purple = int(LabelColour::kPurple);
    make_words(yellow);
    make_words(red);
    for (Word& wd : words) {  // brackets: a blue or purple part ending just before and one starting just after
        for (const int c : {blue, purple}) {
            auto beside = [&](bool left) {
                for (Part& p : parts) {
                    if (p.ink != c || !kept(p) || p.bracket || p.y0 >= wd.y1 || wd.y0 >= p.y1) continue;
                    if (left ? p.x0 < wd.x0 && p.x1 >= wd.x0 - kBracketGap && p.x1 <= wd.x0 + 1
                             : p.x1 > wd.x1 && p.x0 <= wd.x1 + kBracketGap && p.x0 >= wd.x1 - 1)
                        return &p;
                }
                return static_cast<Part*>(nullptr);
            };
            Part *l = beside(true), *r = beside(false);
            if (!l || !r) continue;
            l->bracket = r->bracket = true;
            wd.inside = c;
            wd.left = int(l - parts.data());
            wd.right = int(r - parts.data());
        }
    }
    make_words(blue);
    make_words(purple);

    // Each layer's words over the key, cut out with their own pixels only (and their brackets').
    std::array<std::vector<int>, kKeyLayers> layer_words;
    std::vector<int> red_in_blue;
    for (size_t i = 0; i < words.size(); ++i) {
        const Word& wd = words[i];
        const int middle = x0 + (wd.x0 + wd.x1) / 2;
        if (middle < k.x || middle >= k.x + k.w || wd.y1 - wd.y0 < kMinWordH) continue;
        auto add = [&](KeyLayer l) { layer_words[size_t(l)].push_back(int(i)); };
        if (wd.ink == yellow) add(wd.inside == purple ? KeyLayer::kComplexShift : KeyLayer::kShift);
        if (wd.ink == red) add(KeyLayer::kAlpha);
        if (wd.ink == red && wd.inside == blue) red_in_blue.push_back(int(i));
        if (wd.ink == blue) add(KeyLayer::kBaseN);
        if (wd.ink == purple) add(KeyLayer::kComplex);
    }
    if (layer_words[size_t(KeyLayer::kBaseN)].empty()) layer_words[size_t(KeyLayer::kBaseN)] = red_in_blue;
    for (int l = 1; l < kKeyLayers; ++l) {
        const std::vector<int>& ids = layer_words[size_t(l)];
        if (ids.empty()) continue;
        const KeyLayer layer = KeyLayer(l);
        const bool bracketed = layer == KeyLayer::kComplexShift || (layer == KeyLayer::kBaseN && words[size_t(ids[0])].ink == red);
        std::vector<int> brackets;
        if (bracketed)
            for (int id : ids) brackets.insert(brackets.end(), {words[size_t(id)].left, words[size_t(id)].right});
        Label& lb = out[size_t(l)];
        lb.colour = LabelColour(words[size_t(ids[0])].ink);
        lb.accent_colour = LabelColour(words[size_t(ids[0])].inside < 0 ? words[size_t(ids[0])].ink : words[size_t(ids[0])].inside);
        lb.ink = {w, h, std::vector<uint8_t>(n, 0)};
        if (!brackets.empty()) lb.accent = {w, h, std::vector<uint8_t>(n, 0)};
        for (size_t i = 0; i < n; ++i) {
            const int p = part_of[i];
            if (p < 0 || !kept(parts[size_t(p)]) || amount[i] < kFaintInk) continue;
            if (parts[size_t(p)].bracket) {
                if (std::find(brackets.begin(), brackets.end(), p) != brackets.end()) lb.accent.a[i] = amount[i];
            } else if (std::find(ids.begin(), ids.end(), parts[size_t(p)].word) != ids.end()) {
                lb.ink.a[i] = amount[i];
            }
        }
        lb.word_h = ink_height(lb.ink);
        crop_together(lb.ink, lb.accent, kFaintInk);
    }
    return out;
}

// Catmull-Rom cubic.
double cubic(double x) {
    x = std::abs(x);
    if (x < 1) return (1.5 * x - 2.5) * x * x + 1;
    if (x < 2) return ((-0.5 * x + 2.5) * x - 4) * x + 2;
    return 0;
}

// Each of `lines` rows of n_in values resampled to n_out (the filter widened when shrinking);
// values beyond the ends are 0.
std::vector<float> resample_rows(const std::vector<float>& in, int lines, int n_in, int n_out) {
    std::vector<float> out(size_t(lines) * n_out, 0.0f);
    const double scale = double(n_out) / n_in, widen = std::max(1.0, 1.0 / scale);
    for (int o = 0; o < n_out; ++o) {
        const double centre = (o + 0.5) / scale - 0.5;
        const int i0 = int(std::floor(centre - 2 * widen)), i1 = int(std::ceil(centre + 2 * widen));
        double sum = 0;
        std::vector<std::pair<int, double>> taps;
        for (int i = i0; i <= i1; ++i) {
            const double wt = cubic((i - centre) / widen);
            if (wt == 0) continue;
            sum += wt;
            if (i >= 0 && i < n_in) taps.push_back({i, wt});
        }
        if (sum == 0) continue;
        for (int l = 0; l < lines; ++l) {
            double v = 0;
            for (const auto& [i, wt] : taps) v += wt * in[size_t(l) * n_in + i];
            out[size_t(l) * n_out + o] = float(v / sum);
        }
    }
    return out;
}

std::vector<float> transpose(const std::vector<float>& in, int w, int h) {
    std::vector<float> out(in.size());
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) out[size_t(x) * h + y] = in[size_t(y) * w + x];
    return out;
}

// Ink scaled by s with a cubic filter, not cropped. Enlarged ink has its edges steepened, so that
// letters a few pixels high on the face stay crisp instead of blurred.
Coverage scale_frame(const Coverage& c, double s) {
    const int w = std::max(1, int(std::lround(c.w * s))), h = std::max(1, int(std::lround(c.h * s)));
    std::vector<float> v(c.a.begin(), c.a.end());
    for (float& f : v) f /= 255.0f;
    v = resample_rows(v, c.h, c.w, w);                                     // h rows of w
    v = transpose(resample_rows(transpose(v, w, c.h), w, c.h, h), h, w);    // h rows of w
    Coverage out;
    std::vector<uint8_t> a(v.size());
    for (size_t i = 0; i < v.size(); ++i) {
        double t = std::clamp(double(v[i]), 0.0, 1.0);
        if (s >= 1.5) {  // smoothstep over the middle half
            t = std::clamp((t - 0.25) / 0.5, 0.0, 1.0);
            t = t * t * (3 - 2 * t);
        }
        a[i] = uint8_t(std::lround(t * 255));
    }
    out.w = w;
    out.h = h;
    out.a = std::move(a);
    return out;
}

// Ink scaled by s (scale_frame), cropped again to the ink.
Coverage scale_ink(const Coverage& c, double s) {
    if (c.w == 0 || std::abs(s - 1) < 0.01) return c;
    Coverage out = scale_frame(c, s), none;
    crop_together(out, none, kFaintInk / 2);
    return out;
}

// A label scaled by s: its word and brackets alike, cropped together.
Label scale_label(const Label& l, double s) {
    if (l.ink.w == 0 || std::abs(s - 1) < 0.01) return l;
    Label out = l;
    out.ink = scale_frame(l.ink, s);
    out.accent = l.accent.w ? scale_frame(l.accent, s) : Coverage{};
    crop_together(out.ink, out.accent, kFaintInk / 2);
    return out;
}

}  // namespace

struct KeyStrip::Others {
    std::mutex mu;
    std::map<std::string, Cap> caps;
};

namespace {

int corner_radius(int h) { return std::max(2, h * 18 / 100); }

// Width of a cap h high: its text and a quarter of h on each side, at least a number key's proportions.
int cap_width_for(const Coverage& ink, int h) {
    return std::max(int(std::lround(double(h) * kMinCapW / kMinCapH)), ink.w + 2 * (h / 4));
}

// The tallest ink that fits a cap h high: a margin of an eighth of h above and below.
int max_ink_height(int h) { return h - 2 * std::max(1, h / 8); }

// Ink scaled by `want`, less if it would be taller than max_ink_height(h).
double fit_scale(const Coverage& ink, double want, int h) {
    return std::max(0.01, std::min(want, double(max_ink_height(h)) / std::max(1, ink.h)));
}
Coverage fitted(const Coverage& ink, double want, int h) {
    return ink.w ? scale_ink(ink, fit_scale(ink, want, h)) : ink;
}
Label fitted(const Label& l, double want, int h) {
    return l.ink.w ? scale_label(l, fit_scale(l.ink, want, h)) : l;  // ink and accent share one frame
}

int median(std::vector<int> v) {
    if (v.empty()) return 0;
    std::nth_element(v.begin(), v.begin() + std::ptrdiff_t(v.size() / 2), v.end());
    return v[v.size() / 2];
}

// A cap w x h with corners of radius r and the ink centred on it in `shades` shades from index `text`
// on; an accent of the ink's size (brackets) in shades from `accent_text` on where it is stronger
// (a template only because KeyStrip::Cap is private).
template <typename CapT>
CapT make_cap(const Coverage& ink, int w, int h, int r, uint8_t text, int shades, const Coverage* accent = nullptr,
              uint8_t accent_text = 0, int ty_override = -1) {
    if (accent && (accent->w != ink.w || accent->h != ink.h)) accent = nullptr;
    CapT c;
    c.h = h;
    c.w = w;
    c.px.assign(size_t(c.w) * c.h, kStripBg);
    // Corners: the share of kSuper x kSuper sample points inside the rounded rectangle.
    auto inside = [&](double x, double y) {
        const double cx = std::clamp(x, double(r), double(c.w - r)), cy = std::clamp(y, double(r), double(c.h - r));
        return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= double(r) * r;
    };
    for (int y = 0; y < c.h; ++y)
        for (int x = 0; x < c.w; ++x) {
            int in = 0;
            for (int sy = 0; sy < kSuper; ++sy)
                for (int sx = 0; sx < kSuper; ++sx) in += inside(x + (sx + 0.5) / kSuper, y + (sy + 0.5) / kSuper);
            const int share = in * 4 / (kSuper * kSuper);  // 0..4
            c.px[size_t(y) * c.w + x] = share >= 3 ? kKeyCap : share >= 1 ? kKeyCapEdge : kStripBg;
        }
    const int tx = (c.w - ink.w) / 2;
    const int ty = ty_override >= 0 ? std::clamp(ty_override, 0, std::max(0, c.h - ink.h)) : (c.h - ink.h) / 2;
    for (int y = 0; y < ink.h; ++y)
        for (int x = 0; x < ink.w; ++x) {
            if (tx + x < 0 || ty + y < 0 || tx + x >= c.w || ty + y >= c.h) continue;  // ink wider than the cap
            const int level = (ink.a[size_t(y) * ink.w + x] * shades + 127) / 255;  // 0..shades
            const int accent_level = accent ? (accent->a[size_t(y) * ink.w + x] * shades + 127) / 255 : 0;
            uint8_t& p = c.px[size_t(ty + y) * c.w + tx + x];
            if (p != kKeyCap) continue;
            if (accent_level > level) p = uint8_t(accent_text + accent_level - 1);
            else if (level > 0) p = uint8_t(text + level - 1);
        }
    return c;
}

}  // namespace

KeyStrip::KeyStrip(int fs, const EmulatorArt* art) : fs_(std::max(1, fs)), others_(std::make_unique<Others>()) {
    const auto all = all_keys();
    const int h = kCapFs * fs_, letter = kLetterFs * fs_, r = corner_radius(h);
    // The calculator's own lettering: the sign on each key (the arrow pad has none), the names above
    // the blank keys, and the coloured labels above the keys.
    std::vector<Coverage> sign(all.size());
    std::vector<std::array<Label, kKeyLayers>> labels(all.size());
    if (art)
        for (size_t i = 0; i < all.size(); ++i) {
            if (!is_arrow(all[i].name))
                sign[i] = is_blank(all[i].name) ? printed_name(art->face, all[i]) : key_sign(art->face, all[i]);
            labels[i] = coloured_labels(art->face, all[i]);
        }
    // One letter size on every cap: each kind of lettering is scaled so that its typical height (the
    // median of the kind: a digit on the number keys, a capital on the function keys, the printed
    // names) becomes `letter`; signs keep their size relative to their kind ("=" stays shorter than
    // "1"). The kinds are the key sizes in the key table; the coloured labels are printed like the names.
    std::map<std::pair<int, int>, std::vector<int>> kind_heights;
    std::vector<int> name_heights, label_heights;
    for (size_t i = 0; i < all.size(); ++i) {
        if (sign[i].w) (is_blank(all[i].name) ? name_heights : kind_heights[{all[i].w, all[i].h}]).push_back(sign[i].h);
        for (const Label& l : labels[i])
            if (l.ink.w) label_heights.push_back(l.word_h);
    }
    const int name_h = median(name_heights.empty() ? label_heights : name_heights);
    keys_.resize(all.size());
    for (size_t i = 0; i < all.size(); ++i) {
        const KeyDef& k = all[i];
        Coverage ink = sign[i];
        if (ink.w) {
            const int typical = is_blank(k.name) ? name_h : median(kind_heights[{k.w, k.h}]);
            ink = fitted(ink, double(letter) / std::max(1, typical), h);
        } else {  // Windows fonts at the same letter size
            const CapLabel* l = cap_label(k.name);
            const std::string name = std::string(k.name).substr(1, std::strlen(k.name) - 2);  // no brackets
            ink = l ? cap_ink(l->text, l->font, l->plain, letter, max_ink_height(h), fs_)
                    : cap_ink(name, CapFont::kWord, nullptr, letter, max_ink_height(h), fs_);
        }
        const int base_y = (h + letter) / 2;
        const std::string_view kn(k.name);
        const int plain_ty = (kn == "[.]" || kn == "[cos]") ? base_y - ink.h : -1;
        keys_[i][0] = make_cap<Cap>(ink, cap_width_for(ink, h), h, r, kKeyText, kKeyTextShades, nullptr, 0, plain_ty);
        for (int l = 1; l < kKeyLayers; ++l) {
            if (!labels[i][size_t(l)].ink.w) continue;
            const Label label = fitted(labels[i][size_t(l)], double(letter) / std::max(1, name_h), h);
            const int layer_ty = (kn == "[)]" && KeyLayer(l) == KeyLayer::kShift) ? base_y - label.ink.h + fs_ : -1;
            keys_[i][size_t(l)] = make_cap<Cap>(label.ink, cap_width_for(label.ink, h), h, r, label_shade(label.colour, 0),
                                                kLabelShades, label.accent.w ? &label.accent : nullptr,
                                                label_shade(label.accent_colour, 0), layer_ty);
        }
    }
}

KeyStrip::~KeyStrip() = default;

std::string KeyStrip::cap_text(const std::string& label) {
    const KeyDef* def = label.empty() ? nullptr : find_key(label);
    if (!def) return label;
    const CapLabel* l = cap_label(def->name);
    return l ? l->text : std::string(def->name).substr(1, std::strlen(def->name) - 2);
}

const KeyStrip::Cap& KeyStrip::cap(const Caption& c) const {
    if (const KeyDef* def = c.label.empty() ? nullptr : find_key(c.label)) {
        const auto& caps = keys_[size_t(def - all_keys().data())];
        const Cap& layered = caps[size_t(c.layer)];
        return layered.w ? layered : caps[0];
    }
    std::lock_guard<std::mutex> lock(others_->mu);
    auto it = others_->caps.find(c.label);
    if (it == others_->caps.end()) {
        const int h = kCapFs * fs_;
        const Coverage ink = cap_ink(c.label, CapFont::kWord, nullptr, kLetterFs * fs_, max_ink_height(h), fs_);
        it = others_->caps.emplace(c.label, make_cap<Cap>(ink, cap_width_for(ink, h), h, corner_radius(h), kKeyText,
                                                          kKeyTextShades)).first;
    }
    return it->second;
}

bool KeyStrip::has(const Caption& c) const {
    if (c.layer == KeyLayer::kPlain) return true;
    const KeyDef* def = c.label.empty() ? nullptr : find_key(c.label);
    return def && keys_[size_t(def - all_keys().data())][size_t(c.layer)].w > 0;
}

int KeyStrip::cap_width(const Caption& c) const { return cap(c).w; }

int KeyStrip::cap_height() const { return kCapFs * fs_; }

void KeyStrip::draw_cap(Image& img, int x, int y, const Caption& caption) const {
    const Cap& c = cap(caption);
    for (int cy = 0; cy < c.h; ++cy)
        for (int cx = 0; cx < c.w; ++cx) {
            const int px = x + cx, py = y + cy;
            if (px >= 0 && py >= 0 && px < img.w && py < img.h) img.px[size_t(py) * img.w + px] = c.px[size_t(cy) * c.w + cx];
        }
}

void KeyStrip::draw(Image& img, int y, const std::vector<Caption>& keys) const {
    const int fs = fs_, h = kCapFs * fs, pad = 2 * fs, gap = 3 * fs;
    fill_rect(img, 0, y, img.w, height(), kStripBg);
    // Keys from the newest backwards while they fit; ".." for the dropped ones.
    const int avail = img.w - 2 * pad, dots = text_width("..", fs) + 2 * gap;
    size_t first = keys.size();
    int total = 0;
    while (first > 0) {
        const int w = cap(keys[first - 1]).w + (total ? gap : 0);
        if (total + w + (first > 1 ? dots : 0) > avail) break;
        total += w;
        --first;
    }
    int x = pad;
    if (first > 0) {
        draw_text(img, x + gap, y + pad + (h - 7 * fs) / 2, "..", fs, kStripText);
        x += dots;
    }
    for (size_t i = first; i < keys.size(); ++i) {
        const Cap& c = cap(keys[i]);
        draw_cap(img, x, y + pad, keys[i]);
        if (i + 1 == keys.size()) fill_rect(img, x, y + pad + h + fs, c.w, fs, kHighlight);  // the newest
        x += c.w + gap;
    }
}

DeviceRenderer::DeviceRenderer(const EmulatorArt& art) : art_(art) {
    const RgbImage& face = art.face;
    pal_ = capture::palette();  // the shared Colour values (the member palette() is pal_ itself)
    pal_[kLcdBg] = face.at(kFaceLcdX + 2, kFaceLcdY + 2);
    pal_[kDot] = kDeviceDot;

    // Shape of every key, and how often each lit colour occurs.
    const auto all = all_keys();
    keys_.resize(all.size());
    std::unordered_map<uint32_t, size_t> lit_count, face_count;
    std::vector<std::vector<bool>> edges(all.size());
    for (size_t i = 0; i < all.size(); ++i) {
        const int rx = std::clamp(all[i].x, 0, face.w), ry = std::clamp(all[i].y, 0, face.h);
        const int rw = std::clamp(all[i].x + all[i].w, 0, face.w) - rx, rh = std::clamp(all[i].y + all[i].h, 0, face.h) - ry;
        if (rw <= 0 || rh <= 0) continue;
        const KeyShape s = find_key_shape(face, rx, ry, rw, rh);
        Key& k = keys_[i];
        k.x = s.x, k.y = s.y, k.w = s.w, k.h = s.h, k.shape = s.mask;
        edges[i] = mask_edge(s, kLitEdge);
        for (int y = 0; y < k.h; ++y)
            for (int x = 0; x < k.w; ++x)
                if (k.shape[size_t(y) * k.w + x] && !edges[i][size_t(y) * k.w + x])
                    ++lit_count[blend(face.at(k.x + x, k.y + y), kLitAccent, kLitPercent)];
    }
    for (uint32_t c : face.px) ++face_count[c];

    // Palette: the Colour values (kHighlight is the accent of lit edges), the most frequent face
    // colours, then the most frequent lit colours (at least 24 slots for them). Every other colour
    // maps to the nearest entry.
    const std::vector<uint32_t> fc = by_frequency(face_count), lc = by_frequency(lit_count);
    const size_t free = 256 - pal_.size();
    const size_t lit_slots = std::min(lc.size(), std::max<size_t>(free - std::min(fc.size(), free), 24));
    const size_t face_slots = std::min(fc.size(), free - lit_slots);
    const size_t face_begin = pal_.size();
    pal_.insert(pal_.end(), fc.begin(), fc.begin() + std::ptrdiff_t(face_slots));
    const size_t face_end = pal_.size();
    pal_.insert(pal_.end(), lc.begin(), lc.begin() + std::ptrdiff_t(lit_slots));
    auto nearest = [&](uint32_t c, size_t from, size_t to) {
        size_t best = from;
        for (size_t i = from; i < to; ++i)
            if (dist2(c, pal_[i]) < dist2(c, pal_[best])) best = i;
        return uint8_t(best);
    };
    std::unordered_map<uint32_t, uint8_t> to_index;
    face_.resize(face.px.size());
    for (size_t p = 0; p < face.px.size(); ++p) {
        auto it = to_index.find(face.px[p]);
        if (it == to_index.end()) it = to_index.emplace(face.px[p], nearest(face.px[p], face_begin, face_end)).first;
        face_[p] = it->second;
    }
    to_index.clear();
    for (size_t i = 0; i < keys_.size(); ++i) {
        Key& k = keys_[i];
        k.lit.resize(size_t(k.w) * k.h);
        for (int y = 0; y < k.h; ++y)
            for (int x = 0; x < k.w; ++x) {
                const size_t j = size_t(y) * k.w + x;
                if (!k.shape[j]) {
                    k.lit[j] = face_[size_t(k.y + y) * face.w + k.x + x];
                    continue;
                }
                if (edges[i][j]) {
                    k.lit[j] = kHighlight;
                    continue;
                }
                const uint32_t c = blend(face.at(k.x + x, k.y + y), kLitAccent, kLitPercent);
                auto it = to_index.find(c);
                if (it == to_index.end()) it = to_index.emplace(c, nearest(c, face_begin, pal_.size())).first;
                k.lit[j] = it->second;
            }
    }
    strip_ = std::make_unique<KeyStrip>(2, &art);
}

int DeviceRenderer::height(bool captions) const { return kFaceH + (captions ? strip_->height() : 0); }

Image DeviceRenderer::render(const uint8_t* vram, bool captions, const std::vector<Caption>& keys,
                             const std::string& lit) const {
    Image img;
    img.w = kFaceW;
    img.h = height(captions);
    img.px.assign(size_t(img.w) * img.h, kStripBg);
    std::copy(face_.begin(), face_.end(), img.px.begin());

    if (const KeyDef* def = lit.empty() ? nullptr : find_key(lit)) {
        const Key& k = keys_[size_t(def - all_keys().data())];
        for (int y = 0; y < k.h; ++y)
            std::copy_n(k.lit.begin() + std::ptrdiff_t(size_t(y) * k.w), k.w,
                        img.px.begin() + std::ptrdiff_t(size_t(k.y + y) * img.w + k.x));
    }

    const Lcd lcd = decode_vram(vram);
    const RgbImage& strip = art_.icons[1];  // the face shows the LCD at 2 px per dot
    fill_rect(img, kFaceLcdX, kFaceIconsY, kLcdW * 2, strip.h, kLcdBg);
    draw_icons(img, kFaceLcdX, kFaceIconsY, lcd, strip, 2, strip.h);
    fill_rect(img, kFaceLcdX, kFaceLcdY, kLcdW * 2, kLcdH * 2, kLcdBg);
    for (int dy = 0; dy < kLcdH; ++dy)
        for (int dx = 0; dx < kLcdW; ++dx)
            if (lcd.at(dx, dy)) fill_rect(img, kFaceLcdX + dx * 2, kFaceLcdY + dy * 2, 2, 2, kDot);
    if (captions) strip_->draw(img, kFaceH, keys);
    return img;
}

std::vector<uint8_t> image_to_png(const Image& img) {
    if (img.w <= 0 || img.h <= 0 || img.px.size() != size_t(img.w) * img.h) throw std::invalid_argument("bad image");
    const auto& pal = palette();
    // 4 bits per pixel (the first 16 colours) unless the image uses a label colour past them.
    const bool wide = std::any_of(img.px.begin(), img.px.end(), [](uint8_t i) { return i >= 16; });
    const size_t colours = wide ? pal.size() : std::min<size_t>(pal.size(), 16);
    const int stride = wide ? img.w : (img.w + 1) / 2;
    std::vector<uint8_t> raw;
    raw.reserve(size_t(img.h) * (stride + 1));
    for (int y = 0; y < img.h; ++y) {
        raw.push_back(0);  // filter type: none
        const uint8_t* row = img.px.data() + size_t(y) * img.w;
        if (wide) raw.insert(raw.end(), row, row + img.w);
        else
            for (int x = 0; x < img.w; x += 2)
                raw.push_back(uint8_t((row[x] & 0x0F) << 4 | (x + 1 < img.w ? row[x + 1] & 0x0F : 0)));
    }
    std::vector<uint8_t> plte;
    for (size_t i = 0; i < colours; ++i) {
        plte.push_back(uint8_t(pal[i] >> 16));
        plte.push_back(uint8_t(pal[i] >> 8));
        plte.push_back(uint8_t(pal[i]));
    }
    return png_file(uint32_t(img.w), uint32_t(img.h), wide ? 8 : 4, 3, plte, raw);
}

std::vector<uint8_t> image_to_rgb(const Image& img, int out_w, int out_h) {
    return image_to_rgb(img, out_w, out_h, palette());
}

std::vector<uint8_t> image_to_rgb(const Image& img, int out_w, int out_h, const std::vector<uint32_t>& pal) {
    if (out_w < img.w || out_h < img.h) throw std::invalid_argument("rgb canvas smaller than the image");
    std::vector<uint8_t> rgb(size_t(out_w) * out_h * 3);
    for (int y = 0; y < out_h; ++y)
        for (int x = 0; x < out_w; ++x) {
            const uint8_t idx = (x < img.w && y < img.h) ? img.px[size_t(y) * img.w + x] : kLcdBg;
            const uint32_t c = pal[idx < pal.size() ? idx : 0];
            uint8_t* p = &rgb[(size_t(y) * out_w + x) * 3];
            p[0] = uint8_t(c >> 16);
            p[1] = uint8_t(c >> 8);
            p[2] = uint8_t(c);
        }
    return rgb;
}

}  // namespace fx::capture
