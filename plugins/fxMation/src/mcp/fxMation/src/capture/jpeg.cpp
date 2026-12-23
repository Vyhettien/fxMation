#include "capture/jpeg.h"

#include <windows.h>
// clang-format off
#include <initguid.h>  // defines the WIC CLSID and format GUIDs here (selectany): no import library
#include <wincodec.h>
// clang-format on

#include <cstdio>
#include <cstring>

#include "mcp/backend.h"

namespace fx::capture {

namespace {

// Owns one COM interface pointer.
template <class T>
struct Com {
    T* p = nullptr;
    Com() = default;
    Com(const Com&) = delete;
    Com& operator=(const Com&) = delete;
    ~Com() {
        if (p) p->Release();
    }
    T* operator->() const { return p; }
    T** put() { return &p; }
};

// COM on the calling thread for as long as it lives. A thread that already has COM (in either
// apartment kind) keeps it: WIC works in both.
struct ComScope {
    bool undo = false;
    ComScope() { undo = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)); }
    ~ComScope() {
        if (undo) CoUninitialize();
    }
};

void check(HRESULT hr, const char* what) {
    if (SUCCEEDED(hr)) return;
    char buf[128];
    std::snprintf(buf, sizeof buf, "jpeg: %s failed (HRESULT 0x%08lX)", what, static_cast<unsigned long>(hr));
    throw Error(buf);
}

void make_factory(Com<IWICImagingFactory>& f) {
    check(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(f.put())),
          "starting the Windows Imaging Component");
}

}  // namespace

std::vector<uint8_t> rgb_to_jpeg(const std::vector<uint8_t>& rgb, int w, int h, int quality) {
    if (w <= 0 || h <= 0 || w > 65535 || h > 65535 || rgb.size() != size_t(w) * h * 3)
        throw Error("jpeg: bad image size");
    ComScope com;
    Com<IWICImagingFactory> factory;
    make_factory(factory);
    Com<IStream> stream;
    check(CreateStreamOnHGlobal(nullptr, TRUE, stream.put()), "creating a memory stream");
    Com<IWICBitmapEncoder> encoder;
    check(factory->CreateEncoder(GUID_ContainerFormatJpeg, nullptr, encoder.put()), "creating the JPEG encoder");
    check(encoder->Initialize(stream.p, WICBitmapEncoderNoCache), "starting the JPEG encoder");
    Com<IWICBitmapFrameEncode> frame;
    Com<IPropertyBag2> options;
    check(encoder->CreateNewFrame(frame.put(), options.put()), "creating the JPEG frame");

    PROPBAG2 names[2] = {};
    names[0].pstrName = const_cast<LPOLESTR>(L"ImageQuality");
    names[1].pstrName = const_cast<LPOLESTR>(L"JpegYCrCbSubsampling");
    VARIANT values[2];
    std::memset(values, 0, sizeof values);
    values[0].vt = VT_R4;
    values[0].fltVal = float(quality < 1 ? 1 : quality > 100 ? 100 : quality) / 100.0f;
    values[1].vt = VT_UI1;
    values[1].bVal = WICJpegYCrCbSubsampling444;
    check(options->Write(2, names, values), "setting the JPEG quality");
    check(frame->Initialize(options.p), "starting the JPEG frame");
    check(frame->SetSize(UINT(w), UINT(h)), "setting the JPEG size");
    WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
    check(frame->SetPixelFormat(&format), "setting the pixel format");
    if (!IsEqualGUID(format, GUID_WICPixelFormat24bppBGR)) throw Error("jpeg: the encoder does not take 24-bit pixels");

    std::vector<uint8_t> bgr(rgb.size());
    for (size_t i = 0; i < rgb.size(); i += 3) {
        bgr[i] = rgb[i + 2];
        bgr[i + 1] = rgb[i + 1];
        bgr[i + 2] = rgb[i];
    }
    check(frame->WritePixels(UINT(h), UINT(w) * 3, UINT(bgr.size()), bgr.data()), "writing the pixels");
    check(frame->Commit(), "finishing the JPEG frame");
    check(encoder->Commit(), "finishing the JPEG file");

    STATSTG stat{};
    check(stream->Stat(&stat, STATFLAG_NONAME), "reading the JPEG size");
    HGLOBAL mem = nullptr;
    check(GetHGlobalFromStream(stream.p, &mem), "reading the JPEG data");
    const size_t size = size_t(stat.cbSize.QuadPart);  // the memory block may be larger than the file
    const void* data = GlobalLock(mem);
    if (!data) throw Error("jpeg: cannot read the encoded data");
    std::vector<uint8_t> out(static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + size);
    GlobalUnlock(mem);
    return out;
}

