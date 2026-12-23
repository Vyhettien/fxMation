#include "common/png.h"

#include <algorithm>

namespace fx {

uint32_t crc32(const uint8_t* data, size_t n, uint32_t crc) {
    static uint32_t table[256];
    static bool init = false;
    if (!init) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        init = true;
    }
    crc = ~crc;
    for (size_t i = 0; i < n; ++i) crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

uint32_t adler32(const uint8_t* data, size_t n) {
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < n; ++i) {
        a = (a + data[i]) % 65521;
        b = (b + a) % 65521;
    }
    return (b << 16) | a;
}

static void put_be32(std::vector<uint8_t>& v, uint32_t x) {
    v.push_back(uint8_t(x >> 24)); v.push_back(uint8_t(x >> 16));
    v.push_back(uint8_t(x >> 8));  v.push_back(uint8_t(x));
}

static void put_chunk(std::vector<uint8_t>& png, const char type[4], const std::vector<uint8_t>& body) {
    put_be32(png, static_cast<uint32_t>(body.size()));
    const size_t start = png.size();
    png.insert(png.end(), type, type + 4);
    png.insert(png.end(), body.begin(), body.end());
    put_be32(png, crc32(png.data() + start, png.size() - start));
}

// zlib stream made of uncompressed deflate blocks (max 65535 bytes each).
static std::vector<uint8_t> zlib_stored(const std::vector<uint8_t>& raw) {
    std::vector<uint8_t> z = {0x78, 0x01};
    size_t pos = 0;
    do {
        const size_t len = std::min<size_t>(65535, raw.size() - pos);
        const bool last = pos + len == raw.size();
        z.push_back(last ? 1 : 0);
        z.push_back(uint8_t(len)); z.push_back(uint8_t(len >> 8));
        z.push_back(uint8_t(~len)); z.push_back(uint8_t(~len >> 8));
        z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + len);
        pos += len;
    } while (pos < raw.size());
    put_be32(z, adler32(raw.data(), raw.size()));
    return z;
}

std::vector<uint8_t> lcd_to_png(const Lcd& lcd, int scale) {
    scale = std::clamp(scale, 1, 8);
    constexpr int kMargin = 2;  // dots of light border around the matrix
    const int w = (kLcdW + 2 * kMargin) * scale, h = (kLcdH + 2 * kMargin) * scale;
    const int stride = (w + 7) / 8;

    std::vector<uint8_t> raw;
    raw.reserve(size_t(h) * (stride + 1));
    for (int y = 0; y < h; ++y) {
        raw.push_back(0);  // filter type: none
        const int dy = y / scale - kMargin;
        for (int bx = 0; bx < stride; ++bx) {
            uint8_t byte = 0;
            for (int bit = 0; bit < 8; ++bit) {
                const int x = bx * 8 + bit;
                const int dx = x / scale - kMargin;
                const bool dark = x < w && dx >= 0 && dx < kLcdW && dy >= 0 && dy < kLcdH && lcd.at(dx, dy);
                if (!dark) byte |= uint8_t(0x80 >> bit);  // grayscale 1 = white
            }
            raw.push_back(byte);
        }
    }

    return png_file(uint32_t(w), uint32_t(h), 1, 0, {}, raw);  // 1-bit grayscale
}

std::vector<uint8_t> png_file(uint32_t w, uint32_t h, uint8_t bit_depth, uint8_t colour_type,
                              const std::vector<uint8_t>& plte, const std::vector<uint8_t>& raw) {
    std::vector<uint8_t> png = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    std::vector<uint8_t> ihdr;
    put_be32(ihdr, w);
    put_be32(ihdr, h);
    ihdr.insert(ihdr.end(), {bit_depth, colour_type, 0, 0, 0});  // deflate, filter 0, no interlace
    put_chunk(png, "IHDR", ihdr);
    if (!plte.empty()) put_chunk(png, "PLTE", plte);
    put_chunk(png, "IDAT", zlib_stored(raw));
    put_chunk(png, "IEND", {});
    return png;
}

std::string base64(const std::vector<uint8_t>& data) {
    static const char* tbl = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((data.size() + 2) / 3 * 4);
    size_t i = 0;
    for (; i + 2 < data.size(); i += 3) {
        const uint32_t v = (data[i] << 16) | (data[i + 1] << 8) | data[i + 2];
        out += tbl[v >> 18]; out += tbl[(v >> 12) & 63]; out += tbl[(v >> 6) & 63]; out += tbl[v & 63];
    }
    if (i + 1 == data.size()) {
        const uint32_t v = data[i] << 16;
        out += tbl[v >> 18]; out += tbl[(v >> 12) & 63]; out += "==";
    } else if (i + 2 == data.size()) {
        const uint32_t v = (data[i] << 16) | (data[i + 1] << 8);
        out += tbl[v >> 18]; out += tbl[(v >> 12) & 63]; out += tbl[(v >> 6) & 63]; out += '=';
    }
    return out;
}

}  // namespace fx
