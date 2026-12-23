# fx-580VN X: Ratio mode (`MENU x^-1`)

Solves one proportion A : B = X : D or A : B = C : X. Rows were run on the Emulator unless marked
*(manual)*.

## 1. How it works

`MENU x^-1` shows `1` A:B=X:D, `2` A:B=C:X. Type the three known values in order, each with `=`, then `=`
again. The answer follows SETUP (a fraction in MathO: `S<>D` for the decimal).

## 2. Recipes

| Task | Keys | Screen shows |
|---|---|---|
| 1 : 2 = X : 6 | `MENU x^-1 1 1 = 2 = 6 = =` | X = 3 |
| 3 : 8 = X : 12 | `MENU x^-1 1 3 = 8 = 1 2 = =` | X = 9/2 |
| 1.5 : 2 = X : 6 | `MENU x^-1 1 1 . 5 = 2 = 6 = =` | X = 9/2 |
| 1 : 0 = X : 6 | `MENU x^-1 1 1 = 0 = 6 = =` | Math ERROR |

## 3. Hard problems and what to do

1. **A zero coefficient** gives Math ERROR even where X = 0 is the answer (0 : 5 = X : 3): compute
   X = A·D/B in Calculate.
2. **Which slot is unknown.** Form 1 puts X third, form 2 fourth; swapping them gives the reciprocal
   problem.
3. **Three-part ratios a : b : c** or inverse proportions (speed × time = constant): split into separate
   proportions or use Calculate. Convert to the same units first.

## Sources

[manual: Ratio](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/using_calculation_modes/ratio_calculations/).