std::vector<uint8_t> rgb_to_png(const std::vector<uint8_t>& rgb, int w, int h) {
    if (w <= 0 || h <= 0 || w > 65535 || h > 65535 || rgb.size() != size_t(w) * h * 3)
        throw Error("png: bad image size");
    ComScope com;
    Com<IWICImagingFactory> factory;
    make_factory(factory);
    Com<IStream> stream;
    check(CreateStreamOnHGlobal(nullptr, TRUE, stream.put()), "creating a memory stream");
    Com<IWICBitmapEncoder> encoder;
    check(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, encoder.put()), "creating the PNG encoder");
    check(encoder->Initialize(stream.p, WICBitmapEncoderNoCache), "starting the PNG encoder");
    Com<IWICBitmapFrameEncode> frame;
    check(encoder->CreateNewFrame(frame.put(), nullptr), "creating the PNG frame");
    check(frame->Initialize(nullptr), "starting the PNG frame");
    check(frame->SetSize(UINT(w), UINT(h)), "setting the PNG size");
    WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
    check(frame->SetPixelFormat(&format), "setting the pixel format");
    if (!IsEqualGUID(format, GUID_WICPixelFormat24bppBGR)) throw Error("png: the encoder does not take 24-bit pixels");

    std::vector<uint8_t> bgr(rgb.size());
    for (size_t i = 0; i < rgb.size(); i += 3) {
        bgr[i] = rgb[i + 2];
        bgr[i + 1] = rgb[i + 1];
        bgr[i + 2] = rgb[i];
    }
    check(frame->WritePixels(UINT(h), UINT(w) * 3, UINT(bgr.size()), bgr.data()), "writing the pixels");
    check(frame->Commit(), "finishing the PNG frame");
    check(encoder->Commit(), "finishing the PNG file");

    STATSTG stat{};
    check(stream->Stat(&stat, STATFLAG_NONAME), "reading the PNG size");
    HGLOBAL mem = nullptr;
    check(GetHGlobalFromStream(stream.p, &mem), "reading the PNG data");
    const size_t size = size_t(stat.cbSize.QuadPart);
    const void* data = GlobalLock(mem);
    if (!data) throw Error("png: cannot read the encoded data");
    std::vector<uint8_t> out(static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + size);
    GlobalUnlock(mem);
    return out;
}

RgbPixels decode_image(const std::vector<uint8_t>& file) {
    if (file.empty()) throw Error("decode: empty file");
    ComScope com;
    Com<IWICImagingFactory> factory;
    make_factory(factory);
    Com<IStream> stream;
    check(CreateStreamOnHGlobal(nullptr, TRUE, stream.put()), "creating a memory stream");
    ULONG put = 0;
    check(stream->Write(file.data(), ULONG(file.size()), &put), "copying the file");
    LARGE_INTEGER zero{};
    check(stream->Seek(zero, STREAM_SEEK_SET, nullptr), "rewinding the stream");
    Com<IWICBitmapDecoder> decoder;
    check(factory->CreateDecoderFromStream(stream.p, nullptr, WICDecodeMetadataCacheOnDemand, decoder.put()),
          "reading the image");
    Com<IWICBitmapFrameDecode> frame;
    check(decoder->GetFrame(0, frame.put()), "reading the first frame");
    Com<IWICFormatConverter> converter;
    check(factory->CreateFormatConverter(converter.put()), "creating a converter");
    check(converter->Initialize(frame.p, GUID_WICPixelFormat24bppBGR, WICBitmapDitherTypeNone, nullptr, 0.0,
                                WICBitmapPaletteTypeCustom),
          "converting to 24-bit pixels");
    UINT w = 0, h = 0;
    check(converter->GetSize(&w, &h), "reading the image size");
    RgbPixels out;
    out.w = int(w);
    out.h = int(h);
    out.rgb.resize(size_t(w) * h * 3);
    check(converter->CopyPixels(nullptr, w * 3, UINT(out.rgb.size()), out.rgb.data()), "copying the pixels");
    for (size_t i = 0; i < out.rgb.size(); i += 3) std::swap(out.rgb[i], out.rgb[i + 2]);  // BGR -> RGB
    return out;
}

}  // namespace fx::capture
