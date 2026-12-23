// fxMation-capture: snapshot (PNG) or recording (GIF/MP4) of the fx-580VN X Emulator screen.
// Reads the emulator's memory only (ReadProcessMemory); it never presses keys and never opens the
// proxy pipe, so it can run next to fxMation-mcp or any other client that drives the calculator.
#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "capture/mp4.h"
#include "capture/recorder.h"
#include "capture/render.h"
#include "common/lcd.h"
#include "mcp/backend_direct.h"
#include "mcp/config.h"

namespace cap = fx::capture;

namespace {

std::atomic<bool> g_interrupted{false};
HANDLE g_done = nullptr;  // set once the files are written (or there is nothing to write)
std::string g_keylog_label;  // over the --title problem in the key log (language.captions)

BOOL WINAPI on_ctrl(DWORD type) {
    g_interrupted = true;
    // On close / logoff / shutdown Windows ends the process as soon as this returns: wait for the
    // main thread to save (Windows allows about 5 s).
    if ((type == CTRL_CLOSE_EVENT || type == CTRL_LOGOFF_EVENT || type == CTRL_SHUTDOWN_EVENT) && g_done)
        WaitForSingleObject(g_done, 4500);
    return TRUE;
}

struct UsageError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// Restores the console code page on every way out of main.
struct Utf8Console {
    UINT old = GetConsoleOutputCP();
    Utf8Console() { SetConsoleOutputCP(CP_UTF8); }
    ~Utf8Console() { if (old) SetConsoleOutputCP(old); }
};

void usage() {
    std::fprintf(stderr,
                 "usage:\n"
                 "  fxMation-capture snapshot [--out FILE.png] [--scale N] [--no-icons]\n"
                 "  fxMation-capture record   [--out FILE] [--formats gif,mp4,png] [--scale N] [--fps N]\n"
                 "                         [--seconds N] [--stop-file FILE] [--key-hold MS] [--title TEXT]\n"
                 "                         [--no-icons] [--no-captions] [--device]\n"
                 "Reads the emulator screen from memory only; never presses keys.\n"
                 "record stops on Ctrl+C, after --seconds (max 3600), or once --stop-file exists.\n"
                 "Closing the console window also saves, but Windows allows only ~5 s: the GIF is written\n"
                 "first, an MP4 may be cut off.\n"
                 "Captions show keys the calculator received (read from memory; the same key twice within\n"
                 "~0.6 s shows once). MP4 needs ffmpeg (FX_FFMPEG, PATH or %%USERPROFILE%%\\tools\\ffmpeg-*).\n"
                 "--key-hold: playback shows each key's screens this long, waits cut (default 350 ms, 0 = real time).\n"
                 "--device: film the whole calculator (face, LCD in place, received keys lit), 644x1302.\n"
                 "png: key log picture: rows of key caps, each with the screen it led to (a new row after\n"
                 "a wait of 1.5 s or more), headed by the problem given as --title (up to 2000 characters,\n"
                 "line breaks kept) under the label of language.captions in config\\fx-settings.json.\n"
                 "The calculator face and status icons are fxMation's own pictures, built into the program.\n"
                 "Default folder: FX_CAPTURES, else captures_dir of config\\fx-settings.json, else\n"
                 "<repo>\\captures next to build\\, else Documents\\fxMation\\captures.\n"
                 "Files are never overwritten.\n");
}

std::string utf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(size_t(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}

// Integer option value in [lo, hi]; exits with usage on anything else.
int int_value(const std::string& name, const std::string& v, int lo, int hi) {
    try {
        size_t used = 0;
        const int x = std::stoi(v, &used);
        if (used == v.size() && x >= lo && x <= hi) return x;
    } catch (...) {
    }
    throw UsageError(name + " must be a whole number from " + std::to_string(lo) + " to " + std::to_string(hi));
}

int snapshot(const std::string& out, const cap::RenderOptions& ro) {
    fx::DirectBackend reader(false);
    const auto vram = reader.read_memory(fx::kVramAddr, fx::kVramSize);
    std::filesystem::path file = cap::output_base(out, "snap", {".png"});
    file += ".png";
    const cap::Image img = cap::render_frame(vram.data(), ro);
    const auto png = cap::image_to_png(img);
    cap::write_new_file(file, png);
    std::printf("saved %s (%dx%d px, %zu bytes)\n", cap::utf8(file).c_str(), img.w, img.h, png.size());
    return 0;
}

int record(const std::string& out, cap::StartOptions so, int seconds, const std::wstring& stop_file) {
    std::vector<std::string> exts;
    if (so.out.gif) exts.push_back(".gif");
    if (so.out.mp4) exts.push_back(".mp4");
    if (so.out.jpg) exts.push_back(".png");
    so.out.base = cap::output_base(out, "fxMation", exts);
    so.max_seconds = seconds;
    so.detect_keys = true;
    so.poll_ms = 5;  // keys can follow each other within ~10 ms; KI/KO must be seen in between
    cap::Recorder rec([] { return std::make_unique<fx::DirectBackend>(false); });
    rec.start(so);
    std::fprintf(stderr, "recording to %s (%s%s%s); Ctrl+C to stop\n", cap::utf8(so.out.base).c_str(),
                 so.out.gif ? "gif " : "", so.out.mp4 ? "mp4 " : "", so.out.jpg ? "png" : "");
    for (;;) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        if (g_interrupted) break;
        if (!stop_file.empty() && GetFileAttributesW(stop_file.c_str()) != INVALID_FILE_ATTRIBUTES) break;
        if (!rec.info().capturing) break;  // time or frame limit
    }
    const std::string note = rec.info().note;
    if (!note.empty()) std::fprintf(stderr, "note: %s\n", note.c_str());
    const cap::OutputResult r = rec.stop();
    for (const auto& n : r.notes) std::fprintf(stderr, "note: %s\n", n.c_str());
    for (const auto& f : r.files)
        std::printf("saved %s (%d screens, %.1f s, %d keys)\n", cap::utf8(f).c_str(), r.images, r.seconds, r.keys);
    for (const auto& e : r.errors) std::fprintf(stderr, "error: %s\n", e.c_str());
    return r.files.empty() || !r.errors.empty() ? 1 : 0;
}

}  // namespace

