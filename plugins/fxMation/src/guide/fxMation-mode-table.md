# fx-580VN X: Table mode (`MENU 8`)

A value table of f(x) (and g(x)) over Start … End with a Step. The workhorse for monotonicity, counting
roots, integer solutions and parameter questions. Rows were run on the Emulator unless marked *(manual)*.

## 1. How it works

`MENU 8 AC` clears the old f(x). Type f(x) (Math input; d/dx, ∫, Σ allowed) and `=`; with the default
SETUP "f(x),g(x)" a g(x) prompt follows: `=` again leaves it empty. Then Start `=`, End `=`, Step `=`,
and one more `=` draws the table.

- Rows = (End − Start)/Step + 1: at most **30** with f(x),g(x), **45** with f(x) only
  (`SHIFT MENU Down Down 1 1`; changing this SETUP erases the functions). More rows: Range ERROR.
- Start > End also works: the rows count down.
- `Down`/`Up` scroll; `Right` then `Up`/`Down` shows the selected cell in full on the bottom line.
- Making a table overwrites the variable x *(manual)*. Stored A–F, y stay and act as constants.

## 2. Recipes

| Task | Keys | Screen shows |
|---|---|---|
| f of 2cos x + x on [0; π/2], step π/12 (Radian) | `MENU 8 AC 2 cos x ) + x = =`, `0 = SHIFT *10^x / 2 = SHIFT *10^x / 1 2 = =` | 7 rows; max 2.2556 at x = 0.5235 |
| f′ of x³ − 3x for x = −3 … 3 | `MENU 8 AC SHIFT Integral x ^ 3 Right - 3 x Right x Right = =`, `(-) 3 = 3 = 1 = =` | 24, 9, 0, −3, 0, 9, 24 |
| Integers with (3ˣ − 9)(log₂x − 3) ≤ 0, x = 1 … 10 | `MENU 8 AC ( 3 ^ x Right - 9 ) ( log(a,b) 2 Right x Right - 3 ) = =`, `1 = 1 0 = 1 = =` | 18, 0, −25.47, …, 0, 3343.1, 19006: rows 2 … 8, **7 integers** |
| Partial sums Σₖ₌₁ˣ k | `MENU 8 AC SHIFT x x Right 1 Right x = =`, `1 = 5 = 1 = =` | 1, 3, 6, 10, … |
| F(x) = ∫₀ˣ 2t dt | `MENU 8 AC Integral 2 x Right 0 Right x = =`, `1 = 3 = 1 = =` | 1, 4, 9 |
| Start 5, End 1, Step 1 | `MENU 8 AC x = = 5 = 1 = 1 = =` | 5, 4, 3, 2, … (counts down) |
| 31 rows with f(x),g(x) | `MENU 8 AC x = = 1 = 3 1 = 1 = =` | Range ERROR |

## 3. Hard problems and what to do

1. **A table only samples.** A sign change between rows means a root (for continuous f); no sign change
   does not mean no root (two roots in one step, or a touching root). Refine: a second table around the
   suspicious rows with Step/10, then SOLVE from the nearest row. A row with exactly 0 is a root: check
   whether it is a touching point (no sign change).
2. **Choose the Step.** Pick Step so that (End − Start)/Step is an integer ≤ 29 (or ≤ 44): e.g. (b − a)/29.
   It must be several times smaller than the shortest feature you care about.
3. **ERROR rows** are points outside the domain or poles. Never read "increasing" across them; values
   that explode with a sign flip mark an asymptote, not a root.
4. **Monotonicity and extrema.** Tabulate d/dx f (Radian for trig). + → − is a maximum, − → + a
   minimum, 0 without a sign change is not an extremum. Confirm the exact critical point with SOLVE of the
   hand-derived f′, and compare with the endpoints.
5. **Counting roots / integer solutions.** Step 1 for integers; count rows with the right sign; a 0 row
   is a boundary (strict or not decides); more than 45 integers: several tables.
6. **Parameter m.** Write m = h(x), tabulate h on the allowed x and read its range (or count crossings
   of the line y = m). Or put x in place of m and tabulate the discriminant / the quantity to test.
7. **Two candidate answers.** f(x) = candidate A, g(x) = candidate B (or f = A − B in 45 rows): the right
   one matches everywhere. A constant non-zero difference means only the "+ C" differs.
8. **Antiderivative with F(x₀) = M.** f(x) = ∫ from x₀ to x of the integrand, g(x) = candidate F(x) − M:
   equal columns identify F.
9. **Slow tables.** d/dx, ∫ or Σ in f(x) take seconds per row: wait (`fx_wait_idle` with a long timeout)
   and press nothing meanwhile.

## Sources

[manual: Table](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/using_calculation_modes/creating_number/),
[DThU 2020](https://dthujs.vn/index.php/dthujs/article/download/261/216/412) (tables for monotonicity,
extrema, integrals, roots, integer solutions; 45/30 rows, Step (b − a)/44 or /29),
[bitexedu: F(x₀) = M](https://giaoduc.bitexedu.com/bai-viet/tim-nhanh-nguyen-ham-fx-cua-ham-so-fx-thoa-dieu-kien-fxm-voi-casio-fx-580vnx/)
(its End = −2 is a typo). maytinhcasio580.com gives wrong Table key sequences for this model.
