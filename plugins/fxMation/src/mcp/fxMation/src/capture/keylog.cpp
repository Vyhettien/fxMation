#include "capture/keylog.h"

#include <windows.h>

#include <algorithm>
#include <cstring>
#include <limits>

#include "common/lcd.h"

namespace fx::capture {

namespace {

// Layout, in font pixels (times the strip's font scale).
constexpr int kPad = 8;         // around the picture
constexpr int kCapGap = 3;      // between caps in a line, as in the caption strip
constexpr int kLineGap = 4;     // between lines of caps
constexpr int kColumnGap = 10;  // between the caps and the screen
constexpr int kStepGap = 6;     // above and below the line between two steps
constexpr int kMaxLine = 440;   // caps wrap at this width
constexpr int kTitleEm = 13;    // problem text font size
constexpr int kLabelEm = 10;    // its label ("Đề bài" / "Problem") font size
constexpr int kPanelPad = 8;    // inside the problem panel
constexpr int kLabelGap = 3;    // between the label and the problem text
constexpr int kTitleGap = 8;    // below the problem panel
constexpr int kMaxWiden = 2;    // a long problem widens the picture up to this many times, then wraps
constexpr uint32_t kTitleColour = 0xF5F7FA;
constexpr uint32_t kLabelColour = 0x9AA5B8;
constexpr int kMaxJpegSide = 65535;

void fill(Image& img, int x0, int y0, int w, int h, uint8_t c) {
    for (int y = std::max(0, y0); y < std::min(img.h, y0 + h); ++y)
        for (int x = std::max(0, x0); x < std::min(img.w, x0 + w); ++x) img.px[size_t(y) * img.w + x] = c;
}

std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(std::max(0, n)), L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}

// The caps of a step in lines at most `width` wide (a wider cap gets a line of its own).
std::vector<std::vector<Caption>> wrap(const std::vector<Caption>& keys, const KeyStrip& strip, int width, int gap) {
    std::vector<std::vector<Caption>> lines;
    int used = 0;
    for (const Caption& k : keys) {
        const int w = strip.cap_width(k);
        if (lines.empty() || used + gap + w > width) {
            lines.emplace_back();
            used = -gap;
        }
        lines.back().push_back(k);
        used += gap + w;
    }
    return lines;
}

// Text with Windows' UI font, anti-aliased in grey (no ClearType colour fringes); line breaks in the
// text are kept and lines wrap at word boundaries. Measures when `out` is null: the height when wrapped
// at w, or with w <= 0 the width of the widest unwrapped line. Otherwise draws into out's rows y.. at x,
// width w, in `colour` on `bg`.
int title_text(const std::wstring& text, int px, int x, int y, int w, int h, RgbPixels* out, uint32_t bg,
               uint32_t colour = kTitleColour) {
    HDC dc = CreateCompatibleDC(nullptr);
    if (!dc) throw Error("keylog: cannot draw the title");
    HFONT font = CreateFontW(-px, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS,
                             CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    HGDIOBJ old_font = font ? SelectObject(dc, font) : nullptr;
    constexpr UINT kFormat = DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL;
    int height = 0;
    if (!out && w <= 0) {
        RECT r{0, 0, 0, 0};
        DrawTextW(dc, text.c_str(), int(text.size()), &r, (kFormat & ~UINT(DT_WORDBREAK)) | DT_CALCRECT);
        height = r.right - r.left;  // the width, see above
    } else if (!out) {
        RECT r{0, 0, w, 0};
        DrawTextW(dc, text.c_str(), int(text.size()), &r, kFormat | DT_CALCRECT);
        height = r.bottom - r.top;
    } else if (w > 0 && h > 0) {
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
            auto* p = static_cast<uint32_t*>(bits);  // 0x00RRGGBB
            std::fill(p, p + size_t(w) * h, bg);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, RGB(colour >> 16 & 0xFF, colour >> 8 & 0xFF, colour & 0xFF));
            RECT r{0, 0, w, h};
            DrawTextW(dc, text.c_str(), int(text.size()), &r, kFormat);
            GdiFlush();
            for (int row = 0; row < h && y + row < out->h; ++row)
                for (int col = 0; col < w && x + col < out->w; ++col) {
                    const uint32_t c = p[size_t(row) * w + col];
                    uint8_t* o = &out->rgb[(size_t(y + row) * out->w + x + col) * 3];
                    o[0] = uint8_t(c >> 16);
                    o[1] = uint8_t(c >> 8);
                    o[2] = uint8_t(c);
                }
            SelectObject(dc, old_bmp);
        }
        if (bmp) DeleteObject(bmp);
    }
    if (old_font) SelectObject(dc, old_font);
    if (font) DeleteObject(font);
    DeleteDC(dc);
    return height;
}

}  // namespace

