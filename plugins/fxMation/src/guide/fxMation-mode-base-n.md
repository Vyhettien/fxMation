# fx-580VN X: Base-N mode (`MENU 3`)

Integer arithmetic and logic in decimal, hexadecimal, binary and octal: 32-bit two's complement, no
fractions. Rows were run on the Emulator unless marked *(manual)*. The current base is shown as
`[Dec]`, `[Hex]`, `[Bin]` or `[Oct]` on the top line.

## 1. Keys and menu

| Item | Keys |
|---|---|
| DEC / HEX / BIN / OCT | `x^2` / `^` / `log(a,b)` / `ln` (switch the base of the entry, or re-show the last result) |
| Hex digits A–F | `(-)` `''"` `x^-1` `sin` `cos` `tan` (no SHIFT/ALPHA) |
| `OPTN` page 1 | `1` Neg, `2` Not, `3` and, `4` or, `5` xor, `6` xnor |
| `OPTN Down` | `1` d, `2` h, `3` b, `4` o: prefix one number with its base |

There is no minus-sign key here: `(-)` is the hex digit A. Use `OPTN 1` Neg( for a negative number.

## 2. Recipes

| Task | Keys | Screen shows |
|---|---|---|
| 255 in other bases | `MENU 3 AC 2 5 5 =`, then `^`, `log(a,b)`, `ln`, `x^2` | 000000FF, 0000 … 1111 1111, 377, 255 |
| 1F + 1 in HEX | `AC ^ 1 tan + 1 =` | 00000020 |
| 7 ÷ 2 | `AC x^2 7 / 2 =` | 3 (the fraction is cut off, no warning) |
| −5 in DEC, then BIN | `AC x^2 OPTN 1 5 ) =`, `log(a,b)` | −5, 1111 1111 … 1111 1011 |
| 1010 and 1100 | `AC log(a,b) 1 0 1 0 OPTN 3 1 1 0 0 =` | 0000 … 0000 1000 |
| Not(1010) | `AC log(a,b) OPTN 2 1 0 1 0 ) =` | 1111 … 1111 0101 (32 bits: Not(x) = −x − 1) |
| 5 (decimal) + 5 (hex) shown in BIN | `AC log(a,b) OPTN Down 1 5 + OPTN Down 2 5 =` | 0000 … 0000 1010 |
| 2147483647 + 1 | `AC x^2 2 1 4 7 4 8 3 6 4 7 + 1 =` | Math ERROR (out of the 32-bit range) |
| `(-) 5` in DEC | `AC x^2 (-) 5 =` | Syntax ERROR (A is not a decimal digit) |

## 3. Hard problems and what to do

1. **Which base is the input in?** Digits are read in the base shown on the top line: `1 0` in HEX is
   sixteen. Press the base key first, then type. For one operand in another base use the `OPTN Down`
   prefix.
2. **Signed value of a bit pattern.** Enter it in HEX or BIN, press `x^2`: a set top bit shows as a
   negative decimal (FFFFFFFB → −5). Two's complement of n: `OPTN 1` Neg(n).
3. **Long binary results.** BIN shows 32 digits in blocks of four over two lines: read both lines.
4. **Fractions, fixed point, numbers beyond 32 bits.** Base-N cannot: it truncates or gives Math
   ERROR. Do the arithmetic in Calculate (repeated `ALPHA d/c 2` gives quotient and remainder), or
   split a 64-bit value into two 32-bit halves.
5. **Shifts.** There are none: × 2ⁿ or ÷ 2ⁿ (the division truncates like a right shift for positive
   values; watch overflow on ×).

## Sources

[manual: Base-N](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/using_calculation_modes/base_n/),
[manual: errors](https://support.casio.com/global/vi/fx/manual/fx-580VNX_VI/technical_informatoin/errors/error_messages.html).
fx-570ES/991ES pages describe a 16-bit BIN and a `BASE` key: neither applies here. meta.vn labels
000007E5 as the binary of 2021; it is the hexadecimal value (binary 11111100101).
