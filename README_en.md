<h1 align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="img/fxMation-logo-light.svg">
    <img src="img/fxMation-logo.svg" alt="fxMation" width="420">
  </picture>
</h1>

<p align="center">
  <strong>AI automation for the fx-580VN X calculator and an open-source keycap font family for exams and lessons</strong>
</p>

<p align="center">
  <a href="plugins/fxMation/.claude-plugin/plugin.json"><img src="https://img.shields.io/badge/Version-v.0.12.23-2563EB?style=for-the-badge" alt="Version: v.0.12.23"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/License-MIT-16A34A?style=for-the-badge" alt="License: MIT"></a>
  <a href="keycaps/OFL.txt"><img src="https://img.shields.io/badge/Font-SIL_OFL_1.1-EA580C?style=for-the-badge" alt="Font: SIL OFL 1.1"></a>
  <img src="https://img.shields.io/badge/Windows-10_%7C_11-0078D6?style=for-the-badge" alt="Windows 10 | 11">
  <img src="https://img.shields.io/badge/C%2B%2B-20-00599C?style=for-the-badge&amp;logo=cplusplus&amp;logoColor=white" alt="C++20">
</p>
<p align="center">
  <a href="https://modelcontextprotocol.io"><img src="https://img.shields.io/badge/MCP-Server-1F2937?style=for-the-badge&amp;logo=modelcontextprotocol&amp;logoColor=white" alt="MCP Server"></a>
  <a href="https://claude.com/claude-code"><img src="https://img.shields.io/badge/Claude_Code-supported-D97757?style=for-the-badge&amp;logo=claude&amp;logoColor=white" alt="Claude Code"></a>
  <a href="https://antigravity.google"><img src="https://img.shields.io/badge/Antigravity-supported-4285F4?style=for-the-badge&amp;logo=googlegemini&amp;logoColor=white" alt="Antigravity"></a>
</p>

<p align="center">
  <a href="README.md"><b>Tiếng Việt</b></a> &nbsp;|&nbsp; <b>English</b>
</p>

<p align="center">
  <a href="#2-part-1-the-ai-plugin"><b>Part 1: fxMation Plugin</b></a> &nbsp;|&nbsp; <a href="#3-part-2-the-fxmation-keys-font"><b>Part 2: fxMation Keys Font</b></a>
</p>

> `fxMation` is an independent, non-commercial open-source project. It is **not** affiliated with, sponsored, or endorsed by CASIO COMPUTER CO., LTD. `CASIO` and `ClassWiz` are trademarks of CASIO COMPUTER CO., LTD. fxMation ships **no** emulator, ROM, font, or artwork from CASIO: to use the Plugin, you need your own legally installed **fx-580VN X Emulator**.

---

## 1. What is in this repository?

`fxMation` consists of **2 independent parts** — use both together or pick only the one you need:

| | Part 1: fxMation Plugin (`plugins/fxMation/`) | Part 2: `fxMation Keys` Font (`keycaps/`) |
|---|---|---|
| **What it does** | Lets an AI press keys on the fx-580VN X calculator: solve & verify problems, capture LCD screenshots, record GIF/MP4 animations, export PNG keylog sheets, and control everything in a local Dashboard | Type key names (`AC`, `SHIFT`, `sin`, `x^2`…) in Word, PowerPoint, or LaTeX and watch them turn into crisp calculator keycaps |
| **Requirements** | Windows 10/11, legally installed fx-580VN X Emulator, Claude Code or Antigravity | Just install the `.ttf` / `.otf` font files (no AI and no Emulator needed) |
| **Best for** | Teachers and students who want AI-driven calculator solutions, GIFs, videos, and visual guides | Anyone who just wants clean calculator keycaps in exams, handouts, and slides |
| **Go to details** | [Jump to Part 1 ↓](#2-part-1-the-ai-plugin) · [Full plugin guide](plugins/fxMation/README.md#english) | [Jump to Part 2 ↓](#3-part-2-the-fxmation-keys-font) · [121-key reference (PDF)](keycaps/KEYMAP_en.pdf) |

---

## 2. Part 1: The AI Plugin

The plugin connects **Claude Code** and **Antigravity** to the **fx-580VN X Emulator** on Windows via a native C++20 MCP server. The AI presses real keys and reads the actual LCD instead of guessing, while you keep full use of your mouse and keyboard (fxMation never modifies any Emulator file).

<table align="center">
  <tr>
    <td align="center"><img src="img/readme/demo-quadratic.gif" alt="Whole calculator: AI solving x² − 4x + 3 = 0" width="230"><br><sub><b>Whole calculator (GIF/MP4)</b>: keys light up as they are pressed</sub></td>
    <td align="center"><img src="img/readme/demo-quadratic-lcd.gif" alt="Screen only: x₁ = 3, x₂ = 1" width="430"><br><sub><b>LCD screen only</b>: compact, made for lesson slides</sub></td>
  </tr>
</table>

<p align="center">
  <img src="img/readme/demo-quadratic-keylog.jpg" alt="Keylog sheet: x² − 4x + 3 = 0, pressed keys and results x₁ = 3, x₂ = 1" width="560"><br>
  <sub><b>Lossless PNG keylog sheet</b>: problem on top, each row of keys paired with the screen it produced, ready for Word (all artwork drawn by fxMation)</sub>
</p>

### Step 1. Install the plugin

- **Claude Code** — type in chat, one line at a time:
  ```text
  /plugin marketplace add Vyhettien/fxMation
  /plugin install fxmation@fxmation-marketplace
  ```
- **Antigravity** — run in PowerShell (if Git is installed):
  ```powershell
  git clone https://github.com/Vyhettien/fxMation
  agy plugin install fxMation/plugins/fxMation
  ```
  *No Git installed?* Download the ZIP from GitHub (**Code → Download ZIP**), extract it to `C:\fxMation`, then run in PowerShell:
  ```powershell
  agy plugin install C:\fxMation\plugins\fxMation
  ```

### Step 2. First-time setup

Open a new session and say: **"Set up fxMation"** (the session-start hook also reminds automatically if `bin/` is not built yet).

- The AI checks your machine, asks once, and runs `setup\build.ps1 -InstallCompiler`.
- If no C++ compiler is installed, the script automatically downloads portable [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) into `%USERPROFILE%\tools` (no Administrator rights, no `PATH` edits) and builds all `.exe` binaries.
- When done, **restart Claude Code / Antigravity** and open the **fx-580VN X Emulator** (with no dialog open in it).
- For **MP4** output, install [ffmpeg](https://ffmpeg.org/); without it, PNG snapshots, GIFs, and PNG keylog sheets still work.

### Step 3. Ask in plain language

No commands to memorize — just describe what you want and the AI picks from **7 `fx-*` skills**:

| You tell the AI | What the AI does |
|---|---|
| *"Solve 2x² − 5x + 2 = 0 on the calculator"* | Presses keys on the Emulator, reads the screen, and explains every step (`/fx-calc`) |
| *"Check the answer to question 12 with the calculator"* | Tests the choices on the calculator and reports which is right (`/fx-calc`) |
| *"Record a GIF of the key presses for this problem"* | Creates a GIF (or MP4) of the screen with key captions (`/fx-capture`) |
| *"Make a key-press picture for my Word handout"* | Exports a lossless `.png` keylog sheet with each step and result screen (`/fx-keylog`) |
| *"Record the whole calculator in the background"* | Keeps the Emulator window off-screen while recording (`/fx-headless`) |
| *"Open the dashboard"* | Launches the local browser control panel (`/fx-dashboard`) |
| *"Switch angle unit to Radian / show settings"* | Views or updates calculator preferences (`/fx-setting`) |

### The Dashboard

Once set up, you can use the Dashboard **every day without opening a terminal**: say **"Open the dashboard"** (or pin a Desktop shortcut via `/fx-dashboard shortcut`), or double-click `plugins\fxMation\dashboard\fxMationDashboard.exe` to open it in your browser (`127.0.0.1`, local only):

![The fxMation dashboard](img/readme/dashboard-control-en.png)

- **Control:** clickable 50-key calculator, live LCD, visual Keylogger powered by `fxMation Keys` fonts (animated drag-and-drop, font-syntax key replacement, saved sequences), target subfolder picker, PNG snapshots, GIF/MP4/PNG keylog recording, and Headless toggle.
- **Library:** Grid/Table view, accent-insensitive search, open any existing folder on disk, create/rename/recycle subfolders, drag-and-drop or batch Move, and auto-split files into folders (by date, kind, or prefix).
- **AI:** run **Antigravity CLI (`agy`)** or **Claude Code CLI (`claude`)** directly, choose model & reasoning effort, **drag-and-drop or paste (`Ctrl+V`) problem screenshots, PDFs, Word (`.docx`), or text files** into the prompt, and view Formatted/Raw live responses.
- **Settings & System:** edit `fx-settings.json` (synced with `~/.fxmation/fx-settings.json` so settings survive plugin upgrades) and run environment health checks.

> Captures default to **`Documents\fxMation\captures`** and never overwrite existing files. You and the AI share one calculator cleanly through a cross-process lock.

**Full plugin documentation** (step-by-step setup, all 7 skills, 10 MCP tools, CLI, security, build & tests): see **[plugins/fxMation/README.md](plugins/fxMation/README.md#english)** ([Tiếng Việt](plugins/fxMation/README.md#tiếng-việt)).

---

## 3. Part 2: The `fxMation Keys` Font

Works **completely standalone** from the Plugin — just install the font on Windows to type calculator keys in Word, PowerPoint, LaTeX, or design tools like regular text: `AC`, `SHIFT`, `sin`, `x^2`, `1+2*3=` turn into keycaps automatically.

<p align="center">
  <img src="img/readme/demo-fonts-typing.gif" alt="Typing x^2-4x+3=a0SOLVE= in the 3 fxMation Keys fonts: text turns into keycaps" width="640"><br>
  <sub>Type <code>x^2-4x+3=a0SOLVE=</code> directly: each keycap appears as soon as its name is complete. Top to bottom: monochrome, color, dark background.</sub>
</p>

![fxMation Keys preview](keycaps/fxfontsPreview.png)

### Three font styles (121 keys, SIL OFL 1.1)

| Style | Font name | Files in [`keycaps/fonts/`](keycaps/fonts/) | Best for |
|---|---|---|---|
| **Monochrome** | `fxMation Keys` | `fxMation-Keys.ttf` / `.otf` | Black-and-white printouts, LaTeX, Illustrator |
| **Color (transparent)** | `fxMation Keys Color` | `fxMation-Keys-Color.ttf` / `.otf` | Word documents on white (auto-colored SHIFT/ALPHA/Base-N/Complex layers) |
| **Color (dark bg)** | `fxMation Keys Black-BG` | `fxMation-Keys-Black-BG.ttf` / `.otf` | PowerPoint slides, dark themes, online lessons |

Every one of the 121 keys is also exported as a standalone **SVG and transparent PNG** inside [`keycaps/img/`](keycaps/img/) when you prefer images over installing fonts.

### 3 steps in Word / PowerPoint

1. **Install the font:** open [`keycaps/fonts/`](keycaps/fonts/), right-click the `.ttf` files → **Install** (or **Install for all users**).
2. **Enable Ligatures in Word:** go to **Font → Advanced → Ligatures** and select **Standard Only** so multi-character names (`SHIFT`, `sin`, `sqrt`, `x^2`…) turn into keycaps.
3. **Type naturally (case-insensitive):** e.g. `1+2*3=`, `AC`, `MENU`, `sin`, `sqrt`, `pi`, `d/dx`, `A`, `x` (lowercase `e` is the constant `e`, uppercase `E` is variable `E`; wrap with braces like `{A}{C}` to avoid merging into `[AC]`).

> [!TIP]
> When sharing a Word or PowerPoint file with someone who has not installed the font, enable **File → Options → Save → Embed fonts in the file** so keycaps stay intact. In **Google Docs** or **WPS Office** (where `COLR`/ligatures support is limited), use the monochrome font or insert standalone images from [`keycaps/img/`](keycaps/img/).

**Full 121-key reference:** [KEYMAP_en.pdf](keycaps/KEYMAP_en.pdf) · [KEYMAP_en.md](keycaps/KEYMAP_en.md) · [KEYMAP_en.docx](keycaps/KEYMAP_en.docx) (Vietnamese: [KEYMAP.pdf](keycaps/KEYMAP.pdf) · [KEYMAP.md](keycaps/KEYMAP.md)).

---

## 4. Repository Structure

| Folder | Contents |
|---|---|
| [`plugins/fxMation/`](plugins/fxMation/) | **Part 1 — Plugin:** C++20 MCP server, capture CLI, local dashboard, 7 skills, per-mode AI guides, and built-in C++ artwork renderer |
| [`keycaps/`](keycaps/) | **Part 2 — Keycap fonts & icons:** 3 `fxMation Keys` fonts (`.ttf`/`.otf`), 121 SVG/PNG keycaps, `KEYMAP` references, and `OFL.txt` |
| [`img/`](img/) | fxMation logos and README illustrations |
| [`dev-tests/`](dev-tests/) | 13 C++20 test suites, `parity_check.py`, and runner (`dev-tests\run-tests.ps1`) |

---

## 5. Quick Troubleshooting

| Symptom | Fix |
|---|---|
| AI reports it cannot connect to the calculator | Open the **fx-580VN X Emulator**, close any open dialog inside it, then ask *"check the connection"* |
| Emulator window vanished (still running off-screen) | Say *"show the calculator window"*, or click **Show** in the Dashboard's Control tab |
| `the calculator is busy` | The other side (AI or Dashboard) is pressing keys; wait a few seconds and retry |
| MP4 recording is unavailable | Install [ffmpeg](https://ffmpeg.org/) on `PATH` and restart Claude Code / Antigravity |
| `fx_*` tools do not appear in Claude Code | Say *"Set up fxMation"*, then restart the session |
| Keys appear as plain letters in Word | Install the fonts from [`keycaps/fonts/`](keycaps/fonts/) and enable **Ligatures → Standard Only** |

---

## 6. License

- **Source code & `nlohmann/json`:** **MIT**, see [LICENSE](LICENSE).
- **`fxMation Keys` fonts and fxMation-drawn calculator face & icons:** **SIL Open Font License 1.1**, see [keycaps/OFL.txt](keycaps/OFL.txt). The fonts incorporate **Rajdhani** (`Copyright (c) 2014, Indian Type Foundry`) and **STIX Two** (`Copyright 2001-2021 The STIX Fonts Project Authors`), also under SIL OFL 1.1.

---

## 7. Contact

- **Email:** [xxorleans0@gmail.com](mailto:xxorleans0@gmail.com)