std::vector<KeylogStep> keylog_steps(const Timeline& tl, const std::vector<KeyCaption>& captions,
                                     double result_hold_s) {
    std::vector<KeylogStep> steps;
    std::vector<size_t> first_key;  // the timeline key each step starts with
    const bool marks = !tl.results.empty();
    size_t passed = 0;  // result marks at or before the current key
    const size_t n = std::min(tl.keys.size(), captions.size());
    for (size_t i = 0; i < n; ++i) {
        const double t = tl.keys[i].t;
        bool starts = steps.empty();
        if (marks) {
            size_t m = passed;
            while (m < tl.results.size() && tl.results[m] <= t) ++m;
            starts = starts || m != passed;
            passed = m;
        } else if (i > 0 && result_hold_s > 0 && t - tl.keys[i - 1].t >= result_hold_s) {
            starts = true;
        }
        if (starts) {
            steps.emplace_back();
            first_key.push_back(i);
        }
        // A combined key replaces its SHIFT or ALPHA only when that was pressed in the same step.
        std::vector<Caption>& keys = steps.back().keys;
        if (captions[i].merges && !keys.empty()) keys.pop_back();
        keys.push_back(captions[i].caption);
    }
    for (size_t s = 0; s < steps.size(); ++s) {
        const double until = s + 1 < steps.size() ? tl.keys[first_key[s + 1]].t : std::numeric_limits<double>::infinity();
        const auto it = std::lower_bound(tl.frames.begin(), tl.frames.end(), until,
                                         [](const VramFrame& f, double t) { return f.t < t; });
        steps[s].frame = it == tl.frames.begin() ? 0 : size_t(it - tl.frames.begin()) - 1;
    }
    return steps;
}

