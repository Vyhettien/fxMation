// The fxMation calculator face, drawn as vector shapes.
//
// The layout follows the key table in src/mcp/fxMation/src/common/keys.inc: the capture renderer
// finds every key inside its rectangle there and cuts the coloured labels above each key by colour.
// So key positions, the LCD window, the label inks and the spacing rules noted below must stay.
//
// All lettering (key legends and the labels printed above the keys) comes from the project's own
// keycap font, fxMation Keys (SIL OFL 1.1, built from Rajdhani and STIX Two): each glyph there is a
// key drawn as a frame around its legend, and only the legend's outlines are used. No logo, brand
// or model name is drawn on the face.
#include "face.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <map>
#include <numeric>
#include <optional>
#include <stdexcept>
#include <vector>

#include "ttf.h"

namespace fxr {

namespace {

// ---- Colours ----------------------------------------------------------------------------------
const Rgb kBackdrop = Rgb::hex("#ADACB0");
const Rgb kRim = Rgb::hex("#EEECEF"), kRimEdge = Rgb::hex("#8F8D92"), kRimShade = Rgb::hex("#DCDADE");
const Rgb kBody = Rgb::hex("#4B4D4C");  // flat, like a moulded case; keys are found against it
// Dark ring around the round keys and the cursor pad: within 28 of kBody per channel, so the
// renderer counts it as body (not key, not lettering).
const Rgb kRing = Rgb::hex("#343634");
const Rgb kBezel = Rgb::hex("#121412"), kLcd = Rgb::hex("#D7E2D5");
const Rgb kRoundKey = Rgb::hex("#A09EA2"), kPadPetal = Rgb::hex("#A09EA2");
const Rgb kFnKey = Rgb::hex("#151615"), kFnText = Rgb::hex("#F4F2F4"), kFnLip = Rgb::hex("#2A2B2A");
const Rgb kNumKey = Rgb::hex("#EFEDF0"), kNumEdge = Rgb::hex("#C9C6CC"), kNumText = Rgb::hex("#2C2B2D");
const Rgb kBlueKey = Rgb::hex("#3E7BF2"), kBlueEdge = Rgb::hex("#2D63D6"), kWhite = Rgb::hex("#FFFFFF");
const Rgb kEqKey = Rgb::hex("#F7D395"), kEqEdge = Rgb::hex("#E8AE4E"), kEqText = Rgb::hex("#8C6A2C");
const Rgb kWhiteLabel = Rgb::hex("#F2F0F2");
// Label inks: must match kLabelInk in src/capture/render.cpp (SHIFT, ALPHA, Base-N, complex).
const Rgb kYel = Rgb::hex("#FFD763"), kRed = Rgb::hex("#FF797B"), kBlu = Rgb::hex("#5AAEFF"), kPur = Rgb::hex("#9C79FF");

// ---- Key rectangles (x, y, w, h) from keys.inc ------------------------------------------------
struct XY {
    double x, y;
};
const XY kRound[4] = {{99, 479}, {169, 479}, {427, 479}, {496, 479}};  // SHIFT ALPHA MENU ON
const double kFnX[6] = {94, 172, 250, 329, 406, 484};
const double kFnY[4] = {575, 640, 706, 772};
const double kNumX[5] = {96, 189, 282, 375, 468};
const double kNumY[4] = {841, 921, 1001, 1081};
constexpr double kFnW = 68, kFnH = 40, kNumW = 80, kNumH = 56;
constexpr XY kPadC = {322.5, 536.5};

// ---- Sizes of the lettering, as px per font unit (capitals are 280 units high in the font) ----
// Key legends are sized one by one: each fits the ink box (w, h px) measured around the same legend
// on the emulator's face, so a sign set small there (x, ln, the root) stays small here. Only the box
// sizes were measured; the letters are this font's own. The width may run 10% over, as this font is
// rounder than the emulator's. 0: that side is free (digits keep their height whatever their width;
// the minus sign is as wide as the emulator's).
constexpr double kLabelScale = 10.5 / 280;  // labels above the keys: capitals 10.5 px
constexpr double kFitSlackW = 1.1;
const std::map<uint32_t, std::pair<double, double>> kLegendFit = {
    {0xE008, {52, 17}},  {0xE009, {52, 17}},  {0xE00A, {44, 24}},  {0xE00B, {19, 17}},     // OPTN CALC int x
    {0xE00C, {24, 24}},  {0xE00D, {25, 18}},  {0xE00E, {27, 21}},  {0xE00F, {29, 21}},     // frac root x2 x^
    {0xE010, {47, 22}},  {0xE011, {17, 16}},                                               // log ln
    {0xE012, {36, 22}},  {0xE013, {40, 8}},   {0xE014, {33, 20}},  {0xE015, {31, 17.5}},   // (-) dms x-1 sin
    {0xE016, {31, 13.2}}, {0xE017, {31, 17.0}},                                            // cos tan
    {0xE018, {39, 17}},  {0xE019, {39, 17}},  {0xE01A, {7, 21}},   {0xE01B, {7, 21}},      // STO ENG ( )
    {0xE01C, {48, 17}},  {0xE01D, {31, 17}},                                               // S<>D M+
    {0xE01E, {0, 32}},   {0xE01F, {0, 32}},   {0xE020, {0, 32}},   {0xE021, {58, 27.5}}, {0xE022, {46, 28}},  // 7 8 9 DEL AC
    {0xE023, {0, 32}},   {0xE024, {0, 32}},   {0xE025, {0, 32}},   {0xE026, {26, 26}},   {0xE027, {26, 26}},  // 4 5 6 x /
    {0xE028, {0, 32}},   {0xE029, {0, 32}},   {0xE02A, {0, 32}},   {0xE02B, {26, 26}},   {0xE02C, {26, 0}},   // 1 2 3 + -
    {0xE02D, {0, 32}},   {0xE02E, {8.8, 8.8}}, {0xE02F, {65, 30}}, {0xE030, {54, 25.5}}, {0xE031, {0, 18.5}},  // 0 . x10 Ans =
};
constexpr double kBoldKey = 0.15;    // px of outline added to key legends (Rajdhani-Bold is already weight 700)
constexpr double kBoldLabel = 0.08;  // ... and to the labels above the keys
constexpr double kLabelGap = 6;      // baseline of the labels, px above the key row's top edge
constexpr double kInkClear = 4;      // px between a label's lowest ink and the key below
// px between a label's highest ink and the key above: a label touching a key would join it when the
// renderer floods the key's shape.
constexpr double kTopClear = 3;
constexpr double kLegendBase = 191;  // font units: the legends sit centred in the key frame, capitals on y 191
constexpr double kBracketGap = 1.3;  // px between a Base-N/complex bracket and the letter inside (renderer: <= 2)

enum class Align { kStart, kMiddle, kEnd };

double align_x(Align a, double x, double width) {
    return a == Align::kStart ? x : a == Align::kEnd ? x - width : x - width / 2;
}

// SVG-style path of TrueType contours (quadratic curves); `map` turns font units into canvas px.
Path glyph_path(const std::vector<Contour>& cs, const std::function<Pt(double, double)>& map) {
    Path p;
    for (Contour pts : cs) {
        if (pts.empty()) continue;
        // Start on an on-curve point (or the midpoint of two off-curve ones).
        auto k = std::find_if(pts.begin(), pts.end(), [](const FontPoint& q) { return q.on; });
        size_t start;
        if (k == pts.end()) {
            const FontPoint a = pts[0], b = pts[1 % pts.size()];
            pts.insert(pts.begin() + 1, FontPoint{(a.x + b.x) / 2, (a.y + b.y) / 2, true});
            start = 1;
        } else {
            start = size_t(k - pts.begin());
        }
        std::rotate(pts.begin(), pts.begin() + long(start), pts.end());
        const size_t n = pts.size();
        p.push_back({'M', map(pts[0].x, pts[0].y), {}});
        size_t i = 1;
        while (i <= n) {
            const FontPoint& q = pts[i % n];
            if (q.on) {
                p.push_back({'L', map(q.x, q.y), {}});
                i += 1;
                continue;
            }
            const FontPoint& r = pts[(i + 1) % n];
            FontPoint end = r;
            if (r.on) {
                i += 2;
            } else {
                end = {(q.x + r.x) / 2, (q.y + r.y) / 2, true};
                i += 1;
            }
            p.push_back({'Q', map(q.x, q.y), map(end.x, end.y)});
        }
        p.push_back({'Z', {}, {}});
    }
    return p;
}

// The legend of one keycap glyph: its contours without the two of the frame around it.
struct Legend {
    std::vector<Contour> contours;
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    double width(double s) const { return (x1 - x0) * s; }
    // Contours whose bounding-box centre satisfies pick(cx), e.g. to split brackets from a letter.
    std::vector<Contour> parts(const std::function<bool(double)>& pick) const {
        std::vector<Contour> out;
        for (const Contour& c : contours) {
            const BBox b = bbox(c);
            if (pick((b.x0 + b.x1) / 2)) out.push_back(c);
        }
        return out;
    }
};

struct LabelItem {
    LabelItem(uint32_t c, Rgb i) : cp(c), ink(i) {}
    LabelItem(uint32_t c, Rgb brackets, Rgb letter) : cp(c), ink(brackets), inner(letter) {}
    uint32_t cp;
    Rgb ink;                   // the label's ink (the brackets' ink when `inner` is set)
    std::optional<Rgb> inner;  // set: a bracketed glyph, the letter inside in this ink
};

// ---- Parts, drawn at any position (the face and the separate part images share them) --------------
constexpr double kBlackKeyW = 65, kBlackKeyH = 38;  // centred in the 68 x 40 key rectangles
constexpr double kWhiteKeyW = 81, kWhiteKeyH = 57;  // with a 3 px lower edge
constexpr double kRoundRing = 29.5, kRoundKeyR = 23;
constexpr double kScreenX = 83, kScreenY = 178, kScreenW = 478, kScreenH = 248;
constexpr double kPadA = 98, kPadB = 68;  // cursor pad half-diagonals: its points

void fill(Scene& s, Shape sh, Rgb c) {
    Item it;
    it.shape = std::move(sh);
    it.fill = c;
    s.items.push_back(std::move(it));
}

// Case: backdrop, light rim with its drop shadow, flat body.
void draw_chassis(Scene& s) {
    fill(s, Shape::rect(0, 0, kFaceW, kFaceH), kBackdrop);
    Item rim;
    rim.shape = Shape::rect(46, 55, 552, 1136, 64);
    auto grad = std::make_shared<LinearGradient>();
    grad->id = "rim";
    grad->stops = {{0, kRimShade}, {0.08, kRim}, {0.92, kRim}, {1, kRimShade}};
    rim.gradient = grad;
    rim.stroke_width = 1.5;
    rim.stroke = kRimEdge;
    auto shadow = std::make_shared<DropShadow>();
    *shadow = {"shell-shadow", 0, 10, 10, Rgb::hex("#1A1A1E"), 0.28};
    rim.shadow = shadow;
    s.items.push_back(std::move(rim));
    fill(s, Shape::rect(59, 68, 526, 1108, 52), kBody);
}

// Screen module: black bezel with the LCD glass. On the face (x, y) = (83, 178), so the glass covers
// the renderer's dots at (130, 256) 384x126 and its icon row at y 237.
void draw_screen(Scene& s, double x, double y) {
    fill(s, Shape::rect(x, y, kScreenW, kScreenH, 28), kBezel);
    fill(s, Shape::rect(x + 21, y + 38, 436, 182, 12), kLcd);
}

// Round key (SHIFT, ALPHA, MENU, ON) in its dark ring, centred on (cx, cy).
void draw_round_key(Scene& s, double cx, double cy) {
    fill(s, Shape::circle(cx, cy, kRoundRing), kRing);
    fill(s, Shape::circle(cx, cy, kRoundKeyR), kRoundKey);
}

// Black function key with its top-left corner at (x, y).
void draw_black_key(Scene& s, double x, double y) {
    fill(s, Shape::rect(x, y, kBlackKeyW, kBlackKeyH, 8), kFnKey);
    fill(s, Shape::rect(x + 3, y + kBlackKeyH - 3, kBlackKeyW - 6, 1.5, 0.75), kFnLip);
}

// Light key (digits, operators; blue DEL/AC and the = key in other colours) at (x, y).
void draw_white_key(Scene& s, double x, double y, Rgb face, Rgb edge) {
    fill(s, Shape::rect(x, y, kWhiteKeyW, kWhiteKeyH, 11), edge);
    fill(s, Shape::rect(x, y, kWhiteKeyW, kWhiteKeyH - 3, 11), face);
}

// Rhombus with corners at (cx +- a, cy) and (cx, cy +- b) whose sides curve inward: each side is a
// quadratic curve with its control point pulled from the side's middle towards the centre by the
// fraction k (0: straight; the curve's middle moves in by k/2 of the way).
Path star_rhombus(double cx, double cy, double a, double b, double k) {
    const Pt c[4] = {{cx - a, cy}, {cx, cy - b}, {cx + a, cy}, {cx, cy + b}};
    Path p{{'M', c[0], {}}};
    for (int i = 0; i < 4; ++i) {
        const Pt p0 = c[i], p1 = c[(i + 1) % 4];
        const double mx = (p0.x + p1.x) / 2, my = (p0.y + p1.y) / 2;
        p.push_back({'Q', {cx + (mx - cx) * (1 - k), cy + (my - cy) * (1 - k)}, p1});
    }
    p.push_back({'Z', {}, {}});
    return p;
}

// Cursor pad (d-pad) centred on (cx, cy): a four-pointed star, a rhombus whose sides curve gently
// inward, split into four equal kites (one around each point) by grooves from the centre to the
// middle of each side; a small hub cuts the kites' inner tips flat. Up and Down get the top and
// bottom points, Left and Right the side ones. No arrows printed.
// On the face the renderer finds each arrow key by flooding from its rectangle grown by half its size
// on the sides where the key runs on past it, if at least a quarter of that edge does (13 of 49
// lines). Up/Down are wider than their rectangles: they cross its sides 16 lines tall, and stay
// within x 274..371 and below y 478. Left/Right stay within their rectangle's rows (512..560) and,
// grown sideways, x 211..309 (the hub ends their tips 17 px from the centre, Up/Down's 12 px).
void draw_cursor_pad(Scene& s, double cx, double cy) {
    const double a = kPadA, b = kPadB;
    const double bend = 0.2;            // how far the sides curve in (their middles move in by 10%, ~6 px)
    const double ring = 9, groove = 7;  // px
    const double sin_side = b / std::hypot(a, b), sin_top = a / std::hypot(a, b);
    auto outer = std::make_shared<Shape>(Shape::of(star_rhombus(cx, cy, a, b, bend)));
    fill(s, *outer, kRing);
    fill(s, Shape::of(star_rhombus(cx, cy, a - ring / sin_side, b - ring / sin_top, bend)), kPadPetal);
    // Grooves run on into the ring (clipped by the outer edge), so no seam shows where they meet it.
    for (int sx : {-1, 1})
        for (int sy : {-1, 1}) {
            Item g;
            g.shape = Shape::line(cx, cy, cx + a * sx, cy + b * sy);
            g.fill_on = false;
            g.stroke_width = groove;
            g.stroke = kRing;
            g.clip = outer;
            g.clip_id = "pad-clip";
            s.items.push_back(std::move(g));
        }
    // Hub: a rectangle with its corners on the grooves' centre lines, so it cuts each kite's inner
    // tip flat without notching it.
    const double hx = 17, hy = hx * b / a;
    fill(s, Shape::rect(cx - hx, cy - hy, 2 * hx, 2 * hy), kRing);
}

Scene part_scene(int w, int h, const std::string& title) {
    Scene s;
    s.w = w, s.h = h;
    s.transparent = true;
    s.title = title + " - fxMation original artwork";
    return s;
}

class FaceBuilder {
public:
    FaceBuilder(const std::string& font_path, bool lettering) : lettering_(lettering) {
        if (lettering) font_.emplace(font_path);
        scene_.w = kFaceW;
        scene_.h = kFaceH;
        scene_.title = "fxMation calculator face v11 - original artwork; lettering from fxMation Keys (SIL OFL 1.1)";
    }

