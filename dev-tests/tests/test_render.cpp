// Tests of the face & icon generator in plugins/fxMation/src/render/src (fxMation-render): the PNG
// encoder (decoded again by Windows WIC), the TrueType reader, the 20 icons, and that face_data.h
// holds exactly what the generator draws today (so a stale header fails here).
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "capture/art.h"
#include "tests/check.h"

// Generator sources (linked in by run-tests.ps1 / CMake for this test only).
#include "face.h"
#include "icons.h"
#include "png_encode.h"
#include "raster.h"
#include "svg.h"
#include "ttf.h"

namespace cap = fx::capture;

static const char* kFont = "../plugins/fxMation/src/keycaps/fonts/fxMation-Keys.ttf";

static std::vector<uint32_t> packed(const fxr::Image& img) {
    std::vector<uint32_t> px(size_t(img.w) * img.h);
    for (size_t i = 0; i < px.size(); ++i)
        px[i] = uint32_t(img.rgb[i * 3]) << 16 | uint32_t(img.rgb[i * 3 + 1]) << 8 | img.rgb[i * 3 + 2];
    return px;
}

static bool round_trips(const fxr::Image& img) {
    const std::vector<uint8_t> png = fxr::encode_png_rgb(img.w, img.h, img.rgb.data());
    const cap::RgbImage back = cap::decode_png(png.data(), png.size());
    return back.w == img.w && back.h == img.h && back.px == packed(img);
}

