// Tests of the render gallery builder (plugins/fxMation/src/dashboard, fxMation-dashboard): file name
// parsing, PNG header reading, the scan of src/render, and that plugins/fxMation/dashboard/ holds
// exactly what the builder would write today (so a stale gallery fails here).
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "dashboard.h"
#include "tests/check.h"

namespace fs = std::filesystem;

static const fs::path kPlugin = "../plugins/fxMation";

static void test_parse_stem() {
    const fxd::Stem a = fxd::parse_stem("Down_Arrow_icon_13");
    CHECK(a.name == "Down_Arrow" && a.group == "icon" && a.kind == "13");
    const fxd::Stem b = fxd::parse_stem("Calculator_face_full");
    CHECK(b.name == "Calculator" && b.group == "face" && b.kind == "full");
    for (const char* bad : {"iconsPreview", "S_icon", "_icon_00", "S__00", "S_icon_"}) {
        bool threw = false;
        try {
            fxd::parse_stem(bad);
        } catch (const std::invalid_argument&) {
            threw = true;
        }
        CHECK(threw);
    }
}

static void test_png_info() {
    // Signature + IHDR of a 300 x 2 RGBA image.
    std::vector<uint8_t> png = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n', 0, 0, 0, 13, 'I', 'H', 'D', 'R',
                                0, 0, 1, 44, 0, 0, 0, 2, 8, 6, 0, 0, 0, 0, 0, 0, 0};
    fxd::PngInfo info = fxd::png_info(png);
    CHECK(info.w == 300 && info.h == 2 && info.alpha);
    png[25] = 2;  // RGB
    CHECK(!fxd::png_info(png).alpha);
    png[1] = 'X';
    bool threw = false;
    try {
        fxd::png_info(png);
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(threw);
    CHECK(fxd::svg_viewbox_x("<svg width=\"80\" viewBox=\"184 0 8 10\">") == 184);
    CHECK(fxd::svg_viewbox_x("<svg width=\"80\">") == -1);
}

static void test_scan() {
    const std::vector<fxd::Asset> assets = fxd::scan(kPlugin / "src" / "render");
    auto count = [&](const char* s) { return std::count_if(assets.begin(), assets.end(), [&](const fxd::Asset& a) { return a.section == s; }); };
    CHECK(count("faces") == 2 && count("keys") == 6 && count("display") == 1 && count("icons") == 20 &&
          count("preview") == 1);
    CHECK(!assets.empty() && assets.front().id == "Calculator_face_full" && assets.back().id == "iconsPreview");
    int expect_icon = 0;
    for (const fxd::Asset& a : assets) {
        if (a.section == "faces") CHECK(a.w == 644 && a.h == 1250 && !a.alpha);  // faces are opaque
        if (a.section == "keys" || a.section == "display") CHECK(a.alpha);       // parts are transparent
        if (a.section != "icons") continue;
        CHECK(std::stoi(a.stem.kind) == expect_icon++);  // in VRAM bit order
        CHECK(a.alpha && a.h == 10 && a.scales.size() == 3);
        CHECK(a.col >= 0 && a.col + a.w <= 192);  // inside the 192-dot status row
        for (size_t k = 0; k < a.scales.size(); ++k)
            CHECK(a.scales[k].w == a.w * int(k + 1) && a.scales[k].h == a.h * int(k + 1));
    }
    const std::string js = fxd::manifest_js(assets);
    CHECK(js.rfind("// Generated", 0) == 0 && js.find("window.FX_ASSETS = {") != std::string::npos);
    CHECK(js.find("\"id\": \"S_icon_00\"") != std::string::npos);
}

// A picture without its SVG or PNG twin is an error, not a silent gap in the gallery.
static void test_missing_twin() {
    const fs::path dir = fs::temp_directory_path() / "fxmation-dashboard-test";
    fs::remove_all(dir);
    fs::create_directories(dir / "img" / "face");
    std::ofstream(dir / "img" / "face" / "Lone_face_key.svg") << "<svg/>";
    bool threw = false;
    try {
        fxd::scan(dir);
    } catch (const std::runtime_error&) {
        threw = true;
    }
    CHECK(threw);
    fs::remove_all(dir);
}

// plugins/fxMation/dashboard is up to date: refresh with `setup\build.ps1 -Render` or
// `bin\fxMation-dashboard.exe --build-only` when this fails.
static void test_dashboard_in_sync() {
    const fs::path out = kPlugin / "dashboard";
    const std::vector<fxd::Asset> assets = fxd::scan(kPlugin / "src" / "render");
    const std::vector<uint8_t> manifest = read_file((out / "manifest.js").string());
    const std::string want = fxd::manifest_js(assets);
    CHECK(std::string(manifest.begin(), manifest.end()) == want);
    std::set<std::string> planned;
    for (const fxd::Copy& c : fxd::planned_copies(kPlugin, assets)) {
        planned.insert(c.to);
        const std::vector<uint8_t> src = read_file(c.from.string()), copy = read_file((out / c.to).string());
        if (src.empty() || src != copy) std::fprintf(stderr, "stale: dashboard/%s\n", c.to.c_str());
        CHECK(!src.empty() && src == copy);
    }
    // The pages: the gallery and the control panel shell (served at / by the dashboard server).
    for (const char* page : {"index.html", "dashboard.css", "dashboard.js", "app.html", "app.css", "app.js", "i18n.js",
                             "icons.js", "theme.js", "logo.svg", "favicon.svg"}) {
        if (!planned.count(page)) std::fprintf(stderr, "not copied: dashboard/%s\n", page);
        CHECK(planned.count(page) == 1 && fs::is_regular_file(out / page));
    }
    // No leftover picture of an older render.
    for (const auto& e : fs::recursive_directory_iterator(out / "img")) {
        if (!e.is_regular_file()) continue;
        const std::string rel = fs::relative(e.path(), out).generic_string();
        if (!planned.count(rel)) std::fprintf(stderr, "leftover: dashboard/%s\n", rel.c_str());
        CHECK(planned.count(rel) == 1);
    }
}

int main() {
    test_parse_stem();
    test_png_info();
    test_scan();
    test_missing_twin();
    test_dashboard_in_sync();
    return test_result("test_dashboard");
}
