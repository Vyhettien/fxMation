<h1 align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="img/fxMation-logo-light.svg">
    <img src="img/fxMation-logo.svg" alt="fxMation" width="420">
  </picture>
</h1>

<p align="center">
  <strong>Tự động hoá máy tính fx-580VN X bằng AI và bộ font phím bấm sắc nét cho giáo án, đề thi</strong>
</p>

<p align="center">
  <a href="plugins/fxMation/.claude-plugin/plugin.json"><img src="https://img.shields.io/badge/Phiên_bản-v.0.12.23-2563EB?style=for-the-badge" alt="Phiên bản: v.0.12.23"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/Giấy_phép-MIT-16A34A?style=for-the-badge" alt="Giấy phép: MIT"></a>
  <a href="keycaps/OFL.txt"><img src="https://img.shields.io/badge/Font-SIL_OFL_1.1-EA580C?style=for-the-badge" alt="Font: SIL OFL 1.1"></a>
  <img src="https://img.shields.io/badge/Windows-10_%7C_11-0078D6?style=for-the-badge" alt="Windows 10 | 11">
  <img src="https://img.shields.io/badge/C%2B%2B-20-00599C?style=for-the-badge&amp;logo=cplusplus&amp;logoColor=white" alt="C++20">
</p>
<p align="center">
  <a href="https://modelcontextprotocol.io"><img src="https://img.shields.io/badge/MCP-Server-1F2937?style=for-the-badge&amp;logo=modelcontextprotocol&amp;logoColor=white" alt="MCP Server"></a>
  <a href="https://claude.com/claude-code"><img src="https://img.shields.io/badge/Claude_Code-hỗ_trợ-D97757?style=for-the-badge&amp;logo=claude&amp;logoColor=white" alt="Claude Code"></a>
  <a href="https://antigravity.google"><img src="https://img.shields.io/badge/Antigravity-hỗ_trợ-4285F4?style=for-the-badge&amp;logo=googlegemini&amp;logoColor=white" alt="Antigravity"></a>
</p>

<p align="center">
  <b>Tiếng Việt</b> &nbsp;|&nbsp; <a href="README_en.md"><b>English</b></a>
</p>

<p align="center">
  <a href="#2-phần-1-plugin-cho-ai"><b>Phần 1: Plugin fxMation</b></a> &nbsp;|&nbsp; <a href="#3-phần-2-bộ-font-phím-bấm-fxmation-keys"><b>Phần 2: Bộ font fxMation Keys</b></a>
</p>

> `fxMation` là dự án mã nguồn mở độc lập, phi thương mại, **không** liên kết hay được CASIO COMPUTER CO., LTD. tài trợ hoặc chứng thực. `CASIO` và `ClassWiz` là nhãn hiệu của CASIO COMPUTER CO., LTD. fxMation **không** kèm phần mềm giả lập, ROM, font hay hình ảnh nào của CASIO: để dùng Plugin, bạn cần tự cài bản **fx-580VN X Emulator** hợp pháp.

---

## 1. Kho này có gì?

`fxMation` gồm **2 phần độc lập**, bạn có thể dùng cả hai hoặc chỉ dùng đúng phần mình cần:

| | Phần 1: Plugin fxMation (`plugins/fxMation/`) | Phần 2: Bộ font `fxMation Keys` (`keycaps/`) |
|---|---|---|
| **Làm được gì** | Nhờ AI bấm máy tính fx-580VN X: giải & kiểm tra đề, chụp ảnh LCD, quay GIF/MP4, xuất ảnh keylog PNG, điều khiển qua Dashboard | Gõ tên phím (`AC`, `SHIFT`, `sin`, `x^2`…) ngay trong Word, PowerPoint, LaTeX để tự biến thành hình nút bấm đẹp |
| **Cần gì trên máy** | Windows 10/11, fx-580VN X Emulator, Claude Code hoặc Antigravity | Chỉ cần cài tệp font `.ttf` / `.otf` (không cần AI, không cần Emulator) |
| **Hợp với ai** | Giáo viên, học sinh muốn AI tự bấm máy và dựng ảnh/video hướng dẫn | Ai chỉ cần gõ ký hiệu phím bấm vào đề thi, giáo án, slide |
| **Xem chi tiết** | [Đi tới Phần 1 ↓](#2-phần-1-plugin-cho-ai) · [Hướng dẫn plugin đầy đủ](plugins/fxMation/README.md#tiếng-việt) | [Đi tới Phần 2 ↓](#3-phần-2-bộ-font-phím-bấm-fxmation-keys) · [Bảng 121 phím (PDF)](keycaps/KEYMAP.pdf) |

---

## 2. Phần 1: Plugin cho AI

Plugin kết nối **Claude Code** và **Antigravity** với **fx-580VN X Emulator** trên Windows thông qua máy chủ MCP viết bằng C++20. AI bấm phím và đọc trực tiếp màn hình máy tính thật thay vì đoán, còn bạn vẫn dùng chuột và bàn phím bình thường (fxMation không sửa tệp nào của Emulator).

<table align="center">
  <tr>
    <td align="center"><img src="img/readme/demo-quadratic.gif" alt="Cả mặt máy: AI bấm giải x² − 4x + 3 = 0" width="230"><br><sub><b>Quay cả mặt máy (GIF/MP4)</b>: phím sáng theo từng lần bấm</sub></td>
    <td align="center"><img src="img/readme/demo-quadratic-lcd.gif" alt="Chỉ màn hình: x₁ = 3, x₂ = 1" width="430"><br><sub><b>Quay màn hình LCD</b>: gọn nhẹ, hợp chèn slide</sub></td>
  </tr>
</table>

<p align="center">
  <img src="img/readme/demo-quadratic-keylog.jpg" alt="Ảnh keylog: phương trình x² − 4x + 3 = 0, các phím bấm và kết quả x₁ = 3, x₂ = 1" width="560"><br>
  <sub><b>Ảnh keylog PNG</b>: đề bài ở đầu, từng hàng phím kèm màn hình kết quả, chèn thẳng vào Word (mọi hình đều do fxMation tự vẽ)</sub>
</p>

### Bước 1. Cài plugin

- **Claude Code** — gõ lần lượt trong khung chat:
  ```text
  /plugin marketplace add Vyhettien/fxMation
  /plugin install fxmation@fxmation-marketplace
  ```
- **Antigravity** — chạy trong PowerShell (nếu máy đã có Git):
  ```powershell
  git clone https://github.com/Vyhettien/fxMation
  agy plugin install fxMation/plugins/fxMation
  ```
  *Không cài sẵn Git?* Tải file ZIP từ GitHub (**Code → Download ZIP**), giải nén vào `C:\fxMation`, rồi chạy trong PowerShell:
  ```powershell
  agy plugin install C:\fxMation\plugins\fxMation
  ```

### Bước 2. Cài đặt lần đầu

Mở phiên mới và nhắn: **"Cài đặt fxMation"** (plugin cũng tự nhắc nếu chưa dựng `bin/`).

- AI kiểm tra máy, xin xác nhận một lần rồi chạy `setup\build.ps1 -InstallCompiler`.
- Nếu máy chưa có trình biên dịch C++, script tự tải bản [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) di động vào `%USERPROFILE%\tools` (không cần quyền Admin, không sửa `PATH`) và tự biên dịch các tệp `.exe`.
- Xong xuôi, **khởi động lại Claude Code / Antigravity** và mở **fx-580VN X Emulator** (không để hộp thoại nào đang mở).
- Muốn xuất **MP4** thì cài thêm [ffmpeg](https://ffmpeg.org/); không có vẫn chụp PNG, quay GIF và làm ảnh keylog PNG bình thường.

### Bước 3. Nhờ AI bằng lời thường

Không cần nhớ tên lệnh — cứ nhắn tự nhiên, AI tự chọn đúng trong **7 skill `fx-*`**:

| Bạn nói với AI | AI làm gì |
|---|---|
| *"Bấm máy giải phương trình 2x² − 5x + 2 = 0"* | Tự bấm phím trên Emulator, đọc màn hình và giải thích từng bước (`/fx-calc`) |
| *"Kiểm tra đáp án câu 12 bằng máy tính"* | Bấm thử các phương án, báo đúng/sai (`/fx-calc`) |
| *"Quay GIF quá trình bấm máy câu này"* | Tạo GIF (hoặc MP4) màn hình máy tính kèm chú thích phím (`/fx-capture`) |
| *"Làm ảnh các bước bấm máy để chèn vào Word"* | Xuất ảnh keylog `.png` sắc nét từng hàng phím kèm kết quả (`/fx-keylog`) |
| *"Quay video cả máy tính, chạy ngầm"* | Đưa Emulator ra ngoài màn hình để không che việc của bạn (`/fx-headless`) |
| *"Mở dashboard"* | Mở bảng điều khiển web cục bộ trên trình duyệt (`/fx-dashboard`) |
| *"Đổi góc sang Radian / xem thiết lập"* | Xem hoặc cập nhật cài đặt máy tính (`/fx-setting`) |

### Bảng điều khiển (Dashboard)

Sau khi cài xong, bạn có thể dùng Dashboard **hằng ngày không cần mở terminal**: nói **"Mở dashboard"** (hoặc tạo lối tắt ngoài Desktop bằng `/fx-dashboard shortcut`), hoặc nhấp đúp trực tiếp `plugins\fxMation\dashboard\fxMationDashboard.exe` để mở trên trình duyệt (`127.0.0.1`, chỉ chạy cục bộ):

![Bảng điều khiển fxMation](img/readme/dashboard-control-vi.png)

- **Điều khiển:** bấm 50 phím trực tiếp, màn hình LCD trực tiếp, Keylogger dùng font `fxMation Keys` (kéo-thả có hoạt ảnh, đổi phím theo cú pháp font, lưu chuỗi phím), chọn thư mục con lưu, chụp PNG, quay GIF/MP4/keylog PNG, ẩn/hiện Emulator.
- **Thư viện:** xem ảnh & video dạng Lưới/Bảng, tìm không dấu tiếng Việt, mở thư mục lưu trữ khác, tạo/đổi tên/xoá vào Thùng rác, kéo-thả hoặc tự động chia tệp vào thư mục con.
- **AI:** chạy **Antigravity CLI (`agy`)** hoặc **Claude Code CLI (`claude`)** trực tiếp, chọn mô hình/mức suy luận, **kéo-thả hoặc dán (`Ctrl+V`) ảnh chụp đề bài, PDF, Word (`.docx`), tệp văn bản** vào yêu cầu, xem phản hồi dạng Định dạng/Mã thô.
- **Thiết lập & Hệ thống:** chỉnh `fx-settings.json` (tự đồng bộ sang `~/.fxmation/fx-settings.json` để không mất khi cập nhật) và kiểm tra nhanh toàn bộ môi trường.

> Ảnh và video mặc định lưu ở **`Documents\fxMation\captures`** (không bao giờ ghi đè tệp cũ). Bạn và AI dùng chung máy tính theo lượt nhờ khoá dùng chung nên không bao giờ bấm lẫn nhau.

**Tài liệu đầy đủ của plugin** (hướng dẫn chi tiết từng bước, đủ 7 skill, 10 tool MCP, CLI, bảo mật, build & test): xem **[plugins/fxMation/README.md](plugins/fxMation/README.md#tiếng-việt)** ([English](plugins/fxMation/README.md#english)).

---

## 3. Phần 2: Bộ font phím bấm `fxMation Keys`

Dùng **hoàn toàn độc lập** với Plugin — chỉ cần cài font vào Windows để gõ nút bấm máy tính trong Word, PowerPoint, LaTeX hay phần mềm thiết kế như gõ chữ thường: gõ `AC`, `SHIFT`, `sin`, `x^2`, `1+2*3=` sẽ tự động biến thành hình nút bấm.

<p align="center">
  <img src="img/readme/demo-fonts-typing.gif" alt="Gõ x^2-4x+3=a0SOLVE= bằng 3 font fxMation Keys: chữ biến thành hình phím" width="640"><br>
  <sub>Gõ thẳng <code>x^2-4x+3=a0SOLVE=</code>: gõ xong tên phím nào, hình phím hiện ra ngay. Từ trên xuống: đơn sắc, có màu, nền tối.</sub>
</p>

![Xem trước fxMation Keys](keycaps/fxfontsPreview.png)

### Ba phiên bản font (121 phím, SIL OFL 1.1)

| Phiên bản | Tên font | Tệp trong [`keycaps/fonts/`](keycaps/fonts/) | Phù hợp cho |
|---|---|---|---|
| **Đơn sắc** | `fxMation Keys` | `fxMation-Keys.ttf` / `.otf` | Đề in trắng đen, LaTeX, Illustrator |
| **Có màu (nền trong)** | `fxMation Keys Color` | `fxMation-Keys-Color.ttf` / `.otf` | Tài liệu Word nền trắng (tự tô màu lớp SHIFT/ALPHA/Base-N/Complex) |
| **Có màu (nền tối)** | `fxMation Keys Black-BG` | `fxMation-Keys-Black-BG.ttf` / `.otf` | Slide PowerPoint, bài giảng online |

Ngoài font, từng phím trong 121 phím đều có sẵn ảnh rời **SVG và PNG trong suốt** tại [`keycaps/img/`](keycaps/img/) để chèn trực tiếp khi không muốn cài font.

### 3 bước dùng nhanh trong Word / PowerPoint

1. **Cài font:** mở thư mục [`keycaps/fonts/`](keycaps/fonts/), chuột phải vào các tệp `.ttf` → **Install** (hoặc **Install for all users**).
2. **Bật Ligatures trong Word:** vào **Font → Advanced → Ligatures**, chọn **Standard Only** để tên phím nhiều ký tự (`SHIFT`, `sin`, `sqrt`, `x^2`…) tự ghép thành hình nút.
3. **Gõ trực quan (không phân biệt hoa/thường):** ví dụ `1+2*3=`, `AC`, `MENU`, `sin`, `sqrt`, `pi`, `d/dx`, `A`, `x` (chỉ riêng `e` thường là hằng số `e`, `E` hoa là biến `E`; dùng `{A}{C}` nếu muốn tách 2 phím liền nhau khỏi `[AC]`).

> [!TIP]
> Khi gửi file Word/PowerPoint cho người khác chưa cài font, hãy bật **File → Options → Save → Embed fonts in the file** để phím không bị biến thành chữ thường. Trên **Google Docs** hoặc **WPS Office** (không hỗ trợ đủ màu `COLR`/ligatures), hãy dùng font đơn sắc hoặc chèn ảnh phím rời trong [`keycaps/img/`](keycaps/img/).

**Bảng tra cứu đầy đủ 121 phím:** [KEYMAP.pdf](keycaps/KEYMAP.pdf) · [KEYMAP.md](keycaps/KEYMAP.md) · [KEYMAP.docx](keycaps/KEYMAP.docx) (bản tiếng Anh: [KEYMAP_en.pdf](keycaps/KEYMAP_en.pdf) · [KEYMAP_en.md](keycaps/KEYMAP_en.md)).

---

## 4. Cấu trúc kho mã nguồn

| Thư mục | Bên trong có gì |
|---|---|
| [`plugins/fxMation/`](plugins/fxMation/) | **Phần 1 — Plugin:** máy chủ MCP C++20, công cụ chụp/quay, bảng điều khiển, 7 skill, cẩm nang theo chế độ máy và bộ vẽ mặt máy |
| [`keycaps/`](keycaps/) | **Phần 2 — Font & icon phím:** 3 bộ font `fxMation Keys` (`.ttf`/`.otf`), 121 ảnh phím SVG/PNG, bảng tra `KEYMAP` và `OFL.txt` |
| [`img/`](img/) | Logo fxMation và ảnh minh hoạ cho README |
| [`dev-tests/`](dev-tests/) | Bộ 13 kiểm thử C++20, `parity_check.py` và script chạy test (`dev-tests\run-tests.ps1`) |

---

## 5. Xử lý nhanh sự cố

| Hiện tượng | Cách xử lý |
|---|---|
| AI báo không kết nối được máy tính | Mở **fx-580VN X Emulator**, đóng mọi hộp thoại đang mở trong nó, rồi nhắn *"kiểm tra kết nối"* |
| Cửa sổ Emulator biến mất (vẫn chạy ngầm) | Nhắn *"hiện cửa sổ máy tính"*, hoặc bấm **Hiện** ở tab Điều khiển trên Dashboard |
| Báo `the calculator is busy` | Bên kia (AI hoặc Dashboard) đang bấm máy; chờ xong vài giây rồi thử lại |
| Không quay được MP4 | Cài [ffmpeg](https://ffmpeg.org/) vào `PATH` rồi khởi động lại Claude Code / Antigravity |
| Công cụ `fx_*` chưa hiện trong Claude Code | Nhắn *"Cài đặt fxMation"*, sau đó khởi động lại phiên làm việc |
| Phím hiện thành chữ thường trong Word | Cài font trong [`keycaps/fonts/`](keycaps/fonts/) và bật **Ligatures → Standard Only** |

---

## 6. Giấy phép

- **Mã nguồn & thư viện `nlohmann/json`:** **MIT**, xem [LICENSE](LICENSE).
- **Bộ font `fxMation Keys`, mặt máy tính và biểu tượng do fxMation vẽ:** **SIL Open Font License 1.1**, xem [keycaps/OFL.txt](keycaps/OFL.txt). Bộ font sử dụng **Rajdhani** (`Copyright (c) 2014, Indian Type Foundry`) và **STIX Two** (`Copyright 2001-2021 The STIX Fonts Project Authors`), cùng giấy phép SIL OFL 1.1.

---

## 7. Liên hệ

- **Email:** [xxorleans0@gmail.com](mailto:xxorleans0@gmail.com)
