// fxMation-inspect: checks the embedded face the way the capture renderer sees it.
// Writes into <outdir>: device.png (a whole-calculator frame with captions, "=" lit), lit_*.png (one
// lit key each), shapes.png (every detected key shape tinted on the face) and caps.png (the caps
// KeyStrip cuts from the face for every key and layer); prints each key's rectangle and shape.
//
// Usage: fxMation-inspect <vram.bin> <outdir>   (e.g. dev-tests/tests/fixtures/vram_1plus2.bin)
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "capture/art.h"
#include "capture/render.h"
#include "common/keys.h"
#include "png_encode.h"

namespace cap = fx::capture;

namespace {

void write_png(const std::string& path, int w, int h, const std::vector<uint32_t>& rgb) {
    std::vector<uint8_t> bytes(rgb.size() * 3);
    for (size_t i = 0; i < rgb.size(); ++i) {
        bytes[i * 3] = uint8_t(rgb[i] >> 16), bytes[i * 3 + 1] = uint8_t(rgb[i] >> 8), bytes[i * 3 + 2] = uint8_t(rgb[i]);
    }
    fxr::write_file(path, fxr::encode_png_rgb(w, h, bytes.data()));
}

void save(const std::string& path, const cap::Image& img, const std::vector<uint32_t>& pal) {
    std::vector<uint32_t> rgb(img.px.size());
    for (size_t i = 0; i < rgb.size(); ++i) rgb[i] = pal[img.px[i]];
    write_png(path, img.w, img.h, rgb);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::puts("usage: fxMation-inspect <vram.bin> <outdir>");
        return 2;
    }
    std::ifstream in(argv[1], std::ios::binary);
    if (!in) {
        std::printf("cannot read %s\n", argv[1]);
        return 1;
    }
    std::vector<uint8_t> vram((std::istreambuf_iterator<char>(in)), {});
    const std::string out = argv[2];
    std::filesystem::create_directories(out);
    std::string why;
    const cap::EmulatorArt* art = cap::emulator_art(&why);
    if (!art) {
        std::printf("art: %s\n", why.c_str());
        return 1;
    }
    try {
        const cap::DeviceRenderer dev(*art);

        // 1. Device frames: one with captions and "=" lit, one per lit key sample.
        const std::vector<cap::Caption> keys = {{"SHIFT"}, {"sin", cap::KeyLayer::kShift}, {"3"}, {"0"}, {")"}, {"="}};
        save(out + "/device.png", dev.render(vram.data(), true, keys, "="), dev.palette());
        for (const std::string k : {"Up", "Left", "Right", "Down", "SHIFT", "OPTN", "x", "M+", "AC", "="}) {
            const std::string name = k == "=" ? "eq" : k == "M+" ? "Mplus" : k;
            save(out + "/lit_" + name + ".png", dev.render(vram.data(), false, {}, k.c_str()), dev.palette());
        }

        // 2. Every key's detected shape, tinted on the face; report boxes.
        std::vector<uint32_t> rgb = art->face.px;
        const uint32_t tints[3] = {0xFF3050, 0x30C050, 0x3070FF};
        const auto all = fx::all_keys();
        for (size_t i = 0; i < all.size(); ++i) {
            const auto a = dev.key_area(i);
            int n = 0;
            for (int y = 0; y < a.h; ++y)
                for (int x = 0; x < a.w; ++x)
                    if ((*a.mask)[size_t(y) * a.w + x]) {
                        ++n;
                        uint32_t& p = rgb[size_t(a.y + y) * art->face.w + a.x + x];
                        const uint32_t t = tints[i % 3];
                        p = ((((p >> 16 & 255) + (t >> 16 & 255)) / 2) << 16) | ((((p >> 8 & 255) + (t >> 8 & 255)) / 2) << 8) |
                            (((p & 255) + (t & 255)) / 2);
                    }
            std::printf("%-14s rect %3d,%4d %2dx%2d  shape %3d,%4d %3dx%2d  fill %3d%%\n", all[i].name, all[i].x, all[i].y,
                        all[i].w, all[i].h, a.x, a.y, a.w, a.h, a.w * a.h ? 100 * n / (a.w * a.h) : 0);
        }
        write_png(out + "/shapes.png", art->face.w, art->face.h, rgb);

        // 3. Caps of every key in every layer it has.
        const cap::KeyStrip& strip = dev.strip();
        const cap::KeyLayer layers[] = {cap::KeyLayer::kPlain, cap::KeyLayer::kShift, cap::KeyLayer::kAlpha,
                                        cap::KeyLayer::kBaseN, cap::KeyLayer::kComplex, cap::KeyLayer::kComplexShift};
        const int cell_w = 150, cell_h = strip.cap_height() + 8;
        cap::Image sheet;
        sheet.w = cell_w * 6;
        sheet.h = cell_h * int(all.size());
        sheet.px.assign(size_t(sheet.w) * sheet.h, cap::kStripBg);
        for (size_t i = 0; i < all.size(); ++i)
            for (int l = 0; l < 6; ++l) {
                const cap::Caption c(all[i].name, layers[l]);
                if (strip.has(c)) strip.draw_cap(sheet, l * cell_w + 4, int(i) * cell_h + 4, c);
            }
        save(out + "/caps.png", sheet, dev.palette());
        std::printf("palette %zu\n", dev.palette().size());
    } catch (const std::exception& e) {
        std::printf("inspect: %s\n", e.what());
        return 1;
    }
    return 0;
}
