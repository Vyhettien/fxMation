---
name: fx-setup
description: Check, build, and troubleshoot the fxMation MCP server, Emulator connection, ffmpeg (for MP4), and fxMation Keys fonts on Windows. Use when the user asks to set up fxMation ("cài đặt fxMation", "kiểm tra kết nối máy tính"), when MCP tools are missing or fx_status reports not connected, or when invoking /fx-setup.
argument-hint: '<optional: check | build | fonts>'
---

# fx-setup

Check, build, and troubleshoot `fxMation` on Windows without modifying the CASIO Emulator folder. All scripts run on Windows PowerShell 5.1 (`powershell.exe`) or PowerShell 7 (`pwsh`) with no Administrator rights. Reply in the user's language.

## Rules

- **Check first, ask once:** run the read-only check before compiling or downloading anything, summarize what is present/missing in plain language, and get confirmation once before running `setup/build.ps1`.
- **Antigravity sandbox recovery:** if `setup/build.ps1` or `bin/fxMation-mcp.exe` hits `Access is denied` or cannot see installed tools (`llvm-mingw`, MSVC, Emulator) inside a sandboxed shell, explain briefly and ask the user to allow running outside the sandbox (or run `powershell.exe -NoProfile -ExecutionPolicy Bypass -File setup/build.ps1 -InstallCompiler` in their own PowerShell window).

## Checklist (run inside plugin folder)

1. **Check environment:** run `powershell.exe -NoProfile -ExecutionPolicy Bypass -File setup/check.ps1` (or `bin/fxMation-mcp.exe --check` once built):
   - Checks `bin/fxMation-mcp.exe`, `bin/fxMation-capture.exe`, `bin/fxMation-dashboard.exe` (`Binaries up to date` vs `src/`).
   - Checks fx-580VN X Emulator install/running state, optional `ffmpeg` (only needed for `.mp4`), C++ compiler (`llvm-mingw` or MSVC), settings (`config/fx-settings.json` ↔ `%USERPROFILE%\.fxmation\fx-settings.json`), and captures folder.
2. **Build missing/outdated binaries (after user confirms):**
   - Run `powershell.exe -NoProfile -ExecutionPolicy Bypass -File setup/build.ps1 -InstallCompiler` — auto-detects `llvm-mingw` or MSVC, or downloads portable `llvm-mingw` into `%USERPROFILE%\tools\` (no Admin, no `PATH` edits), builds all 4 `.exe` files (including `dashboard/fxMationDashboard.exe`), and refreshes `dashboard/`.
   - Optional flags: `-IfNeeded` (skip if fresh), `-Compiler llvm-mingw|msvc`, `-Test` (full repo checkout only).
   - Verify `bin/fxMation-mcp.exe --version` prints `fxMation-mcp 0.12.23`, then tell the user to restart Claude Code / Antigravity so MCP loads.
3. **Fix Emulator connection (`fx_status` disconnected):**
   - Ask the user to open their legally installed fx-580VN X Emulator with no dialog open (any size, Normal or Fit), then verify with `fx_status` + `fx_screen`.
   - Running but off-screen / missing from taskbar (left hidden by a killed headless server): run `fx_headless {"action": "show"}` or `bin/fxMation-mcp.exe --show-window`.
4. **Install `fxMation Keys` fonts (only needed for `fx-keylog` Option B in Word/PowerPoint):**
   - Point the user to `src/keycaps/fonts/` (`fxMation-Keys.ttf`, `fxMation-Keys-Color.ttf`, `fxMation-Keys-Black-BG.ttf`): right-click → **Install** (or **Install for all users**), plus `src/keycaps/KEYMAP(_en).pdf`.
   - Remind Word/PowerPoint sharers to enable **File → Options → Save → Embed fonts in the file** (LaTeX can load the `.ttf` directly via `fontspec`). Not needed for PNG keylogs, GIFs, or MP4s.
