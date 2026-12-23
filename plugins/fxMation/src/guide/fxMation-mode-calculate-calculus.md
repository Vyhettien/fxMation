# fx-580VN X: derivatives, integrals, sums and limits (Calculate mode)

d/dx, ∫, Σ and Π are numerical; limits are evaluated near the point with CALC. **Set Radian first**
(`AC SHIFT MENU 2 2 AC`) whenever trig appears: in Degree the numbers are silently wrong. Rows were run on
the Emulator (Math input) unless marked *(manual)*.

## 1. Templates and rules

| Item | Keys (Math input) |
|---|---|
| d/dx f at a | `SHIFT Integral` f(x) `Right` a |
| ∫ₐᵇ f dx | `Integral` f(x) `Right` a `Right` b |
| Σ / Π, x = a … b | `SHIFT x` / `ALPHA x` term `Right` a `Right` b |
| with tolerance (Line input only) | `SHIFT MENU 1 3`, then `Integral 1 / x x^2 SHIFT ) 1 SHIFT ) 5 SHIFT ) 1 *10^x (-) 7 ) =` → 0.8 |

- Defaults: ∫ tolerance 1×10⁻⁵, d/dx 1×10⁻¹⁰ (min 1×10⁻¹⁴) *(manual)*. A tolerance can only be typed in
  Line input.
- No nesting: no ∫, d/dx, Σ, Π inside another one (so no direct f″). Σ/Π bounds are integers, step 1.
- Other letters inside f are constants (their stored values).
- ∫, d/dx and Σ work inside Table, also with x as a bound (`fxmation://guide/mode-table`).

## 2. Recipes

| Task | Keys | Screen shows |
|---|---|---|
| f′(2) for 3x² − 5x + 2 | `AC SHIFT Integral 3 x x^2 - 5 x + 2 Right 2 =` | 7 |
| Is f′(x) = 2sin x + 1 for f = 2cos x + x? (Radian) | `AC SHIFT Integral 2 cos x ) + x Right x Right - ( 2 sin x ) + 1 )`, `CALC 1 = =` | −3.365883939 ≠ 0: false |
| d/dx(x² − 2x) at 1 | `AC SHIFT Integral x x^2 - 2 x Right 1 =` | 0 |
| d/dx \|x\| at 0 | `AC SHIFT Integral SHIFT ( x Right Right 0 =` | 0 (wrong: not differentiable) |
| ∫₀³ x² dx | `AC Integral x x^2 Right 0 Right 3 =` | 9 |
| ∫₁³⁰ e^(−x) dx (stands for ∫₁^∞) | `AC Integral ALPHA *10^x ^ (-) x Right Right 1 Right 3 0 =` | 0.3678794412 (= 1/e) |
| ∫₀¹ 1/√x dx | `AC Integral d/c 1 Down Square Root x Right Right Right 0 Right 1 =` | Math ERROR (singular end: substitute x = u², ∫₀¹ 2 du = 2) |
| F(5) if F′ = 2/√(2x−1), F(1) = 2 | `AC 2 + Integral d/c 2 Down Square Root 2 x - 1 Right Right Right 1 Right 5 =` | 6 |
| Area between y = x³ − x and y = x − x² | `AC Integral SHIFT ( x ^ 3 Right - x - ( x - x x^2 ) Right Right (-) 2 Right 0 Right + Integral SHIFT ( x ^ 3 Right - x - ( x - x x^2 ) Right Right 0 Right 1 =` | 37/12 |
| Volume about Ox, y = 2(x−1)eˣ on [0; 1] | `AC SHIFT *10^x Integral ( 2 ( x - 1 ) SHIFT ln x Right ) x^2 Right 0 Right 1 =` | 7.505441089 (= π(e² − 5)) |
| ∫₁₆⁵⁵ dx/(x√(x+9)) = a ln2 + b ln5 + c ln11 | `AC Integral d/c 1 Down x Square Root x + 9 Right Right Right 1 6 Right 5 5 =`, `SHIFT ln 3 Ans Right =` | 0.1992790003, e^(3I) = 20/11 → a = 2/3, b = 1/3, c = −1/3 |
| 1² + … + 10² | `AC SHIFT x x x^2 Right 1 Right 1 0 =` | 385 |
| 1·2·…·6 | `AC ALPHA x x Right 1 Right 6 =` | 720 |
| lim x→2 (x² − 4)/(x − 2) | `AC d/c x x^2 - 4 Down x - 2 Right`, `CALC 2 + 1 *10^x (-) 6 = =` | 4.000001 → 4 |
| lim x→∞ (1 + 1/x)ˣ | `AC ( 1 + d/c 1 Down x Right ) ^ x Right`, `CALC 1 *10^x 6 = =` | 2.718280469 → e |
| Horizontal asymptotes of (x+1)/√(4x²+2x+1) | `AC d/c x + 1 Down Square Root 4 x x^2 + 2 x + 1 Right Right`, `CALC 1 *10^x 9 = =`, `CALC (-) 1 *10^x 9 = =` | 0.5000000004, −0.4999999996 → y = ±½ |
| lim x→∞ x(√(x²+1) − x) | `AC x ( Square Root x x^2 + 1 Right - x ) CALC 1 *10^x 3 = =`, then `1 *10^x 6` | 0.49999987 at 10³, **0** at 10⁶ and 10⁹ (cancellation) |

