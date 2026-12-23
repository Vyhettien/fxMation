#include "capture/gif.h"

#include <algorithm>
#include <stdexcept>

namespace fx::capture {

namespace {

void put_u16(std::vector<uint8_t>& v, int x) {
    v.push_back(uint8_t(x & 0xFF));
    v.push_back(uint8_t((x >> 8) & 0xFF));
}

// Packs variable-length codes LSB-first, as GIF requires.
class BitPacker {
public:
    void put(uint32_t code, int bits) {
        acc_ |= code << n_;
        n_ += bits;
        while (n_ >= 8) {
            out.push_back(uint8_t(acc_ & 0xFF));
            acc_ >>= 8;
            n_ -= 8;
        }
    }
    void flush() {
        if (n_ > 0) out.push_back(uint8_t(acc_ & 0xFF));
        acc_ = 0;
        n_ = 0;
    }
    std::vector<uint8_t> out;

private:
    uint32_t acc_ = 0;
    int n_ = 0;
};

}  // namespace

std::vector<uint8_t> gif_lzw(const std::vector<uint8_t>& pixels, int min_code_size) {
    if (min_code_size < 2 || min_code_size > 8) throw std::invalid_argument("gif: bad min code size");
    const uint32_t clear = 1u << min_code_size, eoi = clear + 1, alphabet = clear;
    BitPacker bits;
    int code_size = min_code_size + 1;
    bits.put(clear, code_size);
    if (pixels.empty()) {
        bits.put(eoi, code_size);
        bits.flush();
        return std::move(bits.out);
    }

    // next_[code * alphabet + pixel] = code of the string (code + pixel), 0 = not in the table yet.
    std::vector<uint16_t> next(size_t(4096) * alphabet, 0);
    uint32_t max_code = eoi;  // last code in use
    uint32_t cur = pixels[0];
    if (cur >= alphabet) throw std::invalid_argument("gif: pixel outside the palette");
    for (size_t i = 1; i < pixels.size(); ++i) {
        const uint32_t p = pixels[i];
        if (p >= alphabet) throw std::invalid_argument("gif: pixel outside the palette");
        const uint16_t found = next[size_t(cur) * alphabet + p];
        if (found) {
            cur = found;
            continue;
        }
        bits.put(cur, code_size);
        next[size_t(cur) * alphabet + p] = uint16_t(++max_code);
        if (max_code >= (1u << code_size)) ++code_size;  // the decoder widens after the same code
        if (max_code == 4095) {                         // table full: start over
            bits.put(clear, code_size);
            std::fill(next.begin(), next.end(), uint16_t(0));
            code_size = min_code_size + 1;
            max_code = eoi;
        }
        cur = p;
    }
    bits.put(cur, code_size);
    // The decoder adds a table entry after this last code too, and may widen before reading EOI.
    if (++max_code >= (1u << code_size) && code_size < 12) ++code_size;
    bits.put(eoi, code_size);
    bits.flush();
    return std::move(bits.out);
}

GifWriter::GifWriter(int width, int height, const std::vector<uint32_t>& palette) : w_(width), h_(height) {
    if (width < 1 || height < 1 || width > 65535 || height > 65535) throw std::invalid_argument("gif: bad size");
    if (palette.size() < 2 || palette.size() > 256) throw std::invalid_argument("gif: palette needs 2..256 colours");
    bits_ = 1;
    while ((size_t{1} << bits_) < palette.size()) ++bits_;

    const char* sig = "GIF89a";
    out_.insert(out_.end(), sig, sig + 6);
    put_u16(out_, w_);
    put_u16(out_, h_);
    out_.push_back(uint8_t(0x80 | ((bits_ - 1) << 4) | (bits_ - 1)));  // global table, its size
    out_.push_back(0);                                                // background colour index
    out_.push_back(0);                                                // square pixels
    for (uint32_t i = 0; i < (1u << bits_); ++i) {
        const uint32_t c = i < palette.size() ? palette[i] : 0;
        out_.push_back(uint8_t(c >> 16));
        out_.push_back(uint8_t(c >> 8));
        out_.push_back(uint8_t(c));
    }
    // NETSCAPE2.0 block: loop forever.
    const uint8_t loop[] = {0x21, 0xFF, 0x0B, 'N', 'E', 'T', 'S', 'C', 'A', 'P', 'E', '2', '.', '0',
                            0x03, 0x01, 0x00, 0x00, 0x00};
    out_.insert(out_.end(), loop, loop + sizeof(loop));
}

void GifWriter::add_frame(const std::vector<uint8_t>& pixels, int delay_cs) {
    if (pixels.size() != size_t(w_) * h_) throw std::invalid_argument("gif: frame size mismatch");
    if (delay_cs > 65535) {  // the format's limit (~11 min): continue with unchanged frames
        add_frame(pixels, 65535);
        add_frame(pixels, delay_cs - 65535);
        return;
    }
    delay_cs = std::max(delay_cs, 0);

    // Graphic control extension: keep the previous frame underneath (disposal 1), no transparency.
    out_.insert(out_.end(), {0x21, 0xF9, 0x04, 0x04});
    put_u16(out_, delay_cs);
    out_.insert(out_.end(), {0x00, 0x00});

    // Bounding box of the pixels that differ from the previous frame (disposal 1 keeps the rest).
    int x0 = 0, y0 = 0, x1 = w_ - 1, y1 = h_ - 1;
    if (!prev_.empty()) {
        x0 = w_; y0 = h_; x1 = -1; y1 = -1;
        for (int y = 0; y < h_; ++y)
            for (int x = 0; x < w_; ++x)
                if (pixels[size_t(y) * w_ + x] != prev_[size_t(y) * w_ + x]) {
                    x0 = std::min(x0, x); x1 = std::max(x1, x);
                    y0 = std::min(y0, y); y1 = std::max(y1, y);
                }
        if (x1 < 0) x0 = y0 = x1 = y1 = 0;  // unchanged: a 1x1 patch still carries the delay
    }
    const int rw = x1 - x0 + 1, rh = y1 - y0 + 1;
    std::vector<uint8_t> patch;
    patch.reserve(size_t(rw) * rh);
    for (int y = y0; y <= y1; ++y)
        patch.insert(patch.end(), pixels.begin() + size_t(y) * w_ + x0, pixels.begin() + size_t(y) * w_ + x1 + 1);
    prev_ = pixels;

    // Image descriptor: the patch, no local colour table.
    out_.push_back(0x2C);
    put_u16(out_, x0);
    put_u16(out_, y0);
    put_u16(out_, rw);
    put_u16(out_, rh);
    out_.push_back(0x00);

    const int min_code = std::max(2, bits_);
    out_.push_back(uint8_t(min_code));
    const std::vector<uint8_t> data = gif_lzw(patch, min_code);
    for (size_t pos = 0; pos < data.size(); pos += 255) {  // sub-blocks of at most 255 bytes
        const size_t n = std::min<size_t>(255, data.size() - pos);
        out_.push_back(uint8_t(n));
        out_.insert(out_.end(), data.begin() + pos, data.begin() + pos + n);
    }
    out_.push_back(0x00);
    ++frames_;
}

std::vector<uint8_t> GifWriter::finish() {
    out_.push_back(0x3B);
    return std::move(out_);
}

}  // namespace fx::capture
