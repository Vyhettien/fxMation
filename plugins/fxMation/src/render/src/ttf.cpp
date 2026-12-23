#include "ttf.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace fxr {

Font::Font(const std::string& path) : path_(path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error(path + ": cannot open font");
    data_.assign(std::istreambuf_iterator<char>(in), {});
    need(0, 12);
    const uint16_t num = u16(4);
    for (uint16_t i = 0; i < num; ++i) {
        const size_t r = 12 + 16 * size_t(i);
        need(r, 16);
        tables_[std::string(reinterpret_cast<const char*>(&data_[r]), 4)] = {u32(r + 8), u32(r + 12)};
    }
    for (const char* t : {"head", "maxp", "cmap", "loca", "glyf"})
        if (!tables_.count(t)) throw std::runtime_error(path + ": no " + t + " table (CFF fonts are not supported)");
    loca_long_ = s16(tables_["head"].first + 50) == 1;
    num_glyphs_ = u16(tables_["maxp"].first + 4);
    read_cmap();
}

void Font::need(size_t o, size_t n) const {
    if (o + n > data_.size()) throw std::runtime_error(path_ + ": font data truncated");
}
uint16_t Font::u16(size_t o) const {
    need(o, 2);
    return uint16_t(data_[o] << 8 | data_[o + 1]);
}
int16_t Font::s16(size_t o) const { return int16_t(u16(o)); }
uint32_t Font::u32(size_t o) const { return uint32_t(u16(o)) << 16 | u16(o + 2); }

void Font::read_cmap() {
    const size_t base = tables_["cmap"].first;
    const uint16_t n = u16(base + 2);
    int fmt = 0;
    size_t o = 0;
    for (uint16_t i = 0; i < n; ++i) {
        const size_t sub = base + u32(base + 4 + 8 * size_t(i) + 4);
        const uint16_t f = u16(sub);
        if (f == 12 && fmt != 12) fmt = 12, o = sub;  // full Unicode range wins
        else if (f == 4 && fmt == 0) fmt = 4, o = sub;
    }
    if (fmt == 4) {
        const size_t segx2 = u16(o + 6), ends = o + 14, starts = ends + segx2 + 2, deltas = starts + segx2,
                     ranges = deltas + segx2;
        for (size_t s = 0; s < segx2 / 2; ++s) {
            const uint32_t end = u16(ends + 2 * s), start = u16(starts + 2 * s);
            const int delta = s16(deltas + 2 * s);
            const uint16_t ro = u16(ranges + 2 * s);
            for (uint32_t c = start; c <= end && c != 0xFFFF; ++c) {
                uint32_t g;
                if (ro == 0) {
                    g = uint32_t(int(c) + delta) & 0xFFFF;
                } else {
                    g = u16(ranges + 2 * s + ro + 2 * (c - start));
                    g = g ? uint32_t(int(g) + delta) & 0xFFFF : 0;
                }
                cmap_[c] = g;
            }
        }
    } else if (fmt == 12) {
        const uint32_t groups = u32(o + 12);
        for (uint32_t i = 0; i < groups; ++i) {
            const size_t g = o + 16 + 12 * size_t(i);
            const uint32_t start = u32(g), end = u32(g + 4), gid = u32(g + 8);
            if (end < start || end - start > 0x10FFFF) throw std::runtime_error(path_ + ": bad cmap group");
            for (uint32_t c = start; c <= end; ++c) cmap_[c] = gid + c - start;
        }
    } else {
        throw std::runtime_error(path_ + ": no cmap format 4 or 12");
    }
}

std::vector<Contour> Font::glyph(uint32_t codepoint) const {
    const auto it = cmap_.find(codepoint);
    if (it == cmap_.end()) throw std::runtime_error(path_ + ": no glyph for code point " + std::to_string(codepoint));
    return contours(it->second, 0);
}

