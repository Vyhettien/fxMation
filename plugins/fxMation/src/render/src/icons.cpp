// The order and meaning of the icons were checked on the emulator (bit 0 of VRAM row-0 bytes):
//   S A M STO Math D R G FIX SCI E i angle down-arrow left down up right pause sun
#include "icons.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <numbers>
#include <sstream>
#include <utility>

namespace fxr {

const IconInfo kIcons[kIconCount] = {
    {"S", "S", 0, 5},          {"A", "A", 8, 13},           {"M", "M", 18, 22},
    {"STO", "STO", 27, 36},    {"Math", "Math", 40, 52},    {"D", "D", 57, 62},
    {"R", "R", 64, 69},        {"G", "G", 71, 76},          {"FIX", "FIX", 82, 92},
    {"SCI", "SCI", 95, 105},   {"E", "E", 110, 115},        {"i", "i", 119, 122},
    {"Angle", "ang", 125, 130}, {"Down_Arrow", "dn", 132, 138}, {"Left", "<", 142, 147},
    {"Down", "v", 150, 154},   {"Up", "^", 157, 161},       {"Right", ">", 164, 169},
    {"Pause", "||", 172, 180}, {"Sun", "*", 184, 191},
};

std::string icon_file(int i) {
    char nn[4];
    std::snprintf(nn, sizeof nn, "%02d", i);
    return std::string(kIcons[i].name) + "_icon_" + nn;
}

const Rgb kIconBg = {0xCB, 0xD5, 0xC0}, kIconInk = {0x1D, 0x23, 0x21};

namespace {

constexpr double kTop = 1.9, kBottom = 8.1;  // vertical extent of the icons, in dots (6.2 tall, centred in 10)
constexpr double kPi = std::numbers::pi;

// A shape paints its polygon (add) or clears it again (cut). Shapes apply in order, so overlapping
// strokes merge and a later cut punches letters out of a box.
struct IconShape {
    bool add;
    std::vector<Pt> poly;
};
using Shapes = std::vector<IconShape>;

Shapes& operator+=(Shapes& a, const Shapes& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}
Shapes operator+(Shapes a, const Shapes& b) { return a += b; }

std::vector<Pt> rect(double x0, double y0, double x1, double y1) { return {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}}; }

std::vector<Pt> rounded_rect(double x0, double y0, double x1, double y1, double r, int steps = 6) {
    std::vector<Pt> pts;
    const double corners[4][3] = {{x1 - r, y0 + r, -90}, {x1 - r, y1 - r, 0}, {x0 + r, y1 - r, 90}, {x0 + r, y0 + r, 180}};
    for (const auto& c : corners)
        for (int k = 0; k <= steps; ++k) {
            const double a = (c[2] + 90.0 * k / steps) * (kPi / 180.0);
            pts.push_back({c[0] + r * std::cos(a), c[1] + r * std::sin(a)});
        }
    return pts;
}

// A straight bar of the given width from p to q, ends extended by half the width (square caps),
// so bars that meet at a corner leave no notch.
std::vector<Pt> bar(Pt p, Pt q, double width) {
    const double dx = q.x - p.x, dy = q.y - p.y;
    const double n = std::hypot(dx, dy);
    const double ux = dx / n * width / 2, uy = dy / n * width / 2;
    const double ox = -uy, oy = ux;
    const Pt a{p.x - ux, p.y - uy}, b{q.x + ux, q.y + uy};
    return {{a.x + ox, a.y + oy}, {b.x + ox, b.y + oy}, {b.x - ox, b.y - oy}, {a.x - ox, a.y - oy}};
}

Shapes polyline(const std::vector<Pt>& pts, double width, bool add = true) {
    Shapes out;
    for (size_t i = 0; i + 1 < pts.size(); ++i) out.push_back({add, bar(pts[i], pts[i + 1], width)});
    return out;
}

// Letters: strokes in a unit box (x 0..1 across the letter's width, y 0..1 top to bottom), and the
// letter's width in units.
struct Letter {
    std::vector<std::vector<Pt>> strokes;
    double width;
};
const std::map<char, Letter>& letters() {
    static const std::map<char, Letter> m = {
        {'S', {{{{1, .16}, {.84, 0}, {.16, 0}, {0, .16}, {0, .34}, {.16, .5}, {.84, .5}, {1, .66}, {1, .84}, {.84, 1},
                 {.16, 1}, {0, .84}}}, 1.0}},
        {'A', {{{{0, 1}, {0, .2}, {.2, 0}, {.8, 0}, {1, .2}, {1, 1}}, {{0, .56}, {1, .56}}}, 1.0}},
        {'M', {{{{0, 1}, {0, 0}, {.5, .45}, {1, 0}, {1, 1}}}, 1.15}},
        {'D', {{{{0, 0}, {.7, 0}, {1, .28}, {1, .72}, {.7, 1}, {0, 1}, {0, 0}}}, 1.0}},
        {'R', {{{{0, 1}, {0, 0}, {.8, 0}, {1, .18}, {1, .36}, {.8, .54}, {0, .54}}, {{.5, .54}, {1, 1}}}, 1.0}},
        {'G', {{{{1, .18}, {.82, 0}, {.18, 0}, {0, .18}, {0, .82}, {.18, 1}, {.82, 1}, {1, .82}, {1, .54}, {.5, .54}}}, 1.0}},
        {'C', {{{{1, .18}, {.82, 0}, {.18, 0}, {0, .18}, {0, .82}, {.18, 1}, {.82, 1}, {1, .82}}}, 1.0}},
        {'F', {{{{1, 0}, {0, 0}, {0, 1}}, {{0, .5}, {.8, .5}}}, .85}},
        {'I', {{{{.5, 0}, {.5, 1}}, {{0, 0}, {1, 0}}, {{0, 1}, {1, 1}}}, .6}},
        {'X', {{{{0, 0}, {1, 1}}, {{1, 0}, {0, 1}}}, 1.0}},
    };
    return m;
}

// Stroked string centred in the box (x0, y0)-(x1, y1), strokes included. Letters keep a 0.62
// width:height ratio and are narrowed only when the string would not fit.
Shapes text(const std::string& s, double x0, double y0, double x1, double y1, double width, bool add = true,
            double gap = 0.45) {
    const double ix0 = x0 + width / 2, iy0 = y0 + width / 2, ix1 = x1 - width / 2, iy1 = y1 - width / 2;
    const double h = iy1 - iy0;
    double units = 0;
    for (char c : s) units += letters().at(c).width;
    units += gap * double(s.size() - 1);
    const double u = std::min(h * 0.62, (ix1 - ix0) / units);  // width of one letter unit
    double pen = ix0 + ((ix1 - ix0) - units * u) / 2;
    Shapes out;
    for (char c : s) {
        const Letter& l = letters().at(c);
        for (const auto& st : l.strokes) {
            std::vector<Pt> pts;
            for (const Pt& p : st) pts.push_back({pen + p.x * l.width * u, iy0 + p.y * h});
            out += polyline(pts, width, add);
        }
        pen += (l.width + gap) * u;
    }
    return out;
}

// ---- the icons ----

// Light letter on a dark rounded box (S, A, D, R, G).
Shapes boxed(const char* letter, int c0, int c1) {
    Shapes box{{true, rounded_rect(c0, kTop - 0.1, c1 + 1, kBottom + 0.1, 0.75)}};
    return box + text(letter, c0 + 0.95, kTop + 0.8, c1 + 0.05, kBottom - 0.8, 0.85, false);
}

Shapes plain(const char* s, int c0, int c1, double width = 0.92, double gap = 0.45, double pad_y = 0.2) {
    return text(s, c0, kTop + pad_y, c1 + 1, kBottom - pad_y, width, true, gap);
}

// Arrow pointing into a small boxed 'x': store into a variable.
Shapes sto(int c0, int c1) {
    const double w = 0.85, cy = (kTop + kBottom) / 2;
    const double bx0 = c1 - 4.4, bx1 = c1 + 0.9, by0 = kTop + 0.2, by1 = kBottom - 0.2;
    const Shapes frame = polyline({{bx0, by0}, {bx1, by0}, {bx1, by1}, {bx0, by1}, {bx0, by0}}, 0.75);
    const double ix0 = bx0 + 1.4, ix1 = bx1 - 1.4, iy0 = by0 + 1.5, iy1 = by1 - 1.5;
    const Shapes x_mark = polyline({{ix0, iy0}, {ix1, iy1}}, 0.75) + polyline({{ix1, iy0}, {ix0, iy1}}, 0.75);
    const double tip = bx0 - 0.4;
    const Shapes shaft = polyline({{c0 + 0.3, cy}, {tip - 1.1, cy}}, w);
    const Shapes head{{true, {{tip + 0.2, cy}, {tip - 1.5, cy - 1.6}, {tip - 1.5, cy + 1.6}}}};
    return frame + x_mark + shaft + head;
}

// Compact radical sign over a small box with a diagonal edit nib: natural textbook input.
Shapes math_icon(int c0, int c1) {
    const double w = 0.88;
    const double x = c0 + 1.0;  // slightly inset so the icon feels balanced across its 13 dots
    const double right = c1 - 0.4;
    const Shapes rad = polyline({{x, kTop + 3.4}, {x + 1.1, kTop + 2.8}, {x + 2.3, kBottom - 0.2}, {x + 3.9, kTop + 0.2},
                                 {right - 1.4, kTop + 0.2}}, w);
    const double bx0 = x + 4.8, bx1 = right - 2.0, by0 = kTop + 2.1, by1 = kBottom - 0.3;
    const Shapes box = polyline({{bx0, by0}, {bx1, by0}, {bx1, by1}, {bx0, by1}, {bx0, by0}}, 0.8);
    const Shapes nib = polyline({{bx1 + 0.2, by0 + 1.6}, {right + 0.2, kTop + 0.7}}, 0.82);
    return rad + box + nib;
}

// Engineering E: a capital with crisp slab serifs.
Shapes serif_e(int c0, int c1) {
    const double w = 0.95;
    const double x0 = c0 + 1.2, x1 = c1 + 1 - w / 2, y0 = kTop + 0.2 + w / 2, y1 = kBottom - 0.2 - w / 2;
    const double ym = (y0 + y1) / 2;
    return polyline({{x1, y0 + 1.1}, {x1, y0}, {c0 + 0.4, y0}}, w) + polyline({{x1, y1 - 1.1}, {x1, y1}, {c0 + 0.4, y1}}, w) +
           polyline({{x0, y0}, {x0, y1}}, w) + polyline({{x0, ym}, {x1 - 1.3, ym}}, w);
}

// Italic complex 'i' with subtle top/bottom serifs.
Shapes italic_i(int c0, int) {
    const double w = 0.95;
    return polyline({{c0 + 2.5, kTop + 2.4}, {c0 + 1.6, kBottom - 0.3}}, w) +
           polyline({{c0 + 1.6, kTop + 2.4}, {c0 + 2.6, kTop + 2.4}}, 0.75) +
           polyline({{c0 + 1.1, kBottom - 0.3}, {c0 + 2.5, kBottom - 0.3}}, 0.75) +
           Shapes{{true, rounded_rect(c0 + 2.1, kTop + 0.1, c0 + 3.3, kTop + 1.3, 0.45)}};
}

Shapes angle(int c0, int c1) {
    const double w = 0.92, base = kBottom - 0.3 - w / 2;
    return polyline({{c1 + 1 - w / 2, kTop + 0.6}, {c0 + w / 2 + 0.2, base}, {c1 + 1 - w / 2, base}}, w);
}

// Hollow down arrow (outline).
Shapes down_arrow(int c0, int c1) {
    const double w = 0.82, cx = (c0 + c1 + 1) / 2.0;
    const double l = c0 + w / 2 + 0.1, r = c1 + 1 - w / 2 - 0.1, mid_y = kTop + 3.0, top = kTop + 0.2 + w / 2;
    return polyline({{cx - 1.1, top}, {cx + 1.1, top}, {cx + 1.1, mid_y}, {r, mid_y}, {cx, kBottom - 0.2}, {l, mid_y},
                     {cx - 1.1, mid_y}, {cx - 1.1, top}}, w);
}

enum class Dir { kLeft, kRight, kUp, kDown };
Shapes triangle(int c0, int c1, Dir d) {
    const double x0 = c0 + 0.2, x1 = c1 + 0.8, cx = (x0 + x1) / 2, cy = (kTop + kBottom) / 2, h = 2.3;
    switch (d) {
        case Dir::kLeft: return {{true, {{x0, cy}, {x1, cy - h}, {x1, cy + h}}}};
        case Dir::kRight: return {{true, {{x1, cy}, {x0, cy - h}, {x0, cy + h}}}};
        case Dir::kUp: return {{true, {{cx, kTop + 0.8}, {x1, kBottom - 0.8}, {x0, kBottom - 0.8}}}};
        case Dir::kDown: return {{true, {{cx, kBottom - 0.8}, {x0, kTop + 0.8}, {x1, kTop + 0.8}}}};
    }
    return {};
}

Shapes pause(int c0, int c1) {
    return {{true, rect(c0 + 1.3, kTop + 0.4, c0 + 3.6, kBottom - 0.4)}, {true, rect(c1 - 2.6, kTop + 0.4, c1 - 0.3, kBottom - 0.4)}};
}

Shapes sun(int c0, int c1) {
    const double cx = (c0 + c1 + 1) / 2.0, cy = (kTop + kBottom) / 2;
    std::vector<Pt> disc;
    for (int k = 0; k < 24; ++k) {
        const double a = 2 * kPi * k / 24;
        disc.push_back({cx + 1.4 * std::cos(a), cy + 1.4 * std::sin(a)});
    }
    Shapes out{{true, disc}};
    for (int k = 0; k < 8; ++k) {
        const double a = kPi * k / 4;
        out.push_back({true, bar({cx + 2.3 * std::cos(a), cy + 2.3 * std::sin(a)}, {cx + 2.95 * std::cos(a), cy + 2.95 * std::sin(a)}, 0.7)});
    }
    return out;
}

Shapes icon_shapes(int i) {
    const int c0 = kIcons[i].first, c1 = kIcons[i].last;
    switch (i) {
        case 0: return boxed("S", c0, c1);
        case 1: return boxed("A", c0, c1);
        case 2: return plain("M", c0, c1, 1.12);
        case 3: return sto(c0, c1);
        case 4: return math_icon(c0, c1);
        case 5: return boxed("D", c0, c1);
        case 6: return boxed("R", c0, c1);
        case 7: return boxed("G", c0, c1);
        case 8: return plain("FIX", c0, c1, 0.85, 0.55, 0.35);
        case 9: return plain("SCI", c0, c1, 0.85, 0.55, 0.35);
        case 10: return serif_e(c0, c1);
        case 11: return italic_i(c0, c1);
        case 12: return angle(c0, c1);
        case 13: return down_arrow(c0, c1);
        case 14: return triangle(c0, c1, Dir::kLeft);
        case 15: return triangle(c0, c1, Dir::kDown);
        case 16: return triangle(c0, c1, Dir::kUp);
        case 17: return triangle(c0, c1, Dir::kRight);
        case 18: return pause(c0, c1);
        case 19: return sun(c0, c1);
        default: return {};
    }
}

// Inside intervals of one polygon on the horizontal line y (non-zero rule).
std::vector<std::pair<double, double>> spans(const std::vector<Pt>& poly, double y) {
    std::vector<std::pair<double, int>> hits;
    const size_t n = poly.size();
    for (size_t i = 0; i < n; ++i) {
        const Pt a = poly[i], b = poly[(i + 1) % n];
        if ((a.y <= y && y < b.y) || (b.y <= y && y < a.y))
            hits.push_back({a.x + (y - a.y) * (b.x - a.x) / (b.y - a.y), b.y > a.y ? 1 : -1});
    }
    std::sort(hits.begin(), hits.end());
    std::vector<std::pair<double, double>> out;
    int wind = 0;
    for (size_t k = 0; k < hits.size(); ++k) {
        wind += hits[k].second;
        if (wind != 0 && k + 1 < hits.size()) out.push_back({hits[k].first, hits[k + 1].first});
    }
    return out;
}

// Two-colour mask of the whole strip at `scale`: 8 x 8 samples per pixel, dark where at least half
// of them are painted; pixels outside every icon's columns stay clear.
std::vector<uint8_t> strip_mask(int scale) {
    static std::map<int, std::vector<uint8_t>> cache;
    if (auto it = cache.find(scale); it != cache.end()) return it->second;
    constexpr int ss = 8;
    const int w = kStripW * scale, h = kStripH * scale;
    std::vector<IconShape> shapes;
    for (int i = 0; i < kIconCount; ++i)
        for (IconShape s : icon_shapes(i)) {
            for (Pt& p : s.poly) p = {p.x * scale, p.y * scale};
            shapes.push_back(std::move(s));
        }
    std::vector<std::pair<double, double>> ybounds;
    for (const IconShape& s : shapes) {
        double lo = 1e300, hi = -1e300;
        for (const Pt& p : s.poly) lo = std::min(lo, p.y), hi = std::max(hi, p.y);
        ybounds.push_back({lo, hi});
    }
    std::vector<int> cover(size_t(w) * h, 0);
    std::vector<uint8_t> line(size_t(w) * ss);
    for (int sy = 0; sy < h * ss; ++sy) {
        const double y = (sy + 0.5) / ss;
        std::fill(line.begin(), line.end(), uint8_t{0});
        for (size_t k = 0; k < shapes.size(); ++k) {
            if (!(ybounds[k].first <= y && y <= ybounds[k].second)) continue;
            for (const auto& [a, b] : spans(shapes[k].poly, y)) {
                const long lo = std::max(0L, long(std::ceil(a * ss - 0.5)));
                const long hi = std::min(long(w) * ss, long(std::ceil(b * ss - 0.5)));
                for (long sx = lo; sx < hi; ++sx) line[size_t(sx)] = shapes[k].add ? 1 : 0;
            }
        }
        int* row = &cover[size_t(sy / ss) * w];
        for (int sx = 0; sx < w * ss; ++sx)
            if (line[size_t(sx)]) ++row[sx / ss];
    }
    std::vector<uint8_t> allowed(size_t(w), 0);
    for (const IconInfo& ic : kIcons)
        for (int x = ic.first * scale; x < (ic.last + 1) * scale; ++x) allowed[size_t(x)] = 1;
    std::vector<uint8_t> mask(cover.size());
    for (size_t i = 0; i < cover.size(); ++i) mask[i] = cover[i] >= ss * ss / 2 && allowed[i % size_t(w)];
    return cache.emplace(scale, std::move(mask)).first->second;
}

// Ink pixels opaque; every other pixel fully transparent. Transparent pixels still carry the LCD
// green as their colour, so a decoder that drops alpha (the renderer's WIC 24-bit conversion) gets
// exactly the two-colour icon the renderer expects.
Image two_colour(const std::vector<uint8_t>& mask, int mask_w, int x0, int w, int h) {
    Image img{w, h, std::vector<uint8_t>(size_t(w) * h * 3), std::vector<uint8_t>(size_t(w) * h)};
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const bool ink = mask[size_t(y) * mask_w + x0 + x] != 0;
            const Rgb c = ink ? kIconInk : kIconBg;
            const size_t i = size_t(y) * w + x;
            uint8_t* p = &img.rgb[i * 3];
            p[0] = c.r, p[1] = c.g, p[2] = c.b;
            img.alpha[i] = ink ? 255 : 0;
        }
    return img;
}

