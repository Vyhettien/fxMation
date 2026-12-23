#include "dashboard.h"

#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>
#include <stdexcept>

namespace fs = std::filesystem;

namespace fxd {

namespace {

std::vector<uint8_t> read_bytes(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in) throw std::runtime_error(p.string() + ": cannot read");
    return {std::istreambuf_iterator<char>(in), {}};
}

void write_bytes(const fs::path& p, const std::string& text) {
    std::ofstream out(p, std::ios::binary);
    out.write(text.data(), std::streamsize(text.size()));
    if (!out) throw std::runtime_error(p.string() + ": cannot write");
}

std::string json_string(const std::string& s) {
    std::string out = "\"";
    for (const char c : s) {
        if (c == '"' || c == '\\') out += '\\', out += c;
        else if (uint8_t(c) < 0x20) {
            char buf[8];
            std::snprintf(buf, sizeof buf, "\\u%04x", unsigned(uint8_t(c)));
            out += buf;
        } else out += c;
    }
    return out + "\"";
}

int section_rank(const std::string& s) {
    static const char* order[] = {"faces", "keys", "display", "icons", "preview"};
    for (int i = 0; i < 5; ++i)
        if (s == order[i]) return i;
    return 5;
}

// Inside a section: full face before base, icons by number, the rest by name.
bool before(const Asset& a, const Asset& b) {
    if (a.section != b.section) {
        const int ra = section_rank(a.section), rb = section_rank(b.section);
        return ra != rb ? ra < rb : a.section < b.section;
    }
    if (a.section == "faces") {
        auto rank = [](const std::string& k) { return k == "full" ? 0 : k == "base" ? 1 : 2; };
        if (rank(a.stem.kind) != rank(b.stem.kind)) return rank(a.stem.kind) < rank(b.stem.kind);
    }
    if (a.section == "icons") {
        const int na = std::atoi(a.stem.kind.c_str()), nb = std::atoi(b.stem.kind.c_str());
        if (na != nb) return na < nb;
    }
    return a.id < b.id;
}

// Fills the PNG fields of `a` from <dir>/<stem>.png.
void read_png(Asset& a, const fs::path& file) {
    const std::vector<uint8_t> bytes = read_bytes(file);
    const PngInfo info = png_info(bytes);
    a.w = info.w, a.h = info.h, a.alpha = info.alpha;
    a.png_bytes = bytes.size();
}

}  // namespace

Stem parse_stem(const std::string& stem) {
    const size_t last = stem.rfind('_');
    if (last == std::string::npos || last == 0) throw std::invalid_argument(stem + ": expected <Name>_<group>_<kind>");
    const size_t mid = stem.rfind('_', last - 1);
    if (mid == std::string::npos || mid == 0 || mid + 1 == last || last + 1 == stem.size())
        throw std::invalid_argument(stem + ": expected <Name>_<group>_<kind>");
    return {stem.substr(0, mid), stem.substr(mid + 1, last - mid - 1), stem.substr(last + 1)};
}

PngInfo png_info(const std::vector<uint8_t>& b) {
    static const uint8_t sig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    if (b.size() < 33 || !std::equal(sig, sig + 8, b.begin()) || std::string(b.begin() + 12, b.begin() + 16) != "IHDR")
        throw std::runtime_error("not a PNG file");
    auto be32 = [&](size_t i) { return int(uint32_t(b[i]) << 24 | uint32_t(b[i + 1]) << 16 | uint32_t(b[i + 2]) << 8 | b[i + 3]); };
    const uint8_t colour = b[25];
    return {be32(16), be32(20), colour == 4 || colour == 6};
}

int svg_viewbox_x(const std::string& svg) {
    const size_t at = svg.find("viewBox=\"");
    if (at == std::string::npos) return -1;
    const char* p = svg.c_str() + at + 9;
    char* end = nullptr;
    const long x = std::strtol(p, &end, 10);
    return end == p ? -1 : int(x);
}

