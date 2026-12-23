// Renders the calculator LCD (from the 2048-byte VRAM) into a palette image for snapshots and
// recordings: optional row of lit status icons on top, the 192x63 dots, optional key caption strip.
// DeviceRenderer draws the whole calculator instead (face, LCD in place, lit key); KeyStrip draws the
// captions as key caps (white lettering, or a function printed above the key in its colours).
#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "capture/art.h"

namespace fx::capture {

class KeyStrip;

struct RenderOptions {
    int scale = 3;          // 1..8 image pixels per LCD dot
    bool icons = true;      // row with the lit status icons above the dots
    bool captions = false;  // strip with the most recent keys below the dots
    // The built-in status icons in their places (like the real LCD); nullptr: text labels in a strip.
    const EmulatorArt* art = nullptr;
    // Captions as key caps (a KeyStrip made for font_scale(scale) and art); nullptr: names as text.
    const KeyStrip* key_strip = nullptr;
};

// Palette indices used in rendered images. Key caps: kKeyCap with text in kKeyTextShades shades from
// just above the cap colour (kKeyText) to white (kKeyWhite); kKeyCapEdge for their rounded corners.
enum Colour : uint8_t {
    kLcdBg = 0,
    kDot = 1,
    kStripBg = 2,
    kStripText = 3,
    kHighlight = 4,
    kKeyCap = 5,
    kKeyCapEdge = 6,
    kKeyText = 7,
};
constexpr int kKeyTextShades = 6;
constexpr uint8_t kKeyWhite = kKeyText + kKeyTextShades - 1;
// Combined caps show a label in the colour printed on the face: kLabelShades shades from just above
// the cap colour to that colour, for each LabelColour in turn, from kLabelText on.
enum class LabelColour : uint8_t { kYellow, kRed, kBlue, kPurple };
constexpr int kLabelColours = 4, kLabelShades = 4;
constexpr uint8_t kLabelText = kKeyWhite + 1;
constexpr uint8_t label_shade(LabelColour c, int i) { return uint8_t(kLabelText + int(c) * kLabelShades + i); }

// What a pressed key did, for its caption: its own function, or one printed above it on the face,
// in that label's colours: SHIFT (yellow), ALPHA (red), in Base-N mode (blue: DEC HEX BIN OCT; A-F
// as printed, red in blue brackets), in complex mode (purple: i), and SHIFT in complex mode (the
// angle as printed, yellow in purple brackets).
enum class KeyLayer : uint8_t { kPlain, kShift, kAlpha, kBaseN, kComplex, kComplexShift };
constexpr int kKeyLayers = 6;

struct Caption {
    std::string label;  // key name as in key_label() ("sin", "SHIFT"), or any text
    KeyLayer layer = KeyLayer::kPlain;
    Caption() = default;
    Caption(std::string l, KeyLayer y = KeyLayer::kPlain) : label(std::move(l)), layer(y) {}
    Caption(const char* l) : label(l) {}
    bool operator==(const Caption&) const = default;
};

// 0xRRGGBB for each Colour.
const std::vector<uint32_t>& palette();

struct Image {
    int w = 0, h = 0;
    std::vector<uint8_t> px;  // palette indices, row-major
    bool operator==(const Image&) const = default;
};

// ASCII label of status icon i (0..19) for the 5x7 font:
// S A M STO Math D R G FIX SCI E i ang dn < v ^ > || *
const char* icon_label(int i);

// Glyph pixel size used with a dot scale (scale 3 -> 2).
int font_scale(int scale);

// Image size for these options.
int frame_width(const RenderOptions& opt);
int frame_height(const RenderOptions& opt);

// vram: 2048 bytes from 0xF800. keys: recent key captions, oldest first; the newest is highlighted and
// older ones are dropped from the left when they do not fit. keys is ignored unless opt.captions.
Image render_frame(const uint8_t* vram, const RenderOptions& opt, const std::vector<Caption>& keys = {});

class DeviceRenderer;

// Captions as key caps: dark rounded rectangles all 22*fs high and at least as wide as a number key
// (80:56), wider when the text needs it, with the key's sign in white (SHIFT, ALPHA, MENU and ON by
// name, x², √, ∫, ▲...). All lettering has one size: the digits, the function keys' words and the
// printed names are each scaled so that a digit or a capital is 8*fs high (signs keep their size
// relative to them). With the built-in art the signs are the calculator's own lettering cut
// from its face (the names printed above SHIFT, ALPHA, MENU and ON); without it, and for the arrows,
// they are drawn with Windows fonts. A caption with another layer shows the label printed above the
// key in that colour (cut from the face, at the same letter size); keys without such a label, and all
// keys without the art, have only the plain cap. A label that is no key (an unknown KI/KO) gets a
// cap with that text. The newest key is underlined in kHighlight. Uses only palette() colours, so it
// fits both views.
class KeyStrip {
public:
    // fs: font scale of the image it is drawn into (caps 22*fs high). art: the built-in face, for
    // the calculator's own lettering (only used while constructing); nullptr: Windows fonts.
    explicit KeyStrip(int fs, const EmulatorArt* art = nullptr);
    ~KeyStrip();
    int height() const { return 26 * fs_; }
    int fs() const { return fs_; }
    // Strip across the image's width from row y; keys oldest first, older ones dropped ("..") when
    // they do not fit. A caption whose layer has no cap is drawn plain.
    void draw(Image& img, int y, const std::vector<Caption>& keys) const;
    // True if the caption's label is a key with a cap for its layer (always for kPlain).
    bool has(const Caption& c) const;
    // Width of the cap drawn for a caption.
    int cap_width(const Caption& c) const;
    int cap_height() const;
    // One cap with its top left corner at (x, y), clipped to the image.
    void draw_cap(Image& img, int x, int y, const Caption& c) const;
    // Text on the cap of a key (UTF-8), e.g. "SHIFT", "x²", "√"; the label itself for one that is no key.
    static std::string cap_text(const std::string& label);

private:
    struct Cap {
        int w = 0, h = 0;
        std::vector<uint8_t> px;  // palette indices
    };
    const Cap& cap(const Caption& c) const;
    int fs_;
    std::vector<std::array<Cap, kKeyLayers>> keys_;  // parallel to all_keys(), by KeyLayer; w 0 = none
    struct Others;           // caps of labels that are no key, made when first drawn
    std::unique_ptr<Others> others_;
};

// Whole-calculator frames, kFaceW wide: the face with the LCD (icons and dots, 2 px per dot) drawn in
// its place, one key drawn lit, and with captions a KeyStrip below the face.
// Built once per recording: it indexes the face's colours and finds the shape of every key.
class DeviceRenderer {
public:
    explicit DeviceRenderer(const EmulatorArt& art);
    // At most 256 colours; the Colour values come first (kLcdBg is the face's LCD colour).
    const std::vector<uint32_t>& palette() const { return pal_; }
    int width() const { return kFaceW; }
    int height(bool captions) const;
    // lit: key label as in the captions ("AC", "Square Root", "[1]"...); "" or unknown = no key lit.
    Image render(const uint8_t* vram, bool captions, const std::vector<Caption>& keys,
                 const std::string& lit) const;
    const KeyStrip& strip() const { return *strip_; }  // the captions' caps
    // Box on the face and mask (w*h) of the pixels that light up for key i (index in all_keys()).
    struct KeyArea {
        int x = 0, y = 0, w = 0, h = 0;
        const std::vector<bool>* mask = nullptr;
    };
    KeyArea key_area(size_t i) const { return {keys_[i].x, keys_[i].y, keys_[i].w, keys_[i].h, &keys_[i].shape}; }

private:
    struct Key {
        int x = 0, y = 0, w = 0, h = 0;  // box of the key as drawn (may exceed its rectangle in the key table)
        std::vector<bool> shape;         // w*h: part of the key (not the body around it)
        std::vector<uint8_t> lit;        // w*h palette indices of the lit key
    };
    const EmulatorArt& art_;
    std::vector<uint32_t> pal_;
    std::vector<uint8_t> face_;  // the face as palette indices
    std::vector<Key> keys_;      // parallel to all_keys()
    std::unique_ptr<KeyStrip> strip_;  // captions below the face
};

// Text in the 5x7 font, each glyph pixel drawn fs x fs, glyphs 6*fs apart. Clipped to the image.
void draw_text(Image& img, int x, int y, const std::string& s, int fs, uint8_t colour);
int text_width(const std::string& s, int fs);

// Indexed-colour PNG of the image: bit depth 4 with the first 16 colours, 8 if it uses more.
std::vector<uint8_t> image_to_png(const Image& img);

// Packed rgb24 for ffmpeg, padded with the LCD background to out_w x out_h (>= the image size).
std::vector<uint8_t> image_to_rgb(const Image& img, int out_w, int out_h);
std::vector<uint8_t> image_to_rgb(const Image& img, int out_w, int out_h, const std::vector<uint32_t>& pal);

}  // namespace fx::capture