    Scene build() {
        draw_chassis(scene_);
        draw_screen(scene_, kScreenX, kScreenY);
        draw_cursor_pad(scene_, kPadC.x, kPadC.y);
        round_keys();
        fn_keys();
        num_keys();
        if (lettering_) labels();
        return std::move(scene_);
    }

private:
    const Legend& legend(uint32_t cp) {
        auto it = legends_.find(cp);
        if (it != legends_.end()) return it->second;
        std::vector<Contour> cs = font_->glyph(cp);
        std::vector<size_t> order(cs.size());
        std::iota(order.begin(), order.end(), 0);
        auto w = [&](size_t i) { const BBox b = bbox(cs[i]); return b.x1 - b.x0; };
        std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return w(a) > w(b); });
        Legend lg;
        for (size_t i = 0; i < cs.size(); ++i)
            if (std::find(order.begin(), order.begin() + long(std::min<size_t>(2, order.size())), i) ==
                order.begin() + long(std::min<size_t>(2, order.size())))
                lg.contours.push_back(cs[i]);
        if (lg.contours.empty()) throw std::runtime_error("U+" + std::to_string(cp) + ": no legend inside the frame");
        const BBox b = bbox(lg.contours);
        lg.x0 = b.x0, lg.y0 = b.y0, lg.x1 = b.x1, lg.y1 = b.y1;
        return legends_.emplace(cp, std::move(lg)).first->second;
    }

