// Key table of the fx-580VN X emulator (50 keys).
#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace fx {

struct KeyDef {
    const char* name;  // keylog name, e.g. "[1]", "[SHIFT]"
    uint8_t ki;        // key input line (row), 0x80..0x01; ON is 0
    uint8_t ko;        // key output line (column), 0x01..0x40; ON is 0
    int x, y, w, h;    // key rectangle in the 644x1250 face bitmap
};

std::span<const KeyDef> all_keys();

// Accepts the keylog name with or without brackets, case-insensitive ("[sin]", "sin", "SIN"),
// plus a few aliases ("×", "mul", "÷", "√", "exe"...). Returns nullptr if unknown.
const KeyDef* find_key(std::string_view name);

// Comma-separated list of all key names without brackets, for tool descriptions.
std::string key_names_list();

}  // namespace fx
