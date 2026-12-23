# fx-580VN X: CALC and SOLVE (Calculate mode)

CALC evaluates a stored expression at values you type; SOLVE (`SHIFT CALC`) finds one root by Newton's
method. They are the main tools for true/false statements, roots of any equation and parameter
questions. Rows were run on the Emulator (Math input, Degree unless stated) unless marked *(manual)*.

## 1. How they work

- **CALC:** type the expression, `CALC`; the calculator asks every variable **in the order they appear in
  the expression**, showing its stored value. Type a value and `=` (or just `=` to keep it); after the last
  one `=` gives the result. `CALC` again (or `=`) starts a new round with the last values. Works in
  Calculate and Complex.
- CALC does **not** evaluate an equation "x² = 4" (Syntax ERROR): type left − right, or use Verify mode.
- **SOLVE:** type an equation with `ALPHA CALC` for "=", or just an expression (= 0), then `SHIFT CALC`.
  It prompts the variables in order of appearance; **the variable highlighted when you press the final `=`
  is solved**, its prompt value is the start value, the others are fixed. After the last prompt the last
  variable is highlighted: `Up` moves the highlight to another variable.
- The answer screen shows the variable, the root (stored in that variable) and L−R (left − right; 0 is
  exact). Calculate mode only. No Σ, Π, Pol, Rec, ÷R or multi-statements in SOLVE.
- Messages: "Variable ERROR" (no unknown), "Cannot Solve" (no root from that start), "Continue:[=]"
  (iteration limit: `=` continues, `AC` stops).

## 2. Recipes

| Task | Keys | Screen shows |
|---|---|---|
| 3A + B at A = 5, B = 10 | `AC 3 ALPHA (-) + ALPHA ''" CALC 5 = 1 0 = =` | prompts A, then B; 25 |
| Prompt order | `AC ALPHA ''" + x x^2 + ALPHA (-) CALC` | asks B first (order of appearance) |
| f(0) and f(π/2) for 2cos x + x (Radian) | `AC 2 cos x ) + x CALC 0 = =`, `CALC SHIFT *10^x / 2 = =` | 2, ½π |
| x² = 2 | `AC x x^2 ALPHA CALC 2 SHIFT CALC 1 = =` | x = 1.414213562, L−R = 0 |
| other root | `SHIFT CALC (-) 1 = =` | x = −1.414213562 |
| 3^(x−1) = 27 | `AC 3 ^ x - 1 Right ALPHA CALC 2 7 SHIFT CALC 0 = =` | x = 4 |
| \|x − 1\| = 3, two starts | `AC SHIFT ( x - 1 Right ALPHA CALC 3 SHIFT CALC 1 0 = =`; again with `(-) 1 0` | 4; −2 |
| x³ − 3x + A = 0 for x with A = 1 | `AC x ^ 3 Right - 3 x + ALPHA (-) SHIFT CALC 0 = 1 = Up =` | x = 0.3472963553 |
| same keys without `Up` | `... SHIFT CALC 1 = 0 = =` | solves A instead: A = 2 (with x = 1) |
| No unknown | `AC 5 + 2 SHIFT CALC` | Variable ERROR |
| Coefficients by CALC at 1000 | `AC x ^ 3 Right - 6 x x^2 + 1 1 x - 6 CALC 1 0 0 0 = =` | 994010994 → 1 \| −6 \| 11 \| −6 (blocks of 3 digits, borrow from the left) |
| Parameter in an integral (find m) | `AC Integral x ( cos x ) + 2 ALPHA ) ) Right 0 Right SHIFT *10^x / 2 Right - ( 2 SHIFT *10^x x^2 + SHIFT *10^x / 2 - 1 )`, `SHIFT CALC 0 = 0 = =` (Radian) | y = 8, L−R = 0 |

## 3. Hard problems and what to do

1. **All roots / how many roots.** One start gives one root. Look at a Table first, then SOLVE from a start
   next to every sign change; collect distinct roots. Polynomials of degree ≤ 4: `MENU 9 2` lists them all.
   To push SOLVE away from a found root r, solve f(x)/(x − r) (never start at r).
2. **Cannot Solve / Continue.** Check the typing (closing brackets, Radian), then move the start closer,
   try the other sign, match the scale of the root (start 10⁻⁷ for a tiny root), or rewrite the equation
   (clear denominators, take logs). Accept a root only when L−R ≈ 0.
3. **Double (touching) roots.** f does not change sign; SOLVE crawls or fails. Solve f′ = 0 (hand
   derivative) and CALC f there: 0 ⇒ double root.
4. **Root inside [a; b] only.** Start at the midpoint; discard roots outside. SOLVE knows no domain: ln of
   a negative gives Math ERROR, not a warning.
5. **Parameter m (multiple choice).** Put m in a letter (A or y). Test each option: store it, SOLVE for x
   from several starts, count/locate roots. Or solve for m at a fixed x (move the highlight to m). Boundary
   values of m often give double roots (item 3).
6. **SOLVE on a d/dx template is unreliable.** It worked for d/dx(x³ − 3x) (start 2 → x = 1) and for
   d/dx(2cos x + x) − 1 (start 2 → x = π), but returned Cannot Solve for d/dx(2cos x + x) = 0 from 0.5 (root
   π/6). Prefer the hand derivative (check it with d/dx at one point first), and try several starts.
7. **Identities and true/false.** CALC left − right at two or three ordinary values (not 0, 1): all 0 ⇒
   very likely true; any non-zero value ⇒ false. Trig in Radian; ±1×10⁻¹² counts as 0.
8. **Reading coefficients by CALC at 1000.** Works for integer coefficients |c| < 500 and degree ≤ 3
   (10 display digits); read 3-digit blocks from the right, a block > 500 means a negative coefficient and a
   borrow. Check the factorisation afterwards.
9. **Keep the root.** SOLVE stores it in the solved variable (x); `STO` it in A–F before the next SOLVE or
   Table overwrites x.

## Sources

[manual: SOLVE](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/function_calculations/using_solve/),
[manual: SOLVE examples](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/function_calculations/using_solve/example.html),
[manual: CALC](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/function_calculations/using_calc/),
[DThU 2019](https://dthujs.vn/index.php/dthujs/article/download/403/354/683) (SOLVE with parameters, the m = 8
integral), [DThU 2020](https://dthujs.vn/index.php/dthujs/article/download/261/216/412) (Table + SOLVE + STO).
fptshop.com.vn types x as `ALPHA )`: that is y on this model.