    // Contours (font units, y up) at scale s, font x = 0 at ox (+dx font units), font y = 0 at base.
    // bold: width of an outline in the fill colour, to make the font heavier.
    void draw(const std::vector<Contour>& cs, double s, double ox, double base, Rgb fill, double dx = 0,
              double bold = kBoldLabel) {
        Item it;
        it.shape = Shape::of(glyph_path(cs, [&](double x, double y) { return Pt{ox + (x + dx) * s, base - y * s}; }));
        it.fill = fill;
        if (bold > 0) it.stroke_width = bold, it.stroke = fill, it.round_join = true;
        scene_.items.push_back(std::move(it));
    }

    // Legend cp with its ink starting at x (start), ending there (end) or centred (middle).
    // floor: lowest y its ink may reach (a fraction or subscript below the baseline is raised);
    // ceiling: highest y (a legend taller than floor - ceiling is set smaller). Returns the ink's end.
    double place(uint32_t cp, double s, double x, double base, Rgb fill, Align align,
                 std::optional<double> floor = {}, std::optional<double> ceiling = {}) {
        const Legend& lg = legend(cp);
        if (floor && ceiling) s = std::min(s, (*floor - *ceiling) / (lg.y1 - lg.y0));
        if (floor) base = std::min(base, *floor + (lg.y0 - kLegendBase) * s);  // ink bottom = base - (y0 - 191) s
        const double ink_x = align_x(align, x, lg.width(s));
        draw(lg.contours, s, ink_x - lg.x0 * s, base + kLegendBase * s, fill);
        return ink_x + lg.width(s);
    }

