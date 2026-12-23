# AGENTS.md — plugins/fxMation

Detailed engineering guide for the public, open-source `fxMation` plugin (100% C++20 core, direct Win32 mode, zero proprietary assets).

## 1. Architecture & How It Works

`fxMation` automates and records a legally installed **fx-580VN X Emulator** on Windows without modifying the Emulator's install folder:

- **Control & Readout (`backend_direct`):** Connects to the Emulator window (`"fx-580VN X Emulator"`; any window size, Normal or Fit: the face is always drawn to the client width, so key positions scale with it; no dialog may be open in the Emulator). Reads simulated VRAM (`0xF800–0xFFFF`: 20 status icons in row 0 + `192×63` dot matrix in rows 1–63) and key-wait state (`0x48E00`) via read-only Win32 `ReadProcessMemory`, and presses keys via Win32 window messages mapped to the 50 rectangles in `src/common/keys.inc`.
- **MCP Server (`fxMation-mcp.exe`):** Speaks JSON-RPC 2.0 over `stdin`/`stdout` (supports both `2026-07-28` `_meta` stateless era and legacy `initialize` handshake; logs go to `stderr`). Exposes 10 tools (`fx_status`, `fx_press`, `fx_screen`, `fx_wait_idle`, `fx_reset`, `fx_read_memory`, `fx_snapshot`, `fx_record`, `fx_record_device`, `fx_headless`) and resources `fxmation://spec`, `fxmation://keys`, `fxmation://config` (`config/fx-settings.json` merged with the defaults, `mcp/config.*`; the server itself uses only `captures_dir`, after `FX_CAPTURES`) plus one `fxmation://guide[/<name>]` per `src/guide/fxMation-*.md` (read from disk on each request). Built-in `--check`, `--launch`, `--headless`, `--show-window`, `--version` flags.
- **Headless (`headless.*`, `fx_headless`, `--headless`):** keeps the Emulator window shown but moved to `(-20000, -20000)` as a tool window (no taskbar button, not in Alt+Tab), so an AI can make pictures/videos without covering the user's screen. Measured: `SW_HIDE` stops keys from being accepted, and a minimized window pops up when `click()` restores it, so the window is never hidden or minimized, only moved. `hide()` saves the rect and extended style once; `show()` restores them (or the primary work area's top-left when the saved place is on no monitor); The hide state (hidden flag, saved look, hider pid) lives in the shared block of `emulator_lock.h` (`SharedBlock::headless`), under the calculator mutex, so every fxMation process sees it: `click()` in any process puts a hidden window back off-screen if anything restored or moved it, and `show` from any process restores the saved look. A server shows the window when it exits (stdin closed, Ctrl+C/console close) only if it is the current hider; the calculator mutex also serializes this with the console handler's thread. A killed server restores nothing: the next server started without `--headless` brings back a window that looks hidden (`headless::looks_hidden`: not shown, or a tool window on no monitor) when it connects, unless a live process holds the hidden flag (`headless::should_auto_show`), and `fxMation-mcp --show-window` does the same from the command line. Screen readers and `fxMation-capture` use `WindowMode::leave` and never touch the window.
- **Emulator lock (`src/mcp/emulator_lock.*`):** one calculator, many processes. `Local\fxMation-emulator` (named mutex) serializes every key press, and `Local\fxMation-emulator-owner` (named shared block, `version = 1`) holds the current owner (name, pid) and the headless state. `FxTools::call_tool` takes the mutex only for `fx_press`, `fx_reset` and `fx_headless` hide/show (screen reads, snapshots, recording control and status do not) and waits up to `kLockWaitMs` (10000); on timeout it fails with exactly `the calculator is busy (used by <owner>, pid <N>)`. A crashed holder (`WAIT_ABANDONED`) is taken over and a stale `owner_pid` is ignored, so "busy" never sticks.
- **Dashboard (`fxMation-dashboard.exe`, `src/dashboard/`):** a local control panel over loopback HTTP + SSE with five main tabs: **Control** (the calculator, live LCD, key presses, record/screenshot, target save subfolder, keylogger sequences, headless), **Library** (external workspace switcher `/api/workspace*`, subfolder CRUD `/api/captures/folders*`, drag/batch move `/api/captures/move`, auto-split `/api/captures/organize`, Grid/Table view, accent-insensitive search, preview/open/reveal/rename/Recycle-Bin delete; auto-refreshes from `GET /api/captures/summary`), **AI** (run Antigravity CLI `agy` or Claude Code CLI `claude` on the calculator; parallel agent detection + 24h `agy models` disk cache; attachments; history with delete/clear), **Settings** (`config/fx-settings.json` mirrored to `~/.fxmation/fx-settings.json`, server restart), **System** (`GET /api/system`: Emulator, ffmpeg, active captures folder, exe versions, lock, settings). The standalone render gallery remains `dashboard/index.html`. Page-wide (`web/kit.js` + `kit.css`, `window.fxKit`): toasts, busy buttons, Ctrl+K command palette, a bottom log drawer, a collapsible sidebar, tab-title/Windows notifications when a long job ends, and a stale-server banner from `GET /api/server/status`. All Emulator actions go through `FxTools::call_tool`, so the dashboard and an MCP client take turns through the lock. `Engine` (`engine.*`) wraps the tools and runs a poller that streams raw VRAM to the page only while an event stream is open.
  - **Command line:** no flag = rebuild `dashboard/`, reuse the running server or start a detached `--serve`, print the URL and open the browser (returns at once). `--serve` runs the server in the foreground; `--build-only` rebuilds `dashboard/` and exits; `--shortcut` / `--remove-shortcut` creates or removes `fxMation Dashboard.lnk` on the Windows Desktop; `--status` prints the URL (exit 1 when none runs); `--stop` stops it; `--no-open` skips the browser; `--port N` (default any free port); `--idle-timeout S` (default 1800, 0 = never; ends only with no request, no open event stream and no AI run); `--plugin <root>`. `--open` no longer exists (exit 2). `--restart-of <pid>` is internal (`POST /api/server/restart`).
  - **Security:** binds `127.0.0.1` only. A random session token lives in an `HttpOnly` cookie (set when the page is opened through the URL from `--status`); `/api/*` without it gives 401. Mutating requests need the header `X-FX-Request: 1` and a same-origin `Origin` (else 403); a wrong `Host` gives 421 (DNS rebinding); HTML responses set `Content-Security-Policy: default-src 'self'; img-src 'self' data: blob:; media-src 'self' blob:; style-src 'self' 'unsafe-inline'; script-src 'self'; font-src 'self'; connect-src 'self'; object-src 'none'; base-uri 'self'; frame-ancestors 'self'`. State file (port, pid, token): `FX_DASHBOARD_STATE` or `%LOCALAPPDATA%\fxMation\dashboard.json`.
  - **AI tab:** supports both **Antigravity CLI (`agy`)** and **Claude Code CLI (`claude`)** (probed in parallel at startup; `agy models` cached on disk for 24h keyed by version). Claude runs with `-p --output-format stream-json --verbose --strict-mcp-config --mcp-config <file> --allowedTools <the 9 mcp__fxMation__fx_* tools, never fx_read_memory> Read Glob Grep --disallowedTools <deny list> --permission-mode dontAsk`; the prompt goes to stdin, the cwd is the captures folder, and a resume id must be a UUID. One run at a time (a second start gives 409); Cancel kills the whole process tree. History: `dashboard_prompts.json` beside the state file, last 40 runs. The user's own Claude hooks still run, and there is no run time limit.
  - **Library delete** moves the file to the Recycle Bin and answers 409 when the drive cannot recycle: it never deletes for good.
  - **Headless is shared:** the hide/show state is in the shared block, so the dashboard's Headless switch, `fx_headless` and `fxMation-mcp --headless` agree.
