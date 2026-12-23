#include "capture/recorder.h"

#include <windows.h>
#include <initguid.h>  // defines FOLDERID_Documents here, so no uuid library is needed
#include <knownfolders.h>
#include <shlobj.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <cwctype>

#include "capture/gif.h"
#include "capture/jpeg.h"
#include "capture/keylog.h"
#include "capture/mp4.h"
#include "common/keys.h"
#include "common/lcd.h"

namespace fx::capture {

namespace fs = std::filesystem;

namespace {

constexpr uint32_t kMailbox = 0x48E00;  // 0x48E01/02 = KI/KO of the last key the firmware received
constexpr size_t kMaxFrames = 60000;    // ~120 MB of VRAM copies: stop capturing beyond this
constexpr size_t kMaxCaptionKeys = 32;  // the caption strip shows at most the newest few anyway
constexpr int kFinalHoldCs = 200;       // the last GIF frame stays at least 2 s before the loop
constexpr double kMp4TailSeconds = 1.0;
// Key log picture: caps of the scale-3 recordings (font scale 2) and screens at 2 px per dot, so the
// screen's characters and the caps' lettering are about the same size.
constexpr int kKeylogFontScale = 2, kKeylogDotScale = 2;

long long centis(double t) { return std::llround(t * 100.0); }

std::string lower(std::string s) {
    for (auto& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

fs::path with_ext(const fs::path& base, const std::string& ext) {
    fs::path p = base;
    p += ext;
    return p;
}

}  // namespace

uint8_t read_mode(Backend& reader) {
    try {
        const std::vector<uint8_t> b = reader.read_memory(kModeAddr, 1);
        return b.empty() ? 0 : b[0];
    } catch (const Error&) {
        return 0;
    }
}

std::string utf8(const fs::path& p) {
    const std::u8string s = p.u8string();
    return std::string(s.begin(), s.end());
}

std::vector<KeyCaption> key_captions(const Timeline& tl, const KeyStrip& strip) {
    std::vector<KeyCaption> out;
    for (size_t i = 0; i < tl.keys.size(); ++i) {
        const std::string& label = tl.keys[i].label;
        KeyCaption kc{Caption(label)};
        // The newest screen from before the key (a frame read in the same poll may show its effect).
        const auto f = std::lower_bound(tl.frames.begin(), tl.frames.end(), tl.keys[i].t,
                                        [](const VramFrame& x, double t) { return x.t < t; });
        const bool modifier = label == "SHIFT" || label == "ALPHA";
        if (f != tl.frames.begin() && !modifier && (f - 1)->vram.size() == kVramSize) {
            const Lcd lcd = decode_vram((f - 1)->vram.data());
            const uint8_t mode = (f - 1)->mode;
            const bool shift = lcd.icons[0], alpha = lcd.icons[1];  // the S and A icons
            std::vector<KeyLayer> layers;  // the first one the key has a cap for
            if (shift && mode == kModeComplex) layers.push_back(KeyLayer::kComplexShift);
            if (shift) layers.push_back(KeyLayer::kShift);
            if (alpha) layers.push_back(KeyLayer::kAlpha);
            if (!shift && !alpha && mode == kModeBaseN) layers.push_back(KeyLayer::kBaseN);
            if (!shift && !alpha && mode == kModeComplex) layers.push_back(KeyLayer::kComplex);
            for (KeyLayer l : layers)
                if (strip.has({label, l})) {
                    kc.caption.layer = l;
                    break;
                }
        }
        const std::string before = i > 0 ? tl.keys[i - 1].label : "";
        const KeyLayer l = kc.caption.layer;
        kc.merges = ((l == KeyLayer::kShift || l == KeyLayer::kComplexShift) && before == "SHIFT") ||
                    (l == KeyLayer::kAlpha && before == "ALPHA");
        out.push_back(std::move(kc));
    }
    return out;
}

std::vector<Caption> captions_after(const std::vector<KeyCaption>& keys, size_t n, size_t keep) {
    n = std::min(n, keys.size());
    // A merge only replaces the caption of the SHIFT or ALPHA just before it, so every two keys leave
    // at least one caption: the newest `keep` come from the last 2 * keep + 1 keys.
    const size_t first = keep < n / 2 ? n - 2 * keep - 1 : 0;
    std::vector<Caption> out;
    for (size_t i = first; i < n; ++i) {
        if (keys[i].merges && !out.empty()) out.pop_back();
        out.push_back(keys[i].caption);
    }
    if (out.size() > keep) out.erase(out.begin(), out.end() - std::ptrdiff_t(keep));
    return out;
}

std::string key_label(uint8_t ki, uint8_t ko) {
    for (const auto& k : all_keys())
        if (k.ki == ki && k.ko == ko) {
            std::string n = k.name;
            if (n.size() >= 2 && n.front() == '[' && n.back() == ']') n = n.substr(1, n.size() - 2);
            return n;
        }
    char buf[32];
    std::snprintf(buf, sizeof(buf), "KI 0x%02X KO 0x%02X", ki, ko);
    return buf;
}

namespace {
std::mutex& captures_dir_mutex() {
    static std::mutex m;
    return m;
}
fs::path& configured_captures_dir() {
    static fs::path dir;
    return dir;
}
fs::path& override_captures_dir() {
    static fs::path dir;
    return dir;
}
}  // namespace

void set_configured_captures_dir(const fs::path& dir) {
    std::lock_guard<std::mutex> lock(captures_dir_mutex());
    configured_captures_dir() = dir;
}

void set_override_captures_dir(const fs::path& dir) {
    std::lock_guard<std::mutex> lock(captures_dir_mutex());
    override_captures_dir() = dir;
}

fs::path default_captures_dir(const fs::path& exe_dir, const fs::path& documents) {
    std::wstring name = exe_dir.filename().wstring();
    for (auto& c : name) c = wchar_t(std::towlower(c));
    if (name == L"build") return exe_dir.parent_path() / L"captures";
    return documents / L"fxMation" / L"captures";
}

namespace {
// The user's Documents folder; %USERPROFILE%\Documents when the shell cannot tell.
fs::path documents_dir() {
    PWSTR known = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &known)) && known) {
        const fs::path p(known);
        CoTaskMemFree(known);
        return p;
    }
    if (known) CoTaskMemFree(known);
    wchar_t buf[MAX_PATH];
    const DWORD n = GetEnvironmentVariableW(L"USERPROFILE", buf, MAX_PATH);
    if (n > 0 && n < MAX_PATH) return fs::path(std::wstring(buf, n)) / L"Documents";
    return fs::absolute(L"Documents");
}
}  // namespace

