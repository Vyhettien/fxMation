# fx-580VN X: SETUP, reset and display state

Read this before any calculation whose result depends on a setting (angle, number format, fractions,
statistics frequency, table rows, decimal mark). Every key sequence was run on the fx-580VN X Emulator
(English menus) unless marked *(manual)*. `''"` below is the °'" key.

## 0. User settings (`fxmation://config`)

The user keeps their wishes in `config/fx-settings.json` of the plugin; the server serves it, merged with
the defaults, as `fxmation://config` (JSON: `file`, `found`, `error`, `captures_dir`, `settings`). Read it
once at the start of a session. `error` not null: the file was ignored (defaults used): tell the user the
reason in one line. The file holds the user's wishes, **not the calculator's current state**: read that from
the status icons (section 1) before you change anything, and note it.

| Setting | What you do |
|---|---|
| `setup.enforce` true | Before solving, read the status line and SETUP (section 2) and set every `setup.*` item that differs. Status icons alone do not show Fraction Result, Decimal Mark, Table etc.: check those when the problem depends on them. |
| `setup.restore` true | When the work is done, put the calculator back to the state you noted at the start (e.g. it was in Radian: leave it in Radian, even though `setup.angle_unit` is Degree). false: leave it in the `setup.*` state. |
| `setup.*` values | Names as in section 2: `input_output` MathI/MathO…, `angle_unit` Degree/Radian/Gradian, `number_format` Norm 1/2, Fix 0–9, Sci 0–9, `engineer_symbol`, `fraction_result` d/c or ab/c, `complex` a+bi or r∠θ, `statistics_frequency`, `equation_complex_roots`, `table` f(x) or f(x),g(x), `recurring_decimal`, `decimal_mark` Dot/Comma, `digit_separator`. A problem that needs another setting (Radian for calculus) still gets it: change it, then put back the configured value. |
| `language.calculator_menu` | `en` or `vi`: the Emulator's menu language. Menus have the same item numbers in both; only the words differ. If the screen shows the other language, set it: `AC SHIFT MENU Up 1 2` = Tiếng Việt, `AC SHIFT MENU Up 1 1` = English (the list reads `1:English 2:Tiếng Việt` in both languages; wait for each screen, a key pressed during the redraw is lost), or just read it as it is. Common Vietnamese screens: below the SETUP map. |
| `language.captions` | Language of text you write on pictures: key log titles (`fx_record` `title`). |
| `recall.clear_before` true | Clear variables before each problem: `SHIFT 9 2 =` (clears A–F, x, y, z, M, Ans; section 4). |
| `recall.preset` | Store each value before solving: `value STO var` (e.g. `9 . 8 STO (-)` = A). |
| `recall.report` true | After solving, show the variables (`SHIFT STO`) and report the ones you used. |
| `captures_dir` | The server already writes pictures and videos there; `captures_dir` in the report is the folder really used. Empty in the file = `FX_CAPTURES`, else `Documents\fxMation\captures` (the same folder for every fxMation process). |

## 1. Check the state first

The status line of `fx_screen` tells you most of the state:

| Icon | Meaning | If it is wrong |
|---|---|---|
| `Math` | Math input (textbook templates) | `SHIFT MENU 1 1` |
| `D` / `R` / `G` | Degree / Radian / Gradian | `SHIFT MENU 2 1` / `2 2` / `2 3` |
| `FIX` / `SCI` | Fix or Sci number format | `SHIFT MENU 3 3 1` (Norm 1) |
| `M` | independent memory M ≠ 0 | `0 STO M+` clears it |
| `E` | Engineer Symbol on | `SHIFT MENU 4 2` |
| `◀` | a menu is open | `AC` |

Default working state for exam work and for `dev-tests` (test_direct expects it): **Math, D, Norm 1,
Dot, Calculate mode**. An earlier session may have left Radian or Fix on: look before you trust a number.

**Measure the number format** (the icons show neither the digit count of Fix/Sci nor Norm 1 versus Norm 2).
In Calculate mode, before you change anything, so that `setup.restore` can put back exactly what you found:

| Check | Keys | Read the result (run on the Emulator) |
|---|---|---|
| `FIX` lit | `AC SHIFT ×10^x SHIFT =` (π as a decimal) | digits after the point: `3.` Fix 0, `3.142` Fix 3, `3.14159` Fix 5, `3.141592654` Fix 9 |
| `SCI` lit | the same keys | significant digits: `3.142×10⁰` Sci 4; all ten digits `3.141592654×10⁰` Sci 0 |
| neither lit | `AC 1 ÷ 1 0 0 0 SHIFT =` | `1×10⁻³` Norm 1, `0.001` Norm 2 |

Both checks overwrite `Ans`. Restore with the SETUP keys of section 2: Fix n = `SHIFT MENU 3 1 n`, Sci n =
`SHIFT MENU 3 2 n` (n = 0 means 10 digits), Norm 1/2 = `SHIFT MENU 3 3 1` / `3 3 2`.

## 2. SETUP map (`SHIFT MENU`)

Four pages; `Down` goes to the next page and wraps from page 4 back to page 1 (`Up` from page 1 opens
page 4). Choose an item with its digit, then an option with its digit: no `=`. `AC` leaves.

| Page | 1 | 2 | 3 | 4 |
|---|---|---|---|---|
| 1 | Input/Output | Angle Unit | Number Format | Engineer Symbol |
| 2 (`Down`) | Fraction Result | Complex | Statistics | Equation/Func |
| 3 (`Down Down`) | Table | Recurring Dec | Decimal Mark | Digit Separator |
| 4 (`Up`) | Language | Contrast | | |

| Item | Options (default **bold**) | Keys |
|---|---|---|
| Input/Output | **1 MathI/MathO**, 2 MathI/DecimalO, 3 LineI/LineO, 4 LineI/DecimalO | `SHIFT MENU 1 n` |
| Angle Unit | **1 Degree**, 2 Radian, 3 Gradian | `SHIFT MENU 2 n` |
| Number Format | 1 Fix (then 0–9), 2 Sci (then 0–9), 3 Norm (then **1** or 2) | `SHIFT MENU 3 1 3` = Fix 3 |
| Engineer Symbol | 1 On, **2 Off** | `SHIFT MENU 4 n` |
| Fraction Result | 1 ab/c (mixed), **2 d/c** (improper) | `SHIFT MENU Down 1 n` |
| Complex | **1 a+bi**, 2 r∠θ | `SHIFT MENU Down 2 n` |
| Statistics (Frequency column) | 1 On, **2 Off** | `SHIFT MENU Down 3 n` |
| Equation/Func (complex roots) | **1 On**, 2 Off | `SHIFT MENU Down 4 n` |
| Table | 1 f(x) (45 rows), **2 f(x),g(x)** (30 rows) | `SHIFT MENU Down Down 1 n` |
| Recurring Dec | **1 On**, 2 Off | `SHIFT MENU Down Down 2 n` |
| Decimal Mark | **1 Dot**, 2 Comma | `SHIFT MENU Down Down 3 n` |
| Digit Separator | 1 On, **2 Off** | `SHIFT MENU Down Down 4 n` |
| Language / Contrast | `1` English, `2` Tiếng Việt; contrast screen | `SHIFT MENU Up 1 1` / `Up 1 2` (run); `Up 2` *(manual)* |

**Vietnamese menus** (`language.calculator_menu` `vi`), seen on the Emulator. Item numbers are the same as in English,
so every key sequence in the guides works unchanged; read the words with this table:

| English | Tiếng Việt |
|---|---|
| Input/Output, Angle Unit, Number Format, Engineer Symbol | Nhập/Xuất, Đơn vị góc, Định dạng số, Ký hiệu kthuật |
| Language, Contrast | Ngôn ngữ, Sáng/tối Mhình |
| Calculate (mode menu, item 1) | Ptính thường |
| OPTN in Calculate: Hyperbolic Func, Angle Unit, Engineer Symbol | Hàm Hyperbolic, Đơn vị góc, Ký hiệu kthuật |
| Statistics: 1-Variable, y=a+bx, … | Tính tkê 1-biến, y=a+bx, … |
| OPTN in Statistics: Select Type, 1-Variable Calc, Data | Chọn kiểu tính, Tính 1-biến, Dữ liệu |
| Equation/Func: Simul Equation, Polynomial | Hệ phương trình, Phương trình |
| Math ERROR: [AC] Cancel, [◀][▶] Goto | Lỗi phép tính: [AC] Hủy, [◀][▶] Đi đến |

