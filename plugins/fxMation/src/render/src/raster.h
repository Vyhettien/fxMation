// Anti-aliased rasterizer for a Scene: grey coverage only (no sub-pixel colour), sRGB blending.
#pragma once
#include <cstdint>
#include <vector>

#include "geometry.h"

namespace fxr {

struct Image {
    int w = 0, h = 0;
    std::vector<uint8_t> rgb;    // 3 bytes per pixel, row-major, top row first
    std::vector<uint8_t> alpha;  // 1 byte per pixel (straight, not premultiplied); empty: opaque
};

// PNG of an image: 8-bit RGB, or RGBA when it has an alpha channel.
std::vector<uint8_t> to_png(const Image& img);

// Coverage (0..1) of the union of polygons under the non-zero rule, over the canvas w x h.
// Exact across each row, 16 samples down each pixel.
struct Mask {
    int x0 = 0, y0 = 0, w = 0, h = 0;  // the part of the canvas it covers
    std::vector<float> a;
    float at(int x, int y) const {
        x -= x0, y -= y0;
        return x >= 0 && y >= 0 && x < w && y < h ? a[size_t(y) * w + x] : 0.0f;
    }
};
Mask coverage(const std::vector<std::vector<Pt>>& polys, int canvas_w, int canvas_h);

// Polygons whose union is the stroke of `lines` (width w, round joins, butt caps).
std::vector<std::vector<Pt>> stroke_polygons(const std::vector<Polyline>& lines, double width);

Image rasterize(const Scene& scene);

}  // namespace fxr
