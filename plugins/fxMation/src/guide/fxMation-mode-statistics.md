# fx-580VN X: Statistics mode (`MENU 6`)

One-variable statistics (mean, variance, quartiles), grouped data, discrete random variables and
regression. Linear input. Rows were run on the Emulator unless marked *(manual)*.

## 1. Keys and menus

- `MENU 6` then the type: `1` 1-Variable, `2` y=a+bx, `3` y=a+bx+cx², `4` y=a+b·ln(x); `Down`: `1` y=a·e^(bx),
  `2` y=a·b^x, `3` y=a·x^b, `4` y=a+b/x.
- Editor: type a value and `=` (cursor moves down). `Down Right` after the last x jumps to the top of the
  next column (Freq or y). `DEL` deletes the row under the cursor.
- Frequency column: SETUP `SHIFT MENU Down 3 1` (on) / `3 2` (off), **before** entering data: changing it
  (or the type) erases the data. Rows: 160 (1-var, no Freq), 80 (with Freq) *(manual)*.
- `OPTN` in the editor: `1` Select Type, `2` Editor, `3` 1-Variable Calc (results), `4` Statistics Calc
  (regression results). `Down` scrolls the results page by page.
- After `AC` (calculation line), `OPTN` gives single values to use in an expression: `Down` then
  `1` Summation, `2` Variable (`1` x̄, `3` σx …), `3` Min/Max, `4` Regression (`1` a, `2` b, `3` r, `4` x̂,
  `5` ŷ, typed after the known value).

## 2. Recipes

| Task | Keys | Screen shows |
|---|---|---|
| 2, 4, 6 | `MENU 6 1 2 = 4 = 6 = OPTN 3` | x̄ = 4, Σx = 12, σ²x = 2.666…, σx = 1.632… |
| Quartiles, odd n: 2, 3, 5, 5, 7, 10, 13 | `MENU 6 1 2 = 3 = 5 = 5 = 7 = 1 0 = 1 3 = OPTN 3 Down` | Q₁ = 3, Med = 5, Q₃ = 10 |
| Quartiles, even n: 3, 6, 7, 10, 15, 18, 20, 22 | `MENU 6 1 3 = 6 = 7 = 1 0 = 1 5 = 1 8 = 2 0 = 2 2 = OPTN 3`, `Down` | x̄ = 12.625, σx = 6.632071697; Q₁ = 6.5, Med = 12.5, Q₃ = 19 |
| Grouped [0;10) 2, [10;20) 5, [20;30) 3 | Freq on, `MENU 6 1 5 = 1 5 = 2 5 = Up Up Up Right 2 = 5 = 3 = OPTN 3` | x̄ = 16, σ²x = 49, σx = 7 |
| Grouped heights, 5 classes from [150;155), n = 50 | Freq on, `MENU 6 1 1 5 2 . 5 = 1 5 7 . 5 = 1 6 2 . 5 = 1 6 7 . 5 = 1 7 2 . 5 = Up Up Up Up Up Right 5 = 1 2 = 1 8 = 1 0 = 5 = OPTN 3`, `Down` | x̄ = 162.3, σ²x = 30.96, σx = 5.564171097, n = 50; Q₁ = 157.5, Med = 162.5, Q₃ = 167.5 (midpoints: **not** the textbook values) |
| Textbook Q₁, Me, Q₃, Mo of that table | `AC 1 5 5 + ( 1 2 . 5 - 5 ) / 1 2 * 5 =` (Q₁), likewise Me and Q₃; Mo = 160 + (18 − 12)/((18 − 12) + (18 − 10))·5 | 158.125, 162.2222222, 166.25, 162.1428571 *(arithmetic)* |
| E(X), V(X): X = 0, 1, 2 with P = ¼, ½, ¼ | Freq on, `MENU 6 1 0 = 1 = 2 = Down Right 1 = 2 = 1 = OPTN 3` | x̄ = 1, σ²x = 0.5 |
| Regression of (1,3) (2,5) (3,7) | `MENU 6 2 1 = 2 = 3 = Down Right 3 = 5 = 7 = OPTN 4` | a = 1, b = 2, r = 1 |
| ŷ at x = 4, x̂ at y = 11 | `AC 4 OPTN Down 4 5 =`, `AC 1 1 OPTN Down 4 4 =` | 9, 5 |
| σx / x̄ of 2, 4, 6 | `MENU 6 1 2 = 4 = 6 = AC OPTN Down 2 3 / OPTN Down 2 1 =` | 0.4082482905 |

Turn the frequency column off afterwards (`AC SHIFT MENU Down 3 2 AC`).

## 3. Hard problems and what to do

1. **Median, quartiles, mode of grouped data (mẫu ghép nhóm) — the main trap.** The calculator treats
   midpoints as raw values. Use it only for x̄, σx, n. Compute by the textbook formula in Calculate:
   Qᵢ = a + (iN/4 − cf)/nₖ · h, Me = Q₂, where [a; a + h) is the first class whose cumulative count
   reaches iN/4, cf the count before it, nₖ its count. Mo = a + (nₖ − nₖ₋₁)/((nₖ − nₖ₋₁) + (nₖ − nₖ₊₁))·h
   in the modal class. Interquartile range ΔQ = Q₃ − Q₁ from the formula values.
2. **Variance and standard deviation of a sample in the textbook divide by n:** σ²x and σx, not s²x/sx.
   Check that n equals the total frequency.
3. **Midpoints.** (a + b)/2 for [a; b); type `( 1 5 0 + 1 5 5 ) / 2 =` in a cell if needed.
4. **x̄ looks like the plain mean of the midpoints** → the Freq column was off. Turn it on first and
   re-enter (switching erases data).
5. **Raw data quartiles are textbook-correct** (median of the lower/upper half without the median for
   odd n; both odd and even n checked above): read them directly.
6. **Random variable from a table of probabilities.** Values as x, probabilities as Freq (scale to
   integers in the same ratio if a decimal is refused); x̄ = E(X), σ²x = V(X). Check the probabilities
   sum to 1.
7. **Regression (physics, older exams).** Compare r of the candidate models (each type change clears the
   data: re-enter); the best fit has |r| nearest 1.

## Sources

[manual: Statistics](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/using_calculation_modes/statistical_calculations/inputting.html),
[manual: single statistics](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/using_calculation_modes/statistical_calculations/using.html),
[maytinhcasio580.com: mẫu số liệu ghép nhóm](https://maytinhcasio580.com/tinh-mau-so-lieu-ghep-nhom/) (formulas;
it puts Min/Max at `OPTN 4`, wrong here), [maytinhcasio580.com: kỳ vọng, phương sai](https://maytinhcasio580.com/tinh-ky-vong-phuong-sai/).
[situ.ap.vn](https://situ.ap.vn/cach-bam-may-tinh-mau-so-lieu-ghep-nhom-tren-casio-570-580/) prints x̄ = 5.2
where its own data give 199/37 ≈ 5.378; meta.vn and muaban.net quote variances for other data.
