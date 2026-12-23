# fx-580VN X: Distribution mode (`MENU 7`), counting and probability

Normal, binomial and Poisson probabilities, plus the counting and conditional-probability work done in
Calculate. Linear input. Rows were run on the Emulator unless marked *(manual)*.

## 1. Menu and parameter order

`MENU 7` page 1: `1` Normal PD, `2` Normal CD, `3` Inverse Normal, `4` Binomial PD; `Down`: `1` Binomial
CD, `2` Poisson PD, `3` Poisson CD. Binomial and Poisson then ask `1` List or `2` Variable.

| Distribution | Prompts in order (each value then `=`; one more `=` computes) |
|---|---|
| Normal PD | x, σ, μ |
| Normal CD | Lower, Upper, σ, μ |
| Inverse Normal | Area (left tail), σ, μ |
| Binomial PD / CD | x, N, p |
| Poisson PD / CD | x, λ |

List mode: type the x values (each `=`), `AC`, `=`, then N and p (or λ) and `=`: a table of P for every x.

## 2. Recipes

| Task | Keys | Screen shows |
|---|---|---|
| Normal PD at 0, σ = 1, μ = 0 | `MENU 7 1 0 = 1 = 0 = =` | 0.3989422804 |
| P(−1 ≤ Z ≤ 1) | `MENU 7 2 (-) 1 = 1 = 1 = 0 = =` | 0.6826894921 |
| z with left area 0.975 | `MENU 7 3 0 . 9 7 5 = 1 = 0 = =` | 1.959964028 |
| B(4; 0.5): P(X = 2) | `MENU 7 4 2 2 = 4 = 0 . 5 = =` | 0.375 |
| B(4; 0.5): P(X ≤ 2) | `MENU 7 Down 1 2 2 = 4 = 0 . 5 = =` | 0.6875 |
| B(4; 0.5): P(X = 0, 1, 2) as a list | `MENU 7 4 1 0 = 1 = 2 = AC = 4 = 0 . 5 = =` | 0.0625, 0.25, 0.375 |
| P(X ≥ 3) for B(10; 0.3) | `MENU 7 Down 1 2 2 = 1 0 = 0 . 3 = =`, `AC MENU 1 AC 1 - Ans =` | 0.3827827872, 0.6172172128 |
| Poisson λ = 2: P(X = 3), P(X ≤ 3) | `MENU 7 Down 2 2 3 = 2 = =`, `MENU 7 Down 3 2 3 = 2 = =` | 0.1804470443, 0.8571234644 |
| 10P4, 10C4, 5! | `AC 1 0 SHIFT * 4 =`, `AC 1 0 SHIFT / 4 =`, `AC 5 SHIFT x^-1 =` | 5040, 210, 120 |
| P(both red \| ≥ 1 red), 5 red + 3 blue, draw 2 | `AC d/c 5 SHIFT / 2 Down 8 SHIFT / 2 - 3 SHIFT / 2 Right =` | 2/5 |
| 7 books on 4 shelves (2025 exam): 7!·C(6,3)/50 | `AC 7 SHIFT x^-1 * 6 SHIFT / 3 / 5 0 =` | 2016 |
| Total probability P(B) = 0.1·0.1 + 0.9·0.9, kept in A | `AC 0 . 1 * 0 . 1 + 0 . 9 * 0 . 9 = STO (-)` | 0.82 |
| Bayes P(A₂ \| B) = 0.9·0.9 / P(B) | `AC 0 . 9 * 0 . 9 / ALPHA (-) =` | 81/82 |

The result of a Variable-mode calculation stays in `Ans`, also after `MENU 1`.

## 3. Hard problems and what to do

1. **"At least / more than / between" with Binomial or Poisson.** CD is always P(X ≤ x). Write the
   conversion before pressing: X ≥ k → 1 − CD(k − 1); X > k → 1 − CD(k); X < k → CD(k − 1);
   a ≤ X ≤ b → CD(b) − CD(a − 1); "at least one" → 1 − PD(0). Off-by-one is the usual wrong answer.
2. **Two CDs in one answer.** Run the first, `AC MENU 1 AC Ans STO (-)`, run the second, then in
   `MENU 1`: `ALPHA (-) - Ans` (or the reverse; not run).
3. **Normal one-sided.** Lower or Upper far away: μ ± 10σ. Inverse Normal uses the left tail: for a right
   tail α use area 1 − α.
4. **Bayes with three branches** (three machines, factories): P(B) as one line of three products,
   `STO (-)`; each posterior = its product / `ALPHA (-)`; the posteriors must add up to 1. Keep P(B|Aᵢ)
   and P(Aᵢ|B) apart, bracket 1 − p.
5. **Counting with restrictions.** Complement first (total − bad). Leading digit ≠ 0: fix it
   (`9 * 9 SHIFT * 3`). n^k arrangements with repetition use `^`. x! stops at 69 (70! is Math ERROR);
   nCr works while n < 10¹⁰ and the value < 10¹⁰⁰: write ratios as one expression so they cancel.
6. **Two-way tables.** P(A|B) = n(A∩B)/n(B): divide counts, not rounded probabilities.
7. **Short-answer rounding** (Part III: at most four characters, e.g. 0,85). Get the exact fraction,
   `S<>D` for the decimal, round as the question says (phần mười / trăm / nghìn = 1 / 2 / 3 decimals).
8. **E(X), V(X)** of a table: Statistics mode with Freq (`fxmation://guide/mode-statistics`), or directly
   Σx·p in Calculate.

## Sources

[manual: Distribution](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/using_calculation_modes/distribution_calculations/),
[manual: nPr, nCr](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/function_calculations/permutation.html),
[maytinhcasio580.com: Bayes](https://maytinhcasio580.com/tinh-xac-suat-co-dieu-kien-bayes/),
[hoanghamobile: xác suất trên 580](https://hoanghamobile.com/tin-tuc/cach-bam-xac-suat-tren-casio-580/),
[meta.vn: xác suất](https://meta.vn/hotro/cach-bam-xac-suat-tren-may-tinh-casio-fx-580-vnx-19895),
[loigiaihay: đề 2025 mã 123](https://loigiaihay.com/de-thi-toan-thpt-nam-2025-ma-123-co-loi-giai-chi-tiet-a186614.html).
