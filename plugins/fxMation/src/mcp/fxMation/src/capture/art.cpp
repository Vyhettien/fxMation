// Original fxMation calculator face & 20 LCD status icons (embedded SIL OFL 1.1 PNGs, see face_data.h).
// Decoded in-memory via Windows WIC — zero CASIO/Microsoft DLL/EXE reads, zero logos/model names.
#include "capture/art.h"

#include <windows.h>
#include <objbase.h>
#include <wincodec.h>

#include <cstring>
#include <iterator>
#include <memory>
#include <mutex>
#include <vector>

#include "capture/face_data.h"
#include "mcp/backend.h"  // fx::Error

namespace fx::capture {

namespace fs = std::filesystem;

namespace {

constexpr int kIconCols[20][2] = {{0, 5},     {8, 13},    {18, 22},   {27, 36},   {40, 52},
                                  {57, 62},   {64, 69},   {71, 76},   {82, 92},   {95, 105},
                                  {110, 115}, {119, 122}, {125, 130}, {132, 138}, {142, 147},
                                  {150, 154}, {157, 161}, {164, 169}, {172, 180}, {184, 191}};

uint16_t le16(const uint8_t* p) { return uint16_t(p[0] | p[1] << 8); }
uint32_t le32(const uint8_t* p) {
    return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}

template <class T>
struct ComPtr {
    T* p = nullptr;
    ~ComPtr() { if (p) p->Release(); }
    T** put() { return &p; }
    T* operator->() const { return p; }
    explicit operator bool() const { return p != nullptr; }
};

RgbImage decode_png_wic(const uint8_t* data, size_t size) {
    const HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool need_uninit = (co == S_OK || co == S_FALSE);
    struct Uninit {
        bool do_it;
        ~Uninit() { if (do_it) CoUninitialize(); }
    } guard{need_uninit};

    ComPtr<IWICImagingFactory> factory;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_IWICImagingFactory, reinterpret_cast<void**>(factory.put()))))
        throw Error("WIC factory creation failed");

    ComPtr<IWICStream> stream;
    if (FAILED(factory->CreateStream(stream.put())) ||
        FAILED(stream->InitializeFromMemory(const_cast<BYTE*>(data), static_cast<DWORD>(size))))
        throw Error("WIC stream initialization failed");

    ComPtr<IWICBitmapDecoder> decoder;
    if (FAILED(factory->CreateDecoderFromStream(stream.p, nullptr, WICDecodeMetadataCacheOnDemand, decoder.put())))
        throw Error("WIC PNG decoder failed");

    ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(decoder->GetFrame(0, frame.put()))) throw Error("WIC GetFrame failed");

    ComPtr<IWICFormatConverter> conv;
    if (FAILED(factory->CreateFormatConverter(conv.put())) ||
        FAILED(conv->Initialize(frame.p, GUID_WICPixelFormat24bppRGB, WICBitmapDitherTypeNone, nullptr, 0.0,
                                WICBitmapPaletteTypeCustom)))
        throw Error("WIC format conversion failed");

    UINT w = 0, h = 0;
    conv->GetSize(&w, &h);
    const UINT stride = w * 3;
    std::vector<uint8_t> buf(size_t(stride) * h);
    if (FAILED(conv->CopyPixels(nullptr, stride, static_cast<UINT>(buf.size()), buf.data())))
        throw Error("WIC CopyPixels failed");

    RgbImage img;
    img.w = int(w);
    img.h = int(h);
    img.px.resize(size_t(w) * h);
    for (size_t i = 0; i < img.px.size(); ++i) {
        img.px[i] = (uint32_t(buf[i * 3]) << 16) | (uint32_t(buf[i * 3 + 1]) << 8) | uint32_t(buf[i * 3 + 2]);
    }
    return img;
}

}  // namespace

std::array<int, 2> icon_columns(int i) {
    if (i < 0 || i >= 20) return {0, -1};
    return {kIconCols[i][0], kIconCols[i][1]};
}