namespace {

int run(const std::vector<std::string>& args, const std::vector<std::wstring>& wargs) {
    if (args.empty() || args[0] == "--help" || args[0] == "-h") {
        usage();
        return args.empty() ? 2 : 0;
    }
    const std::string cmd = args[0];
    if (cmd != "snapshot" && cmd != "record") { usage(); return 2; }

    std::string out;
    std::wstring stop_file;
    cap::StartOptions so;
    so.out.render.scale = cmd == "snapshot" ? 4 : 3;
    so.out.render.captions = cmd == "record";
    so.out.gif = true;
    so.out.mp4 = cmd == "record" && !cap::find_ffmpeg().empty();
    int seconds = 3600;
    for (size_t i = 1; i < args.size(); ++i) {
        const std::string& a = args[i];
        const bool has_value = i + 1 < args.size();
        if (a == "--no-icons") so.out.render.icons = false;
        else if (a == "--device" && cmd == "record") so.out.device = true;
        else if (a == "--no-captions") so.out.render.captions = false;
        else if (a == "--out" && has_value) out = args[++i];
        else if (a == "--scale" && has_value) so.out.render.scale = int_value(a, args[++i], 1, 8);
        else if (a == "--fps" && has_value) so.out.fps = int_value(a, args[++i], 1, 60);
        else if (a == "--seconds" && has_value) seconds = int_value(a, args[++i], 1, 3600);
        else if (a == "--key-hold" && has_value) so.out.key_hold_ms = int_value(a, args[++i], 0, 5000);
        else if (a == "--stop-file" && has_value) { ++i; stop_file = wargs[i]; }
        else if (a == "--title" && has_value && cmd == "record") {
            so.out.title = args[++i];
            so.out.title_label = g_keylog_label;
            // Counted in characters (UTF-8 lead bytes), the same limit as fx_record's title.
            if (std::count_if(so.out.title.begin(), so.out.title.end(), [](char c) { return (c & 0xC0) != 0x80; }) > 2000)
                throw UsageError("--title takes at most 2000 characters");
        }
        else if (a == "--formats" && has_value) {
            const std::string f = args[++i];
            so.out.gif = f.find("gif") != std::string::npos;
            so.out.mp4 = f.find("mp4") != std::string::npos;
            so.out.jpg = f.find("png") != std::string::npos || f.find("jpg") != std::string::npos;
            std::string rest = f;
            for (const char* known : {"gif", "mp4", "png", "jpg", ","})
                for (size_t p; (p = rest.find(known)) != std::string::npos;) rest.erase(p, std::strlen(known));
            if ((!so.out.gif && !so.out.mp4 && !so.out.jpg) || !rest.empty())
                throw UsageError("--formats takes a comma list of gif, mp4 and png");
        } else { usage(); return 2; }
    }
    if (cmd == "record" && so.out.mp4 && cap::find_ffmpeg().empty()) {
        std::fprintf(stderr, "mp4 needs ffmpeg, which was not found (set FX_FFMPEG or put it on PATH)\n");
        return 1;
    }

    std::string why;
    so.out.render.art = cap::emulator_art(&why);
    if (so.out.device && !so.out.render.art) {
        std::fprintf(stderr, "--device: the built-in calculator face could not be loaded: %s\n", why.c_str());
        return 1;
    }

    timeBeginPeriod(1);
    SetConsoleCtrlHandler(on_ctrl, TRUE);
    int code = 1;
    try {
        code = cmd == "snapshot" ? snapshot(out, so.out.render) : record(out, so, seconds, stop_file);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
    }
    timeEndPeriod(1);
    return code;
}

}  // namespace

int main() {
    Utf8Console console;
    g_done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    int argc = 0;
    LPWSTR* wargv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::vector<std::string> args;
    for (int i = 1; i < argc; ++i) args.push_back(utf8(wargv[i]));
    std::vector<std::wstring> wargs(wargv + std::min(argc, 1), wargv + argc);
    LocalFree(wargv);
    // Same output folder as the MCP server: captures_dir of config\fx-settings.json (FX_CAPTURES wins).
    const fx::Config config = fx::load_config(fx::default_config_path());
    cap::set_configured_captures_dir(config.captures_dir);
    g_keylog_label = fx::keylog_label(config);
    int code = 2;
    try {
        code = run(args, wargs);
    } catch (const UsageError& e) {
        std::fprintf(stderr, "%s\n", e.what());
    }
    if (g_done) SetEvent(g_done);  // lets a waiting close handler return
    return code;
}