static void test_png_encoder() {
    // Flat runs (long matches), a gradient, pseudo-random noise (literals) and a 1-px-wide image.
    fxr::Image img{97, 61, {}, {}};
    uint32_t seed = 12345;
    for (int y = 0; y < img.h; ++y)
        for (int x = 0; x < img.w; ++x) {
            seed = seed * 1103515245u + 12345u;
            const bool noise = y > 40;
            img.rgb.push_back(uint8_t(x < 50 ? 200 : noise ? seed >> 24 : x * 2));
            img.rgb.push_back(uint8_t(y * 4));
            img.rgb.push_back(uint8_t(noise ? seed >> 16 : 7));
        }
    CHECK(round_trips(img));
    CHECK(round_trips(fxr::Image{1, 3, {1, 2, 3, 4, 5, 6, 7, 8, 9}, {}}));
    std::vector<uint8_t> flat(size_t(300) * 300 * 3, 0x5A);
    CHECK(round_trips(fxr::Image{300, 300, flat, {}}));
    const std::vector<uint8_t> png = fxr::encode_png_rgb(300, 300, flat.data());
    // Compressed, not stored (270,000 raw bytes). Fixed Huffman codes cost ~13 bits per 258-byte
    // match, so even an all-zero image needs ~1.7 KB: check the ratio, not a tight size.
    CHECK(png.size() < flat.size() / 50);
    bool threw = false;
    try {
        fxr::encode_png_rgb(0, 5, flat.data());
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    CHECK(threw);
}

static void test_font() {
    const fxr::Font font(kFont);
    const auto shift = font.glyph(0xE000);  // SHIFT keycap: frame + legend
    CHECK(shift.size() > 2);
    const fxr::BBox b = fxr::bbox(shift);
    CHECK(b.x1 > b.x0 && b.y1 > b.y0);
    bool threw = false;
    try {
        font.glyph(0x10FFFD);
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(threw);
    threw = false;
    try {
        fxr::Font("no-such-font.ttf");
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(threw);
}

static void test_icons() {
    const cap::EmulatorArt* art = cap::emulator_art();
    CHECK(art != nullptr);
    if (!art) return;
    for (int f = 1; f <= 3; ++f) {
        // Every icon has ink, inside its own columns only.
        for (int i = 0; i < fxr::kIconCount; ++i) {
            const auto cols = cap::icon_columns(i);
            CHECK(fxr::kIcons[i].first == cols[0] && fxr::kIcons[i].last == cols[1]);
            const fxr::Image ic = fxr::icon_image(i, f);
            CHECK(ic.w == (cols[1] - cols[0] + 1) * f && ic.h == 10 * f);
            // Transparent background: ink opaque, everything else alpha 0 (coloured LCD green).
            bool ink = false, two_level = ic.alpha.size() == size_t(ic.w) * ic.h;
            const std::vector<uint32_t> ipx = packed(ic);
            for (size_t k = 0; two_level && k < ipx.size(); ++k) {
                const bool dark = ipx[k] == 0x1D2321;
                ink = ink || dark;
                two_level = (dark && ic.alpha[k] == 255) || (ipx[k] == 0xCBD5C0 && ic.alpha[k] == 0);
            }
            CHECK(ink && two_level);
            const std::vector<uint8_t> png = fxr::to_png(ic);
            CHECK(png.size() > 25 && png[25] == 6);  // IHDR colour type: RGBA
            CHECK(fxr::icon_file(i).find("_icon_") != std::string::npos);
            CHECK(fxr::icon_svg(i).find("<svg") != std::string::npos);
        }
        // The strips the renderer composes from face_data.h are the generator's strips.
        const fxr::Image strip = fxr::icon_strip(f);
        CHECK(art->icons[size_t(f - 1)].w == strip.w && art->icons[size_t(f - 1)].h == strip.h);
        CHECK(art->icons[size_t(f - 1)].px == packed(strip));
    }
}

static void test_face() {
    const fxr::Scene scene = fxr::build_face(kFont, true);
    const fxr::Image face = fxr::rasterize(scene);
    CHECK(face.w == cap::kFaceW && face.h == cap::kFaceH);
    const std::vector<uint32_t> px = packed(face);

    // face_data.h is up to date: regenerate with `setup\build.ps1 -Render` when this fails.
    const cap::EmulatorArt* art = cap::emulator_art();
    CHECK(art && art->face.px == px);

    // Renderer contract: the LCD dots area is plain LCD green; the label inks appear exactly.
    bool lcd_plain = true;
    for (int y = cap::kFaceLcdY; y < cap::kFaceLcdY + 126; ++y)
        for (int x = cap::kFaceLcdX; x < cap::kFaceLcdX + 384; ++x)
            lcd_plain = lcd_plain && px[size_t(y) * face.w + x] == 0xD7E2D5;
    CHECK(lcd_plain);
    for (uint32_t ink : {0xFFD763u, 0xFF797Bu, 0x5AAEFFu, 0x9C79FFu}) {
        int n = 0;
        for (uint32_t p : px) n += p == ink;
        CHECK(n > 20);
    }
    const std::string svg = fxr::to_svg(scene);
    CHECK(svg.find("<svg") != std::string::npos && svg.find("feDropShadow") != std::string::npos);

    // A blank face has no label ink at all.
    const std::vector<uint32_t> blank = packed(fxr::rasterize(fxr::build_face("", false)));
    int yellow = 0;
    for (uint32_t p : blank) yellow += p == 0xFFD763u;
    CHECK(yellow == 0);
}

// Alpha of pixel (x, y) of a transparent image.
static int alpha_at(const fxr::Image& img, int x, int y) { return img.alpha[size_t(y) * img.w + x]; }

static void test_parts() {
    // Base face: opaque, no key: the key area is plain body colour, the LCD area plain LCD green.
    const fxr::Image base = fxr::rasterize(fxr::build_face_base());
    CHECK(base.w == cap::kFaceW && base.h == cap::kFaceH && base.alpha.empty());
    const std::vector<uint32_t> bpx = packed(base);
    bool body_plain = true;
    for (int y = 470; y < 1140; ++y)
        for (int x = 90; x < 555; ++x) body_plain = body_plain && bpx[size_t(y) * base.w + x] == 0x4B4D4C;
    CHECK(body_plain);
    CHECK(bpx[size_t(cap::kFaceLcdY + 60) * base.w + cap::kFaceLcdX + 190] == 0xD7E2D5);

    // Key parts and the screen module: transparent around the shape, opaque in its middle.
    const std::vector<fxr::Part> parts = fxr::face_parts();
    CHECK(parts.size() == 6);
    for (const fxr::Part& p : parts) {
        const fxr::Image img = fxr::rasterize(p.scene);
        CHECK(!img.alpha.empty() && img.w == p.scene.w && img.h == p.scene.h);
        if (img.alpha.empty()) continue;
        CHECK(alpha_at(img, 0, 0) == 0);  // rounded or pointed corners: nothing there
        CHECK(alpha_at(img, img.w / 2, img.h / 2) == 255);
        CHECK(p.name.find("_face_") != std::string::npos);
        const std::vector<uint8_t> png = fxr::to_png(img);
        CHECK(png.size() > 25 && png[25] == 6);
    }
    const fxr::Image screen = fxr::rasterize(fxr::build_display());
    CHECK(screen.w == 478 && screen.h == 248 && !screen.alpha.empty());
    if (!screen.alpha.empty()) {
        CHECK(alpha_at(screen, 0, 0) == 0 && alpha_at(screen, 239, 124) == 255);
        CHECK(packed(screen)[size_t(124) * screen.w + 239] == 0xD7E2D5);  // LCD glass
        CHECK(packed(screen)[size_t(10) * screen.w + 239] == 0x121412);   // bezel
    }
}

int main() {
    test_png_encoder();
    test_font();
    test_icons();
    test_face();
    test_parts();
    return test_result("test_render");
}
