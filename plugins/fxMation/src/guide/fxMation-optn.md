# fx-580VN X: the OPTN key in every mode

`OPTN` opens the function menu of the current mode. Every menu below was read on the Emulator on
2026-12-18; recipes were run there unless marked *(manual)*.

## 1. How OPTN menus work

- A menu shows up to 4 lines (or a grid); pick an item with its digit. Items after 9 are labelled `A`,
  `B`… and chosen with `(-)`, `''"` (no `ALPHA`).
- `Down` shows the next page and wraps back to page 1; `Up` from page 1 shows the **last** page. A bar
  at the right edge means there are more pages. `AC` closes a menu (the expression stays).
- The **last page is always** `1` Hyperbolic Func, `2` Angle Unit, `3` Engineer Symbol (in every mode
  except Base-N). So in any special mode: hyperbolic = `OPTN Up 1`, angle unit = `OPTN Up 2`, engineer
  symbol = `OPTN Up 3`. In Calculate there is only that page: `OPTN 1/2/3`. (Blogs that say `OPTN Left`
  are wrong.)
- The same command can have a different number on another screen (Statistics editor vs calc line), so
  read the menu before pressing the next digit.
- `SHIFT OPTN` does nothing on this model. While a menu is open the status icons are not drawn.

## 2. Menus by mode

| Mode / screen | Page 1 | Page 2 (`Down`) | Last page |
|---|---|---|---|
| Calculate `MENU 1` | `1` Hyperbolic Func `2` Angle Unit `3` Engineer Symbol | – | (the same page) |
| Complex `MENU 2` | `1` Argument `2` Conjugate `3` Real Part `4` Imaginary Part | `1` ▶r∠θ `2` ▶a+bi | Hyp / Angle / Eng (page 3) |
| Base-N `MENU 3` | `1` Neg `2` Not `3` and `4` or `5` xor `6` xnor | `1` d `2` h `3` b `4` o | – (no hyperbolic page) |
| Matrix, calc line (`MENU 4 AC`) | `1` Define Matrix `2` Edit Matrix `3` MatA `4` MatB `5` MatC `6` MatD | `1` MatAns `2` Determinant `3` Transposition `4` Identity | Hyp / Angle / Eng (page 3) |
| Matrix editor | `1` Define Matrix `2` Edit Matrix `3` Matrix Calc | Hyp / Angle / Eng | |
| Vector, calc line (`MENU 5 AC`) | `1` Define Vector `2` Edit Vector `3` VctA `4` VctB `5` VctC `6` VctD | `1` VctAns `2` Dot Product `3` Angle `4` Unit Vector | Hyp / Angle / Eng (page 3) |
| Vector editor | `1` Define Vector `2` Edit Vector `3` Vector Calc | Hyp / Angle / Eng | |
| Statistics editor, 1-variable | `1` Select Type `2` Editor `3` 1-Variable Calc `4` Statistics Calc | Hyp / Angle / Eng | |
| Statistics editor, 2-variable | `1` Select Type `2` Editor `3` 2-Variable Calc `4` Regression Calc | `1` Statistics Calc | Hyp / Angle / Eng (page 3) |
| Statistics calc line, 1-variable (`AC`) | `1` Select Type `2` 1-Variable Calc `3` Data | `1` Summation `2` Variable `3` Min/Max `4` Norm Dist | Hyp / Angle / Eng (page 3) |
| Statistics calc line, 2-variable | `1` Select Type `2` 2-Variable Calc `3` Regression Calc `4` Data | `1` Summation `2` Variable `3` Min/Max `4` Regression | Hyp / Angle / Eng (page 3) |
| Distribution input screen (`MENU 7 1`) | `1` Select Type | Hyp / Angle / Eng | |
| Table, f(x) editor | Hyp / Angle / Eng (one page) | | |
| Equation/Func, coefficient editor | `1` Simul Equation `2` Polynomial | Hyp / Angle / Eng | |
| Inequality editor | `1` Polynomial | Hyp / Angle / Eng | |
| Verify | `1` = `2` ≠ `3` > `4` < `5` ≥ `6` ≤ | Hyp / Angle / Eng | |
| Ratio editor | `1` Select Type | Hyp / Angle / Eng | |

