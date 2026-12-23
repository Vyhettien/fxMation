# fx-580VN X: Matrix mode (`MENU 4`)

Up to four matrices MatA–MatD of size up to 4×4, plus MatAns. Linear input. Rows were run on the
Emulator unless marked *(manual)*.

## 1. Keys and menu

`MENU 4` opens "Define Matrix" at once: `1`–`4` picks MatA–MatD, then the number of rows and of columns
(digits, no `=`), then every element row by row, each followed by `=`. `AC` leaves the editor.

| `OPTN` page 1 | `OPTN Down` |
|---|---|
| `1` Define Matrix, `2` Edit Matrix, `3`–`6` MatA–MatD | `1` MatAns, `2` Determinant, `3` Transposition, `4` Identity |

`Det(`, `Trn(`, `Identity(` open a bracket: close with `)`. Inverse `x^-1`, square `x^2`, cube
`SHIFT x^2`. **`^` is refused** (Syntax ERROR).

## 2. Recipes (MatA = [[2,1],[1,1]], MatC = [[1,2,3],[4,5,6]])

| Task | Keys | Screen shows |
|---|---|---|
| Define MatA | `MENU 4 1 2 2 2 = 1 = 1 = 1 = AC` | editor, then blank line |
| Define MatC (2×3) | `OPTN 1 3 2 3 1 = 2 = 3 = 4 = 5 = 6 = AC` | |
| A⁻¹ | `AC OPTN 3 x^-1 =` | [[1, −1], [−1, 2]] |
| A·C | `AC OPTN 3 * OPTN 5 =` | [[6, 9, 12], [5, 7, 9]] |
| Cᵀ | `AC OPTN Down 3 OPTN 5 ) =` | [[1, 4], [2, 5], [3, 6]] |
| I₂ + A | `AC OPTN Down 4 2 ) + OPTN 3 =` | [[3, 1], [1, 2]] |
| det [[1,2,3],[4,5,6],[7,8,10]] (in MatB) | `AC OPTN Down 2 OPTN 4 ) =` | −3 |
| B⁴ | `AC OPTN 4 x^2 =`, `x^2 =` (the second `x^2` squares MatAns) | MatAns = B⁴ |
| Copy MatA into MatB | `AC OPTN 2 1` (shows MatA), `STO ''"` | MatB = MatA |
| Inverse of a singular matrix | (det = 0) `OPTN 3 x^-1 =` | Math ERROR |
| 2×2 + 3×3 | `AC OPTN 3 + OPTN 4 =` | Dimension ERROR |
| A⁴ with `^` | `AC OPTN 3 ^ 4 =` | Syntax ERROR |

**Matrices are lost when you leave Matrix mode:** after `MENU 1` and back, `OPTN 3 =` gives Dimension
ERROR. Define them again.

## 3. Hard problems and what to do

1. **System AX = B.** MatA = coefficients (n×n), MatB = constants (n×1), `AC OPTN 3 x^-1 * OPTN 4 =`:
   the column is x, y, z. Math ERROR means det A = 0: use `MENU 9 1` instead, which says "No Solution"
   or "Infinite Solution".
2. **Order of multiplication.** AB ≠ BA; X = A⁻¹B (inverse on the left). Dimension ERROR = sizes do not
   fit: check rows/columns, redefine.
3. **Powers above 3 (Markov chains).** `x^2 =` repeatedly gives A², A⁴, A⁸; A⁵ = A⁴ then
   `* OPTN 3 =`. For a stationary distribution square until the rows stop changing.
4. **det with a parameter m.** Matrix mode has no variables in the result. Expand the determinant by hand
   (Sarrus for 3×3) in Calculate with m as x, then SOLVE or a Table; or evaluate det at n + 1 values of
   m and fit the polynomial.
5. **Rank, row reduction, eigenvalues.** Not available. det ≠ 0 ⇒ full rank; otherwise check minors in
   smaller matrices. Eigenvalues: characteristic polynomial by hand, then `MENU 9 2`.
6. **Coplanar / dependent vectors.** Put them as the rows of a 3×3 matrix: det = 0 ⇔ coplanar.
7. **Stale data.** A matrix keeps its last size and content within the mode: redefine every matrix you
   use at the start of a new problem.

## Sources

[manual: Matrix](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/using_calculation_modes/matrix_calculations/),
[manual: errors](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/technical_informatoin/errors/error_messages.html).
