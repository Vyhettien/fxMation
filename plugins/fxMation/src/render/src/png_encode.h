// PNG encoder for 8-bit RGB images: per-row filters, deflate (LZ77 + fixed Huffman codes).
// No compression library; the output is byte-for-byte deterministic.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace fxr {

std::vector<uint8_t> encode_png_rgb(int w, int h, const uint8_t* rgb);
std::vector<uint8_t> encode_png_rgba(int w, int h, const uint8_t* rgba);  // straight (not premultiplied) alpha

// zlib stream of `data` (exposed for tests).
std::vector<uint8_t> zlib_compress(const std::vector<uint8_t>& data);

void write_file(const std::string& path, const std::vector<uint8_t>& bytes);  // throws std::runtime_error
void write_file(const std::string& path, const std::string& text);

}  // namespace fxr