fs::path captures_dir() {
    fs::path over, cfg;
    {
        std::lock_guard<std::mutex> lock(captures_dir_mutex());
        over = override_captures_dir();
        cfg = configured_captures_dir();
    }
    if (!over.empty()) return fs::absolute(over);
    wchar_t buf[32768];
    const DWORD n = GetEnvironmentVariableW(L"FX_CAPTURES", buf, 32768);
    if (n > 0 && n < 32768) return fs::absolute(fs::path(std::wstring(buf, n)));
    if (!cfg.empty()) return fs::absolute(cfg);
    fs::path exe_dir;
    wchar_t exe[MAX_PATH];
    const DWORD len = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (len > 0 && len < MAX_PATH) exe_dir = fs::path(std::wstring(exe, len)).parent_path();
    return default_captures_dir(exe_dir, documents_dir());
}

fs::path output_base(const std::string& user_path, const std::string& prefix, const std::vector<std::string>& exts) {
    std::error_code ec;
    auto clash = [&](const fs::path& base) -> std::string {
        for (const auto& e : exts)
            if (fs::exists(with_ext(base, e), ec)) return utf8(with_ext(base, e));
        return {};
    };
    fs::path base;
    if (user_path.empty()) {
        const fs::path dir = captures_dir();
        const std::time_t now = std::time(nullptr);
        std::tm tm{};
        localtime_s(&tm, &now);
        char stamp[32];
        std::strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", &tm);
        base = dir / (prefix + "-" + stamp);
        for (int i = 2; !clash(base).empty(); ++i) base = dir / (prefix + "-" + stamp + "-" + std::to_string(i));
    } else {
        if (user_path.find('\0') != std::string::npos) throw Error("path contains a NUL character");
        fs::path p(std::u8string(user_path.begin(), user_path.end()));
        if (p.filename().empty()) throw Error("path must name a file, not a folder");
        if (p.is_relative()) p = captures_dir() / p;
        const std::string ext = lower(utf8(p.extension()));
        if (!ext.empty()) {
            if (std::find(exts.begin(), exts.end(), ext) == exts.end()) {
                std::string allowed;
                for (const auto& e : exts) allowed += (allowed.empty() ? "" : " or ") + e;
                throw Error("path must end in " + allowed + " (or have no extension)");
            }
            p.replace_extension();
        }
        base = fs::absolute(p);
        if (const std::string c = clash(base); !c.empty())
            throw Error(c + " already exists; files are never overwritten, pick another path");
    }
    fs::create_directories(base.parent_path(), ec);
    if (ec) throw Error("cannot create folder " + utf8(base.parent_path()) + ": " + ec.message());
    return base;
}

