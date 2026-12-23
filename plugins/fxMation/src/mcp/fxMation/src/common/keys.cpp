#include "common/keys.h"

#include <cctype>

namespace fx {

static const KeyDef kKeys[] = {
#include "common/keys.inc"
};

std::span<const KeyDef> all_keys() { return kKeys; }

static std::string lower(std::string_view s) {
    std::string out(s);
    for (auto& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

static std::string strip_brackets(std::string_view s) {
    if (s.size() >= 2 && s.front() == '[' && s.back() == ']') s = s.substr(1, s.size() - 2);
    return std::string(s);
}

// Friendly names an AI is likely to use -> keylog name.
struct Alias { const char* alias; const char* key; };
static const Alias kAliases[] = {
    {"×", "[*]"}, {"x*", "[*]"}, {"mul", "[*]"}, {"times", "[*]"},
    {"÷", "[/]"}, {"div", "[/]"},
    {"−", "[-]"}, {"minus", "[-]"}, {"plus", "[+]"},
    {"√", "[Square Root]"}, {"sqrt", "[Square Root]"},
    {"exe", "[=]"}, {"equals", "[=]"}, {"enter", "[=]"},
    {"neg", "[(-)]"}, {"negative", "[(-)]"},
    {"exp", "[*10^x]"}, {"x10", "[*10^x]"},
    {"sd", "[S<>D]"}, {"s<>d", "[S<>D]"},
    {"∫", "[Integral]"}, {"integral", "[Integral]"}, {"int", "[Integral]"},
    {"x^-1", "[x^-1]"}, {"inv", "[x^-1]"},
    {"↑", "[Up]"}, {"↓", "[Down]"}, {"←", "[Left]"}, {"→", "[Right]"},
};

const KeyDef* find_key(std::string_view name) {
    while (!name.empty() && std::isspace(static_cast<unsigned char>(name.front()))) name.remove_prefix(1);
    while (!name.empty() && std::isspace(static_cast<unsigned char>(name.back()))) name.remove_suffix(1);
    if (name.empty()) return nullptr;
    const std::string want = lower(strip_brackets(name));
    for (const auto& k : kKeys)
        if (lower(strip_brackets(k.name)) == want) return &k;
    for (const auto& a : kAliases)
        if (lower(a.alias) == want)
            for (const auto& k : kKeys)
                if (std::string_view(k.name) == a.key) return &k;
    return nullptr;
}

std::string key_names_list() {
    std::string out;
    for (const auto& k : kKeys) {
        if (!out.empty()) out += ", ";
        out += strip_brackets(k.name);
    }
    return out;
}

}  // namespace fx
