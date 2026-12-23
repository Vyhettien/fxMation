# fxMation guide: solving problems on the fx-580VN X

The entry point for an AI that drives the CASIO fx-580VN X Emulator through the `fxMation` MCP server.
It says how to work, which mode fits which problem, and what to do when a problem is hard. The detailed,
Emulator-verified key sequences are in the mode guides listed at the end (`fxmation://guide/<name>`,
files `src/guide/fxMation-<name>.md`). `fxmation://spec` holds the key names and the memory map.

## 1. How to work

0. **Read `fxmation://config` first**: the user's wishes (`config/fx-settings.json`), not the calculator's
   state: the setup to enforce, the menu and caption languages, variables to clear or preset. **Write down
   the status icons, the mode and the measured number format (`FIX`/`SCI` digits, Norm 1 or 2: `fxmation://guide/setup`
   section 1) before changing anything; when done, with `setup.restore` true,
   put exactly that back** (e.g. found `R FIX` and π showed `3.14159`: end in Calculate, Radian, Fix 5).
   SETUP keys and the other settings: `fxmation://guide/setup` sections 0 and 2.
1. **Plan the whole key sequence before pressing.** Write the mathematics first (what to compute, which
   mode, which form of answer), then the keys from the mode guide.
2. **Check the state** with `fx_screen`: icons `Math` and `D` (or `R` for calculus/trig with π), no
   `FIX`/`SCI`, no open menu (`◀`), or whatever `setup` in `fxmation://config` asks for. Fix it with
   `fxmation://guide/setup`. Put back every setting you change.
3. **Start clean:** `AC` (twice when a menu or an error might be open), then `MENU` + mode digit. `AC`
   inside a menu only closes the menu; `MENU` is ignored on an error screen.
4. **Press in chunks and wait.** After a mode change, a menu choice or a long calculation (∫, d/dx,
   Table, SOLVE) call `fx_wait_idle` before the next keys: a key pressed while the screen is redrawn can be
   lost or reported late. Then read the result with `fx_screen`.
5. **Read the whole answer:** extra lines (`=` for the next root), `▶` (more text to the right), several
   result pages (`Down`).
6. **Cross-check every answer that matters** by a second route (substitute back with CALC, Verify mode,
   another method, the exact form vs the decimal). Report what you checked.