RgbPixels render_keylog(const Timeline& tl, const std::vector<KeylogStep>& steps, const KeyStrip& strip,
                        const RenderOptions& lcd, const std::string& title, const std::string& label) {
    if (steps.empty()) throw Error("no keys were pressed");
    if (tl.frames.empty()) throw Error("no screen frames were captured");
    RenderOptions ro = lcd;
    ro.captions = false;
    ro.key_strip = nullptr;
    const int fs = strip.fs(), cap_h = strip.cap_height(), gap = kCapGap * fs, line_gap = kLineGap * fs;
    const int pad = kPad * fs, lcd_w = frame_width(ro), lcd_h = frame_height(ro);

    // The caps column: as wide as the longest step on one line, but wrapped at kMaxLine.
    int column = 0;
    for (const KeylogStep& s : steps) {
        int line = -gap, widest = 0;
        for (const Caption& k : s.keys) {
            line += gap + strip.cap_width(k);
            widest = std::max(widest, strip.cap_width(k));
        }
        column = std::max({column, std::min(line, kMaxLine * fs), widest});
    }
    std::vector<std::vector<std::vector<Caption>>> lines;
    std::vector<int> row_h;
    for (const KeylogStep& s : steps) {
        lines.push_back(wrap(s.keys, strip, column, gap));
        const int n = int(lines.back().size());
        row_h.push_back(std::max(n * cap_h + (n - 1) * line_gap, lcd_h));
    }

    // The problem panel on top: as wide as the rows, or wider (up to kMaxWiden times) so the problem
    // fits on its lines; past that it wraps. The rows stay as they are: screens on the right edge.
    const int rows_w = pad + column + kColumnGap * fs + lcd_w + pad;
    const std::wstring heading = widen(title), tag = heading.empty() ? std::wstring() : widen(label);
    const int title_em = kTitleEm * fs, label_em = kLabelEm * fs, ppad = kPanelPad * fs;
    int w = rows_w;
    if (!heading.empty()) {
        const long long want = 2LL * pad + 2LL * ppad + title_text(heading, title_em, 0, 0, 0, 0, nullptr, 0);
        w = int(std::clamp<long long>(want, rows_w, (long long)kMaxWiden * rows_w));
    }
    const int text_w = w - 2 * pad - 2 * ppad;
    const int title_h = heading.empty() ? 0 : title_text(heading, title_em, 0, 0, text_w, 0, nullptr, 0);
    const int label_h = tag.empty() ? 0 : title_text(tag, label_em, 0, 0, text_w, 0, nullptr, 0);
    const int panel_h = title_h ? 2 * ppad + (label_h ? label_h + kLabelGap * fs : 0) + title_h : 0;
    const int sep = 2 * kStepGap * fs + fs;  // gap, line, gap
    long long h = 2LL * pad + (panel_h ? panel_h + kTitleGap * fs : 0) + (long long)(steps.size() - 1) * sep;
    for (int r : row_h) h += r;
    if (h > kMaxJpegSide || w > kMaxJpegSide) throw Error("the key log is too long for one picture (" +
                                                          std::to_string(steps.size()) + " steps)");

    Image img;
    img.w = w;
    img.h = int(h);
    img.px.assign(size_t(img.w) * img.h, kStripBg);
    if (panel_h) fill(img, pad, pad, w - 2 * pad, panel_h, kKeyCapEdge);
    int y = pad + (panel_h ? panel_h + kTitleGap * fs : 0);
    const std::vector<uint8_t> blank(kVramSize, 0);
    for (size_t s = 0; s < steps.size(); ++s) {
        const int n = int(lines[s].size());
        int cy = y + (row_h[s] - (n * cap_h + (n - 1) * line_gap)) / 2;
        for (const auto& line : lines[s]) {
            int x = pad;
            for (const Caption& k : line) {
                strip.draw_cap(img, x, cy, k);
                x += strip.cap_width(k) + gap;
            }
            cy += cap_h + line_gap;
        }
        const VramFrame& f = tl.frames[std::min(steps[s].frame, tl.frames.size() - 1)];
        const Image screen = render_frame(f.vram.size() == kVramSize ? f.vram.data() : blank.data(), ro);
        const int sx = w - pad - lcd_w, sy = y + (row_h[s] - lcd_h) / 2;
        for (int r = 0; r < screen.h; ++r)
            std::memcpy(&img.px[size_t(sy + r) * img.w + sx], &screen.px[size_t(r) * screen.w], size_t(screen.w));
        y += row_h[s];
        if (s + 1 < steps.size()) {
            fill(img, pad, y + kStepGap * fs, w - 2 * pad, fs, kKeyCapEdge);
            y += sep;
        }
    }

    RgbPixels out;
    out.w = img.w;
    out.h = img.h;
    out.rgb.resize(size_t(img.w) * img.h * 3);
    const std::vector<uint32_t>& pal = palette();
    for (size_t i = 0; i < img.px.size(); ++i) {
        const uint32_t c = pal[img.px[i]];
        out.rgb[i * 3] = uint8_t(c >> 16);
        out.rgb[i * 3 + 1] = uint8_t(c >> 8);
        out.rgb[i * 3 + 2] = uint8_t(c);
    }
    if (panel_h) {
        const int tx = pad + ppad;
        int ty = pad + ppad;
        if (label_h) {
            title_text(tag, label_em, tx, ty, text_w, label_h, &out, pal[kKeyCapEdge], kLabelColour);
            ty += label_h + kLabelGap * fs;
        }
        title_text(heading, title_em, tx, ty, text_w, title_h, &out, pal[kKeyCapEdge]);
    }
    return out;
}

}  // namespace fx::capture