std::vector<Asset> scan(const fs::path& render) {
    std::vector<Asset> assets;
    const fs::path img = render / "img";
    if (!fs::is_directory(img)) throw std::runtime_error(img.string() + ": no pictures (run setup\\build.ps1 -Render)");
    std::vector<fs::path> groups;
    for (const auto& e : fs::directory_iterator(img))
        if (e.is_directory()) groups.push_back(e.path());
    std::sort(groups.begin(), groups.end());
    for (const fs::path& dir : groups) {
        const std::string folder = dir.filename().string();
        std::map<std::string, bool> has_svg;  // stem -> an SVG exists
        std::vector<std::string> pngs;
        for (const auto& e : fs::directory_iterator(dir)) {
            if (!e.is_regular_file()) continue;
            const std::string ext = e.path().extension().string(), stem = e.path().stem().string();
            if (ext == ".svg") has_svg[stem] = true;
            else if (ext == ".png") pngs.push_back(stem);
        }
        // Every PNG (scales included) belongs to an SVG of the same stem.
        for (const std::string& p : pngs) {
            const size_t at = p.rfind('@');
            const std::string base = at == std::string::npos ? p : p.substr(0, at);
            if (!has_svg.count(base)) throw std::runtime_error((dir / (p + ".png")).string() + ": no SVG twin");
        }
        for (const auto& [stem, unused] : has_svg) {
            (void)unused;
            Asset a;
            a.id = stem;
            a.stem = parse_stem(stem);
            a.section = folder == "face" ? (a.stem.kind == "key" ? "keys" : "faces") : folder;
            const std::string rel = "img/" + folder + "/" + stem;
            a.svg = rel + ".svg";
            a.png = rel + ".png";
            if (!fs::exists(dir / (stem + ".png"))) throw std::runtime_error((dir / (stem + ".svg")).string() + ": no PNG twin");
            read_png(a, dir / (stem + ".png"));
            a.svg_bytes = size_t(fs::file_size(dir / (stem + ".svg")));
            if (a.section == "icons") {
                const std::vector<uint8_t> svg = read_bytes(dir / (stem + ".svg"));
                a.col = svg_viewbox_x(std::string(svg.begin(), svg.end()));
            }
            if (fs::exists(dir / (stem + "@2x.png"))) {
                a.scales.push_back({a.png, a.w, a.h, a.png_bytes});
                for (const char* s : {"@2x", "@3x"}) {
                    const fs::path f = dir / (stem + s + ".png");
                    if (!fs::exists(f)) throw std::runtime_error(f.string() + ": missing scale");
                    const std::vector<uint8_t> bytes = read_bytes(f);
                    const PngInfo info = png_info(bytes);
                    a.scales.push_back({rel + s + ".png", info.w, info.h, bytes.size()});
                }
            }
            assets.push_back(std::move(a));
        }
    }
    // The status row preview sits next to img/, as keycaps/ keeps its preview.
    if (fs::exists(render / "iconsPreview.png") && fs::exists(render / "iconsPreview.svg")) {
        Asset a;
        a.id = "iconsPreview";
        a.section = "preview";
        a.stem = {"iconsPreview", "icon", "preview"};
        a.svg = "img/iconsPreview.svg";
        a.png = "img/iconsPreview.png";
        read_png(a, render / "iconsPreview.png");
        a.svg_bytes = size_t(fs::file_size(render / "iconsPreview.svg"));
        assets.push_back(std::move(a));
    }
    std::stable_sort(assets.begin(), assets.end(), before);
    return assets;
}

