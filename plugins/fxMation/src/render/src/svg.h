// SVG text of a Scene (the vector source next to each rendered PNG).
#pragma once
#include <string>

#include "geometry.h"

namespace fxr {

std::string to_svg(const Scene& scene);

// "M x,y L ... Z" path data, coordinates with 2 decimals.
std::string path_data(const Path& p);

// Number as SVG text: up to 2 decimals, no trailing zeros.
std::string num(double v);

}  // namespace fxr