void write_new_file(const fs::path& p, const std::vector<uint8_t>& data) {
    HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        const DWORD err = GetLastError();
        if (err == ERROR_FILE_EXISTS) throw Error(utf8(p) + " already exists; files are never overwritten");
        throw Error("cannot create " + utf8(p) + " (error " + std::to_string(err) + ")");
    }
    DWORD put = 0;
    const bool ok = WriteFile(h, data.data(), DWORD(data.size()), &put, nullptr) && put == data.size();
    CloseHandle(h);
    if (!ok) throw Error("cannot write " + utf8(p));
}

// base, or base-2, base-3 ... if a file for one of the extensions exists (created meanwhile by another
// recorder, for example). Recreates the folder in case it was deleted during the recording.
static fs::path free_base(const fs::path& base, const std::vector<std::string>& exts) {
    std::error_code ec;
    fs::create_directories(base.parent_path(), ec);
    auto taken = [&](const fs::path& b) {
        for (const auto& e : exts)
            if (fs::exists(with_ext(b, e), ec)) return true;
        return false;
    };
    fs::path b = base;
    for (int i = 2; taken(b); ++i) b = base.parent_path() / (base.filename().wstring() + L"-" + std::to_wstring(i));
    return b;
}

OutputResult write_outputs(const Timeline& tl, const OutputOptions& o_in) {
    OutputResult res;
    OutputOptions o = o_in;
    o.fps = std::clamp(o.fps, 1, 60);
    {
        std::vector<std::string> exts;
        if (o.gif) exts.push_back(".gif");
        if (o.mp4) exts.push_back(".mp4");
        if (o.jpg) exts.push_back(".png");
        o.base = free_base(o.base, exts);
        if (o.base != o_in.base)
            res.notes.push_back(utf8(o_in.base) + " was taken by now; saved as " + utf8(o.base) + " instead");
    }
    res.seconds = tl.end;
    res.keys = int(tl.keys.size());
    if (tl.frames.empty()) {
        res.errors.push_back("no screen frames were captured");
        return res;
    }
    if (o.jpg) {
        try {
            const KeyStrip strip(kKeylogFontScale, o.render.art);
            RenderOptions lcd;
            lcd.scale = kKeylogDotScale;
            lcd.icons = o.render.icons;
            lcd.art = o.render.art;
            const std::vector<KeylogStep> steps = keylog_steps(tl, key_captions(tl, strip), o.result_hold_ms / 1000.0);
            const RgbPixels pic = render_keylog(tl, steps, strip, lcd, o.title, o.title_label);
            const fs::path p = with_ext(o.base, ".png");
            write_new_file(p, rgb_to_png(pic.rgb, pic.w, pic.h));
            res.files.push_back(p);
        } catch (const std::exception& e) {  // also bad_alloc for a huge picture: the videos still follow
            res.errors.push_back(std::string("png: ") + e.what());
        }
    }
    if (!o.gif && !o.mp4) {  // only the key log: count the screens as the videos would (changed ones)
        const std::vector<uint8_t>* prev = nullptr;
        for (const VramFrame& f : tl.frames) {
            if (!prev || f.vram != *prev) ++res.images;
            prev = &f.vram;
        }
        return res;
    }
    RenderOptions ro = o.render;
    std::unique_ptr<DeviceRenderer> device;  // whole calculator
    std::unique_ptr<KeyStrip> key_strip;     // the LCD view's key captions
    if (o.device) {
        if (!ro.art) {
            res.errors.push_back("the whole-calculator view needs the built-in calculator face, which could not be loaded");
            return res;
        }
        device = std::make_unique<DeviceRenderer>(*ro.art);
    } else if (ro.captions) {
        key_strip = std::make_unique<KeyStrip>(font_scale(std::clamp(ro.scale, 1, 8)), ro.art);
        ro.key_strip = key_strip.get();
    }
    const std::vector<uint32_t>& pal = device ? device->palette() : palette();
    std::vector<KeyCaption> captions;  // what each key did, for its caption
    if (const KeyStrip* strip = device ? &device->strip() : key_strip.get()) captions = key_captions(tl, *strip);
    else
        for (const KeyEvent& k : tl.keys) captions.push_back({Caption(k.label)});
    const int w = device ? device->width() : frame_width(ro), h = device ? device->height(ro.captions) : frame_height(ro);
    const int mw = w + (w & 1), mh = h + (h & 1);  // yuv420p needs even sizes

    std::unique_ptr<GifWriter> gif;
    if (o.gif) gif = std::make_unique<GifWriter>(w, h, pal);
    std::unique_ptr<Mp4Writer> mp4;
    const fs::path mp4_path = with_ext(o.base, ".mp4");
    if (o.mp4) {
        const fs::path ff = find_ffmpeg();
        if (ff.empty()) res.errors.push_back("mp4: ffmpeg not found (set FX_FFMPEG or put ffmpeg.exe on PATH)");
        else {
            try { mp4 = std::make_unique<Mp4Writer>(ff, mp4_path, mw, mh, o.fps); }
            catch (const Error& e) { res.errors.push_back(e.what()); }
        }
    }
    long long tick = 0;  // next MP4 frame index
    auto mp4_until = [&](double t, const Image& img) {
        if (!mp4) return;
        std::vector<uint8_t> rgb;
        try {
            while (double(tick) / o.fps < t) {
                if (rgb.empty()) rgb = image_to_rgb(img, mw, mh, pal);
                mp4->write(rgb);
                ++tick;
            }
        } catch (const Error& e) {
            res.errors.push_back(e.what());
            mp4.reset();
        }
    };

    // Every moment the picture can change: a new VRAM frame or a new key caption.
    const double t_first = tl.frames.front().t;
    std::vector<double> times;
    for (const auto& f : tl.frames) times.push_back(f.t);
    for (const auto& k : tl.keys) times.push_back(std::max(k.t, t_first));
    std::sort(times.begin(), times.end());
    times.erase(std::unique(times.begin(), times.end()), times.end());

    // Each image is emitted once the next one is known, with its playback duration d (seconds).
    // vt is the playback clock; seg_v the playback time already spent since the last key.
    constexpr double kMinFrame = 0.02;  // GIF delays below 2 cs are shown as 10 cs by browsers
    const double hold = std::max(0, o.key_hold_ms) / 1000.0;
    const double result_hold = std::max(0, o.result_hold_ms) / 1000.0;
    const bool cut = hold > 0;  // no idle time; key_hold_ms 0 = real time
    const double lit_time = cut ? std::min(kKeyLitSeconds, 0.75 * hold) : kKeyLitSeconds;
    // True if an fx_press call ended after the n-th key and at or before t: the screen still shown at
    // t is the result of that call.
    auto result_in = [&](size_t n_keys, double t) {
        const double from = n_keys ? tl.keys[n_keys - 1].t : -1.0;
        return std::any_of(tl.results.begin(), tl.results.end(), [&](double r) { return r > from && r <= t; });
    };
    // fxMation-capture records keys from any client and has no result marks: there a screen that stayed
    // at least result_hold before the next key (or the end) was read by someone, so it is a result too.
    const bool marks = !tl.results.empty();
    auto looked_at = [&](double from, double to) { return !marks && result_hold > 0 && to - from >= result_hold; };
    double vt = 0, seg_v = 0;
    long long gif_cs = 0;  // GIF length so far
    std::vector<uint8_t> last_px;
    auto emit = [&](const Image& img, double d, int min_cs) {
        // Counted here, not by the GIF writer, so that an MP4-only recording reports them too.
        if (img.px != last_px) {
            last_px = img.px;
            ++res.images;
        }
        const long long cs = std::max<long long>({centis(vt + d) - centis(vt), 2, min_cs});
        gif_cs += cs;
        if (gif) gif->add_frame(img.px, int(cs));
        mp4_until(vt + d, img);
        vt += d;
    };
    // Frame f with the captions of the first k keys; in the device view, key k (the newest) lit or not.
    auto render = [&](size_t f, size_t k, bool lit) {
        const std::vector<Caption> caption = captions_after(captions, k, kMaxCaptionKeys);
        if (!device) return render_frame(tl.frames[f].vram.data(), ro, caption);
        return device->render(tl.frames[f].vram.data(), ro.captions, caption, lit && k ? tl.keys[k - 1].label : "");
    };

    Image pend;
    double pend_t = 0;
    size_t pend_k = 0, pend_f = 0;
    bool have = false;
    // Shows the pending image for d seconds. In the device view its key is lit only while the playback
    // time since the key (seg_v at its start) is below lit_time: the rest is shown unlit. The last
    // image (min_cs > 0) is held longer than d in the GIF, so it always ends unlit.
    auto emit_pending = [&](double d, int min_cs) {
        if (device && pend_k > 0) {
            const double lit = lit_time - seg_v;
            if (lit < kMinFrame) {
                emit(render(pend_f, pend_k, false), d, min_cs);
                return;
            }
            if (d - lit >= kMinFrame || min_cs > 0) {
                emit(pend, lit, 0);
                emit(render(pend_f, pend_k, false), std::max(d - lit, kMinFrame), min_cs);
                return;
            }
        }
        emit(pend, d, min_cs);
    };
    size_t last_f = SIZE_MAX, last_k = SIZE_MAX;
    for (const double t : times) {
        const size_t f = size_t(std::upper_bound(tl.frames.begin(), tl.frames.end(), t,
                                                 [](double v, const VramFrame& x) { return v < x.t; }) -
                                tl.frames.begin()) - 1;
        const size_t k = size_t(std::upper_bound(tl.keys.begin(), tl.keys.end(), t,
                                                 [](double v, const KeyEvent& x) { return v < x.t; }) -
                                tl.keys.begin());
        if (f == last_f && k == last_k) continue;
        last_f = f;
        last_k = k;
        Image img = render(f, k, true);
        if (have && img == pend) continue;
        if (have) {
            const bool new_key = k > pend_k;
            const double real = std::max(t - pend_t, kMinFrame);
            double d = real;
            if (!new_key && cut) {
                d = std::min(real, hold - seg_v);  // a change before the next key, within the key's time
            } else if (new_key) {
                // The rest of the key's time, but at least half of it: this is what was on screen
                // when the next key came.
                d = cut ? std::max({hold - seg_v, hold / 2, kMinFrame}) : std::max(real, hold - seg_v);
                if (result_in(pend_k, t) || looked_at(pend_t, t)) d = std::max(d, result_hold);  // a result
            }
            if (new_key || d >= kMinFrame) {  // else the key's time is used up: the change is dropped
                emit_pending(d, 0);
                seg_v = new_key ? 0 : seg_v + d;
            }
        }
        pend = std::move(img);
        pend_t = t;
        pend_k = k;
        pend_f = f;
        have = true;
    }
    // The wait from the last change to stop is cut too: nothing happens in it, and stopping two
    // recorders one after the other would otherwise add the first one's saving time.
    double last_d = cut ? std::max({hold - seg_v, hold / 2, kMinFrame})
                        : std::max(std::min(tl.end - pend_t, std::max(result_hold, 1.0)), kMinFrame);
    if (result_in(pend_k, std::max(tl.end, pend_t)) || looked_at(pend_t, tl.end)) last_d = std::max(last_d, result_hold);
    emit_pending(last_d, kFinalHoldCs);
    mp4_until(vt + kMp4TailSeconds, device && pend_k > 0 ? render(pend_f, pend_k, false) : pend);
    // Length of the longer file written: the GIF holds its last image >= 2 s, the MP4 adds a tail.
    if (gif) {
        try {
            write_new_file(with_ext(o.base, ".gif"), gif->finish());
            res.files.push_back(with_ext(o.base, ".gif"));
            res.video_seconds = std::max(res.video_seconds, double(gif_cs) / 100);
        } catch (const Error& e) {
            res.errors.push_back(std::string("gif: ") + e.what());
        }
    }
    if (mp4) {
        try {
            mp4->finish();
            res.files.push_back(mp4_path);
            res.video_seconds = std::max(res.video_seconds, vt + kMp4TailSeconds);
        } catch (const Error& e) {
            res.errors.push_back(e.what());
        }
    }
    return res;
}