- **Captures default:** `FX_CAPTURES`, else `captures_dir` in `config/fx-settings.json`, else (exe not in a `build` folder) `<Documents>\fxMation\captures`.
- **Capture & Rendering (`src/capture/`):** Renders LCD frames (`PNG`, `GIF`, `MP4` via external `ffmpeg`), multi-step lossless `PNG` keylogs (`keylog.cpp`; `jpg` kept as alias), and whole-calculator videos (`DeviceRenderer`, `644×1302`) using the embedded SIL OFL 1.1 face PNG and 20 separate LCD icon PNGs at 1x/2x/3x (`face_data.h`, generated by `src/render/`; decoded in-memory via Windows WIC, `art.cpp` composes the icons into one 192-dot strip per scale). `KeyStrip` cuts key legends and colored layer labels (`SHIFT`, `ALPHA`, `Base-N`, `Complex`) directly from the embedded face.
- **Standalone CLI (`fxMation-capture.exe`):** Passive recorder/snapshot tool reading Emulator memory only (never presses keys).

## 2. Directory & File Map

```text
plugins/fxMation/
├── .antigravity-plugin/plugin.json   # Antigravity plugin manifest
├── .claude-plugin/plugin.json        # Claude Code plugin manifest (inline "mcpServers" using ${CLAUDE_PLUGIN_ROOT})
├── mcp_config.json                   # Antigravity MCP config: launches ${PLUGIN_ROOT}/bin/fxMation-mcp.exe --launch
├── hooks.json                        # Antigravity SessionStart hook
├── hooks/                            # Claude Code hooks.json + ASCII session-start.ps1
├── config/                           # fx-settings.json (user settings; read at start, served as fxmation://config), fx-settings-default.json (backup of the defaults, never read) + README(_en).md (keys & values)
├── bin/                              # Gitignored outputs: fxMation-mcp.exe, fxMation-capture.exe, fxMation-dashboard.exe (+ fxMation-render.exe, fxMation-inspect.exe with -Render)
├── img/                              # fxMation logo SVGs (fxMation-logo, -logo-light, -icon), copied from the repo's img/:
│                                     # README headers, and the dashboard's logo.svg (light text) / favicon.svg
├── dashboard/                        # Generated (never edit): index.html (render gallery, still opens from file://), app.html + app.css/.js + i18n.js + icons.js + theme.js
│                                     # (the control panel shell, served by the dashboard server), dashboard.css/.js (copied from src/dashboard/web),
│                                     # logo.svg + favicon.svg (copied from img/), manifest.js (window.FX_ASSETS), img/ (copies of src/render pictures)
├── setup/
│   ├── check.ps1                     # Fast prerequisite check (delegates to fxMation-mcp.exe --check when built)
│   ├── build.ps1                     # Builds binaries on PS 5.1 & PS 7 (auto-unlocks running .exe); -IfNeeded skips fresh builds; -InstallCompiler downloads portable llvm-mingw when absent; -Test; -Render; -Compiler auto|llvm-mingw|msvc
│   ├── install-compiler.ps1          # Downloads portable llvm-mingw (ucrt-x86_64) into %USERPROFILE%\tools\ (no admin, no PATH edits; supports -DryRun)
│   └── toolchain.ps1                 # Compiler discovery & invocation (llvm-mingw / MSVC), dot-sourced by build.ps1, check.ps1, dev-tests/run-tests.ps1
├── skills/                           # AI skills (keep in sync with tools.cpp)
│   ├── fx-calc/SKILL.md              # Math solving & calculator recipes
│   ├── fx-capture/SKILL.md           # LCD & full-device PNG/GIF/MP4 capture
│   ├── fx-keylog/SKILL.md            # Step-by-step PNG keylog sheets & fxMation Keys fonts
│   ├── fx-setup/SKILL.md             # Setup, build & troubleshooting
│   ├── fx-headless/SKILL.md          # Illustrations with the Emulator window off-screen (fx_headless)
│   ├── fx-dashboard/SKILL.md         # Start/stop the control dashboard (5 main tabs + standalone gallery) with bin/fxMation-dashboard.exe
│   └── fx-setting/SKILL.md           # View/change config/fx-settings.json (mirrored to ~/.fxmation/fx-settings.json)
└── src/
    ├── guide/                        # AI guides read at runtime: fxMation-guide.md (overview, fxmation://guide), fxMation-setup.md and
    │                                 # fxMation-mode-*.md (fxmation://guide/<name>): Emulator-verified key sequences, hard-problem tactics
    ├── keycaps/                      # 1:1 mirror of top-level keycaps/ (fonts, 121 SVG/PNG, previews, KEYMAP*)
    ├── dashboard/                    # Control dashboard source (fxMation-dashboard.exe), plain C++20 + Winsock, no library:
    │   ├── main.cpp                  # Command line (--serve/--build-only/--status/--stop/--no-open/--port/--idle-timeout/--plugin), launcher, detached server
    │   ├── dashboard.*               # Gallery builder (scan src/render, write manifest.js, copy web/ and pictures)
    │   ├── http.*                    # Winsock HTTP/1.1 + SSE server (127.0.0.1, 16 KB headers, 1 MB bodies) and a small client
    │   ├── auth.*                    # Session token, cookie, Host/Origin/X-FX-Request checks
    │   ├── state.*                   # State file (FX_DASHBOARD_STATE), running-server discovery
    │   ├── app.*                     # Routes (/api/...), static files, page login (/?t=<token>), restart
    │   ├── engine.*                  # FxTools wrapper + live LCD poller (raw VRAM over SSE)
    │   ├── captures.*                # Captures root, safe path resolving, list/serve/open/Recycle-Bin delete
    │   ├── settings_api.*            # GET/PATCH of config/fx-settings.json
    │   ├── agents.*                  # AI tab: claude detection + sign-in probe, run manager, stream-json parsing, prompt history (delete/clear)
    │   ├── sequences.*               # Keylogger key sequences: captures/sequences/*.json list/save/delete
    │   ├── system.*                  # GET /api/system checks and GET /api/server/status (stale exe)
    │   └── web/                      # index.html + dashboard.css/.js (gallery); app.html, app.css, app.js, i18n.js, icons.js, theme.js, kit.js + kit.css (page kit: toasts, palette, log drawer, nav rail, notifications) (control panel, vi + en, Light/Dark; calculator style: graphite case sidebar with keycap tabs, orange = key accent, LCD readouts; Windows fonts Bahnschrift + Segoe UI via local(), none bundled)
    ├── render/                       # Face, parts, screen & 20 LCD icons, laid out like keycaps/ (100% C++, zero Python/PowerShell)
    │   ├── README.md                 # Pipeline, file names, face rules the renderer relies on, icon table
    │   ├── img/face/                 # Calculator_face_full.* (644×1250, embedded as kFxMationFacePng), Calculator_face_base.*
    │   │                             # (no keys), blank transparent parts: {Black,Round,White,Blue,Equals,DPad}_face_key.*
    │   ├── img/display/              # Screen_display_lcd.* (478×248 bezel + LCD glass alone, transparent)
    │   ├── img/icons/                # <Name>_icon_<NN>.svg + .png / @2x / @3x, transparent (embedded as kFxMationIcon<NN><Name>_*)
    │   ├── iconsPreview.svg / .png   # The 20 icons as one status row (6×, transparent)
    │   └── src/                      # fxMation-render: ttf.* (TrueType), geometry.* + raster.* (AA rasterizer),
    │                                 # svg.*, png_encode.* (deflate), face.*, icons.*, header.* (writes face_data.h), main.cpp;
    │                                 # inspect_face.cpp = fxMation-inspect (key shapes & KeyStrip caps on the new face)
    └── mcp/fxMation/                 # 100% C++20 core & test suite (zero Python/PowerShell)
        ├── CMakeLists.txt            # Secondary CMake build definition
        ├── third_party/nlohmann/json.hpp
        ├── src/common/               # keys.h/.cpp/.inc (50 keys), lcd.h/.cpp (VRAM decode), png.h/.cpp
        ├── src/mcp/                  # main.cpp, server.*, tools.*, guide.* (fxmation://guide resources from src/guide), config.* (config/fx-settings.json), backend.h, backend_direct.*, headless.* (off-screen window), emulator_lock.* (cross-process mutex + shared block)
        ├── src/capture/              # art.*, face_data.h, render.*, keylog.*, recorder.*, gif.*, jpeg.*, mp4.*, cli.cpp
```