    // Legend cp centred on its ink box at (cx, cy).
    void centre(uint32_t cp, double s, double cx, double cy, Rgb fill, double bold = kBoldKey) {
        const Legend& lg = legend(cp);
        draw(lg.contours, s, cx - (lg.x0 + lg.x1) / 2 * s, cy + (lg.y0 + lg.y1) / 2 * s, fill, 0, bold);
    }

    struct Split {
        std::vector<Contour> left, inner, right;
    };
    Split split(const Legend& lg) {
        const double mid = (lg.x0 + lg.x1) / 2, third = (lg.x1 - lg.x0) / 6;
        return {lg.parts([&](double c) { return c <= mid - third; }),
                lg.parts([&](double c) { return std::abs(c - mid) < third; }),
                lg.parts([&](double c) { return c >= mid + third; })};
    }

    // A glyph of brackets around a letter ([A] in Base-N, [angle] in complex mode): brackets in one
    // ink, the letter in another, each bracket moved to kBracketGap px from the letter, as the
    // renderer pairs brackets with a word only when they end within 2 px of it. Returns the width.
    double bracketed(uint32_t cp, double s, double x, double base, Rgb bracket_fill, Rgb inner_fill, Align align,
                     std::optional<double> floor = {}) {
        const Split p = split(legend(cp));
        const BBox in = bbox(p.inner), l = bbox(p.left), r = bbox(p.right);
        const double ly0 = std::min(l.y0, r.y0);
        // Keep the inner letter on the baseline unless the bracket posts would pass floor + 2.5.
        if (floor) base = std::min(base, (*floor + 2.5) - (in.y0 - ly0) * s);
        const double gap = kBracketGap / s;
        const double dl = (in.x0 - gap) - l.x1, dr = (in.x1 + gap) - r.x0;  // shifts, font units
        const double lx0 = l.x0 + dl, rx1 = r.x1 + dr;
        const double width = (rx1 - lx0) * s;
        const double ink_x = align_x(align, x, width);
        const double ox = ink_x - lx0 * s, fb = base + in.y0 * s;
        draw(p.left, s, ox, fb, bracket_fill, dl);
        draw(p.right, s, ox, fb, bracket_fill, dr);
        draw(p.inner, s, ox, fb, inner_fill);
        return width;
    }

