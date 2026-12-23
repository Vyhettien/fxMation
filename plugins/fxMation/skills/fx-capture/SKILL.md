---
name: fx-capture
description: Capture LCD snapshots (PNG) and record step-by-step calculator animations (GIF, MP4) on the fx-580VN X Emulator via fxMation MCP tools. Use when the user asks to screenshot the calculator screen, record a GIF or MP4 video of pressing keys ("quay gif", "quay video bấm máy", "chụp màn hình máy tính"), or invokes /fx-capture.
argument-hint: '<problem or recording goal, e.g. "quay GIF giải 2x^2 - 5x + 2 = 0">'
---

# fx-capture

Capture PNG LCD snapshots and clean GIF / MP4 animations via `fxMation` MCP tools. Reply in the user's language.

## Tools

| Tool | Purpose & key options |
|---|---|
| `fx_snapshot` | Saves current LCD as `.png` (`scale` 1–8, default `4`) and returns its path. |
| `fx_record` | Records LCD + key captions to `.gif`, `.mp4` (needs `ffmpeg`), and/or lossless `.png` keylog (`"jpg"` alias). Actions: `start`, `status`, `stop`. Options on `start`: `formats` (e.g. `["gif","mp4"]`), `path` (base without ext; relative paths resolve under captures folder & auto-create subfolders, e.g. `"Chuong-1/cau-03"`), `key_hold_ms` (`350`), `result_hold_ms` (`1500`), `title` (for `png` keylog). |
| `fx_record_device` | Same actions/options as `fx_record`, filming the full calculator with keys lighting up; can run alongside `fx_record`. |
| `fx_headless` | `hide` / `show` Emulator off-screen for background recording (see `fx-headless`). |

## Recording Workflow

1. **Dry-run first (not recording):** verify the full solution and key sequence with `fx_press`, and set the needed mode/angle unit (`Deg`/`Rad`) beforehand unless changing mode is part of the tutorial. **Never explore or fix typos while recording.**
2. **Start right before key 1:** call `fx_record` (and/or `fx_record_device`) with `{"action": "start", "formats": [...]}`.
3. **One `fx_press` per result:** playback strips idle gaps (`key_hold_ms` 0.35 s per key; `result_hold_ms` 1.5 s at the end of each call). End each `fx_press` on a screen the viewer should read (e.g., one `=` per call for `x₁`, `x₂`, vertex).
4. **Stop immediately:** call `{"action": "stop"}` right after the last result. If anything went wrong, discard and re-record cleanly.
5. **Restore state** (`AC MENU 1`, angle unit) after stopping.
6. **Report** clickable `file:///` paths and duration.
