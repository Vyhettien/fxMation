# fxMation settings (`config/fx-settings.json`)

**Easiest way to edit:** open the **Settings** tab in the Dashboard (`dashboard\fxMationDashboard.exe`) or ask the AI *"Switch angle unit to Radian / show settings"* (`/fx-setting`). Changes save immediately and sync automatically with **`~/.fxmation/fx-settings.json`** (override via `FXMATION_HOME`) so your preferences survive plugin updates.

`fxMation-mcp.exe` reads this file when it starts (start a new AI session or restart the MCP server after an edit) and serves it,
merged with the defaults, as the `fxmation://config` resource. The AI reads that resource first and
follows it. `fxMation-capture.exe` and the Dashboard use `captures_dir` too.

- Plain JSON; `//` comments and keys starting with `$` (notes) are allowed and ignored.
- A missing file = all defaults. An unknown key, a wrong type or a value outside the list makes the
  server ignore the whole file (defaults), and say why in `fxMation-mcp.exe --check`, on stderr and in
  `fxmation://config` (`error`).
- Any key left out keeps its default.

| Key | Values (default first) | Used by |
|---|---|---|
| `captures_dir` | `""` = `FX_CAPTURES`, else `captures\` next to the repo build, else `Documents\fxMation\captures` (one shared folder for the server, the CLI and the dashboard). A folder: `%VAR%` allowed (`%USERPROFILE%\\Pictures\\fxMation`); relative = from the plugin folder. `FX_CAPTURES` still wins. | server, CLI, Dashboard |
| `language.calculator_menu` | `en`, `vi` | AI: the Emulator's menu language |
| `language.captions` | `vi`, `en` | AI: text it writes on pictures (key log titles) |
| `setup.enforce` | `true`, `false` | AI: set the calculator to the `setup.*` values before solving |
| `setup.restore` | `true`, `false` | AI: when done, put the calculator back to the state it found |
| `setup.input_output` | `MathI/MathO`, `MathI/DecimalO`, `LineI/LineO`, `LineI/DecimalO` | AI |
| `setup.angle_unit` | `Degree`, `Radian`, `Gradian` | AI |
| `setup.number_format` | `Norm 1`, `Norm 2`, `Fix 0`…`Fix 9`, `Sci 0`…`Sci 9` | AI |
| `setup.engineer_symbol` | `Off`, `On` | AI |
| `setup.fraction_result` | `d/c`, `ab/c` | AI |
| `setup.complex` | `a+bi`, `r∠θ` | AI |
| `setup.statistics_frequency` | `Off`, `On` | AI |
| `setup.equation_complex_roots` | `On`, `Off` | AI |
| `setup.table` | `f(x),g(x)`, `f(x)` | AI |
| `setup.recurring_decimal` | `On`, `Off` | AI |
| `setup.decimal_mark` | `Dot`, `Comma` | AI |
| `setup.digit_separator` | `Off`, `On` | AI |
| `recall.clear_before` | `false`, `true` | AI: clear A–F, x, y, z, M, Ans (`SHIFT 9 2 =`) before each problem |
| `recall.report` | `false`, `true` | AI: show RECALL (`SHIFT STO`) and report the variables used |
| `recall.preset` | `{}`, e.g. `{"A": 9.8}` (A–F, x, y, z, M; numbers) | AI: store these before each problem |

Check the file: `.\bin\fxMation-mcp.exe --check` prints `Settings (config)` and `Captures folder`.

## Back to the defaults

- **In the Dashboard:** open the **Settings** tab and click **Reset to default** on any setting (automatically updates `~/.fxmation/fx-settings.json` too).
- **In PowerShell:** `fx-settings-default.json` is a copy of the default values (the server never reads it). Copy it over both the plugin file and the `~/.fxmation/` mirror (if present), then restart the MCP server / Dashboard:

```powershell
Copy-Item config\fx-settings-default.json config\fx-settings.json
if (Test-Path "$env:USERPROFILE\.fxmation\fx-settings.json") {
  Copy-Item config\fx-settings-default.json "$env:USERPROFILE\.fxmation\fx-settings.json"
}
```

Do not edit `fx-settings-default.json`: `test_config` checks that it matches the defaults in the code.

## Contact

- **Email:** [xxorleans0@gmail.com](mailto:xxorleans0@gmail.com)
