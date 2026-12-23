// Recording of the calculator screen: a background thread polls the VRAM through its own read-only
// reader (never the proxy pipe), keeps every changed frame plus key events, and on stop renders the
// timeline to GIF, MP4 and/or the key log picture (JPEG). Also the output-path rules shared by
// fx_snapshot, fx_record and the CLI.
#pragma once
#include <atomic>
#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "capture/render.h"
#include "mcp/backend.h"

namespace fx::capture {

struct KeyEvent {
    double t;  // seconds since the recording started
    std::string label;
};

// RAM byte with the calculator's mode (observed: the MENU number - 1), read with every frame for the
// captions of the mode keys.
constexpr uint32_t kModeAddr = 0xD161;
constexpr uint8_t kModeComplex = 1, kModeBaseN = 2;
// The byte at kModeAddr, or 0 (Calculate: plain captions) if it cannot be read. It only colours
// captions, so a failed read must not cost the frame or be reported as an unreadable screen.
uint8_t read_mode(Backend& reader);

struct VramFrame {
    double t;
    std::vector<uint8_t> vram;  // 2048 bytes from 0xF800
    uint8_t mode = 0;           // byte at kModeAddr
};

struct Timeline {
    std::vector<VramFrame> frames;  // only frames that differ from the previous one
    std::vector<KeyEvent> keys;
    std::vector<double> results;  // when an fx_press call ended: the screen then (or the one it turned
                                  // into before the next key) is a result the caller looked at
    double end = 0;  // when capturing stopped
};

struct OutputOptions {
    RenderOptions render;         // device: render.art is required, scale and icons are not used
    bool device = false;          // whole calculator (DeviceRenderer) instead of the LCD alone
    bool gif = true, mp4 = false;
    bool jpg = false;             // key log picture (keylog.h), also without gif and mp4
    std::string title;            // UTF-8 problem statement heading the key log picture; may be empty
    std::string title_label;      // its label in the picture ("Đề bài" / "Problem"); empty = none
    int fps = 30;                 // MP4 frame rate
    int key_hold_ms = 350;        // playback shows each key's screens this long in total; 0 = real time
    int result_hold_ms = 1500;    // playback keeps a result screen visible this long; 0 = like key_hold
    std::filesystem::path base;   // output path without extension
};

struct OutputResult {
    std::vector<std::filesystem::path> files;  // written files
    std::vector<std::string> errors;           // per-format failures
    std::vector<std::string> notes;            // e.g. saved under another name
    int images = 0;                            // distinct images, whichever formats are written
    double seconds = 0;
    int keys = 0;
    double video_seconds = 0;  // playback length of the longer file
};

// Renders a timeline to GIF, MP4 and the key log picture (JPEG), as requested. If a file with the
// requested name appeared since the recording started, the files are saved under the next free "-N"
// name instead (reported in notes).
// Timing, so that a video has no idle time: the screens from one key to the next play for key_hold_ms
// in total (changes in real time, at least 20 ms each, the last screen before the next key filling up
// the rest, but at least half of key_hold_ms; changes after that time, such as a blinking cursor while
// the caller thinks, are dropped).
// Where an fx_press call ended (a result mark), the last screen before the next key plays at least
// result_hold_ms; in a timeline without result marks (fxMation-capture), so does a screen that stayed at
// least result_hold_ms. Waits are never kept, nor the time from the last change to the end; the GIF
// holds its last image >= 2 s. key_hold_ms 0 plays everything in real time (only results are held,
// and the end is cut to max(result_hold, 1 s)). In the device view the newest key is drawn lit for its
// first min(kKeyLitSeconds, 3/4 of key_hold) of playback.
// Captions: see key_captions(). The key log picture (jpg) is the same for both views: LCD screens.
constexpr double kKeyLitSeconds = 0.25;
OutputResult write_outputs(const Timeline& tl, const OutputOptions& o);

// What each key of a timeline did, for the captions, from the screen just before it: with SHIFT or
// ALPHA active (the S or A icon lit) the key's yellow or red function, else in Base-N or complex mode
// (the frame's mode byte) the key's function of that mode; each only where the strip has a cap for
// it, otherwise the plain key. merges: it combines with the SHIFT or ALPHA key just before it, whose
// caption it replaces. Only the icons and the mode byte count: a key that answers a prompt or menu
// (after STO, in SETUP) shows as its plain or mode cap.
struct KeyCaption {
    Caption caption;
    bool merges = false;
};
std::vector<KeyCaption> key_captions(const Timeline& tl, const KeyStrip& strip);
// The captions after the first n of them, combined keys merged; at most `keep`, the newest.
std::vector<Caption> captions_after(const std::vector<KeyCaption>& keys, size_t n, size_t keep = size_t(-1));

struct StartOptions {
    OutputOptions out;
    int max_seconds = 600;     // capturing stops by itself after this
    bool detect_keys = false;  // read key events from emulator memory (CLI); else note_key() supplies them
    int poll_ms = 20;
};

class Recorder {
public:
    // Makes the reader the capture thread uses (only read_memory is called on it).
    using ReaderFactory = std::function<std::unique_ptr<Backend>()>;
    explicit Recorder(ReaderFactory make_reader) : make_reader_(std::move(make_reader)) {}
    ~Recorder();  // saves a recording that was never stopped

