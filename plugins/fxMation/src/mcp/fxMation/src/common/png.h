// Minimal PNG writer for the LCD: 1-bit grayscale, zlib "stored" blocks (no compression library).
// At 1 bit per pixel the uncompressed image stays small (scale 4: ~25 KB).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "common/lcd.h"

namespace fx {

// Renders the dot matrix scaled by `scale` (1..8) with a light margin of 2 dots on each side.
std::vector<uint8_t> lcd_to_png(const Lcd& lcd, int scale);

// Whole PNG file from the IHDR fields, an optional PLTE body and the raw filtered scanlines
// (each row starts with its filter byte). IDAT is a zlib stream of stored blocks.
std::vector<uint8_t> png_file(uint32_t w, uint32_t h, uint8_t bit_depth, uint8_t colour_type,
                              const std::vector<uint8_t>& plte, const std::vector<uint8_t>& raw);

uint32_t crc32(const uint8_t* data, size_t n, uint32_t crc = 0);
uint32_t adler32(const uint8_t* data, size_t n);
std::string base64(const std::vector<uint8_t>& data);

}  // namespace fx
