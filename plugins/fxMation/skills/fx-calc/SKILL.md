---
name: fx-calc
description: Compute or solve math problems on the CASIO fx-580VN X Emulator through the fxMation MCP server (press keys, read the LCD). Use when the user asks to calculate, solve an equation, check true/false statements of an exam question, convert bases, work with complex numbers, vectors, statistics, or a value table "on the calculator" / "bằng máy tính" / "bấm máy", or invokes /fx-calc.
argument-hint: '<expression or problem, e.g. "2x² − 5x + 2 = 0">'
---

# fx-calc

Solve `$ARGUMENTS` (or the user's message) on the live **fx-580VN X Emulator** via `fxMation` MCP tools, then report the answer and exact key sequence. Reply in the user's language (Vietnamese when the user writes in Vietnamese).

## Resources & Tools

- **Config (`fxmation://config`):** Read before the first calculation (`ReadMcpResourceTool`, server `plugin:fxmation:fxMation`, or `fxMation` if registered manually). It holds user preferences (`config/fx-settings.json` — SETUP defaults, `setup.restore`, menu language, variable clear/preset/report; see `fxmation://guide/setup` section 0), **not** live calculator state.
- **Guides (`fxmation://guide`, `fxmation://guide/<name>`):** Emulator-verified sequences in `src/guide/fxMation-*.md` (read directly if MCP resources are unavailable). Start with `fxmation://guide`, then the mode needed: `setup`, `constants`, `optn`, `mode-calculate`, `mode-calculate-solve`, `mode-calculate-calculus`, `mode-complex`, `mode-base-n`, `mode-matrix`, `mode-vector`, `mode-statistics`, `mode-distribution`, `mode-table`, `mode-equation`, `mode-inequality`, `mode-verify`, `mode-ratio`.
- **Tools** (`mcp__plugin_fxmation_fxMation__fx_*` or `mcp__fxMation__fx_*`): `fx_status`, `fx_press`, `fx_screen`, `fx_wait_idle`, `fx_reset`, `fx_read_memory`, `fx_snapshot`, `fx_record`, `fx_record_device`, `fx_headless`. Missing tools → run `/fx-setup` and restart the session.

## Procedure

1. **Check connection:** `fx_status`. If disconnected, ask the user to open the Emulator (any window size, Normal or Fit, no dialog open) and retry. Never guess without the calculator.
2. **Read screen & record initial state:** `fx_screen`.
   - `Math` lit = natural input (templates with boxes). Matrix, Vector, Statistics, and Distribution always use linear input (close functions with `)`).
   - `D`/`R`/`G` = angle unit. **Calculus (`d/dx`, `∫`, limits) and trig with `π` require Radian:** `AC SHIFT MENU 2 2 AC` (tell the user).
   - `FIX`/`SCI` = rounded display (e.g. Fix 3 shows `2.479683948` as `2.480`). Switch to Norm 1 unless rounding is wanted.
   - **Record the original state** (icons + measured number format below) so you can restore it when `setup.restore` is `true`. Apply any setting differing from `setup.*` using only verified keys (`AC` before & after):

   | Setting | Keys |
   |---|---|
   | MathI/MathO, MathI/DecO, LineI/LineO, LineI/DecO | `SHIFT MENU 1 1` / `1 2` / `1 3` / `1 4` |
   | Degree, Radian, Gradian | `SHIFT MENU 2 1` / `2 2` / `2 3` |
   | Norm 1, Norm 2, Fix n, Sci n | `SHIFT MENU 3 3 1` / `3 3 2` / `3 1 n` / `3 2 n` |
   | Fraction d/c, ab/c | `SHIFT MENU Down 1 2` / `Down 1 1` |
   | Complex a+bi, r∠θ | `SHIFT MENU Down 2 1` / `Down 2 2` |
   | Statistics Freq On, Off | `SHIFT MENU Down 3 1` / `Down 3 2` |
   | Decimal Mark Dot, Comma | `SHIFT MENU Down Down 3 1` / `Down Down 3 2` |

   **Measure hidden number format (never guess; overwrites `Ans` — note if relevant):**

   | Indicator | Keys (Calculate mode) | Read |
   |---|---|---|
   | `FIX` lit | `AC SHIFT *10^x SHIFT =` (π) | decimals: `3.`=Fix 0, `3.142`=Fix 3, `3.14159`=Fix 5, `3.141592654`=Fix 9 |
   | `SCI` lit | `AC SHIFT *10^x SHIFT =` (π) | sig figs: `3.142×10⁰`=Sci 4; 10 digits `3.141592654×10⁰`=Sci 0 |
   | neither | `AC 1 / 1 0 0 0 SHIFT =` | `1×10⁻³`=Norm 1, `0.001`=Norm 2 |

   *(Other settings: `fxmation://guide/setup` §2. `1÷3 → 0.333…` means Input/Output is not MathI/MathO. Return from another mode via `AC MENU 1`.)*
3. **Plan keys** (one key per array item) before pressing.
4. **Press & read:** `fx_press` (start with `AC` for a fresh expression). Returns LCD PNG (input top, result bottom-right). If hard to read, call `fx_screen` with `scale` up to `8` or `ascii`.
5. **Wait when needed:** call `fx_wait_idle` after heavy ops (`∫`, `SOLVE`, `d/dx` tables) and after mode/menu changes so keys aren't dropped during redraw (`AC` interrupts; inspect screen before re-pressing if "not accepted").
6. **Sanity-check & recover:** cross-check mentally/symbolically. On syntax/math error: `AC`, fix (usually missing `)` or `Right`), retry. After 2 failed attempts, show screen & sequence to the user instead of looping.
7. **Restore state:** if `setup.restore` is `true`, revert every changed setting to step 2's recorded state and verify icons; otherwise keep `setup.*`.
8. **Report:** answer first, one-line key sequence second, caveats last.

*Only call `fx_reset` if stuck or requested: resets CPU (~3 s blank; tool waits until ready; retry if it reports "did not restart").*

## Exam Tactics (THPT)

- **True/False:** compute `left − right` (`0` = true) or `CALC` formula in `x` at 2–3 ordinary points; Verify mode prints `True`/`False`. Report each statement separately with its keys and screen value.
- **Short answer:** read exact form first (fraction, `√`, `π`), then `S<>D` or `SHIFT =` to round. Limits like `4.000001` / `0.4999999996` mean `4` / `0.5`. Part III answers are ≤ 4 characters (`2016`, `1,04`).
- **Tables only sample steps:** locate behavior in Table, then confirm exact values with `SOLVE`, `CALC`, subtraction, and endpoint checks.

## Key Names & Rules

50 keys (case-insensitive, brackets optional, 1 item per key):
```
SHIFT ALPHA MENU ON Up Down Left Right OPTN CALC Integral x
d/c "Square Root" x^2 ^ log(a,b) ln
(-) ''" x^-1 sin cos tan
STO ENG ( ) S<>D M+
7 8 9 DEL AC   4 5 6 * /   1 2 3 + -   0 . *10^x Ans =
```
Aliases: `×`/`mul`/`times`→`*`; `÷`/`div`→`/`; `−`/`minus`→`-`; `plus`→`+`; `√`/`sqrt`→`Square Root`; `exe`/`equals`/`enter`→`=`; `neg`→`(-)`; `exp`/`x10`→`*10^x`; `sd`→`S<>D`; `∫`/`integral`/`int`→`Integral`; `inv`→`x^-1`; `↑↓←→`→arrows.

- `SHIFT`/`ALPHA` are separate preceding presses (`["SHIFT","sin"]` = `sin⁻¹`). Digits go one by one (`1000` → `"1","0","0","0"`).
- `(-)` = unary minus; `-` = subtract; `x` = variable; `*` = multiply. Implicit multiplication binds tighter than `÷` (`6 / 2 ( 1 + 2 )` = `1`).
- `sin`, `cos`, `tan`, `ln`, `Int(` open `(` — close with `)`. Math templates (`Square Root`, `^`, `d/c`, `Integral`, `log(a,b)`, `Abs`, `Σ`) need one `Right` per box exited (`√4+5` = `Square Root 4 Right + 5`).
- Max **64 keys** per `fx_press`; split longer runs and send sequentially.

| Function | Keys | Function | Keys |
|---|---|---|---|
| `π` / `e` | `SHIFT *10^x` / `ALPHA *10^x` | `e^□` / `10^□` | `SHIFT ln` / `SHIFT log(a,b)` |
| `logₐb` | `log(a,b)` base `Right` arg `Right` | `log₁₀(` | `SHIFT (-)` |
| `d/dx` | `SHIFT Integral` f `Right` point | `∫` | `Integral` f `Right` lo `Right` hi |
| `Σ` / `Π` | `SHIFT x` / `ALPHA x`: term `Right` lo `Right` hi | `Abs` | `SHIFT (` |
| `nPr` / `nCr` / `x!` | `SHIFT *` / `SHIFT /` / `SHIFT x^-1` | `Int` / `Intg` | `ALPHA +` / `ALPHA -` |
| `GCD` / `LCM` | `ALPHA *` / `ALPHA /` | prime factors | `SHIFT ''"` |
| `=` (equation) | `ALPHA CALC` | `SOLVE` | `SHIFT CALC` |
| comma | `SHIFT )` | decimal (`≈`) | `SHIFT =` |

Variables: `A` `ALPHA (-)`, `B` `ALPHA ''"`, `C` `ALPHA x^-1`, `D` `ALPHA sin`, `E` `ALPHA cos`, `F` `ALPHA tan`, `y` `ALPHA )`, `z` `ALPHA S<>D`, `M` `ALPHA M+`. Store last result in `A`: `STO (-)` (no `ALPHA`). `S<>D` cycles fraction → recurring decimal → decimal.

**Modes (`MENU` + key):** `1` Calculate, `2` Complex, `3` Base-N, `4` Matrix, `5` Vector, `6` Statistics, `7` Distribution, `8` Table, `9` Equation/Func, `(-)` Inequality, `''"` Verify, `x^-1` Ratio. On sub-setup screens use `AC MENU 1`. Menu choices/sizes take 1 digit with no `=`.

## Verified Recipes (`fxmation://guide/<mode>` for more)

### Functions & Calculus (Radian; `f(x) = 2cos x + x`)

| Task | Keys | Screen |
|---|---|---|
| `f(0)`, `f(π/2)` | `AC 2 cos x ) + x CALC 0 = =`, `CALC SHIFT *10^x / 2 = =` | `2`, `½π` |
| `f′(2)` of `3x²−5x+2` | `AC SHIFT Integral 3 x x^2 - 5 x + 2 Right 2 =` | `7` |
| Check `f′=2sin x+1` | `AC SHIFT Integral 2 cos x ) + x Right x Right - ( 2 sin x ) + 1 )`, `CALC 1 = =` | `−3.365883939` (false) |
| Root `1−2sin x=0` | `AC 1 - 2 sin x ) SHIFT CALC 0 . 5 = =` | `x=0.5235987756, L−R=0` |
| Table on `[0; π/2]` | `MENU 8 AC 2 cos x ) + x = =`, `0 = SHIFT *10^x / 2 = SHIFT *10^x / 1 2 = =` | 7 rows |
| Cubic roots/extrema | `MENU 9 2 3 1 = (-) 1 = (-) 4 = 1 = =`, `=`… | `x₁ x₂ x₃`, Max/Min |
| `lim x→2 (x²−4)/(x−2)` | `AC d/c x x^2 - 4 Down x - 2 Right`, `CALC 2 + 1 *10^x (-) 6 = =` | `4.000001` → `4` |
| `F(5)`, `F′=2/√(2x−1)`, `F(1)=2` | `AC 2 + Integral d/c 2 Down Square Root 2 x - 1 Right Right Right 1 Right 5 =` | `6` |
| `π∫₀¹(2(x−1)eˣ)²` | `AC SHIFT *10^x Integral ( 2 ( x - 1 ) SHIFT ln x Right ) x^2 Right 0 Right 1 =` | `7.505441089` |

- `CALC`/`SOLVE` need `=` twice (confirm value, then compute).
- **Avoid `SOLVE` on `d/dx` templates** (unreliable — differentiate by hand, verify with `d/dx`, then `SOLVE`).
- `SOLVE` solves the highlighted variable at final `=`: `x³−3x+A`, `SHIFT CALC 0 = 1 = Up =` solves `x` with `A=1`.

### Equations, Inequalities, Sequences, Stats, Complex, Vectors, Matrices, Base-N

| Task | Keys | Screen |
|---|---|---|
| `3^(x−1)=27` | `AC 3 ^ x - 1 Right ALPHA CALC 2 7 SHIFT CALC 0 = =` | `x = 4` |
| `2x²−5x+2=0` | `MENU 9 2 2 2 = (-) 5 = 2 = =`, `=` | `2`, `1/2` |
| `x+y=3, x−y=1` | `MENU 9 1 2 1 = 1 = 3 = 1 = (-) 1 = 1 = =`, `=` | `x=2, y=1` |
| `x³−6x²+11x−6<0` | `MENU (-) 3 2 1 = (-) 6 = 1 1 = (-) 6 = =` (`1:>0 2:<0 3:≥0 4:≤0`) | `x<1, 2<x<3` |
| `Σx² (1..10)` / `Πx (1..6)` | `AC SHIFT x x x^2 Right 1 Right 1 0 =` / `AC ALPHA x x Right 1 Right 6 =` | `385` / `720` |
| `10P4`, `10C4`, `5!` | `AC 1 0 SHIFT * 4 =`, `SHIFT /`, `AC 5 SHIFT x^-1 =` | `5040`, `210`, `120` |
| Normal CD `−1..1`, `σ=1,μ=0` | `MENU 7 2 (-) 1 = 1 = 1 = 0 = =` | `0.6826894921` |
| Binomial `P(X≤2)`, `N=4,p=0.5` | `MENU 7 Down 1 2 2 = 4 = 0 . 5 = =` | `0.6875` |
| 1-var `2, 4, 6` | `MENU 6 1 2 = 4 = 6 = OPTN 3` | `x̄=4, σx=1.632…` |
| `(1+2i)(3−i)` | `MENU 2 AC ( 1 + 2 ENG ) * ( 3 - ENG ) =` (`ENG`=`i`) | `5+5i` |
| Vectors `A(1,2,3)`, `B(4,5,6)` | `MENU 5 1 3 1 = 2 = 3 = AC OPTN 1 2 3 4 = 5 = 6 = AC` | `A·B=32`, `A×B=(−3,6,−3)` |
| `det[[1,2],[3,4]]` | `MENU 4 1 2 2 1 = 2 = 3 = 4 = AC OPTN Down 2 OPTN 3 ) =` | `−2` |
| `255` HEX/BIN/OCT/DEC | `MENU 3 AC 2 5 5 =`, then `^` HEX, `log(a,b)` BIN, `ln` OCT, `x^2` DEC | `000000FF`…`255` |

## Do Not

- Never report a number not read from the calculator screen in this session.
- Never leave the calculator in a special mode or altered setting (finish with `AC MENU 1`, restore angle/Freq/Fix).
- Never use `fx_read_memory` for normal math; never screenshot the OS window or move the mouse.