RgbImage dib_to_rgb(const uint8_t* d, size_t n) {
    if (n < 40) throw Error("bitmap too short");
    const uint32_t header = le32(d);
    const int32_t w = int32_t(le32(d + 4)), h_signed = int32_t(le32(d + 8));
    const int bpp = le16(d + 14);
    const uint32_t compression = le32(d + 16), used = le32(d + 32);
    if (header < 40 || header > n) throw Error("bitmap header not supported");
    if (compression != 0) throw Error("compressed bitmap not supported");
    if (bpp != 1 && bpp != 4 && bpp != 8 && bpp != 24 && bpp != 32) throw Error("bitmap depth not supported");
    if (w <= 0 || h_signed == 0 || w > 16384 || h_signed > 16384 || h_signed < -16384)
        throw Error("bitmap size out of range");
    const int h = h_signed < 0 ? -h_signed : h_signed;
    const size_t colours = bpp <= 8 ? (used ? used : 1u << bpp) : used;
    if (colours > 256 && bpp <= 8) throw Error("bitmap colour table too large");
    const size_t table = header, pixels = table + colours * 4, stride = (size_t(w) * bpp + 31) / 32 * 4;
    if (pixels > n || stride * h > n - pixels) throw Error("bitmap data truncated");

    RgbImage img;
    img.w = w;
    img.h = h;
    img.px.resize(size_t(w) * h);
    auto entry = [&](size_t i) -> uint32_t {
        if (i >= colours) throw Error("bitmap pixel outside its colour table");
        const uint8_t* c = d + table + i * 4;
        return uint32_t(c[2]) << 16 | uint32_t(c[1]) << 8 | c[0];
    };
    for (int y = 0; y < h; ++y) {
        const uint8_t* row = d + pixels + stride * size_t(h_signed > 0 ? h - 1 - y : y);
        uint32_t* out = &img.px[size_t(y) * w];
        for (int x = 0; x < w; ++x) {
            switch (bpp) {
                case 1: out[x] = entry((row[x >> 3] >> (7 - (x & 7))) & 1); break;
                case 4: out[x] = entry((row[x >> 1] >> ((x & 1) ? 0 : 4)) & 15); break;
                case 8: out[x] = entry(row[x]); break;
                case 24: out[x] = uint32_t(row[x * 3 + 2]) << 16 | uint32_t(row[x * 3 + 1]) << 8 | row[x * 3]; break;
                default: out[x] = uint32_t(row[x * 4 + 2]) << 16 | uint32_t(row[x * 4 + 1]) << 8 | row[x * 4]; break;
            }
        }
    }
    return img;
}

RgbImage decode_png(const uint8_t* data, size_t size) { return decode_png_wic(data, size); }

EmulatorArt load_art(const fs::path&) {
    EmulatorArt art;
    art.face = decode_png_wic(kFxMationFacePng, sizeof(kFxMationFacePng));
    if (art.face.w != kFaceW || art.face.h != kFaceH) throw Error("embedded face is not 644x1250");
    // The icons are embedded one by one, each cropped to its columns; the renderer wants them as
    // one 192-dot strip per scale.
    static_assert(std::size(kFxMationIcons) == 20, "face_data.h must hold 20 status icons");
    for (int f = 1; f <= 3; ++f) {
        RgbImage& strip = art.icons[size_t(f - 1)];
        strip.w = 192 * f;
        strip.h = 10 * f;
        strip.px.assign(size_t(strip.w) * strip.h, kFxMationIconBg);
        for (int i = 0; i < 20; ++i) {
            const EmbeddedIcon& e = kFxMationIcons[i];
            if (e.first != kIconCols[i][0] || e.last != kIconCols[i][1])
                throw Error(std::string("embedded icon ") + e.name + " does not match its LCD columns");
            const RgbImage icon = decode_png_wic(e.png[f - 1], e.size[f - 1]);
            if (icon.w != (e.last - e.first + 1) * f || icon.h != strip.h)
                throw Error(std::string("embedded icon ") + e.name + " has the wrong size");
            for (int y = 0; y < icon.h; ++y)
                std::memcpy(&strip.px[size_t(y) * strip.w + size_t(e.first) * f], &icon.px[size_t(y) * icon.w],
                            size_t(icon.w) * sizeof(uint32_t));
        }
    }
    return art;
}

fs::path emulator_folder() { return {}; }

const EmulatorArt* emulator_art(std::string* why) {
    static std::mutex mu;
    static std::unique_ptr<EmulatorArt> art;
    std::lock_guard<std::mutex> lock(mu);
    if (!art) {
        try {
            art = std::make_unique<EmulatorArt>(load_art());
        } catch (const Error& e) {
            if (why) *why = e.what();
            return nullptr;
        }
    }
    if (why) why->clear();
    return art.get();
}

}  // namespace fx::capture
