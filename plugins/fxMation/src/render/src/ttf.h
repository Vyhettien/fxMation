// Minimal TrueType reader: glyph outlines by code point (cmap formats 4 and 12, simple and
// composite glyf glyphs with offsets and simple scales). No third-party dependencies.
#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace fxr {

struct FontPoint {
    double x, y;  // font units, y up, as stored in the font
    bool on;      // on-curve point (else a quadratic control point)
};
using Contour = std::vector<FontPoint>;

class Font {
public:
    explicit Font(const std::string& path);  // throws std::runtime_error
    std::vector<Contour> glyph(uint32_t codepoint) const;  // throws if the font has no such glyph

private:
    uint16_t u16(size_t o) const;
    int16_t s16(size_t o) const;
    uint32_t u32(size_t o) const;
    void need(size_t o, size_t n) const;
    void read_cmap();
    std::vector<Contour> contours(uint32_t gid, int depth) const;
    std::vector<Contour> simple(size_t o, int ncont) const;
    std::vector<Contour> composite(size_t o, int depth) const;

    std::string path_;
    std::vector<uint8_t> data_;
    std::unordered_map<std::string, std::pair<uint32_t, uint32_t>> tables_;  // tag -> (offset, length)
    bool loca_long_ = false;
    uint32_t num_glyphs_ = 0;
    std::unordered_map<uint32_t, uint32_t> cmap_;
};

// Bounding box of all points (control points included): x0, y0, x1, y1.
struct BBox {
    double x0, y0, x1, y1;
};
BBox bbox(const std::vector<Contour>& cs);
BBox bbox(const Contour& c);

}  // namespace fxr
