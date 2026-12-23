// Procedural, 100% original minimalist calculator face (644x1250) and status icon strips for
// fxMation. Uses zero CASIO/Microsoft bitmaps, logos, model names, or proprietary fonts.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace fx::capture {

struct RgbImage {
    int w = 0, h = 0;
    std::vector<uint32_t> px;  // 0xRRGGBB, row-major, top row first
    uint32_t at(int x, int y) const { return px[size_t(y) * w + x]; }
};

struct EmulatorArt {
    RgbImage face;                  // 644x1250 original procedural minimalist calculator face
    std::array<RgbImage, 3> icons;  // original 192-wide status icon strips at 1x, 2x, 3x
};

// Face position of the LCD dot matrix (2 px per dot) and of the icon strip above it.
constexpr int kFaceW = 644, kFaceH = 1250;
constexpr int kFaceLcdX = 130, kFaceLcdY = 256, kFaceIconsY = 237;

// Columns [first, last] of status icon i (0..19) in the 192-wide strip at scale 1.
std::array<int, 2> icon_columns(int i);

// Decodes a packed DIB (BITMAPINFOHEADER + optional colour table + pixels): 1, 4, 8, 24 or 32 bpp.
RgbImage dib_to_rgb(const uint8_t* data, size_t size);

// Decodes a PNG (via Windows WIC) to RGB. Throws fx::Error.
RgbImage decode_png(const uint8_t* data, size_t size);

// Decodes the embedded face and composes the 20 embedded icons into one strip per scale (ignores folder).
EmulatorArt load_art(const std::filesystem::path& folder = {});

// Kept for API compatibility; returns empty when no external emulator art is required.
std::filesystem::path emulator_folder();

// Returns the cached procedural fxMation art (always available, zero external files). Thread-safe.
const EmulatorArt* emulator_art(std::string* why = nullptr);

}  // namespace fx::capture
