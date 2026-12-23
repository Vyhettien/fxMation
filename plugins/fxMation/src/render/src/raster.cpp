#include "raster.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "png_encode.h"

namespace fxr {

namespace {

constexpr int kSubRows = 16;  // coverage samples down each pixel

struct Edge {
    double ya, yb;  // ya < yb
    double x_at_ya, dxdy;
    int dir;  // +1 going down the screen, -1 going up
};

double signed_area(const std::vector<Pt>& p) {
    double a = 0;
    for (size_t i = 0; i < p.size(); ++i) {
        const Pt &u = p[i], &v = p[(i + 1) % p.size()];
        a += u.x * v.y - v.x * u.y;
    }
    return a / 2;
}

// Same orientation for every stroke piece, so the non-zero rule takes their union.
void orient(std::vector<Pt>& p) {
    if (signed_area(p) < 0) std::reverse(p.begin(), p.end());
}

void add_span(std::vector<float>& acc, double xa, double xb, double weight) {
    const double n = double(acc.size());
    xa = std::clamp(xa, 0.0, n), xb = std::clamp(xb, 0.0, n);
    if (xb <= xa) return;
    const int ia = int(xa), ib = int(xb);
    if (ia == ib) {
        acc[size_t(ia)] += float((xb - xa) * weight);
        return;
    }
    acc[size_t(ia)] += float((ia + 1 - xa) * weight);
    for (int i = ia + 1; i < ib; ++i) acc[size_t(i)] += float(weight);
    if (ib < int(acc.size())) acc[size_t(ib)] += float((xb - ib) * weight);
}

// Box blur of one line: out[i] = mean of in[i + lo .. i + hi], zero outside.
void box_line(const float* in, float* out, int n, int stride, int lo, int hi) {
    const float inv = 1.0f / float(hi - lo + 1);
    double sum = 0;
    for (int j = lo; j <= hi; ++j)
        if (j >= 0 && j < n) sum += in[size_t(j) * stride];
    for (int i = 0; i < n; ++i) {
        out[size_t(i) * stride] = float(sum) * inv;
        const int drop = i + lo, add = i + hi + 1;
        if (drop >= 0 && drop < n) sum -= in[size_t(drop) * stride];
        if (add >= 0 && add < n) sum += in[size_t(add) * stride];
    }
}

// SVG feGaussianBlur: three box blurs approximating a Gaussian of the given standard deviation.
void gaussian_blur(std::vector<float>& a, int w, int h, double std_dev) {
    const int d = int(std::floor(std_dev * 3 * std::sqrt(2 * std::numbers::pi) / 4 + 0.5));
    if (d <= 1) return;
    int windows[3][2];
    if (d % 2) {
        for (auto& win : windows) win[0] = -(d - 1) / 2, win[1] = (d - 1) / 2;
    } else {
        windows[0][0] = -d / 2, windows[0][1] = d / 2 - 1;
        windows[1][0] = -d / 2 + 1, windows[1][1] = d / 2;
        windows[2][0] = -d / 2, windows[2][1] = d / 2;
    }
    std::vector<float> tmp(a.size());
    for (const auto& win : windows) {
        for (int y = 0; y < h; ++y) box_line(&a[size_t(y) * w], &tmp[size_t(y) * w], w, 1, win[0], win[1]);
        a.swap(tmp);
    }
    for (const auto& win : windows) {
        for (int x = 0; x < w; ++x) box_line(&a[size_t(x)], &tmp[size_t(x)], h, w, win[0], win[1]);
        a.swap(tmp);
    }
}

struct Box {
    double x0, y0, x1, y1;
};

Box bounds(const std::vector<std::vector<Pt>>& polys) {
    Box b{1e300, 1e300, -1e300, -1e300};
    for (const auto& p : polys)
        for (const Pt& q : p) b = {std::min(b.x0, q.x), std::min(b.y0, q.y), std::max(b.x1, q.x), std::max(b.y1, q.y)};
    return b;
}

class Canvas {
public:
    // Premultiplied RGB plus coverage alpha; starts fully transparent.
    Canvas(int w, int h) : w_(w), h_(h), px_(size_t(w) * h * 3, 0.0f), alpha_(size_t(w) * h, 0.0f) {}

    // Paints colour(x) over the canvas with alpha mask(x, y) * clip(x, y).
    template <class ColourAt>
    void paint(const Mask& m, const Mask* clip, ColourAt colour_at) {
        for (int y = m.y0; y < m.y0 + m.h; ++y)
            for (int x = m.x0; x < m.x0 + m.w; ++x) {
                float a = m.a[size_t(y - m.y0) * m.w + (x - m.x0)];
                if (clip) a *= clip->at(x, y);
                if (a <= 0) continue;
                a = std::min(a, 1.0f);
                const Rgb c = colour_at(x);
                float* p = &px_[(size_t(y) * w_ + x) * 3];
                p[0] += (c.r - p[0]) * a, p[1] += (c.g - p[1]) * a, p[2] += (c.b - p[2]) * a;
                float& pa = alpha_[size_t(y) * w_ + x];
                pa += (1 - pa) * a;
            }
    }