double Recorder::now() const {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0_).count();
}

Recorder::~Recorder() {
    bool running;
    {
        std::lock_guard<std::mutex> lock(mu_);
        running = thread_.joinable();
    }
    if (!running) return;
    try {
        const OutputResult r = stop();
        for (const auto& f : r.files) std::fprintf(stderr, "[fxMation] recording saved: %s\n", utf8(f).c_str());
        for (const auto& e : r.errors) std::fprintf(stderr, "[fxMation] recording: %s\n", e.c_str());
    } catch (const std::exception& e) {
        std::fprintf(stderr, "[fxMation] recording lost: %s\n", e.what());
    }
}

void Recorder::start(const StartOptions& o) {
    std::lock_guard<std::mutex> lock(mu_);
    if (thread_.joinable()) throw Error("a recording is already running; stop it first");
    std::unique_ptr<Backend> reader = make_reader_();
    reader->read_memory(kVramAddr, kVramSize);  // fail now, not silently in the thread
    opts_ = o;
    opts_.max_seconds = std::clamp(o.max_seconds, 1, 3600);
    opts_.poll_ms = std::clamp(o.poll_ms, 5, 1000);
    tl_ = Timeline{};
    note_.clear();
    stop_ = false;
    capturing_ = true;
    t0_ = std::chrono::steady_clock::now();
    thread_ = std::thread([this, r = std::move(reader)]() mutable { run(std::move(r)); });
}

