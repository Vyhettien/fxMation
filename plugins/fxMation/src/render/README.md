# fxMation render assets (face & LCD icons)

Original artwork for the calculator face, its parts, the screen module and the 20 LCD status icons,
and the 100% C++ generator that draws them and embeds the face and icons into
`src/mcp/fxMation/src/capture/face_data.h`. Laid out like `keycaps/`: the pictures in `img/<group>/`,
named `<Name>_<group>_<kind>` (like `keycaps/img`'s `<Function>_<LAYER>_<Key>`), a preview sheet at
the top, the source in `src/`. Every picture is an SVG (vector source, lettering as outlines, no font
needed) plus a PNG rendered from the same geometry.

```text
render/
├── README.md
├── iconsPreview.svg / .png              # The 20 icons as one 192-dot status row (PNG at 6x, transparent)
├── img/
│   ├── face/                            # 644x1250 faces (opaque) and each kind of key (transparent)
│   │   ├── Calculator_face_full.*       # Full face with lettering, embedded as kFxMationFacePng
│   │   ├── Calculator_face_base.*       # Same case, body and screen, without any key
│   │   ├── Black_face_key.*             # 65x38 black function key
│   │   ├── Round_face_key.*             # 59x59 round key (SHIFT, ALPHA, MENU, ON) in its dark ring
│   │   ├── White_face_key.*             # 81x57 light key (digits, operators)
│   │   ├── Blue_face_key.*              # 81x57, DEL / AC colours
│   │   ├── Equals_face_key.*            # 81x57, = colours
│   │   └── DPad_face_key.*              # 196x136 cursor pad (d-pad)
│   ├── display/
│   │   └── Screen_display_lcd.*         # 478x248 screen module alone: bezel + LCD glass (transparent)
│   └── icons/                           # 20 icons, transparent background (ink only)
│       ├── <Name>_icon_<NN>.svg         # e.g. S_icon_00, Down_Arrow_icon_13 (viewBox in LCD dots)
│       ├── <Name>_icon_<NN>.png         # 1x: (last - first + 1) x 10 px
│       ├── <Name>_icon_<NN>@2x.png      # 2x
│       └── <Name>_icon_<NN>@3x.png      # 3x; all three embedded as kFxMationIcon<NN><Name>_{1,2,3}x
└── src/                                 # C++20, no third-party library, no browser
    ├── main.cpp                         # fxMation-render: writes everything above + face_data.h
    ├── face.*                           # Face layout and parts (keys, screen, cursor pad, labels)
    ├── icons.*                          # The 20 icons: strokes and shapes, two-colour rasterizer
    ├── ttf.*                            # TrueType reader (glyph outlines of fxMation Keys)
    ├── geometry.* / raster.*            # Vector scene; anti-aliased rasterizer (grey coverage, alpha)
    ├── svg.*                            # SVG writer for the same scene
    ├── png_encode.*                     # PNG encoder, RGB or RGBA (row filters + deflate)
    ├── header.*                         # face_data.h writer
    └── inspect_face.cpp                 # fxMation-inspect: the embedded face as the capture renderer sees it
```

All files under `img/`, `iconsPreview.*` and `face_data.h` are generated: never edit them by hand.

## Regenerate

From the repository root:

```powershell
# Draw face, parts, screen + icons, write img/ and iconsPreview.*, embed into face_data.h, then build the plugin
pwsh -NoProfile -File plugins\fxMation\setup\build.ps1 -Render

# Check that face_data.h matches the generator, and everything else
pwsh -NoProfile -File dev-tests\run-tests.ps1 -SkipBuild

# Optional: detected key shapes and KeyStrip caps on the new face
.\plugins\fxMation\bin\fxMation-inspect.exe dev-tests\tests\fixtures\vram_1plus2.bin $env:TEMP\fx-inspect
```

`fxMation-render.exe [--plugin <plugins\fxMation>] [--blank] [--no-embed]`: `--blank` draws the face
without lettering, `--no-embed` writes the files but leaves `face_data.h` alone. The lettering comes
from `src/keycaps/fonts/fxMation-Keys.ttf`.

## Rules the face must keep

The capture renderer reads the face, so these are requirements, not style:

- Keys inside their rectangles in `src/common/keys.inc` (the arrow petals too: Up/Down within x 274..371;
  a petal running past its rectangle must be over a quarter of that edge wide there, or it is cut); the LCD
  screen covers the dots at (130, 256) 384x126 and the icon row at y 237.
- Body flat (`#4B4D4C`); anything within 28 per channel of it (the dark rings) counts as body.
- Labels in the exact inks of `kLabelInk` (`render.cpp`), within the 30 rows above their key, not
  touching any key, with their middle over their key.
- Base-N / complex brackets end within 2 px of the letter inside them.
- Grey anti-aliasing only: colour fringes would read as red/blue labels. The rasterizer computes one
  coverage value per pixel, so it never makes them.

Key legends are sized one by one (`kLegendFit` in `src/face.cpp`) to the ink boxes measured on the
emulator's face; only those box sizes were measured.

With a blank face the video key strip has no lettering to cut from the face: its caps fall back to
the key names in a Windows font, and a SHIFT/ALPHA function shows the key's own name.

## Status icons

Order and meaning checked on the emulator (icon i is bit 0 of a VRAM row-0 byte, `kIconOffsets`):

| # | File | Lit when | # | File | Lit when |
|---|---|---|---|---|---|
| 0 | `S_icon_00` | SHIFT pressed | 10 | `E_icon_10` | Engineer Symbol on |
| 1 | `A_icon_01` | ALPHA pressed | 11 | `i_icon_11` | Complex, a+bi |
| 2 | `M_icon_02` | memory M is not 0 | 12 | `Angle_icon_12` | Complex, r∠θ |
| 3 | `STO_icon_03` | STO pressed | 13 | `Down_Arrow_icon_13` | not seen yet |
| 4 | `Math_icon_04` | Math input | 14 | `Left_icon_14` | not seen yet |
| 5–7 | `D_icon_05` / `R_icon_06` / `G_icon_07` | angle unit | 15 | `Down_icon_15` | menu screens |
| 8 | `FIX_icon_08` | Fix format | 16 | `Up_icon_16` | calculation history above |
| 9 | `SCI_icon_09` | Sci format | 17–19 | `Right_icon_17` `Pause_icon_18` `Sun_icon_19` | not seen yet |

Each icon is cropped to its LCD columns (`kIconCols` in `art.cpp`, `kIcons` in `src/icons.cpp`, which
must agree): the renderer copies only those columns, and `load_art` composes the 20 icons into one
strip per scale. Only dark pixels count, so the icons are two-level (8x8 samples per pixel, ink where
at least half are painted): ink opaque, everything else transparent. Transparent pixels keep the LCD
green as their colour, so the renderer's 24-bit WIC decode (alpha dropped) gets the two-colour icon
it expects; in the SVGs the cut-out letters (S, A, D, R, G) are mask holes. The letters are drawn as
strokes (no font), and the symbols (store arrow, radical, etc.) are original drawings.

## Licensing

Original artwork. Lettering comes from the project's `fxMation Keys` font (SIL OFL 1.1, built from
Rajdhani and STIX Two), as outlines without the key frames. No logo, brand or model name is drawn.

## Contact

- **Email:** [xxorleans0@gmail.com](mailto:xxorleans0@gmail.com)