Tests are **not** part of the plugin: they live in `<repo>/dev-tests/` (`tests/check.h`, `tests/fixtures/vram_*.bin`, `tests/fixtures/guide/`, `tests/fixtures/config/`, `tests/test_{capture,dashboard,dashboard_api,dashboard_e2e,direct,emulator_lock,headless,http,jsonrpc,lcd,render,stdio_e2e}.cpp`, `run-tests.ps1`). `test_render` links the generator sources from `src/render/src/` and fails if `face_data.h` no longer matches what the generator draws; `test_dashboard` links `src/dashboard/dashboard.cpp` and fails if `dashboard/` is stale; `test_http`, `test_dashboard_api` and `test_dashboard_e2e` link the whole dashboard (everything but `main.cpp`; the e2e test starts the built `fxMation-dashboard.exe --serve`).

## 3. Build, Check & Test Commands

Run from the repository root (PowerShell 7):

```powershell
# Check binaries, Emulator, ffmpeg, and the compilers (llvm-mingw / MSVC)
pwsh -NoProfile -File plugins\fxMation\setup\check.ps1
# Or directly once built:
.\plugins\fxMation\bin\fxMation-mcp.exe --check

# Build fxMation-mcp.exe, fxMation-capture.exe and fxMation-dashboard.exe into bin/
# After rebuilding: run `fxMation-dashboard --stop` and restart Claude Code sessions. build.ps1 only renames a
# locked exe to .old, so an old fxMation-mcp.exe / dashboard keeps running the old code (no shared lock or hide state).
pwsh -NoProfile -File plugins\fxMation\setup\build.ps1

# Redraw face & icons (C++), embed into face_data.h, then build (+ fxMation-render.exe, fxMation-inspect.exe)
pwsh -NoProfile -File plugins\fxMation\setup\build.ps1 -Render
# Optional: key shapes & KeyStrip caps of the embedded face -> device.png, shapes.png, caps.png, lit_*.png
.\plugins\fxMation\bin\fxMation-inspect.exe dev-tests\tests\fixtures\vram_1plus2.bin $env:TEMP\fx-inspect
# Control dashboard: rebuild dashboard/, reuse or start the background server, open the browser
.\plugins\fxMation\bin\fxMation-dashboard.exe [--no-open] [--port N] [--idle-timeout S]
.\plugins\fxMation\bin\fxMation-dashboard.exe --status    # URL of the running server (exit 1 when none)
.\plugins\fxMation\bin\fxMation-dashboard.exe --stop
.\plugins\fxMation\bin\fxMation-dashboard.exe --serve     # server in the foreground (used by tests)
.\plugins\fxMation\bin\fxMation-dashboard.exe --build-only  # rebuild dashboard/ only (what build.ps1 -Render runs)
.\plugins\fxMation\bin\fxMation-dashboard.exe --shortcut    # create fxMation Dashboard.lnk on Desktop (--remove-shortcut removes it)

# Build + compile & run all 13 C++ tests + parity_check.py (from dev-tests/)
pwsh -NoProfile -File dev-tests\run-tests.ps1
pwsh -NoProfile -File dev-tests\run-tests.ps1 -Compiler msvc
```

