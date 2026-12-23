# fx-580VN X: Inequality mode (`MENU (-)`)

Polynomial inequalities of degree 2–4 in the form f(x) > 0, < 0, ≥ 0 or ≤ 0, answered as intervals with
exact ends. Rows were run on the Emulator unless marked *(manual)*.

## 1. How it works

`MENU (-)` + degree (`2`–`4`) + form (`1` > 0, `2` < 0, `3` ≥ 0, `4` ≤ 0), then the coefficients from the
highest power, each with `=` (negatives with `(-)`), then `=`. The answer uses x as the unknown; a `▶` at
the right edge means more text: scroll with `Right`. `AC` returns to the editor; changing the degree or
form clears the coefficients.

## 2. Recipes

| Task | Keys | Screen shows |
|---|---|---|
| x² − 3x + 2 > 0 | `MENU (-) 2 1 1 = (-) 3 = 2 = =` | x<1, 2<x |
| x³ − 6x² + 11x − 6 < 0 | `MENU (-) 3 2 1 = (-) 6 = 1 1 = (-) 6 = =` | x<1, 2<x<3 |
| x⁴ − 10x³ + 35x² − 50x + 24 ≥ 0 | `MENU (-) 4 3 1 = (-) 1 0 = 3 5 = (-) 5 0 = 2 4 = =` | x≤1, 2≤x≤3, 4≤x |
| 3x³ + 3x² − x > 0 | `MENU (-) 3 1 3 = 3 = (-) 1 = 0 = =` | (−3−√21)/6 < x < 0, (−3+√21)/6 < x (exact ends) |
| x² ≤ 0 | `MENU (-) 2 4 1 = 0 = 0 = =` | x=0 (a single point, title "x=a") |
| x² − 2x + 1 > 0 | `MENU (-) 2 1 1 = (-) 2 = 1 = =` | x≠1 |
| x² ≥ 0 / x² < 0 | `MENU (-) 2 3 1 = 0 = 0 = =` / `MENU (-) 2 2 1 = 0 = 0 = =` | All Real Numbers / No Solution |

## 3. Hard problems and what to do

1. **Not in standard form.** Bring everything to the left, expand, collect by powers, then type. A
   constant left on the right side is the most common wrong answer.
2. **Rational P/Q ≷ 0.** Multiply by Q² (> 0): solve P·Q ≷ 0, then remove every zero of Q (those ends are
   always open).
3. **Exponential / logarithmic.** Substitute t = aˣ or t = logₐx, solve in t (the screen's x is your t),
   intersect with the range of t (t > 0 for aˣ) and convert back with the monotonicity of the function
   (base < 1 flips the direction). Add the domain of the log.
4. **Integer solutions.** Round each end inward; an integer end counts only with ≤ / ≥. Non-polynomial:
   Table with Step 1 (`fxmation://guide/mode-table`).
5. **Parameter m.** Do not put m in the editor: test each option value. "For every x" ⇔ the screen says
   All Real Numbers. Always test the boundary values of the options.
6. **Systems of inequalities.** Solve each one alone and intersect by hand on a number line.
7. **Degree ≥ 5.** Find a rational root (SOLVE/Table), divide it out by hand, solve the quotient here, and
   merge the sign charts; or Table + SOLVE in Calculate.

## Sources

[manual: Inequality](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/using_calculation_modes/inequality_calculations/),
[meta.vn: bất phương trình](https://meta.vn/hotro/cach-bam-bat-phuong-trinh-tren-may-tinh-casio-fx-580vnx-19682)
(it types negative coefficients with `-`; use `(-)`).