std::string fmt(double v) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.3f", v);
    std::string s = buf;
    while (s.back() == '0') s.pop_back();
    if (s.back() == '.') s.pop_back();
    return s == "-0" ? "0" : s;
}

std::string poly_path(const std::vector<Pt>& poly, const Rgb& fill) {
    std::ostringstream o;
    o << "<path fill=\"" << fill.str() << "\" d=\"";
    for (size_t k = 0; k < poly.size(); ++k) o << (k ? " L " : "M ") << fmt(poly[k].x) << ',' << fmt(poly[k].y);
    o << " Z\"/>";
    return o.str();
}

// Shapes of icon i as SVG elements, in LCD dot coordinates, on a transparent background. A run of
// cut shapes becomes a mask over everything drawn before it, so cut letters are holes, not green.
std::string icon_elements(int i) {
    const Shapes shapes = icon_shapes(i);
    std::string body;
    int masks = 0;
    for (size_t k = 0; k < shapes.size();) {
        if (shapes[k].add) {
            body += poly_path(shapes[k++].poly, kIconInk) + "\n";
            continue;
        }
        const std::string id = icon_file(i) + "-cut" + std::to_string(masks++);
        std::string mask = "<mask id=\"" + id + "\" maskUnits=\"userSpaceOnUse\" x=\"0\" y=\"0\" width=\"" +
                           std::to_string(kStripW) + "\" height=\"" + std::to_string(kStripH) +
                           "\"><rect width=\"" + std::to_string(kStripW) + "\" height=\"" + std::to_string(kStripH) +
                           "\" fill=\"#FFFFFF\"/>";
        for (; k < shapes.size() && !shapes[k].add; ++k) mask += poly_path(shapes[k].poly, Rgb{0, 0, 0});
        body = "<defs>" + mask + "</mask></defs>\n<g mask=\"url(#" + id + ")\">\n" + body + "</g>\n";
    }
    return body;
}

}  // namespace

