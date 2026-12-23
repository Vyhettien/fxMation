// Minimal animated GIF89a writer: one global palette, full frames, per-frame delays, endless loop.
// Pixels are palette indices (one byte each). LZW is the standard variable-length GIF LZW (max 12 bits).
#pragma once
#include <cstdint>
#include <vector>

namespace fx::capture {

class GifWriter {
public:
    // palette: 0xRRGGBB entries, 2..256 of them (padded to a power of two in the file).
    GifWriter(int width, int height, const std::vector<uint32_t>& palette);

    // pixels: width*height indices into the palette. delay_cs: display time in 1/100 s (0..65535).
    // Only the rectangle that changed since the previous frame is stored.
    void add_frame(const std::vector<uint8_t>& pixels, int delay_cs);

    // Appends the trailer and returns the whole file. Call once, after the last frame.
    std::vector<uint8_t> finish();

    int width() const { return w_; }
    int height() const { return h_; }
    int frames() const { return frames_; }

private:
    int w_, h_, bits_;  // bits_: palette size = 2^bits_
    int frames_ = 0;
    std::vector<uint8_t> out_;
    std::vector<uint8_t> prev_;  // last frame, to store only the changed rectangle
};

// LZW-compress palette indices the way GIF image data expects (without the sub-block framing).
// Exposed for the unit test, which decodes it again.
std::vector<uint8_t> gif_lzw(const std::vector<uint8_t>& pixels, int min_code_size);

}  // namespace fx::capture
