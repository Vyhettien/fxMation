---
name: fx-keylog
description: Generate visual calculator key-press guides using either fx_record PNG keylog sheets or the open-source fxMation Keys fonts (Monochrome, Color, Black-BG) and 121 SVG/PNG keycaps in src/keycaps/. Use when the user asks for a keylog image ("ảnh chuỗi phím", "keylog"), formatted button sequence for Word/Markdown/LaTeX, or invokes /fx-keylog.
argument-hint: '<key sequence or problem, e.g. "tạo keylog giải 2x^2 - 5x + 2 = 0">'
---

# fx-keylog

Create visual calculator key-press guides in two ways depending on what the user needs. Reply in the user's language.

## Option A: Automated PNG Keylog Sheet (Live Emulator)

Call `fx_record` with `"formats": ["png"]` and the verbatim problem as `title` (line breaks and A–D choices kept, max 2000 chars):
```json
{"action": "start", "formats": ["png"], "title": "Giải phương trình x² − 4x + 3 = 0.", "path": "...\\cau-03"}
```
- Opens with a panel labelled **Đề bài** (or **Problem** when `language.captions` in `fxmation://config` is `en`), widening up to 2× before wrapping.
- Each `fx_press` call becomes one row (keycaps + ending LCD screen). Call `{"action": "stop"}` right after the last step.
- Combine `"formats": ["gif", "mp4", "png"]` when both video and a printable sheet are wanted.
- Needs **no** installed font: keycaps come from the face embedded in `fxMation-mcp.exe`.

## Option B: Editable Text / Word / LaTeX Keycaps (`src/keycaps/`)

Uses the SIL OFL 1.1 **fxMation Keys** font family (121 keys):

| Asset | Path | Best for |
|---|---|---|
| `fxMation Keys` (Mono) | `src/keycaps/fonts/fxMation-Keys.ttf/.otf` | B&W printouts, LaTeX |
| `fxMation Keys Color` | `src/keycaps/fonts/fxMation-Keys-Color.ttf/.otf` | White Word pages (colored layers) |
| `fxMation Keys Black-BG` | `src/keycaps/fonts/fxMation-Keys-Black-BG.ttf/.otf` | PowerPoint slides, dark themes |
| 121 SVG + 4× PNG icons | `src/keycaps/img/{base,shift,alpha,basen,complex}/` | Direct image insert (no font needed) |
| Keymaps & preview | `src/keycaps/KEYMAP(_en).md/.docx/.pdf`, `fxfontsPreview.png` | Full 121-key reference |

- **Font install required for Word/PowerPoint:** check `%LOCALAPPDATA%\Microsoft\Windows\Fonts` and `%WINDIR%\Fonts` for `fxMation-Keys*`; if missing, point to `/fx-setup` step 4 (right-click `.ttf` → **Install**). Remind Word users to enable **Font → Advanced → Ligatures → Standard Only**, and **File → Options → Save → Embed fonts in the file** when sharing.
- **Typing syntax** (case-insensitive, AutoCorrect-safe):
  - **1-char:** `0–9`, `+`, `-`, `*`, `/`, `=`, `.`, `(`, `)`, `^`, `%`, `,`, `:`, `~`, `<`, `>`, `A–F`, `M`, `x`/`X`, `y`/`Y`, `z`/`Z`, `i`/`I`, `e`.
  - **Named:** `AC`, `DEL`, `SHIFT`, `ALPHA`, `MENU`, `SETUP`, `SOLVE`, `sin`, `sin-1`, `cos`, `tan`, `ln`, `log`, `sqrt`, `cbrt`, `x^2`, `x^3`, `x^-1`, `x!`, `d/c`, `d/dx`, `Sigma`, `Prod`, `pi`, `DEC`, `HEX`, `BIN`, `OCT`, `[A]`..`[F]`, `angle`, `(-)`, `S<>D`, `Ans`, `PreAns`…
  - **Braced `{token}`:** `{A}{C}` (avoid `[AC]`), `{x}{^}2` (avoid `[x²]`), `{xa}` (red ALPHA `x`).