- **Toolchain:** `llvm-mingw` (auto-discovered via `$env:LLVM_MINGW`, `PATH`, or `%USERPROFILE%\tools\llvm-mingw-*`) or MSVC (a Developer shell, or the newest Visual Studio / Build Tools with "Desktop development with C++", found via `vswhere`). `build.ps1` and `dev-tests\run-tests.ps1` take `-Compiler auto|llvm-mingw|msvc`; `auto` picks llvm-mingw first. Both are set up in `setup/toolchain.ps1` with matching flags (C++20, `-O2`/`/O2`, `-Wall -Wextra`/`/W4`, static runtime `-static`/`/MT`; MSVC adds `/utf-8 /permissive- NOMINMAX`).
- **MSVC portability:** keep the code building warning-free on both. Known traps: `windows.h` min/max macros (guard `#define NOMINMAX` with `#ifndef`), `small`/`near`/`far` are macros under MSVC, and a braced list holding one `json` (`f({item})`) copy-initializes under MSVC instead of making a one-element array (use `json::array({...})` or normalize, as `ok()` in `tools.cpp` does).
- **Tests:** `test_capture`, `test_dashboard`, `test_emulator_lock`, `test_headless` (pure helpers + hide/show on a small window of its own, never the Emulator), `test_http`, `test_jsonrpc`, `test_lcd`, `test_render`, and `test_stdio_e2e` (Part A) always run offline. `test_direct`, `test_dashboard_api`, `test_dashboard_e2e` and `test_stdio_e2e` (Part B) run live parts when the Emulator is open and **press keys on it** (e.g. `AC 1 + 2 =`; default `Math` + `D` mode); they skip those parts cleanly when it is closed. The library delete tests (`test_dashboard_api`) really recycle files: each run leaves 2 small files in the Recycle Bin, which you may empty.