    // Throws fx::Error if a recording is in progress or the screen cannot be read.
    void start(const StartOptions& o);
    // Stops capturing and writes the files. Throws fx::Error if nothing is being recorded.
    OutputResult stop();
    // Adds a key caption at the current time; ignored when not capturing.
    void note_key(const std::string& label);
    // Marks the current screen as a result (an fx_press call ended): playback holds it at least
    // result_hold_ms before the next key. Ignored when not capturing.
    void mark_result();
    // Adds a screen and the mode byte read by the caller (e.g. right after a key) so quick changes
    // between two polls are not lost; ignored when not capturing or unchanged.
    void add_frame(std::vector<uint8_t> vram, uint8_t mode);
    bool capturing();

    struct Info {
        bool active = false;      // started and not yet stopped (saved)
        bool capturing = false;   // still taking frames (false after the time limit)
        double seconds = 0;
        int frames = 0, keys = 0;
        std::string base, note;
    };
    Info info();

private:
    void run(std::unique_ptr<Backend> reader);
    double now() const;

    ReaderFactory make_reader_;
    std::mutex mu_;
    std::thread thread_;
    std::atomic<bool> stop_{false};
    std::atomic<uint64_t> added_{0};  // add_frame() calls, so a stale poll cannot hide their frame
    bool capturing_ = false;
    StartOptions opts_;
    Timeline tl_;
    std::string note_;
    std::chrono::steady_clock::time_point t0_;
};

// Key label without brackets for a KI/KO pair ("KI 0x.. KO 0x.." if unknown).
std::string key_label(uint8_t ki, uint8_t ko);

// The last fallback of captures_dir(), pure so it can be tested: <exe_dir>\..\captures when exe_dir is
// named "build" (case-insensitive), else <documents>\fxMation\captures. One folder for every process.
std::filesystem::path default_captures_dir(const std::filesystem::path& exe_dir,
                                           const std::filesystem::path& documents);

// Output folder: %FX_CAPTURES% if set; else the folder set_configured_captures_dir() gave (the
// "captures_dir" of config\fx-settings.json); else default_captures_dir() (<repo>\captures when the
// exe is in <repo>\build, else <Documents>\fxMation\captures). Created on first use.
std::filesystem::path captures_dir();

// Called once at startup, before any recording thread: dir empty = not configured.
void set_configured_captures_dir(const std::filesystem::path& dir);
// Runtime workspace override (e.g. dashboard switching to an external folder): takes precedence over FX_CAPTURES.
void set_override_captures_dir(const std::filesystem::path& dir);

// Path without extension for new output files. user_path empty: <captures>\<prefix>-YYYYMMDD-HHMMSS[-n]
// so that no "<base><ext>" exists yet. Otherwise user_path (UTF-8; relative = inside the captures
// folder); a trailing extension from exts is dropped, any other extension is an error, and an existing
// "<base><ext>" is an error (files are never overwritten). Creates the parent folder.
std::filesystem::path output_base(const std::string& user_path, const std::string& prefix,
                                  const std::vector<std::string>& exts);

// Writes a new file; throws fx::Error if it already exists or cannot be written.
void write_new_file(const std::filesystem::path& p, const std::vector<uint8_t>& data);

// UTF-8 form of a path, for JSON and console output.
std::string utf8(const std::filesystem::path& p);

}  // namespace fx::capture
