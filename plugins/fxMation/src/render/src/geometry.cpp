#include "geometry.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <stdexcept>

namespace fxr {

namespace {

int hex_digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    throw std::invalid_argument("bad hex colour digit");
}

// Segments needed so a circular arc of radius r over `angle` radians stays within tol of the curve.
int arc_segments(double r, double angle, double tol) {
    if (r <= tol) return 4;
    const double step = 2 * std::acos(std::max(-1.0, 1 - tol / r));
    return std::max(4, int(std::ceil(std::abs(angle) / step)));
}

// Elliptical arc from angle a0 to a1 (radians, screen y down) around (cx, cy); appends without the start.
void arc(std::vector<Pt>& out, double cx, double cy, double rx, double ry, double a0, double a1, double tol) {
    const int n = arc_segments(std::max(rx, ry), a1 - a0, tol);
    for (int k = 1; k <= n; ++k) {
        const double a = a0 + (a1 - a0) * k / n;
        out.push_back({cx + rx * std::cos(a), cy + ry * std::sin(a)});
    }
}

void quad(std::vector<Pt>& out, Pt p0, Pt c, Pt p1, double tol) {
    // Uniform subdivision error of a quadratic is |p0 - 2c + p1| / (8 n^2).
    const double dd = std::hypot(p0.x - 2 * c.x + p1.x, p0.y - 2 * c.y + p1.y);
    const int n = std::max(1, int(std::ceil(std::sqrt(dd / (8 * tol)))));
    for (int k = 1; k <= n; ++k) {
        const double t = double(k) / n, u = 1 - t;
        out.push_back({u * u * p0.x + 2 * u * t * c.x + t * t * p1.x, u * u * p0.y + 2 * u * t * c.y + t * t * p1.y});
    }
}

std::vector<Polyline> flatten(const Path& path, double tol) {
    std::vector<Polyline> out;
    Pt cur{}, start{};
    for (const PathCmd& c : path) {
        switch (c.op) {
            case 'M':
                out.push_back({{c.a}, false});
                cur = start = c.a;
                break;
            case 'L':
                if (out.empty()) out.push_back({{cur}, false});
                out.back().pts.push_back(c.a);
                cur = c.a;
                break;
            case 'Q':
                if (out.empty()) out.push_back({{cur}, false});
                quad(out.back().pts, cur, c.a, c.b, tol);
                cur = c.b;
                break;
            case 'Z':
                if (!out.empty()) out.back().closed = true;
                cur = start;
                break;
            default: throw std::invalid_argument("unknown path command");
        }
    }
    return out;
}

}  // namespace

Rgb Rgb::hex(const char* s) {
    if (!s || s[0] != '#') throw std::invalid_argument("colour must be #RRGGBB");
    auto byte = [&](int i) { return uint8_t(hex_digit(s[1 + 2 * i]) * 16 + hex_digit(s[2 + 2 * i])); };
    return {byte(0), byte(1), byte(2)};
}

std::string Rgb::str() const {
    char buf[8];
    std::snprintf(buf, sizeof buf, "#%02X%02X%02X", r, g, b);
    return buf;
}

Shape Shape::rect(double x, double y, double w, double h, double r) {
    Shape s;
    s.kind = Kind::kRect;
    s.x = x, s.y = y, s.w = w, s.h = h, s.r = r;
    return s;
}

Shape Shape::circle(double cx, double cy, double r) {
    Shape s;
    s.kind = Kind::kCircle;
    s.x = cx, s.y = cy, s.r = r;
    return s;
}

Shape Shape::line(double x1, double y1, double x2, double y2) {
    Shape s;
    s.kind = Kind::kLine;
    s.x = x1, s.y = y1, s.x2 = x2, s.y2 = y2;
    return s;
}

Shape Shape::of(Path p) {
    Shape s;
    s.kind = Kind::kPath;
    s.path = std::move(p);
    return s;
}

Rgb LinearGradient::at(double t) const {
    if (stops.empty()) return {};
    if (t <= stops.front().offset) return stops.front().color;
    for (size_t i = 1; i < stops.size(); ++i) {
        const Stop &a = stops[i - 1], &b = stops[i];
        if (t <= b.offset) {
            const double f = b.offset > a.offset ? (t - a.offset) / (b.offset - a.offset) : 1.0;
            auto mix = [&](uint8_t p, uint8_t q) { return uint8_t(std::lround(p + (q - p) * f)); };
            return {mix(a.color.r, b.color.r), mix(a.color.g, b.color.g), mix(a.color.b, b.color.b)};
        }
    }
    return stops.back().color;
}

std::vector<Polyline> stroke_lines(const Shape& s, double tol) {
    constexpr double kPi = std::numbers::pi;
    switch (s.kind) {
        case Shape::Kind::kLine: return {{{{s.x, s.y}, {s.x2, s.y2}}, false}};
        case Shape::Kind::kCircle: {
            std::vector<Pt> pts{{s.x + s.r, s.y}};
            arc(pts, s.x, s.y, s.r, s.r, 0, 2 * kPi, tol);
            pts.pop_back();  // the last point repeats the first
            return {{pts, true}};
        }
        case Shape::Kind::kRect: {
            // SVG rect: ry = rx, each clamped to half of its side.
            const double rx = std::min(s.r, s.w / 2), ry = std::min(s.r, s.h / 2);
            const double x0 = s.x, y0 = s.y, x1 = s.x + s.w, y1 = s.y + s.h;
            if (rx <= 0 || ry <= 0) return {{{{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}}, true}};
            std::vector<Pt> pts{{x0 + rx, y0}, {x1 - rx, y0}};
            arc(pts, x1 - rx, y0 + ry, rx, ry, -kPi / 2, 0, tol);
            pts.push_back({x1, y1 - ry});
            arc(pts, x1 - rx, y1 - ry, rx, ry, 0, kPi / 2, tol);
            pts.push_back({x0 + rx, y1});
            arc(pts, x0 + rx, y1 - ry, rx, ry, kPi / 2, kPi, tol);
            pts.push_back({x0, y0 + ry});
            arc(pts, x0 + rx, y0 + ry, rx, ry, kPi, 1.5 * kPi, tol);
            pts.pop_back();  // back at the start
            return {{pts, true}};
        }
        case Shape::Kind::kPath: return flatten(s.path, tol);
    }
    return {};
}

std::vector<std::vector<Pt>> outline(const Shape& s, double tol) {
    std::vector<std::vector<Pt>> out;
    if (s.kind == Shape::Kind::kLine) return out;  // a line has no area
    for (Polyline& p : stroke_lines(s, tol))
        if (p.pts.size() >= 3) out.push_back(std::move(p.pts));  // filling closes every subpath
    return out;
}

}  // namespace fxr