    // Flood colour with a whole-canvas alpha (drop shadows).
    void flood(const std::vector<float>& alpha, Rgb c, float opacity) {
        for (size_t i = 0; i < alpha.size(); ++i) {
            const float a = std::min(alpha[i] * opacity, 1.0f);
            if (a <= 0) continue;
            float* p = &px_[i * 3];
            p[0] += (c.r - p[0]) * a, p[1] += (c.g - p[1]) * a, p[2] += (c.b - p[2]) * a;
            alpha_[i] += (1 - alpha_[i]) * a;
        }
    }

    // Opaque: the premultiplied colour as is (what shows over black, i.e. the scene's own backdrop).
    // Transparent: straight colour plus an alpha channel.
    Image image(bool transparent) const {
        auto byte = [](float v) { return uint8_t(std::clamp(std::lround(v), 0L, 255L)); };
        Image img{w_, h_, std::vector<uint8_t>(px_.size()), {}};
        if (!transparent) {
            for (size_t i = 0; i < px_.size(); ++i) img.rgb[i] = byte(px_[i]);
            return img;
        }
        img.alpha.resize(alpha_.size());
        for (size_t i = 0; i < alpha_.size(); ++i) {
            const float a = alpha_[i];
            img.alpha[i] = byte(a * 255);
            for (int c = 0; c < 3; ++c) img.rgb[i * 3 + c] = a > 0 ? byte(px_[i * 3 + c] / a) : 0;
        }
        return img;
    }

private:
    int w_, h_;
    std::vector<float> px_, alpha_;
};

Box shape_box(const Shape& s) {
    switch (s.kind) {
        case Shape::Kind::kRect: return {s.x, s.y, s.x + s.w, s.y + s.h};
        case Shape::Kind::kCircle: return {s.x - s.r, s.y - s.r, s.x + s.r, s.y + s.r};
        case Shape::Kind::kLine:
            return {std::min(s.x, s.x2), std::min(s.y, s.y2), std::max(s.x, s.x2), std::max(s.y, s.y2)};
        case Shape::Kind::kPath: return bounds(outline(s));
    }
    return {};
}

}  // namespace

Mask coverage(const std::vector<std::vector<Pt>>& polys, int canvas_w, int canvas_h) {
    Mask m;
    std::vector<Edge> edges;
    for (const auto& p : polys)
        for (size_t i = 0; i < p.size(); ++i) {
            const Pt &u = p[i], &v = p[(i + 1) % p.size()];
            if (u.y == v.y) continue;  // horizontal edges cross no sample row
            const bool down = v.y > u.y;
            const Pt &a = down ? u : v, &b = down ? v : u;
            edges.push_back({a.y, b.y, a.x, (b.x - a.x) / (b.y - a.y), down ? 1 : -1});
        }
    if (edges.empty()) return m;
    const Box b = bounds(polys);
    m.x0 = std::clamp(int(std::floor(b.x0)), 0, canvas_w);
    m.y0 = std::clamp(int(std::floor(b.y0)), 0, canvas_h);
    m.w = std::clamp(int(std::ceil(b.x1)), 0, canvas_w) - m.x0;
    m.h = std::clamp(int(std::ceil(b.y1)), 0, canvas_h) - m.y0;
    if (m.w <= 0 || m.h <= 0) return Mask{};
    m.a.assign(size_t(m.w) * m.h, 0.0f);
    std::sort(edges.begin(), edges.end(), [](const Edge& p, const Edge& q) { return p.ya < q.ya; });

    std::vector<float> acc(size_t(m.w));
    std::vector<std::pair<double, int>> hits;
    for (int py = m.y0; py < m.y0 + m.h; ++py) {
        std::fill(acc.begin(), acc.end(), 0.0f);
        for (int k = 0; k < kSubRows; ++k) {
            const double y = py + (k + 0.5) / kSubRows;
            hits.clear();
            // Edges are sorted by their top, so the scan stops at the first one starting below y.
            for (size_t i = 0; i < edges.size() && edges[i].ya <= y; ++i) {
                const Edge& e = edges[i];
                if (y < e.yb) hits.push_back({e.x_at_ya + (y - e.ya) * e.dxdy - m.x0, e.dir});
            }
            std::sort(hits.begin(), hits.end());
            int wind = 0;
            for (size_t i = 0; i + 1 < hits.size(); ++i) {
                wind += hits[i].second;
                if (wind != 0) add_span(acc, hits[i].first, hits[i + 1].first, 1.0 / kSubRows);
            }
        }
        float* row = &m.a[size_t(py - m.y0) * m.w];
        for (int x = 0; x < m.w; ++x) row[x] = std::min(acc[size_t(x)], 1.0f);
    }
    return m;
}

std::vector<std::vector<Pt>> stroke_polygons(const std::vector<Polyline>& lines, double width) {
    std::vector<std::vector<Pt>> out;
    const double hw = width / 2;
    auto disc = [&](Pt c) {
        const int n = std::max(12, int(std::ceil(2 * std::numbers::pi * hw / 0.25)));
        std::vector<Pt> d;
        for (int k = 0; k < n; ++k) {
            const double a = 2 * std::numbers::pi * k / n;
            d.push_back({c.x + hw * std::cos(a), c.y + hw * std::sin(a)});
        }
        orient(d);
        out.push_back(std::move(d));
    };
    for (const Polyline& l : lines) {
        const size_t n = l.pts.size();
        if (n < 2) continue;
        const size_t segs = l.closed ? n : n - 1;
        for (size_t i = 0; i < segs; ++i) {
            const Pt &p = l.pts[i], &q = l.pts[(i + 1) % n];
            const double len = std::hypot(q.x - p.x, q.y - p.y);
            if (len <= 0) continue;
            const double ox = -(q.y - p.y) / len * hw, oy = (q.x - p.x) / len * hw;
            std::vector<Pt> quad{{p.x + ox, p.y + oy}, {q.x + ox, q.y + oy}, {q.x - ox, q.y - oy}, {p.x - ox, p.y - oy}};
            orient(quad);
            out.push_back(std::move(quad));
        }
        // Round joins at every corner (and at the start of a closed line); open ends stay butt.
        for (size_t i = l.closed ? 0 : 1; i < (l.closed ? n : n - 1); ++i) disc(l.pts[i]);
    }
    return out;
}

Image rasterize(const Scene& scene) {
    Canvas canvas(scene.w, scene.h);
    for (const Item& it : scene.items) {
        Mask fill, stroke, clip;
        if (it.fill_on) fill = coverage(outline(it.shape), scene.w, scene.h);
        if (it.stroke_width > 0) stroke = coverage(stroke_polygons(stroke_lines(it.shape), it.stroke_width), scene.w, scene.h);
        if (it.clip) clip = coverage(outline(*it.clip), scene.w, scene.h);
        const Mask* clip_p = it.clip ? &clip : nullptr;

        if (it.shadow) {
            // Alpha of the element (fill over stroke), moved by (dx, dy), blurred, in the flood colour.
            const DropShadow& sh = *it.shadow;
            std::vector<float> alpha(size_t(scene.w) * scene.h, 0.0f);
            const int dx = int(std::lround(sh.dx)), dy = int(std::lround(sh.dy));
            for (int y = 0; y < scene.h; ++y)
                for (int x = 0; x < scene.w; ++x) {
                    const float f = fill.at(x - dx, y - dy), s = stroke.at(x - dx, y - dy);
                    alpha[size_t(y) * scene.w + x] = f + s - f * s;
                }
            gaussian_blur(alpha, scene.w, scene.h, sh.std_dev);
            canvas.flood(alpha, sh.color, float(sh.opacity));
        }
        if (it.fill_on) {
            if (it.gradient) {
                const Box b = shape_box(it.shape);
                const double span = std::max(b.x1 - b.x0, 1e-9);
                canvas.paint(fill, clip_p, [&](int x) { return it.gradient->at((x + 0.5 - b.x0) / span); });
            } else {
                canvas.paint(fill, clip_p, [&](int) { return it.fill; });
            }
        }
        if (it.stroke_width > 0) canvas.paint(stroke, clip_p, [&](int) { return it.stroke; });
    }
    return canvas.image(scene.transparent);
}

std::vector<uint8_t> to_png(const Image& img) {
    if (img.alpha.empty()) return encode_png_rgb(img.w, img.h, img.rgb.data());
    std::vector<uint8_t> rgba(img.alpha.size() * 4);
    for (size_t i = 0; i < img.alpha.size(); ++i) {
        rgba[i * 4] = img.rgb[i * 3], rgba[i * 4 + 1] = img.rgb[i * 3 + 1], rgba[i * 4 + 2] = img.rgb[i * 3 + 2];
        rgba[i * 4 + 3] = img.alpha[i];
    }
    return encode_png_rgba(img.w, img.h, rgba.data());
}

}  // namespace fxr
