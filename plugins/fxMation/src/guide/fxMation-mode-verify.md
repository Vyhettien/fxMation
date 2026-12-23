# fx-580VN X: Verify mode (`MENU ''"`)

Judges a typed relation and prints True or False: the direct tool for true/false (đúng/sai) statements.
Rows were run on the Emulator unless marked *(manual)*.

## 1. How it works

Type both sides with a relation from `OPTN`: `1` =, `2` ≠, `3` >, `4` <, `5` ≥, `6` ≤ (`ALPHA CALC` also
types =), then `=`. Variables use their stored values. Ans becomes 1 for True and 0 for False, and keeps
that value in other modes.

## 2. Recipes

| Task | Keys | Screen shows |
|---|---|---|
| 2 < 3 | `MENU ''" 2 OPTN 4 3 =` | True |
| 2² = 2 + 2 = 4 (chain) | `AC 2 x^2 OPTN 1 2 + 2 OPTN 1 4 =` | True |
| 3 < π < 4 | `AC 3 OPTN 4 SHIFT *10^x OPTN 4 4 =` | True |
| 5 ≤ 6 ≥ 4 (mixed directions) | `AC 5 OPTN 6 6 OPTN 5 4 =` | Syntax ERROR |
| 10C3 = 120 | `MENU ''" AC 1 0 SHIFT / 3 ALPHA CALC 1 2 0 =` | True |
| A = log 3, B = log 2 stored, then log₂3 = A/B | `AC log(a,b) 1 0 Right 3 Right = STO (-)`, `AC log(a,b) 1 0 Right 2 Right = STO ''"`, `MENU ''" log(a,b) 2 Right 3 Right ALPHA CALC d/c ALPHA (-) Down ALPHA ''" Right =` | True |
| log 2.25 = A/B | `MENU ''" log(a,b) 1 0 Right 2 . 2 5 Right ALPHA CALC d/c ALPHA (-) Down ALPHA ''" Right =` | False |
| Ans after a True | `AC MENU 1 AC Ans =` | 1 |

## 3. Hard problems and what to do

1. **"True for all x" (identities).** Verify checks numbers, not algebra: store two or three unrelated
   values in x (0.7, 3.1, −2.3; never only 0, 1, 2) and verify at each. One False refutes; Trues are
   strong evidence, not proof.
2. **Statements with given logs/parameters.** Store the given values first (a = log 3 → `STO (-)`), then
   verify every option: in a four-statement question, record each part; never stop at the first True.
3. **Near-equal numbers.** Verify compares rounded decimals: a 12th-digit difference may still say True.
   When it matters, compute left − right in Calculate and look at the size.
4. **Chains are refused** when directions are mixed or ≠ is combined with < or >: split into separate
   checks.
5. **Math ERROR on one side** (log of a negative, tan 90°): the statement is undefined there; say so.
6. **Rounded data in the question** (log 2 ≈ 0.301): verifying against the true log 2 gives False; store the
   rounded value if the statement is meant literally.

## Sources

[manual: Verify](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/using_calculation_modes/using_verify/),
[DThU 2019](https://dthujs.vn/index.php/dthujs/article/download/403/354/683) (log identities, 2.4),
[meta.vn: đúng sai](https://meta.vn/hotro/cach-bam-dung-sai-tren-may-tinh-casio-fx-580vnx-20411).
