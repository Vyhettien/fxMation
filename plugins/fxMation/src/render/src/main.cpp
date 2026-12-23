// fxMation-render: draws the calculator face (full, base without keys, each kind of key), the screen
// module and the 20 LCD status icons, writes them as SVG + PNG into src/render/img/, and embeds the
// full face and the icons into src/mcp/fxMation/src/capture/face_data.h.
//
// Usage: fxMation-render [--plugin <plugin root>] [--blank] [--no-embed]
//   --plugin    plugins/fxMation folder (default: the folder above the one holding this exe)
//   --blank     face without lettering (no key legends, no labels)
//   --no-embed  write the files only; leave face_data.h as it is
#include <windows.h>

#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "face.h"
#include "header.h"
#include "icons.h"
#include "png_encode.h"
#include "raster.h"
#include "svg.h"

namespace fs = std::filesystem;
using namespace fxr;

namespace {

fs::path exe_dir() {
    std::wstring buf(MAX_PATH, L'\0');
    for (;;) {
        const DWORD n = GetModuleFileNameW(nullptr, buf.data(), DWORD(buf.size()));
        if (n < buf.size()) {
            buf.resize(n);
            break;
        }
        buf.resize(buf.size() * 2);
    }
    return fs::path(buf).parent_path();
}

void save(const fs::path& p, const std::vector<uint8_t>& bytes) {
    write_file(p.string(), bytes);
    std::printf("%s\n", p.string().c_str());
}

void save(const fs::path& p, const std::string& text) {
    write_file(p.string(), text);
    std::printf("%s\n", p.string().c_str());
}

std::vector<uint8_t> png(const Image& img) { return to_png(img); }

// Vector source and rendering of a scene, as <dir>/<stem>.svg and .png; returns the PNG.
std::vector<uint8_t> save_scene(const fs::path& dir, const std::string& stem, const Scene& s) {
    std::vector<uint8_t> bytes = png(rasterize(s));
    save(dir / (stem + ".svg"), to_svg(s));
    save(dir / (stem + ".png"), bytes);
    return bytes;
}

int run(int argc, char** argv) {
    fs::path plugin = exe_dir().parent_path();
    bool lettering = true, embed = true;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--plugin" && i + 1 < argc) plugin = argv[++i];
        else if (a == "--blank") lettering = false;
        else if (a == "--no-embed") embed = false;
        else {
            std::fprintf(stderr, "usage: fxMation-render [--plugin <plugin root>] [--blank] [--no-embed]\n");
            return 2;
        }
    }
    const fs::path render = plugin / "src" / "render";
    const fs::path font = plugin / "src" / "keycaps" / "fonts" / "fxMation-Keys.ttf";
    const fs::path header = plugin / "src" / "mcp" / "fxMation" / "src" / "capture" / "face_data.h";
    if (lettering && !fs::exists(font)) throw std::runtime_error(font.string() + ": keycap font not found");
    const fs::path face_dir = render / "img" / "face", display_dir = render / "img" / "display",
                   icon_dir = render / "img" / "icons";
    for (const fs::path& d : {face_dir, display_dir, icon_dir}) fs::create_directories(d);

    // Face: the full face (embedded), the base without keys, and each kind of key on its own.
    const std::vector<uint8_t> face_png =
        save_scene(face_dir, "Calculator_face_full", build_face(font.string(), lettering));
    save_scene(face_dir, "Calculator_face_base", build_face_base());
    for (const Part& p : face_parts()) save_scene(face_dir, p.name, p.scene);

    // Display: the screen module alone.
    save_scene(display_dir, "Screen_display_lcd", build_display());

    // Icons: one file per icon and scale, plus a preview of the whole status row.
    std::vector<IconPngs> icons(kIconCount);
    const char* suffix[3] = {"", "@2x", "@3x"};
    for (int i = 0; i < kIconCount; ++i) {
        save(icon_dir / (icon_file(i) + ".svg"), icon_svg(i));
        for (int f = 0; f < 3; ++f) {
            icons[size_t(i)].png[size_t(f)] = png(icon_image(i, f + 1));
            save(icon_dir / (icon_file(i) + suffix[f] + ".png"), icons[size_t(i)].png[size_t(f)]);
        }
    }
    save(render / "iconsPreview.svg", strip_svg());
    save(render / "iconsPreview.png", png(icon_strip(6)));

    if (embed) {
        // Keep the header's line endings.
        std::string eol = "\n";
        if (std::ifstream in{header, std::ios::binary}) {
            const std::string old((std::istreambuf_iterator<char>(in)), {});
            if (old.find("\r\n") != std::string::npos) eol = "\r\n";
        }
        save(header, face_data_header(face_png, icons, eol));
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        return run(argc, argv);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "fxMation-render: %s\n", e.what());
        return 1;
    }
}
