<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="img/fxMation-logo-light.svg">
    <img src="img/fxMation-logo.svg" alt="fxMation" width="280">
  </picture>
</p>

# fxMation Keys — Keymap Reference (v1.101)

A **121-key calculator keycap font family** — type a key's label to render its button inline.  
Examples: `1+2*3=`, `SHIFT`, `SETUP`, `sin`, `sqrt`, `x^2`, `d/dx`, `Sigma`, `pi`, `[A]`.

## 1. Choose a Font Style

| Font | Files | Best For |
|---|---|---|
| **fxMation Keys** | `fonts/fxMation-Keys.ttf` / `.otf` | Black-and-white print, exam sheets, Word, LaTeX, Illustrator |
| **fxMation Keys Color** | `fonts/fxMation-Keys-Color.ttf` / `.otf` | White documents — layer-colored borders & labels with clear fill |
| **fxMation Keys Black-BG** | `fonts/fxMation-Keys-Black-BG.ttf` / `.otf` | PowerPoint slides and digital lessons with dark keycaps |

> **Included files:** `KEYMAP.md` / `.docx` / `.pdf` (Vietnamese), `KEYMAP_en.md` / `.docx` / `.pdf` (English), `fxfontsPreview.png` / `.svg` (visual chart of all 121 keys), `img/` (121 standalone SVG/PNG keycaps), `OFL.txt` (license).

## 2. How to Type

- **Type the key label directly:** `AC`, `MENU`, `sin-1`, `log_ab`, `10^`, `e^`, `A`, `x`, `i`…
- **Case-insensitive:** Auto-capitalized words (`Sin`, `Sqrt`, `Pi`, `Setup`) or `i` → `I` still map cleanly.  
  *Only exception:* lowercase `e` is Euler's `e`; uppercase `E` is memory variable `E`.
- **When to use `{braces}`:** Only in 3 cases:
  1. Separate adjacent keys that would merge: `{A}{C}` → `[A][C]` (instead of `[AC]`), `{x}{^}2` (instead of `[x²]`).
  2. Red ALPHA `x` key: type `{xa}`.
  3. ALPHA `Int` (integer part) key: type `{Int}` (bare `int` types the integral `∫` key).
- **Microsoft Word setup:** Open **Font → Advanced → Ligatures → Standard Only** so multi-letter labels convert automatically.
- **Compatibility:** Full color and ligatures work best in **Word / PowerPoint (Windows)** and modern browsers. In **Google Docs** or **WPS Office**, use monochrome `fxMation Keys` or insert standalone SVG/PNG keycaps from `img/`.

## 3. Component Copyrights & License (SIL OFL 1.1)

| Component | Version | Role | Copyright & License |
|---|---|---|---|
| **fxMation Keys / Color / Black-BG** | 1.101 | Keycap frames, color palettes, radicals, math boxes, OpenType tables | Copyright (c) 2026 fxMation Contributors (SIL OFL 1.1) |
| **Rajdhani** | 2.000 | Geometric sans-serif labels & digits (`SHIFT`, `MENU`, `0–9`, `sin`, `cos`…) | Copyright (c) 2014, Indian Type Foundry (SIL OFL 1.1) |
| **STIX Two Text (Italic)** | 2.13 | Bold italic math variables (`x`, `y`, `z`, `e`, `i`, `π`, `a–d`) | Copyright 2001-2021 The STIX Fonts Project Authors (SIL OFL 1.1) |
| **STIX Two Math** | 2.12 | Math operators & symbols (`∫`, `Σ`, `Π`, `⇔`, `∠`, `′`, `″`, `←`) | Copyright 2001-2021 The STIX Fonts Project Authors (SIL OFL 1.1) |

> Zero outlines or graphical assets from CASIO or Microsoft are used. Full license: `OFL.txt`.

## 4. Complete 121-Key Reference

