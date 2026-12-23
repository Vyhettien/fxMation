# fx-580VN X: Calculate mode (`MENU 1`)

Arithmetic, fractions, powers and roots, percent, angles, memory and the special functions. CALC and
SOLVE are in `fxmation://guide/mode-calculate-solve`, d/dx, ∫, Σ, Π and limits in
`fxmation://guide/mode-calculate-calculus`. Every row was run on the Emulator (Math input, Degree,
Norm 1) unless marked *(manual)*. `''"` is the °'" key.

## 1. Keys that are not printed on the key

| Function | Keys | Function | Keys |
|---|---|---|---|
| π / e | `SHIFT *10^x` / `ALPHA *10^x` | ≈ (decimal result) | `SHIFT =` |
| e^□ / 10^□ | `SHIFT ln` / `SHIFT log(a,b)` | log₁₀( | `SHIFT (-)` |
| ∛ / x³ / ⁿ√ | `SHIFT Square Root` / `SHIFT x^2` / `SHIFT ^` | Abs | `SHIFT (` |
| x! / nPr / nCr | `SHIFT x^-1` / `SHIFT *` / `SHIFT /` | % | `SHIFT Ans` |
| Pol( / Rec( | `SHIFT +` / `SHIFT -` | Rnd( | `SHIFT 0` |
| Int( / Intg( | `ALPHA +` / `ALPHA -` | GCD( / LCM( | `ALPHA *` / `ALPHA /` |
| ÷R (quotient, remainder) | `ALPHA d/c` | RanInt#( / Ran# | `ALPHA .` / `SHIFT .` |
| comma between arguments | `SHIFT )` | colon (multi-statement) | `ALPHA Integral` |
| mixed-number template | `SHIFT d/c` | recurring-decimal mark | `ALPHA Square Root` |
| prime factors (FACT) | `SHIFT ''"` after `=` | ab/c ↔ d/c | `SHIFT S<>D` |
| PreAns | `ALPHA Ans` | M− | `SHIFT M+` |
| RECALL (all variables) | `SHIFT STO` | UNDO / INS | `ALPHA DEL` / `SHIFT DEL` |
| CONST / CONV | `SHIFT 7` / `SHIFT 8` | ENG ← | `SHIFT ENG` |

Variables: A `(-)`, B `''"`, C `x^-1`, D `sin`, E `cos`, F `tan`, x `x` (or `ALPHA (`), y `)`,
z `S<>D`, M `M+`. Read with `ALPHA` + key, store with `STO` + key. **y is `ALPHA )`, z is `ALPHA S<>D`.**

`OPTN` in Calculate: `1` Hyperbolic Func (`1` sinh … `6` tanh⁻¹), `2` Angle Unit (`1` °, `2` ʳ, `3` ᵍ),
`3` Engineer Symbol (`1` m `2` μ `3` n `4` p `5` f `6` k `7` M `8` G `9` T, then P, E). There is no CATALOG.

## 2. Recipes

| Task | Keys | Screen shows |
|---|---|---|
| √4 + 5 | `AC Square Root 4 Right + 5 =` (without `Right`: √(4+5)) | 7 |
| 6 ÷ 2(1+2) | `AC 6 / 2 ( 1 + 2 ) =` | 1 (implied product binds first) |
| −2² vs (−2)² | `AC (-) 2 x^2 =` | −4: bracket the negative base |
| 3½ + 5 | `AC SHIFT d/c 3 Right 1 Right 2 Right + 5 =` | 17/2 |
| 1/7 and its forms | `AC 1 d/c 7 =`, `S<>D`, `S<>D` | 1/7, 0.(142857), 0.1428571429 |
| 0.(36) as a fraction | `AC 0 . ALPHA Square Root 3 6 =` | 4/11 |
| 0.(3) + 0.(45) | `AC 0 . ALPHA Square Root 3 Right + 0 . ALPHA Square Root 4 5 =`, `S<>D` | 26/33, 0.(78) |
| What % is 660 of 880 | `AC 6 6 0 / 8 8 0 SHIFT Ans =` | 75 |
| 2500 + 15 % | `AC 2 5 0 0 + 2 5 0 0 * 1 5 SHIFT Ans =` | 2875 |
| 2°20'30" + 0°39'30" | `AC 2 ''" 2 0 ''" 3 0 ''" + 0 ''" 3 9 ''" 3 0 ''" =` | 3°0'0" |
| 2.255° in °'" | `AC 2 . 2 5 5 SHIFT =`, `''"` | 2°15'18" |
| sinh 1 | `AC OPTN 1 1 1 ) =` | 1.175201194 |
| π/2 rad in degrees | `AC ( SHIFT *10^x / 2 ) OPTN 2 2 =` | 90 |
| Pol(3, 4) | `AC SHIFT + 3 SHIFT ) 4 ) =` | r=5, θ=53.13010235 (also stored: x = 5, y = θ) |
| Rec(2, 60°) | `AC SHIFT - 2 SHIFT ) 6 0 ) =` | x=1, y=1.732050808 (stored in x, y) |
| GCD(28, 35) | `AC ALPHA * 2 8 SHIFT ) 3 5 ) =` | 7 |
| RanInt#(1, 6) | `AC ALPHA . 1 SHIFT ) 6 ) =` | an integer 1–6 |
| 5 ÷R 2 | `AC 5 ALPHA d/c 2 =` | 2, R=1 (quotient in E, remainder in F) |
| ÷R inside a sum | `AC 1 0 + 1 7 ALPHA d/c 6 =` | 12 (only the quotient continues) |
| ÷R of a negative | `AC (-) 5 ALPHA d/c 2 =` | −5/2 (silently plain division) |
| Prime factors | `AC 1 0 1 4 = SHIFT ''"` | 2×3×13² |
| FACT gives up | `AC 4 1 0 4 6 7 6 = SHIFT ''"` | 2²×(1026169): 1026169 = 1013² is left in brackets |
| Fibonacci with PreAns | `AC 1 = 1 = Ans + ALPHA Ans = = =` | 5 (2, 3, 5) |
| uₙ₊₁ = 2uₙ + 1, u₁ = 1 | `AC 1 =`, `2 Ans + 1 =`, `=`, `=` | 15 (= u₄) |
| Memory M | `AC 0 STO M+ AC 2 3 + 9 M+ 5 3 - 6 M+ 4 5 * 2 SHIFT M+ 9 9 / 3 M+ AC ALPHA M+ =` | 22 (`M` icon on) |
| Two statements | `AC 3 + 3 ALPHA Integral 3 * 3 =`, `=` | 6, then 9 |
| Speed of light c₀ | `AC SHIFT 7 1 3 =` | 299792458 |
| 5 cm in inches | `AC 5 SHIFT 8 1 2 =`, `S<>D` | 250/127, then 1.968503937 |
| All variables at once | `AC SHIFT STO` (`AC` closes) | A=…, B=…, … z=… |

- CONST (`SHIFT 7`): `1` Universal, `2` Electromagnetic, `3` Atomic&Nuclear, `4` Physico-Chem, `Down`
  for more. CONV (`SHIFT 8`): `1` Length, `2` Area, `3` Volume, `4` Mass, `Down` Velocity, Pressure,
  Energy, Power, then Temperature. Menus with more than 9 items label the extra ones `A`, `B`, `C`
  (keys `(-)`, `''"`, `x^-1`). Every constant, conversion and their pitfalls: `fxmation://guide/constants`;
  every OPTN menu: `fxmation://guide/optn`.
- `ALPHA DEL` (UNDO) takes back the last key: `1 2 3 ALPHA DEL` leaves 12.
- Errors show `[AC] :Cancel` and `[◀][▶]:Goto`: `Right` puts the cursor on the faulty spot.

## 3. Hard problems and what to do

1. **Template cursor in the wrong box.** In Math input the cursor stays in a box until `Right`. Count
   one `Right` per box you leave (`^`, √, fraction denominator, `log(a,b)` base and argument). A
   wrong expression is better fixed with `ALPHA DEL` (UNDO) or `AC Left` (reopen) than retyped.
2. **Precision between steps.** Never retype a 10-digit result: the calculator keeps 15 digits. Use
   `Ans`, or `STO` a letter and read it back with `ALPHA`. Pressing an operator right after a result
   types `Ans` for you.
3. **Hidden overwrites.** Pol/Rec write x and y, ÷R writes E and F, `STO` and `M+` also change Ans,
   a Table overwrites x. Keep your own values in A–D, z or M while using these.
4. **Big radicals and factorisation.** FACT handles integers up to 10 digits; a prime factor ≥ 1018081
   (1009²) stays in brackets. Fall back to trial division with `ALPHA d/c` (remainder in F) or GCD.
   To simplify √n, factor n and pull out the squares; `=` in MathO already returns k√m.
5. **Remainders with negatives or decimals.** ÷R silently becomes ordinary division. Use
   `n - d Intg ( n / d )` for a true modulo.
6. **Percent placement.** `SHIFT Ans` divides only its left neighbour by 100: `a / b SHIFT Ans` is 100a/b;
   `A + A * p SHIFT Ans` is A(1 + p/100). If a result is 100× off, check where `%` sits.
7. **Exact versus decimal.** `=` gives the exact form, `SHIFT =` the decimal. Recurring output needs
   SETUP Recurring Dec On and ≤ 10 digits in the mixed form.
8. **Angle unit.** Trig, Pol/Rec and inverse trig use the SETUP unit. Convert one value without changing
   SETUP with `OPTN 2` right after it (inside the bracket).

## Sources

[manual: basic calculations](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/basic_calculations/),
[function calculations](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/function_calculations/),
[remainder](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/basic_calculations/remainder_calculations.html),
[prime factors](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/basic_calculations/prime_factorization.html),
[percent](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/basic_calculations/percent_calculations.html),
[constants](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/function_calculations/scientific_constants.html),
[conversion](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/function_calculations/metric_conversion.html).
quantrimang.com says `SHIFT ^` is a power key and `SHIFT RCL` stores; on this model `^` is the power key
(`SHIFT ^` is ⁿ√) and storing is `STO`. cellphones.com.vn adds an extra `=` when storing: not needed.
