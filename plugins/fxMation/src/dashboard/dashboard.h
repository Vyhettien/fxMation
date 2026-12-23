// fxMation-dashboard: builds a static gallery page (plugins/fxMation/dashboard/) of every picture the
// render generator wrote under src/render/: copies the pictures, the page (src/dashboard/web/) and a
// manifest.js listing them. The page then works from file:// with no server.
#pragma once
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace fxd {

// "<Name>_<group>_<kind>", e.g. "Down_Arrow_icon_13" -> {"Down_Arrow", "icon", "13"}.
struct Stem {
    std::string name, group, kind;
};
// Throws std::invalid_argument when the stem has fewer than three parts.
Stem parse_stem(const std::string& stem);

struct PngInfo {
    int w = 0, h = 0;
    bool alpha = false;  // colour type with an alpha channel
};
// Reads the IHDR of a PNG file's bytes; throws std::runtime_error when they are not a PNG.
PngInfo png_info(const std::vector<uint8_t>& bytes);

// x of the first `viewBox="x y w h"` in SVG text, or -1 when there is none.
int svg_viewbox_x(const std::string& svg);

struct ScaleFile {
    std::string png;  // path relative to the dashboard folder, '/' separated
    int w = 0, h = 0;
    size_t bytes = 0;
};

struct Asset {
    std::string id;       // file stem
    std::string section;  // faces, keys, display, icons, preview: the page's groups
    Stem stem;
    std::string png, svg;  // paths relative to the dashboard folder
    int w = 0, h = 0;      // the 1x PNG's size
    bool alpha = false;
    size_t png_bytes = 0, svg_bytes = 0;
    std::vector<ScaleFile> scales;  // icons: 1x, 2x, 3x
    int col = -1;                   // icons: first LCD column (from the SVG viewBox), else -1
};

// Every picture under `render` (src/render): img/<group>/<stem>.svg with its .png (and @2x/@3x
// PNGs), plus iconsPreview. Sorted: faces, keys, display, icons by number, preview.
// Throws when a picture lacks its SVG or PNG twin.
std::vector<Asset> scan(const std::filesystem::path& render);

// The manifest page script: `window.FX_ASSETS = {...};`. Deterministic (no dates).
std::string manifest_js(const std::vector<Asset>& assets);

// Files the dashboard folder holds, relative path -> source path. web/* goes to the top level,
// pictures keep their place under img/.
struct Copy {
    std::filesystem::path from;
    std::string to;
};
std::vector<Copy> planned_copies(const std::filesystem::path& plugin, const std::vector<Asset>& assets);

// Rebuilds <plugin>/dashboard: removes its img/ folder, copies the pictures and the page, writes
// manifest.js. Returns the number of pictures.
size_t build(const std::filesystem::path& plugin);

}  // namespace fxd
