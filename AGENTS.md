# AGENTS.md — fxMation

Top-level guidance for AI coding agents working in the `fxMation` repository.
For plugin-specific architecture, build commands, and file maps, read the `AGENTS.md` inside each plugin folder.

## 1. Repository Layout

```text
fxMation/
├── .claude-plugin/marketplace.json   # Public plugin marketplace manifest
├── README.md / README_en.md          # Main documentation (Vietnamese default, English `_en`)
├── LICENSE                           # MIT license for repository code
├── img/                              # fxMation logo: fxMation-logo.vectorcraft (source) + SVG/PNG exports; SVG copies live in plugins/fxMation/img/ (keep 1:1)
│   └── readme/                       # README pictures: dashboard screenshots (Control, Gallery; vi + en; LCD blank, no Library thumbnails, no local paths)
│                                     # and the x² − 4x + 3 = 0 demos: demo-quadratic.gif (fx_record_device: rendered face + LCD), demo-quadratic-lcd.gif (fx_record: LCD only), demo-quadratic-keylog.jpg (fx_record jpg); demo-fonts-typing.gif (the 3 fxMation Keys fonts typing x^2-4x+3=a0SOLVE=, rendered in a browser).
│                                     # Only fxMation-rendered output, never a screenshot of the Emulator window
├── keycaps/                          # SIL OFL 1.1 keycap fonts (.ttf/.otf), 121 SVG/PNG icons, previews & KEYMAP*
├── dev-tests/                        # All C++ tests (tests/*.cpp, check.h, fixtures/) + run-tests.ps1; plugins ship no tests; `dev-tests/proxy/` is local-only (gitignored)
├── plugins/
│   ├── fxMation/                     # Public open-source plugin (direct Win32 mode) -> see plugins/fxMation/AGENTS.md
│   │   ├── dashboard/                # Generated control panel + render gallery (index.html still opens from file://); source in src/dashboard/ (HTTP/SSE server, web/), run by skills/fx-dashboard
│   │   └── src/render/               # 100% C++ generator: face + blank key parts (img/face), screen module (img/display), 20 transparent LCD icons (img/icons), src/; embeds into face_data.h
│   └── fxmation-proxy/               # Local-only private proxy plugin (gitignored) -> see plugins/fxmation-proxy/AGENTS.md
```

## 2. Shared Rules (Strict)

1. **IP & Privacy:** Never commit `plugins/fxmation-proxy/`, `plugins/fxMation/bin/`, `plugins/fxMation/src/mcp/*/build/`, `dev-tests/proxy/`, `dev-tests/build/`, or any proprietary CASIO/Microsoft assets (binaries, ROMs, installers, fonts, emulator screenshots).
2. **Naming:** Use `fxMation` for all public identifiers (`fxMation-mcp`, `fxMation-capture`, `fxmation://spec`, `fxmation://keys`). Mention `"CASIO fx-580VN X Emulator"` only as nominative compatibility prose with a non-affiliation disclaimer.
3. **Font Licensing (SIL OFL 1.1):** `fxMation Keys` (`Rajdhani` + `STIX Two` + original vectors) must keep verbatim upstream copyright notices in `OFL.txt`, `KEYMAP*.md`, and font `name` tables.
4. **Sync `keycaps/`:** Any edit to `keycaps/` (fonts, SVGs, PNGs, `fxfontsPreview.*`, `OFL.txt`, `KEYMAP*`) must be mirrored 1:1 to `plugins/fxMation/src/keycaps/` (and `plugins/fxmation-proxy/src/keycaps/` locally).
5. **Docs & Code:** Default root/keymap docs have no suffix (Vietnamese); English versions use `_en`. Write all code, comments, commits (`feat:`, `fix:`, `docs:`, `chore:`), and developer docs in English.
6. **Tests live in `dev-tests/`:** Never add test code or fixtures under `plugins/`. Run `pwsh -NoProfile -File dev-tests\run-tests.ps1` (proxy: `dev-tests\proxy\run-tests.ps1`, local only).
7. **Render is C++ only:** `plugins/fxMation/src/render/` holds generated assets (`img/face/`, `img/display/`, `img/icons/`, `iconsPreview.*`, named `<Name>_<group>_<kind>`) and their C++ generator (`src/`); add no `.py`/`.ps1` there. Never edit `face_data.h` or the generated assets by hand: change `render/src/` and run `pwsh -NoProfile -File plugins\fxMation\setup\build.ps1 -Render`.
8. **Verification:** Never claim a build or test passes without running it and confirming its output.