    double bracketed_width(uint32_t cp, double s) {
        const Split p = split(legend(cp));
        const BBox in = bbox(p.inner), l = bbox(p.left), r = bbox(p.right);
        return ((l.x1 - l.x0) + (in.x1 - in.x0) + (r.x1 - r.x0)) * s + 2 * kBracketGap;
    }

    void round_keys() {
        for (const XY& k : kRound) draw_round_key(scene_, k.x + 24.5, k.y + 24.5);
        if (!lettering_) return;
        const double base = 479 - 9, s = kLabelScale;
        place(0xE000, s, 123.5, base, kYel, Align::kMiddle);  // SHIFT
        place(0xE001, s, 193.5, base, kRed, Align::kMiddle);  // ALPHA
        // MENU (white: the key's own name) and SETUP (SHIFT); SETUP must end before x 490 (key + 14).
        const double setup_x = 489 - legend(0xE032).width(s);
        place(0xE032, s, setup_x, base, kYel, Align::kStart);
        place(0xE002, s, setup_x - 7, base, kWhiteLabel, Align::kEnd);
        place(0xE003, s, 520.5, base, kWhiteLabel, Align::kMiddle);  // ON
    }

    // Scale at which legend cp fits its measured ink box (kLegendFit). The bold outline adds its
    // width to the ink on every side.
    double fit_scale(uint32_t cp) {
        const Legend& lg = legend(cp);
        const auto [w, h] = kLegendFit.at(cp);
        const double inf = std::numeric_limits<double>::infinity();
        const double by_h = h ? (h - kBoldKey) / (lg.y1 - lg.y0) : inf;
        const double by_w = w ? (w * kFitSlackW - kBoldKey) / (lg.x1 - lg.x0) : inf;
        return std::min(by_h, by_w);
    }