| # | Keycap | Group | Key Name | Type Directly | Braced Form | Unicode PUA |
|---:|:---:|---|---|---|---|---|
| 1 | <img src="img/base/SHIFT_KEY.png" alt="SHIFT_KEY" height="26"> | `base` | `SHIFT_KEY` | `SHIFT` | `{SHIFT}` | `U+E000` |
| 2 | <img src="img/base/ALPHA_KEY.png" alt="ALPHA_KEY" height="26"> | `base` | `ALPHA_KEY` | `ALPHA` | `{ALPHA}` | `U+E001` |
| 3 | <img src="img/base/MENU_KEY.png" alt="MENU_KEY" height="26"> | `base` | `MENU_KEY` | `MENU` | `{MENU}` | `U+E002` |
| 4 | <img src="img/base/ON_KEY.png" alt="ON_KEY" height="26"> | `base` | `ON_KEY` | `ON` | `{ON}` | `U+E003` |
| 5 | <img src="img/base/Up_KEY.png" alt="Up_KEY" height="26"> | `base` | `Up_KEY` | `Up` | `{Up}` | `U+E004` |
| 6 | <img src="img/base/Down_KEY.png" alt="Down_KEY" height="26"> | `base` | `Down_KEY` | `Down` | `{Down}` | `U+E005` |
| 7 | <img src="img/base/Left_KEY.png" alt="Left_KEY" height="26"> | `base` | `Left_KEY` | `Left / <` | `{Left}` | `U+E006` |
| 8 | <img src="img/base/Right_KEY.png" alt="Right_KEY" height="26"> | `base` | `Right_KEY` | `Right / >` | `{Right}` | `U+E007` |
| 9 | <img src="img/base/OPTN_KEY.png" alt="OPTN_KEY" height="26"> | `base` | `OPTN_KEY` | `OPTN` | `{OPTN}` | `U+E008` |
| 10 | <img src="img/base/CALC_KEY.png" alt="CALC_KEY" height="26"> | `base` | `CALC_KEY` | `CALC` | `{CALC}` | `U+E009` |
| 11 | <img src="img/base/Integral_KEY.png" alt="Integral_KEY" height="26"> | `base` | `Integral_KEY` | `int / Integral` | `{Integral}` | `U+E00A` |
| 12 | <img src="img/base/x_KEY.png" alt="x_KEY" height="26"> | `base` | `x_KEY` | `x` | `{x}` | `U+E00B` |
| 13 | <img src="img/base/Fraction_KEY.png" alt="Fraction_KEY" height="26"> | `base` | `Fraction_KEY` | `d/c` | `{d/c}` | `U+E00C` |
| 14 | <img src="img/base/Square_Root_KEY.png" alt="Square_Root_KEY" height="26"> | `base` | `Square_Root_KEY` | `sqrt` | `{sqrt}` | `U+E00D` |
| 15 | <img src="img/base/x_Squared_KEY.png" alt="x_Squared_KEY" height="26"> | `base` | `x_Squared_KEY` | `x^2` | `{x^2}` | `U+E00E` |
| 16 | <img src="img/base/x_Power_KEY.png" alt="x_Power_KEY" height="26"> | `base` | `x_Power_KEY` | `^` | `{^}` | `U+E00F` |
| 17 | <img src="img/base/Log_Base_KEY.png" alt="Log_Base_KEY" height="26"> | `base` | `Log_Base_KEY` | `log_ab / logab` | `{log_ab}` | `U+E010` |
| 18 | <img src="img/base/ln_KEY.png" alt="ln_KEY" height="26"> | `base` | `ln_KEY` | `ln` | `{ln}` | `U+E011` |
| 19 | <img src="img/base/Negative_KEY.png" alt="Negative_KEY" height="26"> | `base` | `Negative_KEY` | `(-)` | `{(-)}` | `U+E012` |
| 20 | <img src="img/base/Degrees_Minutes_Seconds_KEY.png" alt="Degrees_Minutes_Seconds_KEY" height="26"> | `base` | `Degrees_Minutes_Seconds_KEY` | `dms / ''"` | `{dms}` | `U+E013` |
| 21 | <img src="img/base/x_Inverse_KEY.png" alt="x_Inverse_KEY" height="26"> | `base` | `x_Inverse_KEY` | `x^-1` | `{x^-1}` | `U+E014` |
| 22 | <img src="img/base/sin_KEY.png" alt="sin_KEY" height="26"> | `base` | `sin_KEY` | `sin` | `{sin}` | `U+E015` |
| 23 | <img src="img/base/cos_KEY.png" alt="cos_KEY" height="26"> | `base` | `cos_KEY` | `cos` | `{cos}` | `U+E016` |
| 24 | <img src="img/base/tan_KEY.png" alt="tan_KEY" height="26"> | `base` | `tan_KEY` | `tan` | `{tan}` | `U+E017` |
| 25 | <img src="img/base/STO_KEY.png" alt="STO_KEY" height="26"> | `base` | `STO_KEY` | `STO` | `{STO}` | `U+E018` |
| 26 | <img src="img/base/ENG_KEY.png" alt="ENG_KEY" height="26"> | `base` | `ENG_KEY` | `ENG` | `{ENG}` | `U+E019` |
| 27 | <img src="img/base/Left_Parenthesis_KEY.png" alt="Left_Parenthesis_KEY" height="26"> | `base` | `Left_Parenthesis_KEY` | `(` | `{(}` | `U+E01A` |
| 28 | <img src="img/base/Right_Parenthesis_KEY.png" alt="Right_Parenthesis_KEY" height="26"> | `base` | `Right_Parenthesis_KEY` | `)` | `{)}` | `U+E01B` |
| 29 | <img src="img/base/Standard_To_Decimal_KEY.png" alt="Standard_To_Decimal_KEY" height="26"> | `base` | `Standard_To_Decimal_KEY` | `S<>D / SD` | `{S<>D}` | `U+E01C` |
| 30 | <img src="img/base/Memory_Plus_KEY.png" alt="Memory_Plus_KEY" height="26"> | `base` | `Memory_Plus_KEY` | `M+` | `{M+}` | `U+E01D` |
| 31 | <img src="img/base/7_KEY.png" alt="7_KEY" height="26"> | `base` | `7_KEY` | `7` | `{7}` | `U+E01E` |
| 32 | <img src="img/base/8_KEY.png" alt="8_KEY" height="26"> | `base` | `8_KEY` | `8` | `{8}` | `U+E01F` |
| 33 | <img src="img/base/9_KEY.png" alt="9_KEY" height="26"> | `base` | `9_KEY` | `9` | `{9}` | `U+E020` |
| 34 | <img src="img/base/DEL_KEY.png" alt="DEL_KEY" height="26"> | `base` | `DEL_KEY` | `DEL` | `{DEL}` | `U+E021` |
| 35 | <img src="img/base/AC_KEY.png" alt="AC_KEY" height="26"> | `base` | `AC_KEY` | `AC` | `{AC}` | `U+E022` |
| 36 | <img src="img/base/4_KEY.png" alt="4_KEY" height="26"> | `base` | `4_KEY` | `4` | `{4}` | `U+E023` |
| 37 | <img src="img/base/5_KEY.png" alt="5_KEY" height="26"> | `base` | `5_KEY` | `5` | `{5}` | `U+E024` |
| 38 | <img src="img/base/6_KEY.png" alt="6_KEY" height="26"> | `base` | `6_KEY` | `6` | `{6}` | `U+E025` |
| 39 | <img src="img/base/Multiply_KEY.png" alt="Multiply_KEY" height="26"> | `base` | `Multiply_KEY` | `*` | `{*}` | `U+E026` |
| 40 | <img src="img/base/Divide_KEY.png" alt="Divide_KEY" height="26"> | `base` | `Divide_KEY` | `/` | `{/}` | `U+E027` |
| 41 | <img src="img/base/1_KEY.png" alt="1_KEY" height="26"> | `base` | `1_KEY` | `1` | `{1}` | `U+E028` |
| 42 | <img src="img/base/2_KEY.png" alt="2_KEY" height="26"> | `base` | `2_KEY` | `2` | `{2}` | `U+E029` |
| 43 | <img src="img/base/3_KEY.png" alt="3_KEY" height="26"> | `base` | `3_KEY` | `3` | `{3}` | `U+E02A` |
| 44 | <img src="img/base/Plus_KEY.png" alt="Plus_KEY" height="26"> | `base` | `Plus_KEY` | `+` | `{+}` | `U+E02B` |
| 45 | <img src="img/base/Minus_KEY.png" alt="Minus_KEY" height="26"> | `base` | `Minus_KEY` | `-` | `{-}` | `U+E02C` |
| 46 | <img src="img/base/0_KEY.png" alt="0_KEY" height="26"> | `base` | `0_KEY` | `0` | `{0}` | `U+E02D` |
| 47 | <img src="img/base/Decimal_Point_KEY.png" alt="Decimal_Point_KEY" height="26"> | `base` | `Decimal_Point_KEY` | `.` | `{.}` | `U+E02E` |
| 48 | <img src="img/base/Times_10_Power_x_KEY.png" alt="Times_10_Power_x_KEY" height="26"> | `base` | `Times_10_Power_x_KEY` | `*10^x / 10^x` | `{*10^x}` | `U+E02F` |
| 49 | <img src="img/base/Ans_KEY.png" alt="Ans_KEY" height="26"> | `base` | `Ans_KEY` | `Ans` | `{Ans}` | `U+E030` |
| 50 | <img src="img/base/Equals_KEY.png" alt="Equals_KEY" height="26"> | `base` | `Equals_KEY` | `=` | `{=}` | `U+E031` |
| 51 | <img src="img/shift/SETUP_SHIFT_MENU.png" alt="SETUP_SHIFT_MENU" height="26"> | `shift` | `SETUP_SHIFT_MENU` | `SETUP` | `{SETUP}` | `U+E032` |
| 52 | <img src="img/shift/SOLVE_SHIFT_CALC.png" alt="SOLVE_SHIFT_CALC" height="26"> | `shift` | `SOLVE_SHIFT_CALC` | `SOLVE` | `{SOLVE}` | `U+E033` |
| 53 | <img src="img/shift/Derivative_d_dx_SHIFT_Integral.png" alt="Derivative_d_dx_SHIFT_Integral" height="26"> | `shift` | `Derivative_d_dx_SHIFT_Integral` | `d/dx` | `{d/dx}` | `U+E034` |
| 54 | <img src="img/shift/Summation_Sigma_SHIFT_x.png" alt="Summation_Sigma_SHIFT_x" height="26"> | `shift` | `Summation_Sigma_SHIFT_x` | `Sigma` | `{Sigma}` | `U+E035` |
| 55 | <img src="img/shift/Mixed_Fraction_SHIFT_Fraction.png" alt="Mixed_Fraction_SHIFT_Fraction" height="26"> | `shift` | `Mixed_Fraction_SHIFT_Fraction` | `mixed` | `{mixed}` | `U+E036` |
| 56 | <img src="img/shift/Cube_Root_SHIFT_Square_Root.png" alt="Cube_Root_SHIFT_Square_Root" height="26"> | `shift` | `Cube_Root_SHIFT_Square_Root` | `cbrt` | `{cbrt}` | `U+E037` |
| 57 | <img src="img/shift/x_Cubed_SHIFT_x_Squared.png" alt="x_Cubed_SHIFT_x_Squared" height="26"> | `shift` | `x_Cubed_SHIFT_x_Squared` | `x^3` | `{x^3}` | `U+E038` |
| 58 | <img src="img/shift/Nth_Root_SHIFT_x_Power.png" alt="Nth_Root_SHIFT_x_Power" height="26"> | `shift` | `Nth_Root_SHIFT_x_Power` | `nroot` | `{nroot}` | `U+E039` |
| 59 | <img src="img/shift/10_Power_SHIFT_Log_Base.png" alt="10_Power_SHIFT_Log_Base" height="26"> | `shift` | `10_Power_SHIFT_Log_Base` | `10^` | `{10^}` | `U+E03A` |
| 60 | <img src="img/shift/e_Power_SHIFT_ln.png" alt="e_Power_SHIFT_ln" height="26"> | `shift` | `e_Power_SHIFT_ln` | `e^` | `{e^}` | `U+E03B` |
| 61 | <img src="img/shift/log_SHIFT_Negative.png" alt="log_SHIFT_Negative" height="26"> | `shift` | `log_SHIFT_Negative` | `log` | `{log}` | `U+E03C` |
| 62 | <img src="img/shift/FACT_SHIFT_Degrees_Minutes_Seconds.png" alt="FACT_SHIFT_Degrees_Minutes_Seconds" height="26"> | `shift` | `FACT_SHIFT_Degrees_Minutes_Seconds` | `FACT` | `{FACT}` | `U+E03D` |
| 63 | <img src="img/shift/x_Factorial_SHIFT_x_Inverse.png" alt="x_Factorial_SHIFT_x_Inverse" height="26"> | `shift` | `x_Factorial_SHIFT_x_Inverse` | `x!` | `{x!}` | `U+E03E` |
| 64 | <img src="img/shift/sin_Inverse_SHIFT_sin.png" alt="sin_Inverse_SHIFT_sin" height="26"> | `shift` | `sin_Inverse_SHIFT_sin` | `sin-1` | `{sin-1}` | `U+E03F` |
| 65 | <img src="img/shift/cos_Inverse_SHIFT_cos.png" alt="cos_Inverse_SHIFT_cos" height="26"> | `shift` | `cos_Inverse_SHIFT_cos` | `cos-1` | `{cos-1}` | `U+E040` |
| 66 | <img src="img/shift/tan_Inverse_SHIFT_tan.png" alt="tan_Inverse_SHIFT_tan" height="26"> | `shift` | `tan_Inverse_SHIFT_tan` | `tan-1` | `{tan-1}` | `U+E041` |
| 67 | <img src="img/shift/RECALL_SHIFT_STO.png" alt="RECALL_SHIFT_STO" height="26"> | `shift` | `RECALL_SHIFT_STO` | `RECALL` | `{RECALL}` | `U+E042` |
| 68 | <img src="img/shift/Engineering_Left_Arrow_SHIFT_ENG.png" alt="Engineering_Left_Arrow_SHIFT_ENG" height="26"> | `shift` | `Engineering_Left_Arrow_SHIFT_ENG` | `<-` | `{<-}` | `U+E043` |
| 69 | <img src="img/shift/Abs_SHIFT_Left_Parenthesis.png" alt="Abs_SHIFT_Left_Parenthesis" height="26"> | `shift` | `Abs_SHIFT_Left_Parenthesis` | `Abs` | `{Abs}` | `U+E044` |
| 70 | <img src="img/shift/Comma_SHIFT_Right_Parenthesis.png" alt="Comma_SHIFT_Right_Parenthesis" height="26"> | `shift` | `Comma_SHIFT_Right_Parenthesis` | `,` | `{,}` | `U+E045` |
| 71 | <img src="img/shift/Mixed_To_Improper_Fraction_SHIFT_Standard_To_Decimal.png" alt="Mixed_To_Improper_Fraction_SHIFT_Standard_To_Decimal" height="26"> | `shift` | `Mixed_To_Improper_Fraction_SHIFT_Standard_To_Decimal` | `ab/c` | `{ab/c}` | `U+E046` |
| 72 | <img src="img/shift/Memory_Minus_SHIFT_Memory_Plus.png" alt="Memory_Minus_SHIFT_Memory_Plus" height="26"> | `shift` | `Memory_Minus_SHIFT_Memory_Plus` | `M-` | `{M-}` | `U+E047` |
| 73 | <img src="img/shift/CONST_SHIFT_7.png" alt="CONST_SHIFT_7" height="26"> | `shift` | `CONST_SHIFT_7` | `CONST` | `{CONST}` | `U+E048` |
| 74 | <img src="img/shift/CONV_SHIFT_8.png" alt="CONV_SHIFT_8" height="26"> | `shift` | `CONV_SHIFT_8` | `CONV` | `{CONV}` | `U+E049` |
| 75 | <img src="img/shift/RESET_SHIFT_9.png" alt="RESET_SHIFT_9" height="26"> | `shift` | `RESET_SHIFT_9` | `RESET` | `{RESET}` | `U+E04A` |
| 76 | <img src="img/shift/INS_SHIFT_DEL.png" alt="INS_SHIFT_DEL" height="26"> | `shift` | `INS_SHIFT_DEL` | `INS` | `{INS}` | `U+E04B` |
| 77 | <img src="img/shift/OFF_SHIFT_AC.png" alt="OFF_SHIFT_AC" height="26"> | `shift` | `OFF_SHIFT_AC` | `OFF` | `{OFF}` | `U+E04C` |
| 78 | <img src="img/shift/nPr_SHIFT_Multiply.png" alt="nPr_SHIFT_Multiply" height="26"> | `shift` | `nPr_SHIFT_Multiply` | `nPr` | `{nPr}` | `U+E04D` |
| 79 | <img src="img/shift/nCr_SHIFT_Divide.png" alt="nCr_SHIFT_Divide" height="26"> | `shift` | `nCr_SHIFT_Divide` | `nCr` | `{nCr}` | `U+E04E` |
| 80 | <img src="img/shift/Pol_SHIFT_Plus.png" alt="Pol_SHIFT_Plus" height="26"> | `shift` | `Pol_SHIFT_Plus` | `Pol` | `{Pol}` | `U+E04F` |
| 81 | <img src="img/shift/Rec_SHIFT_Minus.png" alt="Rec_SHIFT_Minus" height="26"> | `shift` | `Rec_SHIFT_Minus` | `Rec` | `{Rec}` | `U+E050` |
| 82 | <img src="img/shift/Rnd_SHIFT_0.png" alt="Rnd_SHIFT_0" height="26"> | `shift` | `Rnd_SHIFT_0` | `Rnd` | `{Rnd}` | `U+E051` |
| 83 | <img src="img/shift/Random_Number_Ran_SHIFT_Decimal_Point.png" alt="Random_Number_Ran_SHIFT_Decimal_Point" height="26"> | `shift` | `Random_Number_Ran_SHIFT_Decimal_Point` | `Ran#` | `{Ran#}` | `U+E052` |
| 84 | <img src="img/shift/Pi_SHIFT_Times_10_Power_x.png" alt="Pi_SHIFT_Times_10_Power_x" height="26"> | `shift` | `Pi_SHIFT_Times_10_Power_x` | `pi` | `{pi}` | `U+E053` |
| 85 | <img src="img/shift/Percent_SHIFT_Ans.png" alt="Percent_SHIFT_Ans" height="26"> | `shift` | `Percent_SHIFT_Ans` | `%` | `{%}` | `U+E054` |
| 86 | <img src="img/shift/Approximately_Equal_SHIFT_Equals.png" alt="Approximately_Equal_SHIFT_Equals" height="26"> | `shift` | `Approximately_Equal_SHIFT_Equals` | `~= / ~` | `{~=}` | `U+E055` |
| 87 | <img src="img/alpha/Equals_ALPHA_CALC.png" alt="Equals_ALPHA_CALC" height="26"> | `alpha` | `Equals_ALPHA_CALC` | `=a` | `{=a}` | `U+E056` |
| 88 | <img src="img/alpha/Colon_ALPHA_Integral.png" alt="Colon_ALPHA_Integral" height="26"> | `alpha` | `Colon_ALPHA_Integral` | `:` | `{:}` | `U+E057` |
| 89 | <img src="img/alpha/Product_Pi_ALPHA_x.png" alt="Product_Pi_ALPHA_x" height="26"> | `alpha` | `Product_Pi_ALPHA_x` | `Prod` | `{Prod}` | `U+E058` |
| 90 | <img src="img/alpha/Divide_Remainder_ALPHA_Fraction.png" alt="Divide_Remainder_ALPHA_Fraction" height="26"> | `alpha` | `Divide_Remainder_ALPHA_Fraction` | `divR` | `{divR}` | `U+E059` |
| 91 | <img src="img/alpha/Recurring_Decimal_ALPHA_Square_Root.png" alt="Recurring_Decimal_ALPHA_Square_Root" height="26"> | `alpha` | `Recurring_Decimal_ALPHA_Square_Root` | `recur` | `{recur}` | `U+E05A` |
| 92 | <img src="img/alpha/A_ALPHA_Negative.png" alt="A_ALPHA_Negative" height="26"> | `alpha` | `A_ALPHA_Negative` | `A` | `{A}` | `U+E05B` |
| 93 | <img src="img/alpha/B_ALPHA_Degrees_Minutes_Seconds.png" alt="B_ALPHA_Degrees_Minutes_Seconds" height="26"> | `alpha` | `B_ALPHA_Degrees_Minutes_Seconds` | `B` | `{B}` | `U+E05C` |
| 94 | <img src="img/alpha/C_ALPHA_x_Inverse.png" alt="C_ALPHA_x_Inverse" height="26"> | `alpha` | `C_ALPHA_x_Inverse` | `C` | `{C}` | `U+E05D` |
| 95 | <img src="img/alpha/D_ALPHA_sin.png" alt="D_ALPHA_sin" height="26"> | `alpha` | `D_ALPHA_sin` | `D` | `{D}` | `U+E05E` |
| 96 | <img src="img/alpha/E_ALPHA_cos.png" alt="E_ALPHA_cos" height="26"> | `alpha` | `E_ALPHA_cos` | `E` | `{E}` | `U+E05F` |
| 97 | <img src="img/alpha/F_ALPHA_tan.png" alt="F_ALPHA_tan" height="26"> | `alpha` | `F_ALPHA_tan` | `F` | `{F}` | `U+E060` |
| 98 | <img src="img/alpha/x_ALPHA_Left_Parenthesis.png" alt="x_ALPHA_Left_Parenthesis" height="26"> | `alpha` | `x_ALPHA_Left_Parenthesis` | `{xa}` | `{xa}` | `U+E061` |
| 99 | <img src="img/alpha/y_ALPHA_Right_Parenthesis.png" alt="y_ALPHA_Right_Parenthesis" height="26"> | `alpha` | `y_ALPHA_Right_Parenthesis` | `y` | `{y}` | `U+E062` |
| 100 | <img src="img/alpha/z_ALPHA_Standard_To_Decimal.png" alt="z_ALPHA_Standard_To_Decimal" height="26"> | `alpha` | `z_ALPHA_Standard_To_Decimal` | `z` | `{z}` | `U+E063` |
| 101 | <img src="img/alpha/M_ALPHA_Memory_Plus.png" alt="M_ALPHA_Memory_Plus" height="26"> | `alpha` | `M_ALPHA_Memory_Plus` | `M` | `{M}` | `U+E064` |
| 102 | <img src="img/alpha/UNDO_ALPHA_DEL.png" alt="UNDO_ALPHA_DEL" height="26"> | `alpha` | `UNDO_ALPHA_DEL` | `UNDO` | `{UNDO}` | `U+E065` |
| 103 | <img src="img/alpha/GCD_ALPHA_Multiply.png" alt="GCD_ALPHA_Multiply" height="26"> | `alpha` | `GCD_ALPHA_Multiply` | `GCD` | `{GCD}` | `U+E066` |
| 104 | <img src="img/alpha/LCM_ALPHA_Divide.png" alt="LCM_ALPHA_Divide" height="26"> | `alpha` | `LCM_ALPHA_Divide` | `LCM` | `{LCM}` | `U+E067` |
| 105 | <img src="img/alpha/Int_ALPHA_Plus.png" alt="Int_ALPHA_Plus" height="26"> | `alpha` | `Int_ALPHA_Plus` | `{Int}` | `{Int}` | `U+E068` |
| 106 | <img src="img/alpha/Intg_ALPHA_Minus.png" alt="Intg_ALPHA_Minus" height="26"> | `alpha` | `Intg_ALPHA_Minus` | `Intg` | `{Intg}` | `U+E069` |
| 107 | <img src="img/alpha/RanInt_ALPHA_Decimal_Point.png" alt="RanInt_ALPHA_Decimal_Point" height="26"> | `alpha` | `RanInt_ALPHA_Decimal_Point` | `RanInt` | `{RanInt}` | `U+E06A` |
| 108 | <img src="img/alpha/e_ALPHA_Times_10_Power_x.png" alt="e_ALPHA_Times_10_Power_x" height="26"> | `alpha` | `e_ALPHA_Times_10_Power_x` | `e` | `{e}` | `U+E06B` |
| 109 | <img src="img/alpha/PreAns_ALPHA_Ans.png" alt="PreAns_ALPHA_Ans" height="26"> | `alpha` | `PreAns_ALPHA_Ans` | `PreAns` | `{PreAns}` | `U+E06C` |
| 110 | <img src="img/basen/DEC_BASEN_x_Squared.png" alt="DEC_BASEN_x_Squared" height="26"> | `basen` | `DEC_BASEN_x_Squared` | `DEC` | `{DEC}` | `U+E06D` |
| 111 | <img src="img/basen/HEX_BASEN_x_Power.png" alt="HEX_BASEN_x_Power" height="26"> | `basen` | `HEX_BASEN_x_Power` | `HEX` | `{HEX}` | `U+E06E` |
| 112 | <img src="img/basen/BIN_BASEN_Log_Base.png" alt="BIN_BASEN_Log_Base" height="26"> | `basen` | `BIN_BASEN_Log_Base` | `BIN` | `{BIN}` | `U+E06F` |
| 113 | <img src="img/basen/OCT_BASEN_ln.png" alt="OCT_BASEN_ln" height="26"> | `basen` | `OCT_BASEN_ln` | `OCT` | `{OCT}` | `U+E070` |
| 114 | <img src="img/basen/A_BASEN_Negative.png" alt="A_BASEN_Negative" height="26"> | `basen` | `A_BASEN_Negative` | `[A]` | `{[A]}` | `U+E071` |
| 115 | <img src="img/basen/B_BASEN_Degrees_Minutes_Seconds.png" alt="B_BASEN_Degrees_Minutes_Seconds" height="26"> | `basen` | `B_BASEN_Degrees_Minutes_Seconds` | `[B]` | `{[B]}` | `U+E072` |
| 116 | <img src="img/basen/C_BASEN_x_Inverse.png" alt="C_BASEN_x_Inverse" height="26"> | `basen` | `C_BASEN_x_Inverse` | `[C]` | `{[C]}` | `U+E073` |
| 117 | <img src="img/basen/D_BASEN_sin.png" alt="D_BASEN_sin" height="26"> | `basen` | `D_BASEN_sin` | `[D]` | `{[D]}` | `U+E074` |
| 118 | <img src="img/basen/E_BASEN_cos.png" alt="E_BASEN_cos" height="26"> | `basen` | `E_BASEN_cos` | `[E]` | `{[E]}` | `U+E075` |
| 119 | <img src="img/basen/F_BASEN_tan.png" alt="F_BASEN_tan" height="26"> | `basen` | `F_BASEN_tan` | `[F]` | `{[F]}` | `U+E076` |
| 120 | <img src="img/complex/Imaginary_i_COMPLEX_ENG.png" alt="Imaginary_i_COMPLEX_ENG" height="26"> | `complex` | `Imaginary_i_COMPLEX_ENG` | `i` | `{i}` | `U+E077` |
| 121 | <img src="img/complex/Angle_COMPLEX_SHIFT_ENG.png" alt="Angle_COMPLEX_SHIFT_ENG" height="26"> | `complex` | `Angle_COMPLEX_SHIFT_ENG` | `angle` | `{angle}` | `U+E078` |
