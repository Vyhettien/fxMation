#include "png_encode.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <fstream>
#include <stdexcept>

namespace fxr {

namespace {

constexpr int kWindow = 32768, kMaxMatch = 258, kMinMatch = 3, kMaxChain = 128;
constexpr int kHashBits = 15;

constexpr std::array<int, 29> kLenBase = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                          31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
constexpr std::array<int, 29> kLenExtra = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2,
                                           2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
constexpr std::array<int, 30> kDistBase = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
                                           193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
constexpr std::array<int, 30> kDistExtra = {0, 0, 0, 0, 1, 1, 2, 2,  3,  3,  4,  4,  5,  5,  6,
                                            6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

// Deflate bit stream: bits are packed from the least significant bit of each byte.
class BitWriter {
public:
    void put(uint32_t value, int len) {
        acc_ |= value << n_;
        n_ += len;
        while (n_ >= 8) {
            out_.push_back(uint8_t(acc_));
            acc_ >>= 8;
            n_ -= 8;
        }
    }
    // Huffman codes are defined most significant bit first.
    void put_code(uint32_t code, int len) {
        uint32_t r = 0;
        for (int i = 0; i < len; ++i) r |= ((code >> i) & 1) << (len - 1 - i);
        put(r, len);
    }
    std::vector<uint8_t> finish() {
        if (n_ > 0) out_.push_back(uint8_t(acc_));
        acc_ = 0, n_ = 0;
        return std::move(out_);
    }

private:
    std::vector<uint8_t> out_;
    uint32_t acc_ = 0;
    int n_ = 0;
};

// Fixed literal/length code (RFC 1951, 3.2.6).
void put_symbol(BitWriter& bw, int v) {
    if (v <= 143) bw.put_code(0x30 + v, 8);
    else if (v <= 255) bw.put_code(0x190 + v - 144, 9);
    else if (v <= 279) bw.put_code(v - 256, 7);
    else bw.put_code(0xC0 + v - 280, 8);
}

void put_match(BitWriter& bw, int len, int dist) {
    int i = 28;
    while (kLenBase[size_t(i)] > len) --i;
    put_symbol(bw, 257 + i);
    if (kLenExtra[size_t(i)]) bw.put(uint32_t(len - kLenBase[size_t(i)]), kLenExtra[size_t(i)]);
    int d = 29;
    while (kDistBase[size_t(d)] > dist) --d;
    bw.put_code(uint32_t(d), 5);
    if (kDistExtra[size_t(d)]) bw.put(uint32_t(dist - kDistBase[size_t(d)]), kDistExtra[size_t(d)]);
}

std::vector<uint8_t> deflate(const std::vector<uint8_t>& d) {
    const size_t n = d.size();
    std::vector<int64_t> head(size_t(1) << kHashBits, -1), prev(kWindow, -1);
    auto hash = [&](size_t i) { return ((size_t(d[i]) << 10) ^ (size_t(d[i + 1]) << 5) ^ d[i + 2]) & ((1u << kHashBits) - 1); };
    auto insert = [&](size_t i) {
        if (i + 2 >= n) return;
        const size_t h = hash(i);
        prev[i % kWindow] = head[h];
        head[h] = int64_t(i);
    };
    auto find = [&](size_t i, int& best_dist) {
        int best = 0;
        if (i + 2 >= n) return best;
        const int limit = int(std::min<size_t>(kMaxMatch, n - i));
        int64_t cand = head[hash(i)];
        for (int chain = 0; cand >= 0 && chain < kMaxChain; ++chain) {
            const int64_t dist = int64_t(i) - cand;
            if (dist <= 0 || dist > kWindow) break;
            int len = 0;
            while (len < limit && d[size_t(cand) + len] == d[i + len]) ++len;
            if (len > best) {
                best = len, best_dist = int(dist);
                if (len == limit) break;
            }
            const int64_t next = prev[size_t(cand) % kWindow];
            if (next >= cand) break;  // the slot was reused by a newer position
            cand = next;
        }
        return best;
    };

    BitWriter bw;
    bw.put(1, 1);  // final block
    bw.put(1, 2);  // fixed Huffman codes
    size_t i = 0;
    while (i < n) {
        int dist = 0;
        const int len = find(i, dist);
        if (len < kMinMatch) {
            insert(i);
            put_symbol(bw, d[i]);
            ++i;
            continue;
        }
        insert(i);
        int dist2 = 0;
        if (len < kMaxMatch && i + 1 < n && find(i + 1, dist2) > len) {  // lazy: a longer match starts next
            put_symbol(bw, d[i]);
            ++i;
            continue;
        }
        put_match(bw, len, dist);
        for (int k = 1; k < len; ++k) insert(i + size_t(k));
        i += size_t(len);
    }
    put_symbol(bw, 256);  // end of block
    return bw.finish();
}

uint32_t crc32(const uint8_t* p, size_t n, uint32_t crc = 0) {
    static const auto table = [] {
        std::array<uint32_t, 256> t{};
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    crc = ~crc;
    for (size_t i = 0; i < n; ++i) crc = table[(crc ^ p[i]) & 0xFF] ^ (crc >> 8);
    return ~crc;
}

void put32(std::vector<uint8_t>& out, uint32_t v) {
    for (int s = 24; s >= 0; s -= 8) out.push_back(uint8_t(v >> s));
}

void chunk(std::vector<uint8_t>& out, const char* type, const std::vector<uint8_t>& body) {
    put32(out, uint32_t(body.size()));
    const size_t start = out.size();
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), body.begin(), body.end());
    put32(out, crc32(&out[start], out.size() - start));
}

int paeth(int a, int b, int c) {
    const int p = a + b - c, pa = std::abs(p - a), pb = std::abs(p - b), pc = std::abs(p - c);
    return pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
}

}  // namespace

std::vector<uint8_t> zlib_compress(const std::vector<uint8_t>& data) {
    std::vector<uint8_t> out{0x78, 0x9C};
    const std::vector<uint8_t> body = deflate(data);
    out.insert(out.end(), body.begin(), body.end());
    uint32_t a = 1, b = 0;
    for (uint8_t v : data) a = (a + v) % 65521, b = (b + a) % 65521;
    put32(out, b << 16 | a);
    return out;
}

namespace {

// 8-bit PNG of `channels` bytes per pixel (3: RGB, 4: RGBA, straight alpha).
std::vector<uint8_t> encode_png(int w, int h, int channels, const uint8_t* px) {
    if (w <= 0 || h <= 0) throw std::invalid_argument("empty image");
    const size_t bpp = size_t(channels), stride = size_t(w) * bpp;
    std::vector<uint8_t> raw;
    raw.reserve((stride + 1) * size_t(h));
    std::vector<uint8_t> best, cand(stride);
    const std::vector<uint8_t> zero(stride, 0);
    for (int y = 0; y < h; ++y) {
        const uint8_t* cur = px + stride * size_t(y);
        const uint8_t* up = y ? cur - stride : zero.data();
        // Pick the filter with the smallest sum of absolute (signed) bytes, the usual heuristic.
        long best_cost = -1;
        int best_type = 0;
        for (int type = 0; type < 5; ++type) {
            long cost = 0;
            for (size_t i = 0; i < stride; ++i) {
                const int a = i >= bpp ? cur[i - bpp] : 0, b = up[i], c = i >= bpp ? up[i - bpp] : 0;
                const int pred = type == 0 ? 0 : type == 1 ? a : type == 2 ? b : type == 3 ? (a + b) / 2 : paeth(a, b, c);
                cand[i] = uint8_t(cur[i] - pred);
                cost += std::abs(int(int8_t(cand[i])));
            }
            if (best_cost < 0 || cost < best_cost) best_cost = cost, best_type = type, best = cand;
        }
        raw.push_back(uint8_t(best_type));
        raw.insert(raw.end(), best.begin(), best.end());
    }
    std::vector<uint8_t> png{0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    std::vector<uint8_t> ihdr;
    put32(ihdr, uint32_t(w));
    put32(ihdr, uint32_t(h));
    // 8-bit RGB (2) or RGBA (6), deflate, adaptive filters, no interlace
    ihdr.insert(ihdr.end(), {8, uint8_t(channels == 4 ? 6 : 2), 0, 0, 0});
    chunk(png, "IHDR", ihdr);
    chunk(png, "IDAT", zlib_compress(raw));
    chunk(png, "IEND", {});
    return png;
}

}  // namespace

std::vector<uint8_t> encode_png_rgb(int w, int h, const uint8_t* rgb) { return encode_png(w, h, 3, rgb); }
std::vector<uint8_t> encode_png_rgba(int w, int h, const uint8_t* rgba) { return encode_png(w, h, 4, rgba); }

void write_file(const std::string& path, const std::vector<uint8_t>& bytes) {
    std::ofstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error(path + ": cannot write");
    f.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    if (!f) throw std::runtime_error(path + ": write failed");
}

void write_file(const std::string& path, const std::string& text) {
    write_file(path, std::vector<uint8_t>(text.begin(), text.end()));
}

}  // namespace fxr