## 3. Hard problems and what to do

1. **Critical points.** SOLVE the hand-derived f′ (check it first: d/dx at one point minus your f′ = 0).
   SOLVE directly on the d/dx template sometimes works and sometimes says Cannot Solve
   (`fxmation://guide/mode-calculate-solve`, item 6). Then compare f at the critical points and the ends
   with CALC. For cubics `MENU 9 2 3` gives the extrema exactly.
2. **Second derivative / concavity.** No nesting: put your hand f′ in the d/dx template, or use
   (f(a+h) − 2f(a) + f(a−h))/h² with h = 10⁻³ (about 6 good digits). Only the sign is needed for convexity.
3. **d/dx at kinks, extrema, inflection points can be wrong without error** (|x| at 0 gives 0). Compare
   one-sided slopes at a ± 10⁻⁴ instead.
4. **Monotonicity and number of extrema.** Table of d/dx f with Step (b − a)/29; read sign changes
   (`fxmation://guide/mode-table`).
5. **Area.** Find all intersections first (SOLVE from several starts, or `MENU 9`), `STO` them so the
   bounds keep 15 digits, integrate f − g piece by piece and add the absolute values. Abs inside ∫ across a
   sign change is slow and less accurate: split instead.
6. **Volume.** π∫f²; between curves π∫|f² − g²|; about Oy rewrite x = g(y). Divide by π (`Ans / SHIFT *10^x`)
   to compare with a·π answers.
7. **Answers of the form a ln p + b ln q + …** e^(k·I) is a fraction for some small integer k: try k = 1,
   2, 3 (or a Table of e^(x·I) with step 1), factor the fraction (`SHIFT ''"`) and divide the exponents by
   k.
8. **Improper integrals.** No ∞: substitute (x = 1/t, x = u²) to a proper integral, or cut where the tail
   is below 10⁻⁸ (e^(−x): 30 is enough; 1/x² is not: substitute). A singular endpoint gives Math ERROR:
   substitute.
9. **Time Out / slow ∫.** Split at kinks, zeros and singularities; in Line input raise the tolerance to
   10⁻⁴; remove Abs. Wait with `fx_wait_idle` (a long timeout) before reading.
10. **Parameter in an integral (find m).** Write m as y (`ALPHA )`), SOLVE with x = any value and
    y = start (the recipe in the SOLVE guide). Try two or three starts if several m are possible; CALC the
    found m back.
11. **Limits you cannot trust.** Use two scales (10⁶ and 10⁹, or a ± 10⁻³ and a ± 10⁻⁶): they must move
    toward the same value. Expressions with cancellation (√(x²+1) − x, 1 − cos x) lose all digits for large
    x: rationalise by hand or stay near 10³–10⁴. One-sided limits: a + 10⁻⁶ and a − 10⁻⁶ separately. Exactly
    at the point: Math ERROR (0/0).
12. **Σ cases.** A recurrence is not a Σ: use the Ans loop (`2 Ans + 1 = = =`). Σ/Π are not accepted by
    SOLVE: tabulate Σ with x as the upper bound and look for the target.

## Sources

[manual: d/dx](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/function_calculations/differential_calculations/syntax.html),
[manual: ∫](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/function_calculations/integration_calculations/syntax.html),
[∫ tips](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/function_calculations/integration_calculations/tips.html),
[Σ](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/function_calculations/sum_calculations/syntax.html),
[Π](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/function_calculations/prod_calculations/syntax.html),
[DThU 2019](https://dthujs.vn/index.php/dthujs/article/download/403/354/683),
[DThU 2020](https://dthujs.vn/index.php/dthujs/article/download/261/216/412),
[maytinhcasio580.com: giới hạn](https://maytinhcasio580.com/tinh-gioi-han/),
[maytinhcasio580.com: tích phân](https://maytinhcasio580.com/tinh-tich-phan/).
[fptshop: bấm lim](https://fptshop.com.vn/tin-tuc/danh-gia/bam-lim-tren-casio-580-180215) uses x = 9999999999999
for +∞ and reads any a×10^(−b) as 0: both mislead (precision loss; small non-zero limits).
