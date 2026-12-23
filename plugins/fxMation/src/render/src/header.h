// Writes src/capture/face_data.h: the face PNG and the 20 icon PNGs (1x, 2x, 3x) as byte arrays.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace fxr {

struct IconPngs {
    std::array<std::vector<uint8_t>, 3> png;  // 1x, 2x, 3x
};

// Whole header text; `eol` is "\n" or "\r\n".
std::string face_data_header(const std::vector<uint8_t>& face_png, const std::vector<IconPngs>& icons,
                             const std::string& eol);

}  // namespace fxr
