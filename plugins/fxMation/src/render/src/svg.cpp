#include "svg.h"

#include <cmath>
#include <cstdio>
#include <set>
#include <sstream>

namespace fxr {

std::string num(double v) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.2f", std::abs(v) < 0.005 ? 0.0 : v);
    std::string s = buf;
    while (s.back() == '0') s.pop_back();
    if (s.back() == '.') s.pop_back();
    return s;
}

std::string path_data(const Path& p) {
    std::ostringstream o;
    auto pt = [&](Pt q) { o << num(q.x) << ',' << num(q.y); };
    for (const PathCmd& c : p) {
        if (o.tellp() > 0) o << ' ';
        o << c.op;
        if (c.op == 'Z') continue;
        o << ' ';
        pt(c.a);
        if (c.op == 'Q') {
            o << ' ';
            pt(c.b);
        }
    }
    return o.str();
}

namespace {

std::string shape_element(const Shape& s, const std::string& attrs) {
    std::ostringstream o;
    switch (s.kind) {
        case Shape::Kind::kRect:
            o << "<rect x=\"" << num(s.x) << "\" y=\"" << num(s.y) << "\" width=\"" << num(s.w) << "\" height=\""
              << num(s.h) << '"';
            if (s.r > 0) o << " rx=\"" << num(s.r) << '"';
            break;
        case Shape::Kind::kCircle:
            o << "<circle cx=\"" << num(s.x) << "\" cy=\"" << num(s.y) << "\" r=\"" << num(s.r) << '"';
            break;
        case Shape::Kind::kLine:
            o << "<line x1=\"" << num(s.x) << "\" y1=\"" << num(s.y) << "\" x2=\"" << num(s.x2) << "\" y2=\""
              << num(s.y2) << '"';
            break;
        case Shape::Kind::kPath: o << "<path d=\"" << path_data(s.path) << '"'; break;
    }
    o << attrs << "/>";
    return o.str();
}

}  // namespace

std::string to_svg(const Scene& scene) {
    std::ostringstream o;
    o << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
    o << "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" << scene.w << "\" height=\"" << scene.h
      << "\" viewBox=\"0 0 " << scene.w << ' ' << scene.h << "\">\n";
    if (!scene.title.empty()) o << "<title>" << scene.title << "</title>\n";

    // Definitions used by the items, each once.
    std::set<std::string> seen;
    std::ostringstream defs;
    for (const Item& it : scene.items) {
        if (it.shadow && seen.insert(it.shadow->id).second) {
            const DropShadow& d = *it.shadow;
            defs << "<filter id=\"" << d.id << "\" x=\"-10%\" y=\"-5%\" width=\"120%\" height=\"115%\">"
                 << "<feDropShadow dx=\"" << num(d.dx) << "\" dy=\"" << num(d.dy) << "\" stdDeviation=\""
                 << num(d.std_dev) << "\" flood-color=\"" << d.color.str() << "\" flood-opacity=\"" << num(d.opacity)
                 << "\"/></filter>";
        }
        if (it.gradient && seen.insert(it.gradient->id).second) {
            defs << "<linearGradient id=\"" << it.gradient->id << "\" x1=\"0\" y1=\"0\" x2=\"1\" y2=\"0\">";
            for (const auto& s : it.gradient->stops)
                defs << "<stop offset=\"" << num(s.offset) << "\" stop-color=\"" << s.color.str() << "\"/>";
            defs << "</linearGradient>";
        }
        if (it.clip && seen.insert(it.clip_id).second)
            defs << "<clipPath id=\"" << it.clip_id << "\">" << shape_element(*it.clip, "") << "</clipPath>";
    }
    if (!defs.str().empty()) o << "<defs>" << defs.str() << "</defs>\n";

    for (const Item& it : scene.items) {
        std::ostringstream a;
        if (it.gradient) a << " fill=\"url(#" << it.gradient->id << ")\"";
        else if (it.fill_on) a << " fill=\"" << it.fill.str() << '"';
        else a << " fill=\"none\"";
        if (it.stroke_width > 0) {
            a << " stroke=\"" << it.stroke.str() << "\" stroke-width=\"" << num(it.stroke_width) << '"';
            if (it.round_join) a << " stroke-linejoin=\"round\"";
        }
        if (it.clip) a << " clip-path=\"url(#" << it.clip_id << ")\"";
        if (it.shadow) a << " filter=\"url(#" << it.shadow->id << ")\"";
        o << shape_element(it.shape, a.str()) << '\n';
    }
    o << "</svg>\n";
    return o.str();
}

}  // namespace fxr