std::string manifest_js(const std::vector<Asset>& assets) {
    std::ostringstream o;
    o << "// Generated by bin\\fxMation-dashboard.exe from src/render: do not edit.\n"
      << "window.FX_ASSETS = {\n  \"assets\": [\n";
    for (size_t i = 0; i < assets.size(); ++i) {
        const Asset& a = assets[i];
        o << "    {\"id\": " << json_string(a.id) << ", \"section\": " << json_string(a.section)
          << ", \"name\": " << json_string(a.stem.name) << ", \"group\": " << json_string(a.stem.group)
          << ", \"kind\": " << json_string(a.stem.kind) << ",\n     \"png\": " << json_string(a.png)
          << ", \"svg\": " << json_string(a.svg) << ", \"w\": " << a.w << ", \"h\": " << a.h
          << ", \"alpha\": " << (a.alpha ? "true" : "false") << ", \"pngBytes\": " << a.png_bytes
          << ", \"svgBytes\": " << a.svg_bytes;
        if (a.col >= 0) o << ", \"col\": " << a.col;
        if (!a.scales.empty()) {
            o << ",\n     \"scales\": [";
            for (size_t k = 0; k < a.scales.size(); ++k) {
                const ScaleFile& s = a.scales[k];
                o << (k ? ", " : "") << "{\"png\": " << json_string(s.png) << ", \"w\": " << s.w << ", \"h\": " << s.h
                  << ", \"bytes\": " << s.bytes << "}";
            }
            o << "]";
        }
        o << "}" << (i + 1 < assets.size() ? "," : "") << "\n";
    }
    o << "  ]\n};\n";
    return o.str();
}

std::vector<Copy> planned_copies(const fs::path& plugin, const std::vector<Asset>& assets) {
    const fs::path render = plugin / "src" / "render", web = plugin / "src" / "dashboard" / "web";
    std::vector<Copy> copies;
    // The gallery (index.html, dashboard.*) and the control panel shell (app.*, i18n.js, icons.js,
    // theme.js). The control panel bundles no font: it uses Windows' own (Bahnschrift, Segoe UI).
    for (const char* f : {"index.html", "dashboard.css", "dashboard.js", "app.html", "app.css", "app.js", "i18n.js",
                          "icons.js", "theme.js", "kit.js", "kit.css"})
        copies.push_back({web / f, f});
    // The logo SVG the READMEs use too: light text, for the dark backgrounds it sits on (the gallery's
    // catalog, the control panel's graphite sidebar in both themes).
    copies.push_back({plugin / "img" / "fxMation-logo-light.svg", "logo.svg"});
    copies.push_back({plugin / "img" / "fxMation-icon.svg", "favicon.svg"});
    // Keycap fonts (SIL OFL 1.1) for crisp vector keys in the Keylogger (Color, Black-BG, Monochrome).
    const fs::path fonts = plugin / "src" / "keycaps" / "fonts";
    copies.push_back({fonts / "fxMation-Keys.ttf", "fonts/fxMation-Keys.ttf"});
    copies.push_back({fonts / "fxMation-Keys-Color.ttf", "fonts/fxMation-Keys-Color.ttf"});
    copies.push_back({fonts / "fxMation-Keys-Black-BG.ttf", "fonts/fxMation-Keys-Black-BG.ttf"});
    for (const Asset& a : assets) {
        // Manifest paths are relative to the dashboard; in src/render the preview sits above img/.
        auto source = [&](const std::string& rel) {
            return a.section == "preview" ? render / rel.substr(4) : render / rel;
        };
        copies.push_back({source(a.svg), a.svg});
        if (a.scales.empty()) copies.push_back({source(a.png), a.png});
        for (const ScaleFile& s : a.scales) copies.push_back({source(s.png), s.png});
    }
    return copies;
}

size_t build(const fs::path& plugin) {
    const std::vector<Asset> assets = scan(plugin / "src" / "render");
    const fs::path out = plugin / "dashboard";
    fs::create_directories(out);
    fs::remove_all(out / "img");  // only the pictures it copied last time
    for (const Copy& c : planned_copies(plugin, assets)) {
        const fs::path to = out / fs::path(c.to);
        fs::create_directories(to.parent_path());
        fs::copy_file(c.from, to, fs::copy_options::overwrite_existing);
    }
    write_bytes(out / "manifest.js", manifest_js(assets));
    return assets.size();
}

}  // namespace fxd
