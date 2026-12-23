// JPEG encoding (and decoding, for the tests) with the Windows Imaging Component, which is part of
// Windows: no extra library. Used for the key log picture.
#pragma once
#include <cstdint>
#include <vector>

namespace fx::capture {

// rgb: w*h*3 bytes, rows top to bottom, R G B. quality 1..100. Encoded without colour subsampling
// (4:4:4), so thin coloured lettering keeps its colour. Throws fx::Error on failure.
std::vector<uint8_t> rgb_to_jpeg(const std::vector<uint8_t>& rgb, int w, int h, int quality = 95);

// Lossless 24-bit RGB PNG via WIC (used for keylog pictures). Throws fx::Error on failure.
std::vector<uint8_t> rgb_to_png(const std::vector<uint8_t>& rgb, int w, int h);

// Any image file WIC reads (JPEG, PNG, GIF...), as packed RGB. Throws fx::Error on failure.
struct RgbPixels {
    int w = 0, h = 0;
    std::vector<uint8_t> rgb;
};
RgbPixels decode_image(const std::vector<uint8_t>& file);

}  // namespace fx::capture
