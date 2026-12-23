# fx-580VN X: Equation/Func mode (`MENU 9`)

Linear systems with 2–4 unknowns and polynomial equations of degree 2–4, with exact roots and the
extremum screens. Rows were run on the Emulator unless marked *(manual)*.

## 1. How it works

- `MENU 9 1` + number of unknowns (`2`–`4`): coefficients row by row, each with `=`, the constant last.
- `MENU 9 2` + degree (`2`–`4`): coefficients from the highest power, each with `=`.
- One more `=` solves; each further `=` shows the next root, then (degree 2 and 3) the extremum screens;
  after the last screen `=` goes back to the editor. `AC` returns to the editor with the coefficients kept.
- Coefficients may be expressions (`(-) Square Root 2 )`, fractions, stored variables).
- Complex roots appear when SETUP Equation/Func is On (default, `i` lines) and follow SETUP Complex
  (a+bi or r∠θ).

## 2. Recipes

| Task | Keys | Screen shows (`=` for the next) |
|---|---|---|
| 2x² − 5x + 2 = 0 | `MENU 9 2 2 2 = (-) 5 = 2 = =` | x₁ = 2, x₂ = 1/2 |
| 6x² + 3x − 7 = 0 | `MENU 9 2 2 6 = 3 = (-) 7 = =` | x₁ = (−3 + √177)/12, … |
| x² − √2x − 1 = 0 | `MENU 9 2 2 1 = (-) Square Root 2 ) = (-) 1 = =` | x₁ = (√6 + √2)/2, … |
| x² − 4x + 3 = 0 and its vertex | `MENU 9 2 2 1 = (-) 4 = 3 = =`, `=`, `=`, `=` | 3, 1, "Min of y=ax²+bx+c" x = 2, y = −1 |
| x² + 2x + 3 = 0, SETUP Equation/Func Off | `SHIFT MENU Down 4 2`, `MENU 9 2 2 1 = 2 = 3 = =`, `=` | No Real Roots, then the vertex x = −1 |
| x³ − x² − 4x + 1 = 0 | `MENU 9 2 3 1 = (-) 1 = (-) 4 = 1 = =` | 2.46050487, 0.2391232783, −1.699628148, Local Max x = (1−√13)/3, y = (−11+26√13)/27, Local Min x = (1+√13)/3, y = (−11−26√13)/27 |
| −x³ + x² + x − 5 = 0 | `MENU 9 2 3 (-) 1 = 1 = 1 = (-) 5 = =` | −1.594313016, two complex roots, Local Max (1, −4), Local Min (−1/3, −140/27) |
| x⁴ − 17x³ + 89x² − 163x + 90 = 0 | `MENU 9 2 4 1 = (-) 1 7 = 8 9 = (-) 1 6 3 = 9 0 = =` | x₁ = 9 … x₄ = 1; no extremum screen |
| x + y = 3, x − y = 1 | `MENU 9 1 2 1 = 1 = 3 = 1 = (-) 1 = 1 = =` | x = 2, y = 1 |
| x + y = 1, x + y = 2 | `MENU 9 1 2 1 = 1 = 1 = 1 = 1 = 2 = =` | No Solution |
| x + y = 1, 2x + 2y = 2 | `MENU 9 1 2 1 = 1 = 1 = 2 = 2 = 2 = =` | Infinite Solution |

So −x³ + x² + x − 5 = m has three real roots exactly when −140/27 < m < −4.

## 3. Hard problems and what to do

1. **Count real roots.** Lines with `i` are not real roots. For a cubic, y(Local Max)·y(Local Min) < 0
   ⇔ three distinct real roots. Or turn Equation/Func Off: "No Real Roots".
2. **Cubic with a parameter** (f(x) = m has 3 roots, extrema coordinates, the line through the
   extrema): solve with m removed and read the exact Local Max / Min screens.
3. **Irrational cubic/quartic roots come out as decimals.** Store them (`STO A`, `STO B`) and rebuild a
   quadratic factor x² − (A + B)x + AB, then solve that quadratic for the radical form. Vieta checks
   (Σ roots = −b/a) catch a mistyped coefficient.
4. **Degree ≥ 5, exponentials, logs, trig.** Substitute (t = 2ˣ, t = log₂x, t = cos x) to a polynomial
   of degree ≤ 4, solve, then return to x keeping only allowed t (t > 0 for aˣ, |t| ≤ 1 for cos). Otherwise
   Table + SOLVE in Calculate.
5. **System with a parameter.** Not symbolic: test the option values, or work with the determinant
   (`fxmation://guide/mode-matrix`). "No Solution" / "Infinite Solution" tell the two singular cases apart.
6. **Polynomial through given points.** One row per point (xᵢ³ xᵢ² xᵢ 1 | yᵢ, typed as expressions) in
   `MENU 9 1 4`: the solution x, y, z, t is a, b, c, d.
7. **Changing the degree or the number of unknowns resets the coefficients**: retype them all.

## Sources

[manual: Equation/Func](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/using_calculation_modes/equation_calculations/),
[DThU 2019](https://dthujs.vn/index.php/dthujs/article/download/403/354/683) (cubic extrema, examples 2.1.1, 2.1.2).
