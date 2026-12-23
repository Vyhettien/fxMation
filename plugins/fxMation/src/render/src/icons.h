// The 20 LCD status icons: original drawings from straight strokes and simple shapes (letters
// included: no font is used), rasterised two-colour at any scale.
//
// Icon i lives in the LCD columns kIcons[i].first..last of the 192 x 10 dot status row (kIconCols in
// src/capture/art.cpp): the capture renderer copies only those columns of a lit icon, and only dark
// pixels count (it draws them as LCD dots).
#pragma once
#include <string>
#include <vector>

#include "raster.h"

namespace fxr {

constexpr int kStripW = 192, kStripH = 10;  // status row size in LCD dots
constexpr int kIconCount = 20;

struct IconInfo {
    const char* name;   // e.g. "S", "Down_Arrow"
    const char* label;  // short name, as icon_label() in src/capture/render.cpp
    int first, last;    // LCD columns
};
extern const IconInfo kIcons[kIconCount];

// File stem of icon i: name + "_icon_" + two-digit index, e.g. "S_icon_00", "Down_Arrow_icon_13".
std::string icon_file(int i);

extern const Rgb kIconBg, kIconInk;  // LCD green and the renderer's dot colour

// Icon i at `scale` px per dot: (last - first + 1) * scale wide, 10 * scale tall.
Image icon_image(int i, int scale);

// All icons in one strip (192 * scale x 10 * scale), as the renderer composes them.
Image icon_strip(int scale);

// Vector source of icon i (viewBox in LCD dots, drawn `px_per_dot` px per dot).
std::string icon_svg(int i, int px_per_dot = 10);

// Vector source of the whole strip.
std::string strip_svg(int px_per_dot = 6);

}  // namespace fxr