std::vector<Contour> Font::contours(uint32_t gid, int depth) const {
    if (gid >= num_glyphs_) throw std::runtime_error(path_ + ": glyph id out of range");
    const size_t loca = tables_.at("loca").first;
    const size_t a = loca_long_ ? u32(loca + 4 * size_t(gid)) : 2 * size_t(u16(loca + 2 * size_t(gid)));
    const size_t b = loca_long_ ? u32(loca + 4 * size_t(gid) + 4) : 2 * size_t(u16(loca + 2 * size_t(gid) + 2));
    if (a == b) return {};
    const size_t o = tables_.at("glyf").first + a;
    const int ncont = s16(o);
    return ncont >= 0 ? simple(o, ncont) : composite(o, depth);
}

std::vector<Contour> Font::simple(size_t o, int ncont) const {
    std::vector<size_t> ends;
    for (int i = 0; i < ncont; ++i) ends.push_back(u16(o + 10 + 2 * size_t(i)));
    const size_t npts = ends.empty() ? 0 : ends.back() + 1;
    size_t p = o + 10 + 2 * size_t(ncont);
    p += 2 + u16(p);  // skip the instructions
    std::vector<uint8_t> flags;
    while (flags.size() < npts) {
        need(p, 1);
        const uint8_t f = data_[p++];
        flags.push_back(f);
        if (f & 8) {
            need(p, 1);
            flags.insert(flags.end(), data_[p++], f);
        }
    }
    flags.resize(npts);
    auto coords = [&](uint8_t short_bit, uint8_t same_bit) {
        std::vector<double> vals;
        int v = 0;
        for (uint8_t f : flags) {
            if (f & short_bit) {
                need(p, 1);
                const int d = data_[p++];
                v += (f & same_bit) ? d : -d;
            } else if (!(f & same_bit)) {
                v += s16(p);
                p += 2;
            }
            vals.push_back(v);
        }
        return vals;
    };
    const std::vector<double> xs = coords(2, 16), ys = coords(4, 32);
    std::vector<Contour> out;
    size_t start = 0;
    for (size_t e : ends) {
        if (e < start || e >= npts) throw std::runtime_error(path_ + ": bad contour end");
        Contour c;
        for (size_t i = start; i <= e; ++i) c.push_back({xs[i], ys[i], (flags[i] & 1) != 0});
        out.push_back(std::move(c));
        start = e + 1;
    }
    return out;
}

std::vector<Contour> Font::composite(size_t o, int depth) const {
    if (depth > 8) return {};
    size_t p = o + 10;
    std::vector<Contour> out;
    for (;;) {
        const uint16_t flags = u16(p), gid = u16(p + 2);
        p += 4;
        double dx, dy;
        if (flags & 1) {
            dx = s16(p), dy = s16(p + 2);
            p += 4;
        } else {
            need(p, 2);
            dx = int8_t(data_[p]), dy = int8_t(data_[p + 1]);
            p += 2;
        }
        double a = 1, b = 0, c = 0, d = 1;
        if (flags & 8) {
            a = d = s16(p) / 16384.0;
            p += 2;
        } else if (flags & 0x40) {
            a = s16(p) / 16384.0, d = s16(p + 2) / 16384.0;
            p += 4;
        } else if (flags & 0x80) {
            a = s16(p) / 16384.0, b = s16(p + 2) / 16384.0, c = s16(p + 4) / 16384.0, d = s16(p + 6) / 16384.0;
            p += 8;
        }
        for (const Contour& cont : contours(gid, depth + 1)) {
            Contour t;
            for (const FontPoint& q : cont) t.push_back({a * q.x + c * q.y + dx, b * q.x + d * q.y + dy, q.on});
            out.push_back(std::move(t));
        }
        if (!(flags & 0x20)) break;
    }
    return out;
}

BBox bbox(const Contour& c) { return bbox(std::vector<Contour>{c}); }

BBox bbox(const std::vector<Contour>& cs) {
    BBox b{1e300, 1e300, -1e300, -1e300};
    for (const Contour& c : cs)
        for (const FontPoint& p : c)
            b = {std::min(b.x0, p.x), std::min(b.y0, p.y), std::max(b.x1, p.x), std::max(b.y1, p.y)};
    return b;
}

}  // namespace fxr
