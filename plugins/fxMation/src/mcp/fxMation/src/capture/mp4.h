// MP4 output: raw rgb24 frames piped into ffmpeg (libx264). ffmpeg is an external program; nothing
// is linked in. Its stdout/stderr go to a temporary file (never to our stdout, which may carry JSON-RPC).
#pragma once
#include <windows.h>

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace fx::capture {

// ffmpeg.exe to use (absolute): %FX_FFMPEG%, then ffmpeg.exe in a PATH folder (not the current folder), then
// %USERPROFILE%\tools\ffmpeg-*\bin\ffmpeg.exe or %USERPROFILE%\tools\ffmpeg-*\*\bin\ffmpeg.exe.
// Empty path if none exists.
std::filesystem::path find_ffmpeg();

class Mp4Writer {
public:
    // Starts ffmpeg writing `out` (never overwritten: ffmpeg runs with -n). w and h must be even.
    Mp4Writer(const std::filesystem::path& ffmpeg, const std::filesystem::path& out, int w, int h, int fps);
    ~Mp4Writer();
    Mp4Writer(const Mp4Writer&) = delete;
    Mp4Writer& operator=(const Mp4Writer&) = delete;

    // One frame of w*h*3 bytes. Throws fx::Error if ffmpeg exited or made no progress for 30 s
    // (it is then stopped; its message is included).
    void write(const std::vector<uint8_t>& rgb);
    // Closes the input and waits for ffmpeg. Throws fx::Error with ffmpeg's message if it failed.
    void finish();

private:
    std::string log_tail();
    void close_input();
    [[noreturn]] void abort_with(const std::string& what);

    int w_, h_;
    HANDLE in_ = nullptr;    // write end of ffmpeg's stdin
    HANDLE proc_ = nullptr;
    HANDLE log_ = nullptr;   // temp file with ffmpeg's stdout + stderr (deleted on close)
    bool done_ = false;
    bool nonblocking_ = false;  // in_ is PIPE_NOWAIT
};

}  // namespace fx::capture