    // Black keys: 65 x 38 px, centred in their 68 x 40 rectangles, as on the emulator.
    void fn_keys() {
        const uint32_t legends[4][6] = {{0xE008, 0xE009, 0, 0, 0xE00A, 0xE00B},
                                        {0xE00C, 0xE00D, 0xE00E, 0xE00F, 0xE010, 0xE011},
                                        {0xE012, 0xE013, 0xE014, 0xE015, 0xE016, 0xE017},
                                        {0xE018, 0xE019, 0xE01A, 0xE01B, 0xE01C, 0xE01D}};
        const double kw = kBlackKeyW, kh = kBlackKeyH;
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 6; ++c) {
                const uint32_t cp = legends[r][c];
                if (!cp) continue;  // the cursor pad sits there
                const double kx = kFnX[c] + (kFnW - kw) / 2, ky = kFnY[r] + (kFnH - kh) / 2;
                draw_black_key(scene_, kx, ky);
                if (!lettering_) continue;
                if (cp == 0xE016)  // cos has no ascender: sin's scale, baseline lowered to align with sin/tan
                    centre(cp, fit_scale(0xE015), kx + kw / 2, ky + kh / 2 + 1.4, kFnText);
                else
                    centre(cp, fit_scale(cp), kx + kw / 2, ky + kh / 2 - 0.5, kFnText);
            }
    }

    // Light keys: 81 x 57 px with a 3 px lower edge, uniform across all 20 lower keys including =.
    void num_keys() {
        const uint32_t legends[4][5] = {{0xE01E, 0xE01F, 0xE020, 0xE021, 0xE022},
                                        {0xE023, 0xE024, 0xE025, 0xE026, 0xE027},
                                        {0xE028, 0xE029, 0xE02A, 0xE02B, 0xE02C},
                                        {0xE02D, 0xE02E, 0xE02F, 0xE030, 0xE031}};
        // Digits and plain operators: no extra outline.
        const uint32_t unbolded[] = {0xE01E, 0xE01F, 0xE020, 0xE023, 0xE024, 0xE025, 0xE028, 0xE029,
                                     0xE02A, 0xE02D, 0xE026, 0xE027, 0xE02B, 0xE02C, 0xE02F, 0xE030};
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 5; ++c) {
                const uint32_t cp = legends[r][c];
                Rgb fill = kNumKey, edge = kNumEdge, ink = kNumText;
                const double kx = kNumX[c] - 0.5, ky = kNumY[r] + 1, kw = kWhiteKeyW, kh = kWhiteKeyH;
                if (cp == 0xE021 || cp == 0xE022) fill = kBlueKey, edge = kBlueEdge, ink = kWhite;
                else if (cp == 0xE031) fill = kEqKey, edge = kEqEdge, ink = kEqText;
                draw_white_key(scene_, kx, ky, fill, edge);
                if (!lettering_) continue;
                const bool plain = std::find(std::begin(unbolded), std::end(unbolded), cp) != std::end(unbolded);
                const double bold = plain ? 0.0 : cp == 0xE02E ? 0.40 : kBoldKey;
                const double cy = ky + (kh - 3) / 2 + (cp == 0xE02E ? 4.0 : 0.0);
                centre(cp, fit_scale(cp), kx + kw / 2, cy, ink, bold);
            }
    }

    // (floor, ceiling) of the band between the key row below base and the row above it.
    std::pair<double, double> limits(double base) const {
        double below = std::numeric_limits<double>::infinity(), above = -1;
        for (double y : kFnY) {
            if (y > base) below = std::min(below, y);
            if (y + kFnH < base) above = std::max(above, y + kFnH);
        }
        for (double y : kNumY) {
            if (y > base) below = std::min(below, y);
            if (y + kNumH < base) above = std::max(above, y + kNumH);
        }
        // The renderer looks for a key's labels in the 30 rows above it (kLabelBand).
        const double top = std::max(above < 0 ? 0.0 : above, below - 29);
        return {below - kInkClear, top + kTopClear};
    }

    double label_width(const LabelItem& it, double s) {
        return it.inner ? bracketed_width(it.cp, s) : legend(it.cp).width(s);
    }

    void label(const LabelItem& it, double s, double x, double base, Align align) {
        const auto [floor, ceiling] = limits(base);
        if (it.inner) bracketed(it.cp, s, x, base, it.ink, *it.inner, align, floor);
        else place(it.cp, s, x, base, it.ink, align, floor, ceiling);
    }

    // Two labels over one key: SHIFT's (yellow) at the left edge, the second (ALPHA red, Base-N blue)
    // at the right edge. A pair too wide for the key is set smaller. Each label's middle stays over
    // its key (renderer rule).
    void pair(double x, double w, double base, const LabelItem& left, const LabelItem& right) {
        const double min_gap = 7.5, min_inset = 1.5;
        const double base_inset = w >= 75 ? 7.5 : 4.0, max_inset = w >= 75 ? 13.5 : 7.5, max_gap = w >= 75 ? 24.0 : 20.0;
        const double room = w - 2 * min_inset - min_gap;
        const double w_sum = label_width(left, kLabelScale) + label_width(right, kLabelScale);
        const double s = kLabelScale * std::min(1.0, room / w_sum);
        const double actual = label_width(left, s) + label_width(right, s);
        const double avail = w - 2 * base_inset - actual;
        double inset = base_inset;
        if (avail < min_gap) inset = std::max(min_inset, (w - actual - min_gap) / 2.0);
        else if (avail > max_gap) inset = std::min(max_inset, base_inset + (avail - max_gap) / 2.0);
        label(left, s, x + inset, base, Align::kStart);
        label(right, s, x + w - inset, base, Align::kEnd);
    }

    void lone(double x, double w, double base, uint32_t cp, Rgb fill) {
        label(LabelItem(cp, fill), kLabelScale, x + w / 2, base, Align::kMiddle);
    }

    // The functions printed above the keys.
    void labels() {
        double fb[4], nb[4];
        for (int i = 0; i < 4; ++i) fb[i] = kFnY[i] - kLabelGap, nb[i] = kNumY[i] - kLabelGap - 1;
        auto F = [&](int c) { return std::pair<double, double>{kFnX[c], kFnW}; };
        auto N = [&](int c) { return std::pair<double, double>{kNumX[c], kNumW}; };
        auto P = [&](std::pair<double, double> k, double base, LabelItem l, LabelItem r) { pair(k.first, k.second, base, l, r); };
        auto L = [&](std::pair<double, double> k, double base, uint32_t cp) { lone(k.first, k.second, base, cp, kYel); };

        // SOLVE = : the "=" right after SOLVE, clear of the cursor pad's ring on the right.
        const auto [f0, c0] = limits(fb[0]);
        const double end = place(0xE033, kLabelScale, kFnX[1], fb[0], kYel, Align::kStart, f0, c0);
        place(0xE056, kLabelScale, end + 6, fb[0], kRed, Align::kStart, f0, c0);
        P(F(4), fb[0], {0xE034, kYel}, {0xE057, kRed});  // d/dx  :
        P(F(5), fb[0], {0xE035, kYel}, {0xE058, kRed});  // Sigma  Pi
        P(F(0), fb[1], {0xE036, kYel}, {0xE059, kRed});  // mixed  /R
        P(F(1), fb[1], {0xE037, kYel}, {0xE05A, kRed});  // cbrt  (.)
        P(F(2), fb[1], {0xE038, kYel}, {0xE06D, kBlu});  // x^3  DEC
        P(F(3), fb[1], {0xE039, kYel}, {0xE06E, kBlu});  // nroot  HEX
        P(F(4), fb[1], {0xE03A, kYel}, {0xE06F, kBlu});  // 10^  BIN
        P(F(5), fb[1], {0xE03B, kYel}, {0xE070, kBlu});  // e^  OCT
        const uint32_t row2[6][2] = {{0xE03C, 0xE071}, {0xE03D, 0xE072}, {0xE03E, 0xE073},
                                     {0xE03F, 0xE074}, {0xE040, 0xE075}, {0xE041, 0xE076}};
        for (int c = 0; c < 6; ++c)  // log, FACT, x!, sin-1..  [A]..[F]
            P(F(c), fb[2], {row2[c][0], kYel}, {row2[c][1], kBlu, kRed});
        L(F(0), fb[3], 0xE042);  // RECALL
        // ENG: [angle] (complex SHIFT: purple brackets, yellow angle), <- (SHIFT), i (complex). The
        // arrow sits at least 8 px from the angle so they stay separate words (renderer kWordGap).
        const auto [f3, c3] = limits(fb[3]);
        bracketed(0xE078, kLabelScale, kFnX[1], fb[3], kPur, kYel, Align::kStart, f3);
        place(0xE043, kLabelScale * 0.85, kFnX[1] + kFnW / 2 + 11.5, fb[3], kYel, Align::kMiddle, f3, c3);
        place(0xE077, kLabelScale, kFnX[1] + kFnW, fb[3], kPur, Align::kEnd, f3, c3);
        P(F(2), fb[3], {0xE044, kYel}, {0xE061, kRed});  // Abs  x
        P(F(3), fb[3], {0xE045, kYel}, {0xE062, kRed});  // ,  y
        P(F(4), fb[3], {0xE046, kYel}, {0xE063, kRed});  // ab/c<>d/c  z
        P(F(5), fb[3], {0xE047, kYel}, {0xE064, kRed});  // M-  M

        L(N(0), nb[0], 0xE048);                          // CONST
        L(N(1), nb[0], 0xE049);                          // CONV
        L(N(2), nb[0], 0xE04A);                          // RESET
        P(N(3), nb[0], {0xE04B, kYel}, {0xE065, kRed});  // INS  UNDO
        L(N(4), nb[0], 0xE04C);                          // OFF
        P(N(3), nb[1], {0xE04D, kYel}, {0xE066, kRed});  // nPr  GCD
        P(N(4), nb[1], {0xE04E, kYel}, {0xE067, kRed});  // nCr  LCM
        P(N(3), nb[2], {0xE04F, kYel}, {0xE068, kRed});  // Pol  Int
        P(N(4), nb[2], {0xE050, kYel}, {0xE069, kRed});  // Rec  Intg
        L(N(0), nb[3], 0xE051);                          // Rnd
        P(N(1), nb[3], {0xE052, kYel}, {0xE06A, kRed});  // Ran#  RanInt
        P(N(2), nb[3], {0xE053, kYel}, {0xE06B, kRed});  // pi  e
        P(N(3), nb[3], {0xE054, kYel}, {0xE06C, kRed});  // %  PreAns
        L(N(4), nb[3], 0xE055);                          // ~=
    }

    bool lettering_;
    std::optional<Font> font_;
    std::map<uint32_t, Legend> legends_;
    Scene scene_;
};

}  // namespace