Settings are calculator-wide (not per mode) and survive mode changes and power-off.

## 3. What each setting does to a result (run)

| Test | Keys | Screen shows |
|---|---|---|
| Fraction Result ab/c | `AC SHIFT MENU Down 1 1 AC 7 d/c 3 Right =`, then `SHIFT S<>D` | 2⅓, then 7/3 (restore `SHIFT MENU Down 1 2`) |
| Decimal Mark Comma | `AC SHIFT MENU Down Down 3 2 AC 1 d/c 2 Right SHIFT =` | 0,5 (input still uses `.`; restore `... 3 1`) |
| Digit Separator On | `AC SHIFT MENU Down Down 4 1 AC 1 2 3 4 5 6 7 =` | 1 234 567 (restore `... 4 2`) |
| Fix 3 + Rnd | `AC SHIFT MENU 3 1 3 AC SHIFT 0 1 0 / 3 ) * 3 =` vs `AC 1 0 / 3 * 3 =` | 9999/1000 vs 10.000 |
| MathO keeps exact forms | `AC 0 . 0 0 5 =` | 1/200 (a decimal input becomes a fraction) |

- **Fix/Sci only round the display**; the stored value keeps 15 digits. `Rnd(` (`SHIFT 0`) rounds the
  stored value. A fraction result stays a fraction under Fix: finish with `SHIFT =` for the decimal.
- **Norm 1** shows ×10ⁿ below 0.01; **Norm 2** only below 10⁻⁹ *(manual)*. Both above 10¹⁰.
- **MathI/MathO** returns fractions, √ and π forms; `SHIFT =` (≈) or `S<>D` gives the decimal.
  DecimalO modes never show exact forms.
- **Line input** (`SHIFT MENU 1 3`) is the only place where ∫ and d/dx accept a tolerance argument.

## 4. Reset (`SHIFT 9`)

`SHIFT 9` shows `Reset?` with `1 Setup Data`, `2 Memory`, `3 Initialize All`; then `=` = Yes, `AC` =
cancel *(the Yes step is manual)*.

| Item | Clears | Keeps |
|---|---|---|
| 1 Setup Data | all SETUP items back to defaults, mode back to Calculate | variables, Ans, M |
| 2 Memory | A–F, x, y, z, M, Ans | settings |
| 3 Initialize All | both | Language, Contrast |

- Never reset just to "clean up": it wipes the user's variables. Change only what you need and put it
  back. `fx_reset` (the MCP tool) restarts the CPU and keeps settings and memory.
- History (`Up` after `AC`) is lost on a mode change, an Input/Output change or any reset; PreAns is lost
  when you leave Calculate.
- `SHIFT OPTN` does nothing on this model (there is no QR-code function).

## 5. Hard cases

1. **A number is silently wrong.** Look at the icons: `D` during calculus or trig-with-π, `FIX`/`SCI`
   hiding digits, Comma mark (`0,5`, separators), Freq column off in Statistics, complex roots off in
   Equation. Fix the setting, recompute.
2. **The question wants a decimal, the screen shows √ or π.** `SHIFT =` instead of `=`, or `S<>D`.
   Do not switch to DecimalO only for that.
3. **You need a rounded intermediate value** (the exam rounds at each step): `Rnd(` under Fix n.
   Otherwise never round in between: keep values in `Ans` or variables.
4. **Unknown state, many things changed.** `SHIFT 9 1 =` restores every setting without touching
   memory. Tell the user you did it.
5. **Reading the LCD by program.** Turn Digit Separator off and Decimal Mark to Dot first.

## Sources

[manual: SETUP items](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/calculation_calculator/configuring_calculator/available.html),
[Setup Data reset](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/calculation_calculator/configuring_calculator/initializing.html),
[Memory reset](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/basic_calculations/memory_functions/memories.html),
[Initialize All](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/before_using_calculator/initializing.html),
[Rnd](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/function_calculations/rounding_function.html),
[history](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/basic_calculations/calculation_history/calculation_history.html).
[gearvn](https://gearvn.com/blogs/thu-thuat-giai-dap/cach-su-dung-may-tinh-casio) gives `SHIFT MODE` for
SETUP: that is the fx-570ES key; here it is `SHIFT MENU`.