On the mode's own type menus (MENU 7 list, MENU 9 type menu) OPTN does nothing.

### Sub-menus

| Path | Items |
|---|---|
| Hyperbolic Func | `1` sinh `2` cosh `3` tanh `4` sinh⁻¹ `5` cosh⁻¹ `6` tanh⁻¹ |
| Angle Unit | `1` ° `2` ʳ `3` ᵍ (marks the number before it) |
| Engineer Symbol | `1` m `2` μ `3` n `4` p `5` f `6` k `7` M `8` G `9` T `(-)` P `''"` E |
| Statistics Select Type | `1` 1-Variable `2` y=a+bx `3` y=a+bx+cx² `4` y=a+b·ln(x); `Down`: `1` y=a·e^(bx) `2` y=a·b^x `3` y=a·x^b `4` y=a+b/x |
| 1-variable Summation / Variable | `1` Σx `2` Σx² / `1` x̄ `2` σ²x `3` σx `4` s²x `5` sx `6` n |
| 1-variable Min/Max / Norm Dist | `1` min(x) `2` Q₁ `3` Med `4` Q₃ `5` max(x) / `1` P( `2` Q( `3` R( `4` ▶t |
| 2-variable Summation | `1` Σx `2` Σx² `3` Σy `4` Σy² `5` Σxy `6` Σx³ `7` Σx²y `8` Σx⁴ |
| 2-variable Variable | `1` x̄ `2` σ²x `3` σx `4` s²x `5` sx `6` n `7` ȳ `8` σ²y; `Down`: `1` σy `2` s²y `3` sy |
| 2-variable Min/Max | `1` min(x) `2` max(x) `3` min(y) `4` max(y) (no quartiles) |
| Regression, linear (and other 2-coefficient types) | `1` a `2` b `3` r `4` x̂ `5` ŷ |
| Regression, quadratic y=a+bx+cx² | `1` a `2` b `3` c `4` x̂₁ `5` x̂₂ `6` ŷ (no r) |

## 3. Recipes

| Task | Keys | Screen shows |
|---|---|---|
| sinh 1 | `AC OPTN 1 1 1 ) =` | 1.175201194 |
| π/2 rad in degrees (Degree setting) | `AC ( SHIFT *10^x / 2 ) OPTN 2 2 =` | 90 |
| 12 milli (engineer symbol) | `AC 1 2 OPTN 3 1 =` | 3/250 |
| Polar form of 1 + i | `MENU 2 AC 1 + ENG OPTN Down 1 =` | √2∠45 |
| Angle unit inside Complex | `MENU 2 AC OPTN Up 2` | menu `1` ° `2` ʳ `3` ᵍ |
| −5 in Base-N (no minus sign key) | `MENU 3 AC x^2 OPTN 1 5 ) =` | −5 |
| det of MatA = [[1, 2], [3, 4]] | `MENU 4 1 2 2 1 = 2 = 3 = 4 = AC OPTN Down 2 OPTN 3 ) =` | −2 |
| VctA = (1, 2, 3), VctB = (4, 5, 6) | `MENU 5 1 3 1 = 2 = 3 = AC OPTN 1 2 3 4 = 5 = 6 = AC` | |
| A · B (dot) vs A × B (cross) | `AC OPTN 3 OPTN Down 2 OPTN 4 =` vs `AC OPTN 3 * OPTN 4 =` | 32 vs VctAns (−3, 6, −3) |
| Angle(A, B) | `AC OPTN Down 3 OPTN 3 SHIFT ) OPTN 4 ) =` | 12.93315449 (degrees) |
| Sample variance s²x of 1, 2, 3 | `MENU 6 1 1 = 2 = 3 = AC OPTN Down 2 4 =` | 1 |
| P(t ≤ 2) of the standard normal (stat data present) | `AC OPTN Down 4 1 2 ) =` | 0.97725 |
| Quadratic regression a for (1,1) (2,4) (3,9) (4,16) | `MENU 6 3 1 = 2 = 3 = 4 = Up Up Up Up Right 1 = 4 = 9 = 1 6 = AC OPTN Down 4 1 =` | 0 (`… 4 3 =` c = 1) |
| ŷ at x = 2 in that quadratic | `AC 2 OPTN Down 4 6 =` | 4 |
| Linear regression of (1,3) (2,5) (3,7), ŷ at x = 4 | `MENU 6 2 1 = 2 = 3 = Down Right 3 = 5 = 7 = AC 4 OPTN Down 4 5 =` | 9 |
| x▶t of 2 for data 1, 2, 3 (1-variable) | `MENU 6 1 1 = 2 = 3 = AC 2 OPTN Down 4 4 =` | 0 (= (2 − x̄)/σx) |
| 2 < 3 | `MENU ''" 2 OPTN 4 3 =` | True |

## 4. Hard problems and what to do

1. **Population vs sample.** σx, σ²x divide by n; sx, s²x by n − 1. Read which one the question asks
   ("phương sai mẫu" = s²; a data table's variance in the textbook = σ²). Variance: take item 2 or 4
   directly, do not square a rounded σx.
2. **Hidden items.** σy, s²y, sy are on page 2 of the 2-variable Variable menu (`OPTN Down 2 Down`);
   quartiles exist only for 1-variable data (`OPTN Down 3`): for Q₁/Q₃ of x-values switch to 1-Variable.
3. **Numbers change between screens.** From the editor `OPTN 3` = 1-Variable Calc; from the calc line it
   is `OPTN 2`. Blogs that list one path without the screen are wrong half the time.
4. **Regression numbering shifts.** Quadratic: ŷ is `6`, two x̂ values (`4`, `5`), no r. Prediction:
   number first, then the command: `2 OPTN Down 4 5 =` for ŷ in the linear type, `2 OPTN Down 4 6 =` in
   the quadratic type.
5. **Use stored coefficients, not retyped ones.** `OPTN Down 4 1` (a) and `OPTN Down 4 2` (b) keep 15
   digits: build formulas from them instead of copying the 10-digit display.
6. **Norm Dist: P( Q( R( take a standardised t** (P(2) = 0.97725 = Φ(2), whatever the data) and show 5
   decimals; only `▶t` (item 4) uses the data's x̄ and σx (population SD): `x OPTN Down 4 4` gives
   t = (x − x̄)/σx (2▶t = 0 for data 1, 2, 3). For exam questions with given μ, σ use Distribution mode (`MENU 7`).
7. **Dot product is an operator from `OPTN Down 2`.** `×` between vectors is the cross product. Angle
   needs a comma: `OPTN Down 3 VctA SHIFT ) VctB ) =`.
8. **Base-N negatives.** `(-)` is the hex digit A there: use `OPTN 1` Neg(. `Not(` is not negation:
   Not(x) = −x − 1.
9. **Mixed angle units in one expression.** Mark a value with Angle Unit (`OPTN 2` in Calculate,
   `OPTN Up 2` elsewhere) instead of changing SETUP; check the unit before Arg and ▶r∠θ.
10. **Old-model menus.** Guides for fx-570ES/VN PLUS use `SHIFT 1` (STAT), `SHIFT 2` (CMPLX), `SHIFT 5`
    (VECTOR): on the fx-580VN X these are in `OPTN`.

## Sources

[manual: menus](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/before_using_calculator/getting_started/menus.html),
[manual](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/) (each mode chapter lists its OPTN items; its
footnote key for Hyperbolic/Angle Unit outside Calculate is ▲),
[meta.vn: phương sai](https://meta.vn/hotro/cach-bam-may-tinh-phuong-sai-casio-580vnx-19787) (right paths,
spells the key "OTPN"),
[meta.vn: tích có hướng](https://meta.vn/hotro/tinh-tich-co-huong-bang-may-tinh-casio-fx-580vnx-20856),
[cellphones: phương sai](https://cellphones.com.vn/sforum/cach-bam-phuong-sai-tren-may-tinh-casio-580)
(gives editor numbers without saying so).