Scene build_face(const std::string& font_path, bool lettering) { return FaceBuilder(font_path, lettering).build(); }

Scene build_face_base() {
    Scene s;
    s.w = kFaceW, s.h = kFaceH;
    s.title = "fxMation calculator face, base without keys - original artwork";
    draw_chassis(s);
    draw_screen(s, kScreenX, kScreenY);
    return s;
}

std::vector<Part> face_parts() {
    std::vector<Part> parts;
    auto white = [&](const char* name, const char* title, Rgb face, Rgb edge) {
        Scene s = part_scene(int(kWhiteKeyW), int(kWhiteKeyH), title);
        draw_white_key(s, 0, 0, face, edge);
        parts.push_back({name, std::move(s)});
    };
    {
        Scene s = part_scene(int(kBlackKeyW), int(kBlackKeyH), "Black function key");
        draw_black_key(s, 0, 0);
        parts.push_back({"Black_face_key", std::move(s)});
    }
    {
        const int d = int(2 * kRoundRing);
        Scene s = part_scene(d, d, "Round key in its ring");
        draw_round_key(s, kRoundRing, kRoundRing);
        parts.push_back({"Round_face_key", std::move(s)});
    }
    white("White_face_key", "White key", kNumKey, kNumEdge);
    white("Blue_face_key", "Blue key (DEL, AC)", kBlueKey, kBlueEdge);
    white("Equals_face_key", "Equals key", kEqKey, kEqEdge);
    {
        Scene s = part_scene(int(2 * kPadA), int(2 * kPadB), "Cursor pad (d-pad)");
        draw_cursor_pad(s, kPadA, kPadB);
        parts.push_back({"DPad_face_key", std::move(s)});
    }
    return parts;
}

Scene build_display() {
    Scene s = part_scene(int(kScreenW), int(kScreenH), "Calculator screen module (bezel and LCD)");
    draw_screen(s, 0, 0);
    return s;
}

}  // namespace fxr