void Recorder::run(std::unique_ptr<Backend> reader) {
    uint8_t last_ki = 0, last_ko = 0;
    bool first = true, unreadable = false;
    auto next = std::chrono::steady_clock::now();
    while (!stop_) {
        const double t = now();
        if (t >= opts_.max_seconds) {
            std::lock_guard<std::mutex> lock(mu_);
            note_ = "time limit of " + std::to_string(opts_.max_seconds) + " s reached; frames after it were not captured";
            break;
        }
        try {
            const uint64_t added_before = added_;
            std::vector<uint8_t> v = reader->read_memory(kVramAddr, kVramSize);
            const uint8_t mode = read_mode(*reader);
            std::vector<uint8_t> m;
            if (opts_.detect_keys) m = reader->read_memory(kMailbox, 3);
            std::lock_guard<std::mutex> lock(mu_);
            // Skip this sample if add_frame() ran meanwhile: its screen is newer than ours.
            if (added_ == added_before &&
                (tl_.frames.empty() || v != tl_.frames.back().vram || mode != tl_.frames.back().mode)) {
                if (tl_.frames.size() >= kMaxFrames) {
                    note_ = "frame limit reached; frames after it were not captured";
                    break;
                }
                tl_.frames.push_back({std::max(t, tl_.frames.empty() ? 0.0 : tl_.frames.back().t), std::move(v), mode});
            }
            // A key the firmware received shows up as a new KI/KO pair at 0x48E01/02 (a key-wait
            // timeout writes 0/0). The same key again within one key wait leaves no trace there.
            if (opts_.detect_keys) {
                if (!first && (m[1] != last_ki || m[2] != last_ko) && (m[1] || m[2]))
                    tl_.keys.push_back({t, key_label(m[1], m[2])});
                last_ki = m[1];
                last_ko = m[2];
            }
            first = false;
            if (unreadable) note_.clear();
            unreadable = false;
        } catch (const Error& e) {
            std::lock_guard<std::mutex> lock(mu_);
            note_ = std::string("screen not readable: ") + e.what();
            unreadable = true;
            next = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
        }
        next += std::chrono::milliseconds(opts_.poll_ms);
        const auto now_tp = std::chrono::steady_clock::now();
        if (next < now_tp) next = now_tp;  // fell behind: do not burst
        std::this_thread::sleep_until(next);
    }
    std::lock_guard<std::mutex> lock(mu_);
    capturing_ = false;
    tl_.end = std::min(now(), double(opts_.max_seconds));
}

