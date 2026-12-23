---
name: fx-headless
description: Drive the fx-580VN X Emulator with its window kept off-screen (headless) to make illustration pictures, GIFs or videos of a solution without the calculator covering the user's screen. Use when the user asks for pictures/GIF/video of a solution made in the background ("chạy ngầm", "không hiện máy tính", "ẩn máy tính", "headless"), or invokes /fx-headless.
argument-hint: '<problem to illustrate, e.g. "GIF giải 2x² − 5x + 2 = 0, chạy ngầm">'
---

# fx-headless

Generate PNG / GIF / MP4 illustrations while keeping the Emulator window off-screen. All key presses, screen reads, snapshots, and recordings work identically to visible mode. Reply in the user's language.

## Tools

- `fx_headless`: `hide` (moves window off-screen and out of taskbar), `show` (restores saved position or primary screen top-left), `status` (`on_screen`, `hidden_by_server`, `launched_by_server`, `rect`).
- Standard capture/calc tools: `fx_press`, `fx_screen`, `fx_snapshot`, `fx_record`, `fx_record_device` (follow `fx-calc` and `fx-capture`).
- Launching `fxMation-mcp.exe --headless` hides from first connection (and launches hidden with `--launch`).

## Steps

1. **Hide:** `fx_headless {"action": "hide"}`. If window not found, ask the user to open the Emulator (or run `/fx-setup`).
2. **Dry-run:** check screen/modes and test uncertain key sequences with `fx_press` before recording (`fx-calc` rules).
3. **Record / capture:** start `fx_record_device` and/or `fx_record` right before the first key (or use `fx_snapshot` for one PNG).
4. **Press:** one `fx_press` call per result screen to hold.
5. **Stop** immediately after the last result (`{"action": "stop"}` on each recorder).
6. **Report** clickable `file:///` paths and video duration.
7. **Restore calculator state** (`AC MENU 1`, angle unit, changed settings).
8. **Window visibility:** call `fx_headless {"action": "show"}` only if the user wants it back; otherwise leave hidden (the server restores any window it hid on exit).

## Rules

- If the user cannot find a running Emulator (`fx_status` reports "window off-screen"), run `fx_headless {"action": "show"}` (or `bin/fxMation-mcp.exe --show-window` without MCP; a non-`--headless` server also restores it on connect).
- Never close the Emulator for the user; hiding is enough.