Image icon_image(int i, int scale) {
    const IconInfo& ic = kIcons[i];
    return two_colour(strip_mask(scale), kStripW * scale, ic.first * scale, (ic.last - ic.first + 1) * scale,
                      kStripH * scale);
}

Image icon_strip(int scale) {
    return two_colour(strip_mask(scale), kStripW * scale, 0, kStripW * scale, kStripH * scale);
}

std::string icon_svg(int i, int px_per_dot) {
    const IconInfo& ic = kIcons[i];
    const int w = ic.last - ic.first + 1;
    std::ostringstream o;
    o << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
      << "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" << w * px_per_dot << "\" height=\"" << kStripH * px_per_dot
      << "\" viewBox=\"" << ic.first << " 0 " << w << ' ' << kStripH << "\">\n"
      << "<title>fxMation LCD status icon " << icon_file(i) << " - original artwork</title>\n"
      << icon_elements(i) << "</svg>\n";
    return o.str();
}

std::string strip_svg(int px_per_dot) {
    std::ostringstream o;
    o << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
      << "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" << kStripW * px_per_dot << "\" height=\""
      << kStripH * px_per_dot << "\" viewBox=\"0 0 " << kStripW << ' ' << kStripH << "\">\n"
      << "<title>fxMation LCD status icons - original artwork</title>\n";
    // Each icon in a nested viewport, clipped to its own columns as the renderer copies it.
    for (int i = 0; i < kIconCount; ++i) {
        const IconInfo& ic = kIcons[i];
        const int w = ic.last - ic.first + 1;
        o << "<svg x=\"" << ic.first << "\" y=\"0\" width=\"" << w << "\" height=\"" << kStripH << "\" viewBox=\""
          << ic.first << " 0 " << w << ' ' << kStripH << "\">\n"
          << icon_elements(i) << "</svg>\n";
    }
    o << "</svg>\n";
    return o.str();
}

}  // namespace fxr
