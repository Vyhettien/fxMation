---
name: fx-dashboard
description: >-
  Start, check or stop the fxMation control dashboard, a local web page (127.0.0.1) with five main tabs - Control (operate the calculator, live LCD, keylogger, target save subfolder), Library (browse, search, organize/split files into folders, open external folders, rename and delete captures), AI (run Antigravity CLI or Claude Code CLI on the calculator), Settings, and System (check the Emulator, ffmpeg, captures folder and versions) - plus the standalone Render Gallery (dashboard/index.html). Use when the user asks to open or see the dashboard ("mở dashboard", "bảng điều khiển", "xem thư viện ảnh/video đã chụp", "mở thư mục khác", "chia thư mục"), to check or stop it, after redrawing the face or icons, create a Desktop shortcut ("tạo shortcut dashboard", "đưa ra desktop"), or when invoking /fx-dashboard.
argument-hint: '<optional: status | stop | shortcut | a picture name such as "S_icon_00">'
---

# fx-dashboard

Control the local-only (`127.0.0.1`) fxMation web dashboard via `bin/fxMation-dashboard.exe` (or double-clicking `dashboard/fxMationDashboard.exe`). The background server auto-exits after 30 minutes of inactivity. Reply in the user's language.

## Commands (run inside plugin folder)

| Goal | Command |
|---|---|
| Rebuild artwork first (only if `src/render/src/` changed) | `pwsh -NoProfile -File setup/build.ps1 -Render` |
| Build missing binaries (ask user once first) | `powershell.exe -NoProfile -ExecutionPolicy Bypass -File setup/build.ps1 -IfNeeded -InstallCompiler` |
| Start / reuse server & open browser | `bin/fxMation-dashboard.exe` (returns at once; rebuilds `dashboard/`) |
| Check status / Stop / Rebuild static UI | `bin/fxMation-dashboard.exe --status` (exit 1 if stopped) · `--stop` · `--build-only` |
| Create / remove Desktop shortcut | `bin/fxMation-dashboard.exe --shortcut` · `--remove-shortcut` (creates `fxMation Dashboard.lnk` pointing to `dashboard/fxMationDashboard.exe`, including OneDrive Desktop) |

Extra flags: `--no-open`, `--port <N>`, `--idle-timeout <seconds>` (`0` = never). `--open` no longer exists (exit 2). On build error (missing SVG/PNG twin), run `setup/build.ps1 -Render` and retry.

## Tabs

| Tab | Capabilities |
|---|---|
| **Control** | 50-key calculator, live LCD stream, status readout, launch/reset Emulator, PNG snapshot, GIF/MP4/PNG keylog recording, visual `fxMation Keys` Keylogger (font style/size, double-click replace, drag-reorder, saved sequences), target subfolder picker, Headless toggle. |
| **Library** | Grid/Table view, Vietnamese accent-insensitive search, **Open other folder…** live workspace switcher, create/rename/recycle subfolders, drag-and-drop / multi-select Move, **Split into folders…** (date/kind/prefix with dry-run preview; never overwrites). Deletes go to Recycle Bin (409 if drive cannot recycle). |
| **AI** | Run **Antigravity CLI (`agy`)** or **Claude Code CLI (`claude`)** with live Formatted/Raw stream, model & reasoning effort picker, `/fx-*` chips, file attachments, collapsible tools drawer, resume, and 40-run history (`dashboard_prompts.json`). One run at a time; **Cancel** kills the process tree. |
| **Settings** | Edit `config/fx-settings.json` (mirrored to `~/.fxmation/fx-settings.json`) with validation and server restart. |
| **System** | Health checks for Emulator, `ffmpeg`, active captures folder, MCP, dashboard, shared lock, and settings file. |

## Shared Lock, AI Limits, Security & Gallery

- **Shared lock:** Dashboard and MCP share `Local\fxMation-emulator` + Headless state. Busy > 10 s fails with `the calculator is busy (used by <owner>, pid <N>)`.
- **AI tab rules:** `claude` runs with `--strict-mcp-config`, `--permission-mode dontAsk`, 9 `mcp__fxMation__fx_*` tools (never `fx_read_memory`) + `Read`/`Glob`/`Grep` and denies shell/edit/web tools. `agy` runs with session-only `--settings` allowing only the 9 fxMation MCP tools.
- **Security:** `127.0.0.1` only; random `HttpOnly` cookie token; mutations require `X-FX-Request: 1` + same-origin `Origin`; bad `Host` → `421`; strict CSP. State file: `FX_DASHBOARD_STATE` or `%LOCALAPPDATA%\fxMation\dashboard.json`.
- **Render Gallery:** standalone static viewer at `dashboard/index.html` (opens via `file://`; deep-link with `#<name>`, e.g. `#S_icon_00`).

## Rules

- **Never paste the `?t=<token>` launch URL** in chat — report only that the dashboard opened or the bare `http://127.0.0.1:<port>/`.
- **Never edit `dashboard/` by hand:** edit `src/dashboard/web/` or `src/render/src/` and rebuild (`--build-only` or `build.ps1 -Render`).
- Keep the dashboard local-only (never expose or tunnel its port).
