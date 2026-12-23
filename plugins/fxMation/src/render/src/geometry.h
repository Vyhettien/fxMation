// Vector scene shared by the SVG writer and the rasterizer, so both draw the same geometry.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace fxr {

struct Pt {
    double x = 0, y = 0;
};

struct Rgb {
    uint8_t r = 0, g = 0, b = 0;
    static Rgb hex(const char* s);  // "#RRGGBB"
    std::string str() const;        // "#RRGGBB"
    bool operator==(const Rgb&) const = default;
};

// Path in canvas pixels: 'M' move to a, 'L' line to a, 'Q' quadratic with control a ending at b, 'Z' close.
struct PathCmd {
    char op;
    Pt a, b;
};
using Path = std::vector<PathCmd>;

struct Shape {
    enum class Kind { kRect, kCircle, kPath, kLine };
    Kind kind = Kind::kPath;
    double x = 0, y = 0, w = 0, h = 0, r = 0;  // rect: x y w h, corner radius r; circle: centre x y, radius r
    double x2 = 0, y2 = 0;                     // line: (x, y) to (x2, y2)
    Path path;

    static Shape rect(double x, double y, double w, double h, double r = 0);
    static Shape circle(double cx, double cy, double r);
    static Shape line(double x1, double y1, double x2, double y2);
    static Shape of(Path p);
};

// Horizontal gradient across the shape's bounding box (SVG objectBoundingBox x1=0 x2=1).
struct LinearGradient {
    std::string id;
    struct Stop {
        double offset;
        Rgb color;
    };
    std::vector<Stop> stops;
    Rgb at(double t) const;
};

// SVG feDropShadow of the element's alpha.
struct DropShadow {
    std::string id;
    double dx = 0, dy = 0, std_dev = 0;
    Rgb color;
    double opacity = 1;
};

struct Item {
    Shape shape;
    bool fill_on = true;
    Rgb fill;
    std::shared_ptr<const LinearGradient> gradient;  // replaces `fill` when set
    double stroke_width = 0;                         // 0: no stroke
    Rgb stroke;
    bool round_join = false;  // SVG stroke-linejoin="round" (the rasterizer always joins round)
    std::shared_ptr<const Shape> clip;
    std::string clip_id;
    std::shared_ptr<const DropShadow> shadow;
};

struct Scene {
    int w = 0, h = 0;
    bool transparent = false;  // no backdrop: the PNG keeps an alpha channel
    std::string title;
    std::vector<Item> items;
};

// Closed polygons of a shape's outline (curves flattened to within `tol` px).
std::vector<std::vector<Pt>> outline(const Shape& s, double tol = 0.01);

// Polylines a stroke follows; `closed` tells whether each one joins back to its start.
struct Polyline {
    std::vector<Pt> pts;
    bool closed;
};
std::vector<Polyline> stroke_lines(const Shape& s, double tol = 0.01);

}  // namespace fxr
