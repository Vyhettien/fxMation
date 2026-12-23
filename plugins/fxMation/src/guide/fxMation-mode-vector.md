# fx-580VN X: Vector mode (`MENU 5`) and Oxyz problems

Four vectors VctA–VctD (2D or 3D) plus VctAns. Linear input. Rows were run on the Emulator (Degree)
unless marked *(manual)*.

## 1. Keys and menu

`MENU 5` opens "Define Vector" at once: `1`–`4` picks VctA–VctD, then the dimension (`2` or `3`), then
the coordinates each followed by `=`. `AC` leaves the editor.

| `OPTN` page 1 | `OPTN Down` |
|---|---|
| `1` Define Vector, `2` Edit Vector, `3`–`6` VctA–VctD | `1` VctAns, `2` Dot Product, `3` Angle, `4` Unit Vector |

Cross product `*`, length `SHIFT (` … `)`, comma in Angle( `SHIFT )`. **`d/c` is a Syntax ERROR here**:
write `/` with brackets.

## 2. Recipes (VctA = (1, 2, 3), VctB = (4, 5, 6), VctC = (1, 0, 0))

| Task | Keys | Screen shows |
|---|---|---|
| Define the three | `MENU 5 1 3 1 = 2 = 3 = AC OPTN 1 2 3 4 = 5 = 6 = AC OPTN 1 3 3 1 = 0 = 0 = AC` | |
| A · B | `AC OPTN 3 OPTN Down 2 OPTN 4 =` | 32 |
| A × B | `AC OPTN 3 * OPTN 4 =` | VctAns = (−3, 6, −3) |
| angle(A, B) | `AC OPTN Down 3 OPTN 3 SHIFT ) OPTN 4 ) =` | 12.93315449 |
| \|A\| | `AC SHIFT ( OPTN 3 ) =` | 3.741657387 (√14) |
| unit vector of A | `AC OPTN Down 4 OPTN 3 ) =` | (0.2672612419, 0.5345…, 0.8017…) |
| 3A, then A + VctAns (VctA = (1, 2)) | `AC 3 OPTN 3 =`, `AC OPTN 3 + OPTN Down 1 =` | (3, 6), (4, 8) |
| triangle area ½\|A × B\| | `AC SHIFT ( OPTN 3 * OPTN 4 ) / 2 =` | 3.674234614 |
| tetrahedron volume \|(A × B)·C\|/6 | `AC SHIFT ( ( OPTN 3 * OPTN 4 ) OPTN Down 2 OPTN 5 ) / 6 =` | 0.5 |
| 2D: (1, 2) × (3, 4) | define both with dimension `2`, `AC OPTN 3 * OPTN 4 =` | VctAns = (0, 0, −2): a 3D vector |
| 3D × 2D | `OPTN 3 * OPTN 5 =` with different dimensions | Dimension ERROR |

**Vectors are lost when you leave Vector mode** (Dimension ERROR on return): finish the vector work, write
down the scalars, then leave.

Distances (define the vectors first):

| Task | Vectors | Keys | Screen shows |
|---|---|---|---|
| O to the line through A(1, 2, 0), u = (1, 0, 1): \|AO × u\|/\|u\| | VctA = AO = (−1, −2, 0), VctB = u | `AC SHIFT ( OPTN 3 * OPTN 4 ) / SHIFT ( OPTN 4 ) =` | 2.121320344 (3/√2) |
| Skew lines M(1,0,0), u = (1,1,0); N(0,1,3), v = (0,1,1) | VctA = u, VctB = v, VctC = MN = (−1, 1, 3) | `AC SHIFT ( ( OPTN 3 * OPTN 4 ) OPTN Down 2 OPTN 5 ) / SHIFT ( OPTN 3 * OPTN 4 ) =` | 0.5773502692 (1/√3) |
| M(1, 2, 3) to 2x − y + 2z − 1 = 0 (in `MENU 1`) | | `AC d/c SHIFT ( 2 * 1 - 2 + 2 * 3 - 1 Right Down Square Root 2 x^2 + 1 + 2 x^2 Right Right =` | 5/3 |
| Line–plane angle, u = (1, −3, −1), n = (3, −3, 2) | VctA = u, VctB = n | `AC OPTN Down 3 OPTN 3 SHIFT ) OPTN 4 ) =`, `9 0 - Ans =` | 49.99725224, 40.00274776 |

## 3. Hard problems and what to do

1. **Points, not vectors.** The calculator does not subtract points: type AB = (x_B − x_A, …) yourself,
   with `(-)` for negatives. Or define OA, OB and take `OPTN 4 - OPTN 3 =` (VctAns = AB).
2. **More than four vectors.** Use VctAns for the intermediate cross product and overwrite a slot that
   is no longer needed (`OPTN 1` again or `OPTN 2` Edit).
3. **Angles between lines and planes.** Angle(u, n) is between direction and normal: the line–plane
   angle is |90° − Angle|. For two lines or two planes take 180° − Angle when Angle > 90°. Check the
   angle unit (`D`): 12.93 in Degree is 0.2257 in Radian.
4. **Plane through A, B, C.** n = AB × AC; d = −n·OA (`OPTN Down 1 OPTN Down 2 OPTN 5 =` with VctC = OA,
   then change the sign; not run). Divide n by the common factor for the textbook form, and check B and C give 0.
5. **Mixed products need brackets.** `( OPTN 3 * OPTN 4 ) OPTN Down 2 OPTN 5`; without the bracket the
   dot is taken first. Zero mixed product = coplanar (or the two lines meet/are parallel); a zero cross
   product = parallel vectors / collinear points.
6. **Applied 3D problems** (drone, radar, room): choose O and axes, write every point with units, then
   position = P₀ + t·v with v = speed × UnitV(u). "Enters the radar range" = distance from the centre to
   the line ≤ R: point-to-line distance above.
7. **Exact answers.** Vector results are decimals; recognise √ forms from the square (Ans x^2 in
   `MENU 1`: 2.1213…² = 4.5 → 3/√2).

## Sources

[manual: Vector](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/using_calculation_modes/vector_calculations/),
[meta.vn: tích có hướng](https://meta.vn/hotro/tinh-tich-co-huong-bang-may-tinh-casio-fx-580vnx-20856),
[maytinhcasio580.com: vectơ](https://maytinhcasio580.com/tinh-vecto-tich-vo-huong-co-huong/),
[maytinhcasio580.com: khoảng cách Oxyz](https://maytinhcasio580.com/tinh-khoang-cach-oxyz/) (its Abs key
`SHIFT hyp` belongs to the fx-570VN PLUS). [maytinhgiaphat.vn](https://maytinhgiaphat.vn/) gives 43.09° for
the angle between (1, 1, 3) and (5, 5, 2); it is 48.97°. One book states "u·n = 0 ⇒ line ⊥ plane": it means
the line is parallel to the plane (or in it); u × n = 0 is perpendicular.
