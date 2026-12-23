---
name: fx-setting
description: View or change fxMation settings in config/fx-settings.json (mirrored to ~/.fxmation/fx-settings.json so preferences survive plugin updates): captures folder, Emulator menu and caption language, calculator SETUP defaults (angle unit, MathI/MathO, decimal mark, Fix/Sci/Norm, complex, table), and RECALL memory variable rules. Use when the user asks to view or change fxMation settings ("xem thiết lập fxMation", "đổi sang độ/radian", "đổi dấu phẩy thập phân", "đổi thư mục lưu ảnh", "show my fxMation settings"), or invokes /fx-setting.
argument-hint: '<optional: show | setting to change, e.g. "đổi sang Radian">'
---

# fx-setting

Read and update `config/fx-settings.json` safely with valid keys only. Reply in the user's language.

## Storage & Sync

- **Plugin file:** `config/fx-settings.json` (defaults backup: `config/fx-settings-default.json`, full docs: `config/README.md` / `config/README_en.md`).
- **Persistent mirror:** `%USERPROFILE%\.fxmation\fx-settings.json` (or `%FXMATION_HOME%\fx-settings.json`). `fxMation-mcp.exe` and `fxMation-dashboard.exe` reconcile both at startup; when editing from chat, write **both** files so changes survive plugin upgrades.

## Valid Keys (unknown keys invalidate the whole file)

| Key | Allowed values | Default |
|---|---|---|
| `captures_dir` | Path string (`%VAR%` ok; `""` = `Documents\fxMation\captures`) | `""` |
| `language.calculator_menu` | `"en"`, `"vi"` | `"en"` |
| `language.captions` | `"en"`, `"vi"` | `"vi"` |
| `setup.enforce` | `true`, `false` | `true` |
| `setup.restore` | `true`, `false` | `true` |
| `setup.input_output` | `"MathI/MathO"`, `"MathI/DecimalO"`, `"LineI/LineO"`, `"LineI/DecimalO"` | `"MathI/MathO"` |
| `setup.angle_unit` | `"Degree"`, `"Radian"`, `"Gradian"` | `"Degree"` |
| `setup.number_format` | `"Norm 1"`, `"Norm 2"`, `"Fix 0"`..`"Fix 9"`, `"Sci 0"`..`"Sci 9"` | `"Norm 1"` |
| `setup.engineer_symbol` | `"On"`, `"Off"` | `"Off"` |
| `setup.fraction_result` | `"d/c"`, `"ab/c"` | `"d/c"` |
| `setup.complex` | `"a+bi"`, `"r∠θ"` | `"a+bi"` |
| `setup.statistics_frequency` | `"On"`, `"Off"` | `"Off"` |
| `setup.equation_complex_roots` | `"On"`, `"Off"` | `"On"` |
| `setup.table` | `"f(x)"`, `"f(x),g(x)"` | `"f(x),g(x)"` |
| `setup.recurring_decimal` | `"On"`, `"Off"` | `"On"` |
| `setup.decimal_mark` | `"Dot"`, `"Comma"` | `"Dot"` |
| `setup.digit_separator` | `"On"`, `"Off"` | `"Off"` |
| `recall.clear_before` | `true`, `false` | `false` |
| `recall.report` | `true`, `false` | `false` |
| `recall.preset` | Object mapping `"A"`..`"F"`, `"x"`, `"y"`, `"z"`, `"M"` → finite number | `{}` |

## Steps

1. **Read** `fxmation://config` (or `config/fx-settings.json` directly).
2. **If viewing:** show active values grouped as Captures folder, Language, Calculator SETUP, and Memory Variables.
3. **If changing:**
   - Validate every key and value against the table above.
   - Write UTF-8 JSON to `config/fx-settings.json` **and** copy it to `%USERPROFILE%\.fxmation\fx-settings.json` (or `%FXMATION_HOME%\fx-settings.json`).
   - Run `bin/fxMation-mcp.exe --check` (if built) to verify `Settings (config) : OK`.
   - Remind the user to restart the MCP session for `fxMation-mcp.exe` to pick up changes (the dashboard's **Settings** tab saves immediately).