OutputResult Recorder::stop() {
    {
        std::lock_guard<std::mutex> lock(mu_);
        if (!thread_.joinable()) throw Error("no recording is running");
    }
    stop_ = true;
    thread_.join();
    Timeline tl;
    OutputOptions out;
    {
        std::lock_guard<std::mutex> lock(mu_);
        tl = std::move(tl_);
        tl_ = Timeline{};
        out = opts_.out;
    }
    return write_outputs(tl, out);
}

void Recorder::note_key(const std::string& label) {
    std::lock_guard<std::mutex> lock(mu_);
    if (capturing_) tl_.keys.push_back({now(), label});
}

void Recorder::mark_result() {
    std::lock_guard<std::mutex> lock(mu_);
    if (capturing_) tl_.results.push_back(now());
}

void Recorder::add_frame(std::vector<uint8_t> vram, uint8_t mode) {
    std::lock_guard<std::mutex> lock(mu_);
    if (!capturing_ || vram.size() != kVramSize) return;
    ++added_;
    if (!tl_.frames.empty() && tl_.frames.back().vram == vram && tl_.frames.back().mode == mode) return;
    if (tl_.frames.size() >= kMaxFrames) return;
    tl_.frames.push_back({std::max(now(), tl_.frames.empty() ? 0.0 : tl_.frames.back().t), std::move(vram), mode});
}

bool Recorder::capturing() {
    std::lock_guard<std::mutex> lock(mu_);
    return capturing_;
}

Recorder::Info Recorder::info() {
    std::lock_guard<std::mutex> lock(mu_);
    Info i;
    i.active = thread_.joinable();
    i.capturing = capturing_;
    if (i.active) {
        i.seconds = capturing_ ? now() : tl_.end;
        i.frames = int(tl_.frames.size());
        i.keys = int(tl_.keys.size());
        i.base = utf8(opts_.out.base);
        i.note = note_;
    }
    return i;
}

}  // namespace fx::capture
