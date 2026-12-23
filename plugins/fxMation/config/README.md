# Cài đặt fxMation (`config/fx-settings.json`)

**Cách chỉnh nhanh nhất:** mở tab **Thiết lập (Settings)** trên Dashboard (`dashboard\fxMationDashboard.exe`) hoặc nhắn AI *"Đổi góc sang Radian / xem thiết lập"* (`/fx-setting`). Mọi thay đổi được lưu ngay và tự đồng bộ sang **`~/.fxmation/fx-settings.json`** (có thể đổi thư mục qua biến `FXMATION_HOME`) để không bị mất khi cập nhật plugin.

`fxMation-mcp.exe` đọc file này khi khởi động (sửa xong thì mở phiên AI mới hoặc khởi động lại MCP server) và trả về, đã gộp
với giá trị mặc định, qua resource `fxmation://config`. AI đọc resource này đầu tiên và làm theo.
`fxMation-capture.exe` và Dashboard cũng dùng `captures_dir`.

- JSON thường; được phép có chú thích `//` và khoá bắt đầu bằng `$` (ghi chú), chúng bị bỏ qua.
- Không có file = toàn bộ mặc định. Khoá lạ, sai kiểu hoặc giá trị ngoài danh sách: server bỏ qua cả
  file (dùng mặc định) và báo lý do trong `fxMation-mcp.exe --check`, stderr và `fxmation://config`
  (`error`).
- Khoá nào không ghi thì giữ mặc định.

| Khoá | Giá trị (mặc định đứng đầu) | Ai dùng |
|---|---|---|
| `captures_dir` | `""` = `FX_CAPTURES`, nếu không có thì `captures\` cạnh thư mục build của repo, nếu không thì `Documents\fxMation\captures` (một thư mục chung cho server, CLI và dashboard). Một thư mục: được dùng `%VAR%` (`%USERPROFILE%\\Pictures\\fxMation`); đường dẫn tương đối tính từ thư mục plugin. `FX_CAPTURES` vẫn được ưu tiên. | server, CLI, Dashboard |
| `language.calculator_menu` | `en`, `vi` | AI: ngôn ngữ menu của Emulator |
| `language.captions` | `vi`, `en` | AI: chữ AI viết lên ảnh (tiêu đề keylog) |
| `setup.enforce` | `true`, `false` | AI: đặt máy theo các giá trị `setup.*` trước khi giải |
| `setup.restore` | `true`, `false` | AI: xong việc thì trả máy về đúng trạng thái lúc bắt đầu |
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
| `recall.clear_before` | `false`, `true` | AI: xoá A–F, x, y, z, M, Ans (`SHIFT 9 2 =`) trước mỗi bài |
| `recall.report` | `false`, `true` | AI: mở RECALL (`SHIFT STO`) và báo các biến đã dùng |
| `recall.preset` | `{}`, ví dụ `{"A": 9.8}` (A–F, x, y, z, M; giá trị số) | AI: nạp các giá trị này trước mỗi bài |

Kiểm tra file: `.\bin\fxMation-mcp.exe --check` in ra dòng `Settings (config)` và `Captures folder`.

## Quay về mặc định

- **Trên Dashboard:** vào tab **Thiết lập (Settings)** rồi bấm **Về mặc định** ở từng mục muốn đặt lại (tự động đồng bộ cả bản lưu ở `~/.fxmation/fx-settings.json`).
- **Bằng PowerShell:** `fx-settings-default.json` là bản sao các giá trị mặc định (server không đọc file này). Chép đè lên cả file của plugin và bản sao ở `~/.fxmation/` (nếu có) rồi khởi động lại MCP server / Dashboard:

```powershell
Copy-Item config\fx-settings-default.json config\fx-settings.json
if (Test-Path "$env:USERPROFILE\.fxmation\fx-settings.json") {
  Copy-Item config\fx-settings-default.json "$env:USERPROFILE\.fxmation\fx-settings.json"
}
```

Đừng sửa file `fx-settings-default.json`; test `test_config` kiểm tra nó luôn khớp với giá trị mặc định trong code.

## Liên hệ

- **Email:** [xxorleans0@gmail.com](mailto:xxorleans0@gmail.com)