## 4. Editing Invariants

- **Keep core and render 100% C++20:** Do not add `.py` or `.ps1` files under `src/mcp/fxMation/` or `src/render/`. The generator uses no third-party library and no browser: its own TrueType reader, anti-aliased rasterizer (grey coverage only, never ClearType colour fringes) and deflate PNG encoder.
- **Renderer / face contract (`render.cpp` ↔ `face_data.h`):** Key rects must match `src/common/keys.inc`; LCD dots draw at `(130, 256)` (`384×126`), status icons at `y = 237`, canvas `644×1250`; label inks must equal `kLabelInk`. The rules the face must keep are in `src/render/README.md`.
- **Never edit generated files by hand:** `face_data.h`, `src/render/img/**` and `src/render/iconsPreview.*` come from `src/render/src/`. Change the C++ there and run `build.ps1 -Render`; `test_render` fails when they drift apart.
- **Icon columns:** icon i must stay inside `kIconCols[i]` (`art.cpp`), which must equal `kIcons[i].first/last` (`src/render/src/icons.cpp`); `load_art` throws on a mismatch. Icon order is the VRAM row-0 bit order: never reorder.
- **Transparent icons:** icon PNGs are RGBA, ink opaque and every other pixel alpha 0 but coloured `kFxMationIconBg`, because `art.cpp` decodes them to 24-bit RGB (alpha dropped) and the renderer counts only dark pixels. Never store transparent pixels as black.
- **Render file names:** `<Name>_<group>_<kind>` per `img/` group (`Black_face_key`, `Screen_display_lcd`, `S_icon_00`); a new part goes through `face_parts()` / `build_display()` in `src/render/src/face.cpp`, never as a hand-made file. Parts and the base face reuse the face's own drawing helpers, so they stay identical to the keys on the full face.
- **Dashboard:** `dashboard/` is generated by `fxMation-dashboard` (`src/dashboard/`): never edit it; change `src/dashboard/web/` (pages) or `src/render/src/` (pictures) and rerun `build.ps1 -Render` or `bin\fxMation-dashboard.exe --build-only`. The gallery (`index.html`) must keep working from `file://` with no server, CDN or library: plain HTML/CSS/JS, data in `manifest.js` (a script, since `fetch` of local JSON is blocked on `file://`). `test_dashboard` fails when `dashboard/` drifts from `src/render/`. The page is the calculator rebuilt from the render parts: `dashboard.js` places keys at the face coordinates (`FN_X/FN_Y`, `NUM_X/NUM_Y`, `ROUND`, d-pad centre, LCD dots at `(130, 256)`, icons at `y = 237` by their `col`), so a layout change in `src/render/src/face.cpp` must be mirrored there.
- **Lock names and block version are shared with the proxy:** `Local\fxMation-emulator`, `Local\fxMation-emulator-owner`, block `version = 1` and the layout of `SharedBlock` (`emulator_lock.h`) are also used by `plugins/fxmation-proxy` (phase 2). Never rename them or change the layout without bumping `version` in both plugins. The busy message `the calculator is busy (used by <owner>, pid <N>)` is matched by tests.
- **`--build-only` is a contract:** `setup/build.ps1 -Render` runs `fxMation-dashboard.exe --build-only` to refresh `dashboard/`; keep it non-interactive and side-effect free beyond `dashboard/`.
- **Captures path safety:** every path from the page is resolved under the captures root; `..`, absolute paths and junction/symlink escapes are rejected (400) in `captures.cpp`. Known limit: there is a TOCTOU window between the check and the use of a path (a junction swapped in between), accepted because the server only serves the local user.
- **The dashboard never calls `fx_read_memory`:** it is not in the dashboard's tool list and is in the AI deny list (`kDeniedTools`); the AI tab allows exactly the 9 other `mcp__fxMation__fx_*` tools by name, never a wildcard.
- **Tool & skill sync:** When changing tool names, arguments, or output schemas in `src/mcp/tools.cpp`, update the 5 tool skills (`fx-calc`, `fx-capture`, `fx-keylog`, `fx-setup`, `fx-headless`; `fx-dashboard` uses no MCP tool, but keep it in step with `src/dashboard/main.cpp` flags and `agents.cpp`) and `test_jsonrpc.cpp` / `test_stdio_e2e.cpp`.
- **Settings sync:** a new or changed setting goes into `default_settings()` (and `choices()` for a fixed list) in `src/mcp/config.cpp`, `config/fx-settings.json`, `config/fx-settings-default.json` (the defaults only: `test_config` fails if it differs), both `config/README*.md`, section 0 of `src/guide/fxMation-setup.md`, and `test_config` in `test_jsonrpc.cpp`. Unknown keys are errors on purpose (typos must not pass silently).
- **No tests in the plugin:** Put new tests in `dev-tests/tests/` and register them via `run-tests.ps1` (auto-globs `test_*.cpp`) and `dev-tests/CMakeLists.txt`.
- **Zero warnings:** Compile cleanly under `-Wall -Wextra`. Never commit `bin/` or `src/mcp/fxMation/build/`.
