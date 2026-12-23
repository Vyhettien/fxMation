# fx-580VN X: Complex mode (`MENU 2`)

Complex arithmetic with `ENG` = i and `SHIFT ENG` = ∠. Complex numbers left the 2018 maths programme but
still appear in older exams and in physics (phasors, oscillation sums). Rows were run on the Emulator
(Math input, Degree) unless marked *(manual)*.

## 1. Keys and menu

| Item | Keys |
|---|---|
| i / ∠ | `ENG` / `SHIFT ENG` |
| \|z\| | `SHIFT (` (template: leave with `Right`) |
| `OPTN` page 1 | `1` Argument, `2` Conjugate, `3` Real Part, `4` Imaginary Part (each opens a bracket: close with `)`) |
| `OPTN Down` | `1` ▶r∠θ, `2` ▶a+bi (put at the end of the expression, before `=`) |
| Result form for every result | SETUP `SHIFT MENU Down 2`: `1` a+bi, `2` r∠θ (also used by Equation roots) |

## 2. Recipes

| Task | Keys | Screen shows |
|---|---|---|
| (1 + 2i)(3 − i) | `AC ( 1 + 2 ENG ) * ( 3 - ENG ) =` | 5+5i |
| (2 + 3i)/(5 + 7i) | `AC d/c 2 + 3 ENG Down 5 + 7 ENG Right =` | 31/74 + (1/74)i |
| \|3 + 4i\| | `AC SHIFT ( 3 + 4 ENG Right =` | 5 |
| arg(−1 − i) | `AC OPTN 1 (-) 1 - ENG ) =` | −135 (θ is in (−180°; 180°]) |
| conjugate / Re / Im of 2 + 3i | `AC OPTN 2` / `OPTN 3` / `OPTN 4`, then `2 + 3 ENG ) =` | 2−3i / 2 / 3 |
| 1 + i in polar form | `AC 1 + ENG OPTN Down 1 =` | √2∠45 |
| 2∠45 in a+bi | `AC 2 SHIFT ENG 4 5 =` | √2+√2i |
| (1 + i)¹⁰⁰ | `AC ( 1 + ENG ) ^ 1 0 0 =` | −1.125899907×10¹⁵ (= −2⁵⁰) |
| √(−4) | `AC Square Root (-) 4 =` | 2i |
| sin(i) | `AC sin ENG ) =` | Math ERROR: no trig/log/e^ of a complex argument |
| Check z = 2i solves z² + 4 = 0 | `AC x x^2 + 4 CALC 2 ENG = =` | 0 |
| Roots of x² + 2x + 3 in polar form | SETUP r∠θ (`SHIFT MENU Down 2 2`), `AC MENU 9 2 2 1 = 2 = 3 = =` | √3∠125.2643897 (restore `SHIFT MENU Down 2 1`) |

**Linear equation in z and z̄ (CALC 1000 + 100i).** Move everything to one side, write z as `x`,
z̄ as `OPTN 2 x )`, and CALC at x = 1000 + 100i. When the expression is linear in a = Re z and b = Im z,
the digits of the result give the coefficients.

| Task | Keys | Screen shows |
|---|---|---|
| (2 − 3i)z + (4 + i)z̄ + (1 + 3i)² at 1000 + 100i | `MENU 2 AC ( 2 - 3 ENG ) x + ( 4 + ENG ) OPTN 2 x ) + ( 1 + 3 ENG ) x^2`, `CALC 1 0 0 0 + 1 0 0 ENG = =` | 6392−2194i |
| same at z = −2 + 5i | `CALC (-) 2 + 5 ENG = =` | 0 |

6392 = 6a + 4b − 8, −2194 = −2a − 2b + 6 (a = 1000, b = 100): solve 6a + 4b = 8, a + b = 3 → z = −2 + 5i.

## 3. Hard problems and what to do

1. **Need r∠θ (or a+bi) for one answer only.** Append `OPTN Down 1` (or `2`) before `=`; leave SETUP
   alone. The angle follows the angle unit: set Radian first when the answer is in π.
2. **Physics phasor sums** (x = A₁cos(ωt + φ₁) + A₂cos(ωt + φ₂)): type `A₁ SHIFT ENG φ₁ + A₂ SHIFT ENG φ₂`
   then `OPTN Down 1 =`: the amplitude and phase. In Degree with φ in degrees, or Radian with φ in π.
3. **z appears non-linearly (z², |z|, z·z̄).** The 1000 + 100i digits mix. Use z = a + bi by hand to get
   two real equations, or test each answer option with CALC (a correct z gives 0 exactly).
4. **Square or n-th root of a non-real number.** `Square Root` only accepts real numbers (√(−4) = 2i
   works). Go polar: z = r∠θ → √z = √r∠(θ/2) and the opposite. Check by squaring with CALC.
5. **Locus questions** (set of points z with …): test each option with two or three points on it, with
   `SHIFT (` for moduli. One point is not enough. Distances and min/max of |z| are plane geometry:
   compute |c| ± R with Abs.
6. **What Complex mode cannot do:** SOLVE, Pol/Rec, ∫, d/dx, Σ, Table, trig/log/e^ of a complex
   argument. Do the real-variable steps in `MENU 1` and come back. The imaginary part of Ans is lost
   when you change mode.
7. **Angle ranges.** Arguments are in (−180°; 180°]; an answer key in [0°; 360°) needs +360 by hand.

## Sources

[manual: Complex](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/using_calculation_modes/complex_number/calculation.html),
[meta.vn: số phức](https://meta.vn/hotro/cach-bam-so-phuc-tren-may-tinh-casio-fx-580vnx-20850),
Vương Thanh Bình (CALC 1000 + 100i). verbalearn.com and toanmath.com give fx-570ES keys (`SHIFT 2 1`
arg, `SHIFT hyp` Abs, `SHIFT (-)` ∠): on this model they are `OPTN 1`, `SHIFT (`, `SHIFT ENG`.
blogchiasekienthuc.com prints −81−19i for a conjugate that is −79−19i.