Key notation: emulator key names separated by spaces, one name per press (`SHIFT sin` = sin⁻¹; `(-)` is
the sign, `-` subtraction; `''"` the °'" key; `x` the variable, `*` multiplication; digits one by one).

## 2. Which tool for which problem

| Problem | Mode / tool | Guide |
|---|---|---|
| Arithmetic, fractions, %, powers, logs, GCD/LCM, prime factors, remainders | Calculate `MENU 1` | `mode-calculate` |
| Physical constants (h, c, e, N_A, R…), unit conversions (km/h, atm, cal, °F…) | CONST `SHIFT 7`, CONV `SHIFT 8` | `constants` |
| Hyperbolic functions, angle-unit marks, engineering prefixes, any mode's function menu | `OPTN` | `optn` |
| Value of an expression, identity check, any equation in one unknown, parameter m | CALC / SOLVE | `mode-calculate-solve` |
| Derivative, tangent, extrema, integral, area, volume, Σ, Π, limits, asymptotes | d/dx, ∫, Σ, CALC (Radian) | `mode-calculate-calculus` |
| Complex numbers, phasors | Complex `MENU 2` | `mode-complex` |
| Number bases, bit logic | Base-N `MENU 3` | `mode-base-n` |
| Matrices, linear systems AX = B, determinants | Matrix `MENU 4` | `mode-matrix` |
| Vectors, Oxyz: angles, areas, volumes, distances, planes | Vector `MENU 5` | `mode-vector` |
| Mean, variance, quartiles, grouped data, E(X), regression | Statistics `MENU 6` | `mode-statistics` |
| Normal / binomial / Poisson, counting, conditional probability, Bayes | Distribution `MENU 7` | `mode-distribution` |
| Monotonicity, counting roots, integer solutions, comparing formulas | Table `MENU 8` | `mode-table` |
| Polynomial equations ≤ degree 4, cubic extrema, systems of 2–4 equations | Equation/Func `MENU 9` | `mode-equation` |
| Polynomial inequalities ≤ degree 4 | Inequality `MENU (-)` | `mode-inequality` |
| True/false of a relation | Verify `MENU ''"` | `mode-verify` |
| Proportions a : b = x : d | Ratio `MENU x^-1` | `mode-ratio` |
| Settings, display, reset | SETUP `SHIFT MENU`, RESET `SHIFT 9` | `setup` |

## 3. Exam questions (THPT from 2025)

- **Part I, multiple choice.** Compute the value and compare, or test each option (CALC, Verify, a
  two-column Table). Eliminate with special values when a parameter is free.
- **Part II, four true/false statements per question (scored by how many are right).** Turn each
  statement into "left − right" and compute (0 = true), or use Verify. For "for all x" test two or three
  ordinary values (not 0 or 1). Answer all four separately.
- **Part III, short answers of at most four characters** (keys like 2016, 1,04, 0,85). Get the exact
  value, then the decimal (`S<>D` / `SHIFT =`), round only at the end as the question says.
- The 2018 programme examines derivatives and integrals, exponentials and logarithms, Oxyz, statistics of
  grouped data, counting, probability up to Bayes. Complex numbers and regression are no longer in it (they
  remain for older exams and physics).

## 4. When a problem is hard

1. **The calculator cannot do the step** (proofs, symbolic formulas, "for which m does it hold for all
   x"): do the algebra yourself and use the calculator to test candidates at 2–3 values.
2. **Precision.** Never retype a rounded display: chain with `Ans`, `STO` into A–F and read back with
   `ALPHA`. Avoid catastrophic cancellation (√(x²+1) − x at x = 10⁶ already gives 0): rationalise by hand.
3. **Samples are not proofs.** Tables and CALC sample points: confirm a location with SOLVE, a value with
   an exact computation, an interval with points just inside and outside each end.
4. **Recognise exact values from decimals.** `S<>D` for fractions; `Ans x^2` for square roots;
   `Ans / SHIFT *10^x` for multiples of π; e^(kI) for combinations of logarithms.
5. **One root per SOLVE.** Several starts guided by a Table; the polynomial solver for degree ≤ 4.
6. **Silent wrong answers** come from: Degree during calculus or trig with π, Fix/Sci hiding digits, the
   frequency column off, grouped-data quartiles read from the calculator, CD (≤) used for ≥, d/dx at a
   kink, ∫ across a sign change or a singular end, Pol/Rec/÷R/Table overwriting x, y, E, F, CONST values
   where the question gives rounded constants (h = 6,625.10⁻³⁴, 1u = 931,5 MeV/c²: type those).
7. **Break long work into stored steps**: shorter expressions avoid Stack ERROR and make each part
   checkable.

## 5. Errors

| Message | Usual cause | What to do |
|---|---|---|
| Syntax ERROR | stray operator, template in linear input, `d/c` in Vector, `(-)` in Base-N DEC, `^` on a matrix, mixed relation directions in Verify | `Left`/`Right` jumps to the spot; fix or `AC` |
| Math ERROR | 0/0 at a limit point, outside a domain, ÷0, singular matrix, singular ∫ end, 32-bit overflow, zero in Ratio | evaluate near the point, substitute, change the method |
| Cannot Solve / Continue:[=] | no root from that start | another start (from a Table); `=` continues, `AC` stops |
| Variable ERROR | SOLVE without the unknown | include the variable |
| Dimension ERROR | matrix/vector not defined (lost when the mode was left) or sizes not compatible | define again, check sizes |
| Range ERROR | Table longer than 30 rows (45 with f(x) only) | larger Step |
| Time Out *(manual)* | ∫ or d/dx did not converge | split the interval; raise the tolerance in Line input |
| Stack ERROR / Argument ERROR *(manual)* | expression too deep / wrong argument | split into stored parts / fix the argument |

## 6. Mode guides

| Resource | File | Content |
|---|---|---|
| `fxmation://guide/setup` | `fxMation-setup.md` | user settings (`fxmation://config`), SETUP map, what each setting changes, reset, display icons |
| `fxmation://guide/constants` | `fxMation-constants.md` | all 47 constants and 40 conversions with keys and values, exam-constant pitfalls |
| `fxmation://guide/optn` | `fxMation-optn.md` | the OPTN menu of every mode and screen, statistics sub-menus, regression items |
| `fxmation://guide/mode-calculate` | `fxMation-mode-calculate.md` | shifted functions, fractions, %, angles, ÷R, FACT, memory, CONST, CONV |
| `fxmation://guide/mode-calculate-solve` | `fxMation-mode-calculate-solve.md` | CALC, SOLVE, parameters, coefficient reading |
| `fxmation://guide/mode-calculate-calculus` | `fxMation-mode-calculate-calculus.md` | d/dx, ∫, Σ, Π, limits, area, volume |
| `fxmation://guide/mode-complex` | `fxMation-mode-complex.md` | complex arithmetic, polar form, z and z̄ |
| `fxmation://guide/mode-base-n` | `fxMation-mode-base-n.md` | bases, two's complement, logic |
| `fxmation://guide/mode-matrix` | `fxMation-mode-matrix.md` | matrices, inverse, det, systems |
| `fxmation://guide/mode-vector` | `fxMation-mode-vector.md` | vectors, Oxyz distances, angles, volumes |
| `fxmation://guide/mode-statistics` | `fxMation-mode-statistics.md` | statistics, grouped data, E(X), regression |
| `fxmation://guide/mode-distribution` | `fxMation-mode-distribution.md` | distributions, counting, Bayes |
| `fxmation://guide/mode-table` | `fxMation-mode-table.md` | value tables and how to read them |
| `fxmation://guide/mode-equation` | `fxMation-mode-equation.md` | polynomial equations, systems, cubic extrema |
| `fxmation://guide/mode-inequality` | `fxMation-mode-inequality.md` | polynomial inequalities |
| `fxmation://guide/mode-verify` | `fxMation-mode-verify.md` | True/False checks |
| `fxmation://guide/mode-ratio` | `fxMation-mode-ratio.md` | proportions |

Every key sequence in a mode guide was run on the fx-580VN X Emulator (English menus) between 2026-12-08
and 2026-12-18; rows marked *(manual)* come from the official user's guide and were not run.

## Sources

| Source | Used for | Reliability |
|---|---|---|
| [CASIO fx-580VN X user's guide (Vietnamese, HTML)](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/) | keys, SETUP, functions, modes, errors | official |
| Nguyễn Thành Nhân et al., [Table on the fx-580VN X](https://dthujs.vn/index.php/dthujs/article/download/261/216/412), Tạp chí Khoa học ĐH Đồng Tháp 9(3), 2020 | tables for monotonicity, extrema, integrals, roots | journal paper, real exam questions |
| Lê Ngô Nhật Huy, Lê Trung Hiếu, [fx-580VN X for grade 12 calculus](https://dthujs.vn/index.php/dthujs/article/download/403/354/683), Tạp chí Khoa học ĐH Đồng Tháp 38, 2019 | cubic extrema, SOLVE, Verify, complex numbers | journal paper; one answer letter wrong |
| [Báo Đại biểu Nhân dân: cấu trúc đề thi 2025](https://daibieunhandan.vn/chi-tiet-cau-truc-dinh-dang-de-thi-tot-nghiep-thpt-tu-nam-2025-10332424.html), [loigiaihay: đề 2025 mã 123](https://loigiaihay.com/de-thi-toan-thpt-nam-2025-ma-123-co-loi-giai-chi-tiet-a186614.html) | exam format and scoring | official reporting; worked solutions |
| Vương Thanh Bình, [Thủ thuật Casio giải nhanh trắc nghiệm Toán 12](https://archive.org/stream/ThuThuatCasioGiaiNhanhTracNghiemToan12VuongThanhBinh/) | asymptotes, area, volume, CALC 1000 + 100i | fx-570 keys, translated |
| [maytinhcasio580.com](https://maytinhcasio580.com/), [meta.vn](https://meta.vn/hotro/), [fptshop.com.vn](https://fptshop.com.vn/tin-tuc/), [hoanghamobile.com](https://hoanghamobile.com/tin-tuc/cach-bam-xac-suat-tren-casio-580/) | worked examples per topic | numbers mostly right; many key sequences wrong for this model (each mode guide says which) |
