<h1 align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="img/fxMation-logo-light.svg">
    <img src="img/fxMation-logo.svg" alt="fxMation Plugin" width="400">
  </picture>
</h1>

<p align="center">
  <strong>Điều khiển máy tính fx-580VN X, chụp/quay và làm ảnh hướng dẫn bấm máy ngay trong AI Coding Agent</strong><br>
  <em>Automate the fx-580VN X calculator, record animations, and build keylog guides right inside an AI coding agent</em>
</p>

<p align="center">
  <a href=".claude-plugin/plugin.json"><img src="https://img.shields.io/badge/Version-v.0.12.23-2563EB?style=for-the-badge" alt="Version: v.0.12.23"></a>
  <a href="../../LICENSE"><img src="https://img.shields.io/badge/License-MIT-16A34A?style=for-the-badge" alt="License: MIT"></a>
  <a href="src/keycaps/OFL.txt"><img src="https://img.shields.io/badge/Font-SIL_OFL_1.1-EA580C?style=for-the-badge" alt="Font: SIL OFL 1.1"></a>
  <img src="https://img.shields.io/badge/Windows-10_%7C_11-0078D6?style=for-the-badge" alt="Windows 10 | 11">
  <img src="https://img.shields.io/badge/C%2B%2B-20-00599C?style=for-the-badge&amp;logo=cplusplus&amp;logoColor=white" alt="C++20">
</p>
<p align="center">
  <a href="https://modelcontextprotocol.io"><img src="https://img.shields.io/badge/MCP-Server-1F2937?style=for-the-badge&amp;logo=modelcontextprotocol&amp;logoColor=white" alt="MCP Server"></a>
  <a href="https://claude.com/claude-code"><img src="https://img.shields.io/badge/Claude_Code-supported-D97757?style=for-the-badge&amp;logo=claude&amp;logoColor=white" alt="Claude Code"></a>
  <a href="https://antigravity.google"><img src="https://img.shields.io/badge/Antigravity-supported-4285F4?style=for-the-badge&amp;logo=googlegemini&amp;logoColor=white" alt="Antigravity"></a>
</p>

> `fxMation` is an independent, non-commercial open-source project and is **not** affiliated with, sponsored, or endorsed by CASIO COMPUTER CO., LTD. This plugin ships **no** emulator, ROM, font, or artwork from CASIO or Microsoft.

---

<p align="center">
  <a href="#tiếng-việt"><b>Tiếng Việt</b></a> &nbsp;|&nbsp; <a href="#english"><b>English</b></a>
</p>

### Mục lục ngôn ngữ / Language Table of Contents

| [Tiếng Việt](#tiếng-việt) | [English](#english) |
|---|---|
| [Bắt đầu nhanh](#bắt-đầu-nhanh) | [Quick start](#quick-start) |
| [1. Plugin fxMation là gì?](#1-plugin-fxmation-là-gì) | [1. What is the fxMation plugin?](#1-what-is-the-fxmation-plugin) |
| [2. Yêu cầu](#2-yêu-cầu) | [2. Requirements](#2-requirements) |
| [3. Cài đặt trên Claude Code](#3-cài-đặt-trên-claude-code) | [3. Install on Claude Code](#3-install-on-claude-code) |
| [4. Cài đặt trên Antigravity](#4-cài-đặt-trên-antigravity) | [4. Install on Antigravity](#4-install-on-antigravity) |
| [5. Plugin làm việc như thế nào?](#5-plugin-làm-việc-như-thế-nào) | [5. How the plugin works](#5-how-the-plugin-works) |
| [6. Lần đầu dùng: cài đặt](#6-lần-đầu-dùng-cài-đặt) | [6. First use: setup](#6-first-use-setup) |
| [7. Bảy skill của fxMation](#7-bảy-skill-của-fxmation) | [7. The seven fxMation skills](#7-the-seven-fxmation-skills) |
| [8. Bảng điều khiển (Dashboard)](#8-bảng-điều-khiển-dashboard) | [8. The Dashboard](#8-the-dashboard) |
| [9. MCP server, dòng lệnh và thiết lập](#9-mcp-server-dòng-lệnh-và-thiết-lập) | [9. MCP server, capture CLI, and settings](#9-mcp-server-capture-cli-and-settings) |
| [10. Font fxMation Keys và hình vẽ máy tính](#10-font-fxmation-keys-và-hình-vẽ-máy-tính) | [10. fxMation Keys fonts and rendered artwork](#10-fxmation-keys-fonts-and-rendered-artwork) |
| [11. Cấu trúc thư mục plugin](#11-cấu-trúc-thư-mục-plugin) | [11. Plugin folder structure](#11-plugin-folder-structure) |
| [12. Phát triển và kiểm thử](#12-phát-triển-và-kiểm-thử) | [12. Development and testing](#12-development-and-testing) |
| [13. Giấy phép](#13-giấy-phép) | [13. License](#13-license) |
| [14. Liên hệ](#14-liên-hệ) | [14. Contact](#14-contact) |

---

# Tiếng Việt

<p align="right"><a href="#english">English ↓</a> &nbsp;|&nbsp; <a href="#mục-lục-ngôn-ngữ--language-table-of-contents">Mục lục ↑</a> &nbsp;|&nbsp; <a href="../../README.md">README gốc ↑</a></p>

Plugin **fxMation** chạy bên trong **Claude Code** hoặc **Antigravity** trên Windows, giúp AI bấm phím thật trên **fx-580VN X Emulator**, đọc màn hình LCD trực tiếp, chụp/quay quá trình bấm máy và mở bảng điều khiển web cục bộ. Bạn chỉ cần nhờ bằng lời thường, tiếng Việt hay tiếng Anh.

### Bắt đầu nhanh

1. **Cài plugin** cho [Claude Code](#3-cài-đặt-trên-claude-code) hoặc [Antigravity](#4-cài-đặt-trên-antigravity).
2. **Mở phiên mới** và nói *"Cài đặt fxMation"*: skill `fx-setup` kiểm tra máy, xin xác nhận rồi tự tải trình biên dịch di động (nếu cần) và build các tệp `.exe` ([mục 6](#6-lần-đầu-dùng-cài-đặt)).
3. **Khởi động lại agent** và mở **fx-580VN X Emulator** (không để hộp thoại nào đang mở).
4. **Dùng ngay:** *"Bấm máy giải phương trình x² − 4x + 3 = 0 và quay GIF cả máy"* hoặc *"Mở dashboard"*.

---

## 1. Plugin fxMation là gì?

- **Bấm phím và đọc màn hình thật:** không đoán đáp án; AI đọc thẳng ma trận điểm `192×63` + 20 biểu tượng trạng thái từ Emulator và bấm qua thông điệp Win32 (không chiếm chuột/bàn phím của bạn, không sửa tệp nào của Emulator).
- **Trọn bộ đầu ra minh hoạ:** ảnh chụp LCD (`.png`), ảnh động màn hình hoặc cả mặt máy có phím phát sáng (`.gif` / `.mp4`), và ảnh chuỗi phím keylog `.png` không nén (đề bài ở đầu + từng hàng phím + màn hình kết quả).
- **Chạy ngầm (Headless):** đưa cửa sổ Emulator ra ngoài màn hình để AI quay/chụp mà không che việc của bạn.
- **Bảng điều khiển web cục bộ:** 5 tab trực quan (Điều khiển, Thư viện, AI, Thiết lập, Hệ thống), mở ngay bằng cách nhấp đúp `dashboard\fxMationDashboard.exe`.
- **Dữ liệu bền vững:** cài đặt đồng bộ tự động giữa plugin và `~/.fxmation/fx-settings.json`, không bị mất khi cập nhật plugin.

### Các thuật ngữ chính

- **Skill `fx-*`:** 7 skill của fxMation; agent tự chọn theo yêu cầu của bạn ([mục 7](#7-bảy-skill-của-fxmation)).
- **MCP (`fxMation-mcp.exe`):** máy chủ Model Context Protocol cung cấp 10 công cụ điều khiển máy tính và bộ cẩm nang theo từng chế độ máy (`fxmation://guide`).
- **Headless:** giữ cửa sổ Emulator hoạt động ở ngoài màn hình (`(-20000, -20000)`), không ẩn/thu nhỏ nên vẫn nhận phím bình thường.
- **Keylog PNG:** ảnh tổng hợp các hàng phím bấm kèm màn hình kết quả, chèn thẳng vào Word hoặc slide (không cần cài font).
- **Thư mục captures:** nơi lưu ảnh/video, mặc định `Documents\fxMation\captures`.
- **`~/.fxmation/`:** nơi giữ bản sao thiết lập cá nhân (`fx-settings.json`) qua các lần cập nhật plugin.

---

## 2. Yêu cầu

- **Windows 10 hoặc 11.**
- **fx-580VN X Emulator** cài hợp pháp trên máy.
- **Claude Code** hoặc **Antigravity** (`agy`), đã đăng nhập.
- **Windows PowerShell 5.1** (có sẵn trên Windows) hoặc **PowerShell 7**.
- **Không cần cài sẵn trình biên dịch C++:** `setup\build.ps1 -InstallCompiler` tự tải `llvm-mingw` di động vào `%USERPROFILE%\tools\` (không cần quyền Admin, không đổi `PATH`). Máy có sẵn `llvm-mingw` hoặc Visual Studio / Build Tools (MSVC) thì dùng luôn.
- **Tuỳ chọn — [ffmpeg](https://ffmpeg.org/):** chỉ cần khi muốn xuất video `.mp4` (chụp PNG, quay GIF và keylog PNG không cần ffmpeg).

---

## 3. Cài đặt trên Claude Code

**Cài đặt** ngay trong khung chat Claude Code:

```text
/plugin marketplace add Vyhettien/fxMation
/plugin install fxmation@fxmation-marketplace
```

Hoặc từ PowerShell (sau đó chạy `/reload-plugins` hoặc mở phiên mới):

```powershell
claude plugin marketplace add Vyhettien/fxMation
claude plugin install fxmation@fxmation-marketplace
```

**Cập nhật:**

```powershell
claude plugin marketplace update fxmation-marketplace
claude plugin update fxmation@fxmation-marketplace
```

Sau khi cập nhật, chạy lại *"Cài đặt fxMation"* nếu mã nguồn C++ có thay đổi, rồi mở phiên mới. Thiết lập ở `~/.fxmation/fx-settings.json` được giữ nguyên.

**Gọi skill trực tiếp:** `/fxmation:fx-calc`, `/fxmation:fx-capture`, `/fxmation:fx-dashboard`… (bình thường chỉ cần nhắn bằng lời).

---

## 4. Cài đặt trên Antigravity

**Cài đặt** trong PowerShell (nếu đã có Git):

```powershell
git clone https://github.com/Vyhettien/fxMation
agy plugin install fxMation/plugins/fxMation
```

*Chưa cài Git?* Tải file ZIP từ GitHub (**Code → Download ZIP**), giải nén vào `C:\fxMation`, rồi chạy:

```powershell
agy plugin install C:\fxMation\plugins\fxMation
```

**Cập nhật:**

```powershell
git -C fxMation pull
agy plugin install fxMation/plugins/fxMation
```

**Gọi skill trực tiếp:** `/fx-calc`, `/fx-capture`, `/fx-dashboard`, `/fx-setup`…

> [!NOTE]
> Trong phiên tương tác của Antigravity, nếu lệnh `setup\build.ps1` bị chặn trong hộp cát (`Access is denied`), bạn đồng ý cho chạy ngoài hộp cát là xong. Khi chạy Antigravity từ tab **AI** của Dashboard (`agy -p`), Dashboard tự cấp quyền phiên cho 9 công cụ MCP của fxMation (trừ `fx_read_memory`) mà không sửa tệp `settings.json` của bạn.

---

## 5. Plugin làm việc như thế nào?

```text
 Claude Code / Antigravity            Trình duyệt (127.0.0.1)
          │ JSON-RPC 2.0 (stdio)              │ HTTP + SSE
          ▼                                   ▼
   fxMation-mcp.exe                  fxMation-dashboard.exe
          │        └──── FxTools (10 tool) ────┘
          │                    │
          │     khoá chung Local\fxMation-emulator
          ▼                    ▼
   backend_direct: ReadProcessMemory (chỉ đọc) + thông điệp Win32
          │
          ▼
   fx-580VN X Emulator (không sửa tệp nào của Emulator)
```

- **Đọc màn hình:** đọc VRAM giả lập `0xF800–0xFFFF` (hàng 0: 20 biểu tượng trạng thái; hàng 1–63: ma trận điểm `192×63`) và trạng thái chờ phím `0x48E00` ở chế độ chỉ đọc.
- **Bấm phím:** gửi thông điệp cửa sổ tới 50 vùng phím (`src/common/keys.inc`), tự co giãn theo mọi cỡ cửa sổ (Normal hoặc Fit).
- **Khoá dùng chung giữa các tiến trình:** mutex `Local\fxMation-emulator` và vùng nhớ chung `Local\fxMation-emulator-owner` giúp AI và Dashboard dùng máy tính theo lượt (chờ tối đa 10 giây; nếu tiến trình giữ khoá gặp sự cố thì khoá tự được thu hồi).
- **Ba nơi lưu dữ liệu:**
  - thư mục plugin: mã nguồn C++, skill, hướng dẫn, giao diện và `bin/`;
  - `~/.fxmation/fx-settings.json`: bản sao thiết lập người dùng (còn nguyên sau cập nhật plugin);
  - thư mục captures (mặc định `Documents\fxMation\captures`): ảnh, video, keylog và chuỗi phím `sequences\`.

Chi tiết kỹ thuật đầy đủ cho nhà phát triển và AI agent: [AGENTS.md](AGENTS.md).

---

## 6. Lần đầu dùng: cài đặt

Ở phiên đầu sau khi cài (hoặc khi `bin/` chưa dựng / đã cũ), hook khởi động sẽ nhắc chạy `fx-setup`. Bạn cũng có thể gọi bất cứ lúc nào: *"Cài đặt fxMation"* hoặc `/fx-setup`.

1. **Kiểm tra (`setup\check.ps1`):** kiểm tra các tệp `.exe` trong `bin/`, kết nối Emulator, `ffmpeg`, trình biên dịch C++ và thiết lập.
2. **Hỏi một lần rồi dựng (`setup\build.ps1 -InstallCompiler`):**
   - tự tìm `llvm-mingw` hoặc MSVC;
   - nếu chưa có cả hai, tải bản `llvm-mingw` di động vào `%USERPROFILE%\tools\` (không cần Admin, không đổi `PATH`);
   - biên dịch `bin\fxMation-mcp.exe`, `bin\fxMation-capture.exe`, `bin\fxMation-dashboard.exe` và bộ khởi chạy `dashboard\fxMationDashboard.exe`, đồng thời dựng thư mục `dashboard\`.
3. **Khởi động lại phiên Claude Code / Antigravity** để nạp máy chủ MCP vừa biên dịch.
4. **Cài font (tuỳ chọn):** chỉ cần nếu bạn muốn gõ phím dạng văn bản trong Word/PowerPoint (`src/keycaps/fonts/`). Ảnh keylog PNG và video không cần cài font.

---

## 7. Bảy skill của fxMation

Chỉ cần nói tự nhiên theo nhu cầu, agent tự chọn đúng skill:

| Skill | Công dụng | Câu lệnh mẫu |
|---|---|---|
| [`fx-calc`](skills/fx-calc/SKILL.md) | Tính toán, giải phương trình/hệ/bất phương trình, kiểm tra đáp án THPT, số phức, vectơ, ma trận, thống kê, Base-N, bảng giá trị | *"Bấm máy giải phương trình 2x² − 5x + 2 = 0"* |
| [`fx-capture`](skills/fx-capture/SKILL.md) | Chụp LCD (PNG), quay GIF/MP4 màn hình hoặc cả mặt máy có phím sáng | *"Quay GIF cả máy tính khi tính tích phân này"* |
| [`fx-keylog`](skills/fx-keylog/SKILL.md) | Xuất ảnh keylog PNG nhiều bước hoặc hướng dẫn gõ phím bằng font `fxMation Keys` | *"Làm ảnh keylog các bước giải bài này"* |
| [`fx-headless`](skills/fx-headless/SKILL.md) | Đưa cửa sổ Emulator ra ngoài màn hình để AI giải/quay chụp chạy ngầm | *"Chạy ngầm, quay video câu này giúp tôi"* |
| [`fx-dashboard`](skills/fx-dashboard/SKILL.md) | Mở, kiểm tra, tắt bảng điều khiển web hoặc tạo/gỡ shortcut ngoài Desktop | *"Mở dashboard"* / *"Tạo shortcut dashboard ngoài desktop"* |
| [`fx-setting`](skills/fx-setting/SKILL.md) | Xem và đổi thiết lập `fx-settings.json` (góc, ngôn ngữ, thư mục lưu, biến nhớ…) | *"Đổi đơn vị góc sang Radian"* |
| [`fx-setup`](skills/fx-setup/SKILL.md) | Kiểm tra môi trường, biên dịch lại binary, cài trình biên dịch/ffmpeg/font, gỡ lỗi | *"Cài đặt fxMation"* / *"Kiểm tra kết nối máy tính"* |

---

## 8. Bảng điều khiển (Dashboard)

Sau khi cài đặt xong, bạn có thể dùng Dashboard **hằng ngày không cần mở terminal**: nhấp đúp `dashboard\fxMationDashboard.exe` (không hiện cửa sổ console), tạo shortcut ngoài Desktop bằng `/fx-dashboard shortcut` (hoặc nút trong tab Hệ thống), hay nói *"Mở dashboard"*.

![Tab Điều khiển của fxMation Dashboard](../../img/readme/dashboard-control-vi.png)

### Các tab trong Dashboard

| Tab | Chức năng |
|---|---|
| **Điều khiển (Control)** | Mặt máy 50 phím bấm được, màn hình LCD trực tiếp, Keylogger dùng font `fxMation Keys` (đổi kiểu/cỡ font, nhấp đúp đổi phím theo cú pháp font, kéo-thả có hoạt ảnh, lưu chuỗi phím vào `captures\sequences\`), chọn thư mục con lưu, chụp PNG, quay GIF/MP4/keylog PNG, công tắc Hiện/Ẩn Emulator |
| **Thư viện (Library)** | Xem Lưới/Bảng, tìm không dấu tiếng Việt, **Mở thư mục khác…** ngay lúc đang chạy, tạo/đổi tên/xoá thư mục con vào Thùng rác (từ chối 409 nếu ổ không có Thùng rác), kéo-thả hoặc chọn nhiều tệp để di chuyển, **Chia vào thư mục…** tự động (theo ngày, loại tệp hoặc tiền tố tên) |
| **AI** | Chạy **Antigravity CLI (`agy`)** hoặc **Claude Code CLI (`claude`)** trực tiếp (mặc định `agy`), tự nạp danh sách mô hình & mức suy luận, chip `/fx-*` có gợi ý công dụng, **kéo-thả hoặc dán (`Ctrl+V`) ảnh chụp đề bài, PDF, Word (`.docx`), tệp văn bản**, gom công cụ vào mục gấp gọn riêng, xem phản hồi dạng Định dạng/Mã thô và lưu 40 lượt gần nhất |
| **Thiết lập (Settings)** | Sửa `config/fx-settings.json` với tên chức năng + tên khóa + mô tả song ngữ rõ ràng, tự đồng bộ với `~/.fxmation/fx-settings.json` |
| **Hệ thống (System)** | Kiểm tra nhanh Emulator, `ffmpeg`, thư mục captures, MCP server, dashboard server, khoá dùng chung và tệp thiết lập |

Bộ sưu tập hình vẽ render (mặt máy, phím rời, 20 biểu tượng LCD) vẫn mở độc lập tại `dashboard\index.html` qua `file://` không cần server.

### Lệnh dòng lệnh của `fxMation-dashboard.exe`

```powershell
.\bin\fxMation-dashboard.exe                    # dựng dashboard/, mở hoặc tái sử dụng server nền và mở trình duyệt
.\bin\fxMation-dashboard.exe --status           # in URL server đang chạy (mã thoát 1 nếu chưa chạy)
.\bin\fxMation-dashboard.exe --stop             # tắt server
.\bin\fxMation-dashboard.exe --build-only       # chỉ dựng lại thư mục dashboard/
.\bin\fxMation-dashboard.exe --shortcut         # tạo shortcut fxMation Dashboard ngoài Desktop
.\bin\fxMation-dashboard.exe --remove-shortcut  # gỡ shortcut ngoài Desktop
```

Cờ bổ sung: `--serve` (chạy foreground), `--no-open`, `--port N`, `--idle-timeout S` (mặc định 1800 giây, `0` = không tự tắt), `--plugin <thư mục>`.

**Bảo mật:** chỉ nghe trên `127.0.0.1`; token phiên lưu trong cookie `HttpOnly` (không dán URL chứa `?t=...` ra ngoài); mọi lệnh ghi kiểm tra `X-FX-Request: 1`, `Origin` cùng nguồn, chống DNS rebinding (421) và chặn thoát khỏi thư mục captures (`..`, đường dẫn tuyệt đối, symlink/junction).

---

## 9. MCP server, dòng lệnh và thiết lập

### Máy chủ MCP (`bin\fxMation-mcp.exe`)

JSON-RPC 2.0 qua `stdin`/`stdout`, log ra `stderr`. Cờ: `--launch` (tự mở Emulator nếu chưa chạy), `--headless`, `--show-window`, `--check`, `--version`.

- **10 công cụ (Tools):** `fx_status`, `fx_press`, `fx_screen`, `fx_wait_idle`, `fx_reset`, `fx_read_memory` (chỉ để gỡ lỗi; Dashboard và tab AI không bao giờ dùng), `fx_snapshot`, `fx_record` (GIF / MP4 / keylog PNG; `jpg` là alias), `fx_record_device`, `fx_headless`.
- **Resources:** `fxmation://spec`, `fxmation://keys`, `fxmation://config`, và `fxmation://guide[/<tên>]` (cẩm nang trong [src/guide/](src/guide/fxMation-guide.md)).

### Chụp/quay dòng lệnh (`bin\fxMation-capture.exe`)

Chế độ thụ động: chỉ đọc bộ nhớ Emulator, không bao giờ tự bấm phím (bạn bấm tay, công cụ ghi lại):

```powershell
.\bin\fxMation-capture.exe snapshot [--out FILE.png] [--scale N] [--no-icons]
.\bin\fxMation-capture.exe record   [--out FILE] [--formats gif,mp4,png] [--scale N] [--fps N]
                                    [--seconds N] [--stop-file FILE] [--key-hold MS] [--title TEXT]
                                    [--no-icons] [--no-captions] [--device]
```

### Cài đặt (`config/fx-settings.json`)

Đồng bộ tự động với `~/.fxmation/fx-settings.json` (hoặc `%FXMATION_HOME%\fx-settings.json`). Thứ tự chọn thư mục captures: biến môi trường `FX_CAPTURES` → `captures_dir` trong cài đặt → `Documents\fxMation\captures`. Chi tiết mọi khoá cài đặt: [config/README.md](config/README.md).

---

## 10. Font `fxMation Keys` và hình vẽ máy tính

- **Font phím bấm (`src/keycaps/`):** bản sao 1:1 của `keycaps/` ở gốc repo — 3 bộ font (`fxMation Keys`, `Color`, `Black-BG`), 121 phím SVG/PNG, [KEYMAP.md](src/keycaps/KEYMAP.md) / [KEYMAP_en.md](src/keycaps/KEYMAP_en.md) và [OFL.txt](src/keycaps/OFL.txt). Dashboard dùng trực tiếp bộ font này trong Keylogger.
- **Bộ vẽ mặt máy (`src/render/`):** viết 100% bằng C++20 không thư viện ngoài, vẽ mặt máy `644×1250`, phím rời trong suốt, khối màn hình và 20 biểu tượng LCD (1×/2×/3×), nhúng thẳng vào `face_data.h`.

<p align="center">
  <img src="src/render/img/face/Calculator_face_full.png" alt="Mặt máy do fxMation vẽ" width="180">
</p>

![20 biểu tượng LCD](src/render/iconsPreview.png)

Không sửa tay tệp sinh tự động (`face_data.h`, `src/render/img/**`, `dashboard/`); sửa `src/render/src/` rồi chạy `setup\build.ps1 -Render`. Chi tiết: [src/render/README.md](src/render/README.md).

---

## 11. Cấu trúc thư mục plugin

```text
plugins/fxMation/
├── .claude-plugin/plugin.json      # Khai báo plugin + cấu hình mcpServers cho Claude Code
├── .antigravity-plugin/plugin.json # Khai báo plugin cho Antigravity
├── mcp_config.json                 # Cấu hình MCP cho Antigravity
├── hooks.json, hooks/              # Hook SessionStart nhắc chạy fx-setup khi bin/ chưa sẵn sàng
├── config/                         # fx-settings.json, fx-settings-default.json, README(_en).md
├── setup/                          # check.ps1, build.ps1, install-compiler.ps1, toolchain.ps1
├── skills/                         # 7 skill: fx-calc, fx-capture, fx-keylog, fx-headless, fx-dashboard, fx-setting, fx-setup
├── bin/                            # (không commit) fxMation-mcp.exe, fxMation-capture.exe, fxMation-dashboard.exe
├── dashboard/                      # (sinh tự động) app.html, index.html, fonts/, img/, fxMationDashboard.exe (không commit)
├── img/                            # Logo SVG (chép từ img/ gốc repo)
├── src/
│   ├── guide/                      # Cẩm nang theo từng chế độ máy (fxmation://guide)
│   ├── mcp/fxMation/               # Lõi C++20: common/ (50 phím, LCD, PNG), mcp/, capture/
│   ├── dashboard/                  # Server HTTP/SSE Winsock C++20 + launcher/ + web/
│   ├── render/                     # Bộ vẽ mặt máy & 20 icon LCD (100% C++20)
│   └── keycaps/                    # Bản sao 1:1 của keycaps/ ở gốc repo
├── AGENTS.md                       # Hướng dẫn kỹ thuật cho AI agent sửa mã nguồn
└── README.md                       # Tài liệu này (Tiếng Việt & English)
```

---

## 12. Phát triển và kiểm thử

Trước khi sửa mã nguồn, đọc [AGENTS.md](AGENTS.md) và [AGENTS.md gốc](../../AGENTS.md).

```powershell
# Từ thư mục plugins\fxMation
pwsh -NoProfile -File setup\check.ps1           # kiểm tra môi trường
pwsh -NoProfile -File setup\build.ps1           # build bin\*.exe + dashboard\fxMationDashboard.exe (-Compiler auto|llvm-mingw|msvc)
pwsh -NoProfile -File setup\build.ps1 -Render   # vẽ lại mặt máy & icon, nhúng face_data.h, làm mới dashboard/ rồi build

# Từ gốc repo: build + chạy toàn bộ 13 kiểm thử C++20 và parity_check.py
pwsh -NoProfile -File dev-tests\run-tests.ps1
pwsh -NoProfile -File dev-tests\run-tests.ps1 -Compiler msvc
```

- Sau khi build lại: dừng dashboard cũ (`.\bin\fxMation-dashboard.exe --stop`) và khởi động lại phiên Claude Code / Antigravity.
- Luôn giữ biên dịch sạch không cảnh báo (`-Wall -Wextra` / `/W4`) trên cả `llvm-mingw` và `MSVC`.
- Bộ kiểm thử đặt tại `dev-tests/` ở gốc repo (không đặt test trong thư mục plugin). Các phần live test chỉ chạy khi Emulator đang mở và tự bỏ qua khi Emulator đóng.

---

## 13. Giấy phép

- **Mã nguồn & `nlohmann/json`:** **MIT**, xem [LICENSE](../../LICENSE).
- **Bộ font `fxMation Keys`, mặt máy tính và biểu tượng render:** **SIL Open Font License 1.1**, xem [src/keycaps/OFL.txt](src/keycaps/OFL.txt). Font dựng từ **Rajdhani** (`Copyright (c) 2014, Indian Type Foundry`) và **STIX Two** (`Copyright 2001-2021 The STIX Fonts Project Authors`), cùng giấy phép SIL OFL 1.1.

---

## 14. Liên hệ

- **Email:** [xxorleans0@gmail.com](mailto:xxorleans0@gmail.com)

---

# English

<p align="right"><a href="#tiếng-việt">Tiếng Việt ↑</a> &nbsp;|&nbsp; <a href="#mục-lục-ngôn-ngữ--language-table-of-contents">Table of Contents ↑</a> &nbsp;|&nbsp; <a href="../../README_en.md">Root README ↑</a></p>

The **fxMation** plugin runs inside **Claude Code** or **Antigravity** on Windows, letting the AI press real keys on the **fx-580VN X Emulator**, read its LCD directly, capture screenshots/animations/keylog sheets, and drive everything from a local web dashboard. Just ask in plain English or Vietnamese.

### Quick start

1. **Install the plugin** on [Claude Code](#3-install-on-claude-code) or [Antigravity](#4-install-on-antigravity).
2. **Open a new session** and say *"Set up fxMation"*: `fx-setup` checks your machine, asks once, downloads a portable C++ compiler if needed, and builds all `.exe` binaries ([section 6](#6-first-use-setup)).
3. **Restart your agent session** and open the **fx-580VN X Emulator** (with no dialog open inside it).
4. **Try it:** *"Solve x² − 4x + 3 = 0 on the calculator and record a whole-device GIF"* or *"Open the dashboard"*.

---

## 1. What is the fxMation plugin?

- **Real key presses & real screen reads:** no guessing — the AI reads the live `192×63` dot matrix and 20 status icons from the Emulator and sends Win32 key messages without stealing your mouse or keyboard (and without modifying any Emulator file).
- **Complete visual outputs:** LCD snapshots (`.png`), screen-only or full-calculator animations with lit keys (`.gif` / `.mp4`), and lossless `.png` keylog sheets (problem statement on top + each row of keys + resulting screen).
- **Headless mode:** moves the Emulator off-screen so the AI can render figures and videos without covering your work.
- **Local web Dashboard:** 5 tabs (Control, Library, AI, Settings, System), launched by double-clicking `dashboard\fxMationDashboard.exe`.
- **Persistent preferences:** settings sync automatically between the plugin and `~/.fxmation/fx-settings.json`, surviving plugin updates.

### Key terms

- **`fx-*` skills:** fxMation's 7 skills; the agent selects the right one from your request ([section 7](#7-the-seven-fxmation-skills)).
- **MCP (`fxMation-mcp.exe`):** Model Context Protocol server exposing 10 calculator tools and Emulator-verified per-mode guides (`fxmation://guide`).
- **Headless:** keeps the Emulator window active off-screen (`(-20000, -20000)`) instead of hiding or minimizing it, so key presses still register.
- **PNG keylog:** a lossless visual guide pairing each row of pressed keys with the LCD screen it produced, ready for Word or slides (no font installation required).
- **Captures folder:** where images and videos are saved, defaulting to `Documents\fxMation\captures`.
- **`~/.fxmation/`:** stores your persistent settings mirror (`fx-settings.json`) across plugin upgrades.

---

## 2. Requirements

- **Windows 10 or 11.**
- **fx-580VN X Emulator**, legally installed.
- **Claude Code** or **Antigravity** (`agy`), signed in.
- **Windows PowerShell 5.1** (built into Windows) or **PowerShell 7**.
- **No pre-installed C++ compiler needed:** `setup\build.ps1 -InstallCompiler` automatically downloads portable `llvm-mingw` into `%USERPROFILE%\tools\` (no Administrator rights, no `PATH` edits). Existing `llvm-mingw` or Visual Studio / Build Tools (MSVC) installs are auto-detected.
- **Optional — [ffmpeg](https://ffmpeg.org/):** needed only for `.mp4` video output (PNG snapshots, GIFs, and PNG keylogs work without it).

---

## 3. Install on Claude Code

**Install** in a Claude Code chat session:

```text
/plugin marketplace add Vyhettien/fxMation
/plugin install fxmation@fxmation-marketplace
```

Or from PowerShell (then run `/reload-plugins` or start a new session):

```powershell
claude plugin marketplace add Vyhettien/fxMation
claude plugin install fxmation@fxmation-marketplace
```

**Update:**

```powershell
claude plugin marketplace update fxmation-marketplace
claude plugin update fxmation@fxmation-marketplace
```

After updating, run *"Set up fxMation"* if C++ sources changed, then restart the session. Settings in `~/.fxmation/fx-settings.json` are preserved.

**Calling skills directly:** `/fxmation:fx-calc`, `/fxmation:fx-capture`, `/fxmation:fx-dashboard`, etc. (plain-language prompts usually suffice).

---

## 4. Install on Antigravity

**Install** in PowerShell (if Git is installed):

```powershell
git clone https://github.com/Vyhettien/fxMation
agy plugin install fxMation/plugins/fxMation
```

*No Git installed?* Download the ZIP from GitHub (**Code → Download ZIP**), extract it to `C:\fxMation`, then run:

```powershell
agy plugin install C:\fxMation\plugins\fxMation
```

**Update:**

```powershell
git -C fxMation pull
agy plugin install fxMation/plugins/fxMation
```

**Calling skills directly:** `/fx-calc`, `/fx-capture`, `/fx-dashboard`, `/fx-setup`, etc.

> [!NOTE]
> In an interactive Antigravity session, if `setup\build.ps1` hits sandbox restrictions (`Access is denied`), simply approve running it outside the sandbox. When running Antigravity from the Dashboard's **AI** tab (`agy -p`), the Dashboard passes session-only permission rules for the 9 fxMation MCP tools (excluding `fx_read_memory`) without modifying your `settings.json`.

---

## 5. How the plugin works

```text
 Claude Code / Antigravity            Browser (127.0.0.1)
          │ JSON-RPC 2.0 (stdio)              │ HTTP + SSE
          ▼                                   ▼
   fxMation-mcp.exe                  fxMation-dashboard.exe
          │        └──── FxTools (10 tools) ───┘
          │                    │
          │     shared lock Local\fxMation-emulator
          ▼                    ▼
   backend_direct: ReadProcessMemory (read-only) + Win32 messages
          │
          ▼
   fx-580VN X Emulator (zero changes to Emulator files)
```

- **Screen reading:** read-only `ReadProcessMemory` of simulated VRAM (`0xF800–0xFFFF`: row 0 = 20 status icons, rows 1–63 = `192×63` dot matrix) and key-wait state (`0x48E00`).
- **Key pressing:** Win32 window messages mapped to the 50 key rectangles (`src/common/keys.inc`), scaling cleanly with any window size (Normal or Fit).
- **Cross-process lock:** named mutex `Local\fxMation-emulator` and shared block `Local\fxMation-emulator-owner` coordinate turns between AI and Dashboard (10 s wait; crashed holders are recovered automatically).
- **Data in three places:**
  - plugin folder: C++ sources, skills, guides, dashboard web assets, and `bin/`;
  - `~/.fxmation/fx-settings.json`: persistent user settings mirror across plugin updates;
  - captures folder (default `Documents\fxMation\captures`): snapshots, videos, keylogs, and saved `sequences\`.

Full engineering architecture and invariants: [AGENTS.md](AGENTS.md).

---

## 6. First use: setup

On the first session after install (or whenever `bin/` is missing or outdated), the session-start hook prompts the agent to run `fx-setup`. You can also invoke it anytime with *"Set up fxMation"* or `/fx-setup`.

1. **Check (`setup\check.ps1`):** inspects `bin/` binaries, Emulator connection, `ffmpeg`, C++ compiler, and settings.
2. **Ask once & build (`setup\build.ps1 -InstallCompiler`):**
   - detects `llvm-mingw` or MSVC;
   - if neither is installed, downloads portable `llvm-mingw` into `%USERPROFILE%\tools\` (no Admin rights, no `PATH` edits);
   - compiles `bin\fxMation-mcp.exe`, `bin\fxMation-capture.exe`, `bin\fxMation-dashboard.exe`, and `dashboard\fxMationDashboard.exe`, and refreshes `dashboard\`.
3. **Restart Claude Code / Antigravity** so the host picks up the newly built MCP server.
4. **Install fonts (optional):** only required if you type key sequences as text in Word/PowerPoint (`src/keycaps/fonts/`). PNG keylogs and videos work without installing fonts.

---

## 7. The seven fxMation skills

Ask naturally and the agent selects the matching skill:

| Skill | Purpose | Example prompt |
|---|---|---|
| [`fx-calc`](skills/fx-calc/SKILL.md) | Compute, solve equations/systems/inequalities, verify exam choices, complex numbers, vectors, matrices, statistics, Base-N, tables | *"Solve 2x² − 5x + 2 = 0 on the calculator"* |
| [`fx-capture`](skills/fx-capture/SKILL.md) | Capture LCD snapshots (PNG) or record GIF/MP4 (screen only or full calculator) | *"Record a full-calculator GIF for this integral"* |
| [`fx-keylog`](skills/fx-keylog/SKILL.md) | Export step-by-step PNG keylog sheets or format key sequences with `fxMation Keys` fonts | *"Create a PNG keylog guide for this problem"* |
| [`fx-headless`](skills/fx-headless/SKILL.md) | Run the Emulator off-screen while solving or capturing in the background | *"Run headless and record this question for me"* |
| [`fx-dashboard`](skills/fx-dashboard/SKILL.md) | Open, check, or stop the local web dashboard, or create/remove a Desktop shortcut | *"Open the dashboard"* / *"Create a desktop shortcut"* |
| [`fx-setting`](skills/fx-setting/SKILL.md) | View or change `fx-settings.json` (angle unit, language, captures folder, variables…) | *"Switch the angle unit to Radian"* |
| [`fx-setup`](skills/fx-setup/SKILL.md) | Check prerequisites, compile binaries, install compiler/ffmpeg/fonts, troubleshoot | *"Set up fxMation"* / *"Check calculator connection"* |

---

## 8. The Dashboard

Once set up, you can use the Dashboard **every day without opening a terminal**: double-click `dashboard\fxMationDashboard.exe` (windowless launcher), pin a Desktop shortcut via `/fx-dashboard shortcut` (or from the System tab), or say *"Open the dashboard"*.

![The fxMation Dashboard Control tab](../../img/readme/dashboard-control-en.png)

### Dashboard tabs

| Tab | What it does |
|---|---|
| **Control** | Clickable 50-key calculator, live LCD stream, `fxMation Keys`-powered Keylogger (font style & size controls, double-click font-syntax replacement, animated drag-and-drop, saved `captures\sequences\`), target subfolder picker, PNG snapshots, GIF/MP4/PNG keylog recording, and Headless toggle |
| **Library** | Grid/Table view, accent-insensitive search, **Open other folder…** live workspace switcher, create/rename/recycle subfolders (refuses with 409 if the drive has no Recycle Bin), drag-and-drop or batch Move, and **Split into folders…** (by date, file kind, or filename prefix) |
| **AI** | Run **Antigravity CLI (`agy`)** or **Claude Code CLI (`claude`)** directly (`agy` default), dynamic model & reasoning effort picker, `/fx-*` chips with live usage hints, **drag-and-drop or paste (`Ctrl+V`) problem screenshots, PDFs, Word (`.docx`), or text files**, collapsible tool-calls drawer, Formatted/Raw live output, and 40-run history |
| **Settings** | Edit `config/fx-settings.json` with clear bilingual labels, keys, and descriptions, synced with `~/.fxmation/fx-settings.json` |
| **System** | Readiness checks for Emulator, `ffmpeg`, active captures folder, MCP server, dashboard server, shared lock, and settings file |

The standalone Render Gallery (face, blank keys, 20 LCD icons) opens directly from `dashboard\index.html` over `file://` with no server.

### `fxMation-dashboard.exe` CLI flags

```powershell
.\bin\fxMation-dashboard.exe                    # rebuild dashboard/, reuse/start background server, open browser
.\bin\fxMation-dashboard.exe --status           # print running server URL (exit 1 when stopped)
.\bin\fxMation-dashboard.exe --stop             # stop the running server
.\bin\fxMation-dashboard.exe --build-only       # rebuild dashboard/ only
.\bin\fxMation-dashboard.exe --shortcut         # create fxMation Dashboard Desktop shortcut
.\bin\fxMation-dashboard.exe --remove-shortcut  # remove Desktop shortcut
```

Additional flags: `--serve` (foreground), `--no-open`, `--port N`, `--idle-timeout S` (default 1800 s, `0` = never), `--plugin <dir>`.

**Security:** binds `127.0.0.1` only; random session token in an `HttpOnly` cookie (never share the `?t=...` launch URL); mutations require `X-FX-Request: 1` and same-origin `Origin`; invalid `Host` returns 421; strict path containment rejects `..`, absolute paths, and symlink/junction escapes.

---

## 9. MCP server, capture CLI, and settings

### MCP server (`bin\fxMation-mcp.exe`)

JSON-RPC 2.0 over `stdin`/`stdout`, logs to `stderr`. Flags: `--launch` (starts Emulator if closed), `--headless`, `--show-window`, `--check`, `--version`.

- **10 Tools:** `fx_status`, `fx_press`, `fx_screen`, `fx_wait_idle`, `fx_reset`, `fx_read_memory` (debugging only; never exposed to Dashboard or AI tab), `fx_snapshot`, `fx_record` (GIF / MP4 / PNG keylog; `jpg` accepted as alias), `fx_record_device`, `fx_headless`.
- **Resources:** `fxmation://spec`, `fxmation://keys`, `fxmation://config`, and `fxmation://guide[/<name>]` (guides in [src/guide/](src/guide/fxMation-guide.md)).

### Standalone capture CLI (`bin\fxMation-capture.exe`)

Passive recorder reading Emulator memory only (never presses keys — you operate the calculator, it records):

```powershell
.\bin\fxMation-capture.exe snapshot [--out FILE.png] [--scale N] [--no-icons]
.\bin\fxMation-capture.exe record   [--out FILE] [--formats gif,mp4,png] [--scale N] [--fps N]
                                    [--seconds N] [--stop-file FILE] [--key-hold MS] [--title TEXT]
                                    [--no-icons] [--no-captions] [--device]
```

### Settings (`config/fx-settings.json`)

Automatically synced with `~/.fxmation/fx-settings.json` (or `%FXMATION_HOME%\fx-settings.json`). Captures folder resolution order: `FX_CAPTURES` env var → `captures_dir` setting → `Documents\fxMation\captures`. Full key reference: [config/README_en.md](config/README_en.md).

---

## 10. `fxMation Keys` fonts and rendered artwork

- **Keycap fonts (`src/keycaps/`):** 1:1 mirror of root `keycaps/` — 3 fonts (`fxMation Keys`, `Color`, `Black-BG`), 121 SVG/PNG icons, [KEYMAP.md](src/keycaps/KEYMAP.md) / [KEYMAP_en.md](src/keycaps/KEYMAP_en.md), and [OFL.txt](src/keycaps/OFL.txt). Used directly by the Dashboard's Keylogger.
- **Built-in renderer (`src/render/`):** 100% dependency-free C++20 generator drawing the `644×1250` face, transparent key parts, LCD screen module, and 20 status icons (1×/2×/3×), embedded into `face_data.h`.

<p align="center">
  <img src="src/render/img/face/Calculator_face_full.png" alt="Calculator face drawn by fxMation" width="180">
</p>

![20 LCD status icons](src/render/iconsPreview.png)

Never edit generated files (`face_data.h`, `src/render/img/**`, `dashboard/`) by hand; edit `src/render/src/` and run `setup\build.ps1 -Render`. Details: [src/render/README.md](src/render/README.md).

---

## 11. Plugin folder structure

```text
plugins/fxMation/
├── .claude-plugin/plugin.json      # Claude Code plugin manifest + mcpServers config
├── .antigravity-plugin/plugin.json # Antigravity plugin manifest
├── mcp_config.json                 # Antigravity MCP server config
├── hooks.json, hooks/              # SessionStart hooks prompting fx-setup when bin/ is missing
├── config/                         # fx-settings.json, fx-settings-default.json, README(_en).md
├── setup/                          # check.ps1, build.ps1, install-compiler.ps1, toolchain.ps1
├── skills/                         # 7 skills: fx-calc, fx-capture, fx-keylog, fx-headless, fx-dashboard, fx-setting, fx-setup
├── bin/                            # (gitignored) fxMation-mcp.exe, fxMation-capture.exe, fxMation-dashboard.exe
├── dashboard/                      # (generated) app.html, index.html, fonts/, img/, fxMationDashboard.exe (gitignored)
├── img/                            # Logo SVGs (mirrored from repo root img/)
├── src/
│   ├── guide/                      # Per-mode AI guides (fxmation://guide)
│   ├── mcp/fxMation/               # C++20 core: common/ (50 keys, LCD, PNG), mcp/, capture/
│   ├── dashboard/                  # Winsock HTTP/SSE C++20 server + launcher/ + web/
│   ├── render/                     # Built-in C++20 face & 20 LCD icon generator
│   └── keycaps/                    # 1:1 mirror of repo root keycaps/
├── AGENTS.md                       # Engineering guide for AI coding agents
└── README.md                       # This guide (Tiếng Việt & English)
```

---

## 12. Development and testing

Read [AGENTS.md](AGENTS.md) and the [root AGENTS.md](../../AGENTS.md) before making changes.

```powershell
# From plugins\fxMation
pwsh -NoProfile -File setup\check.ps1           # check environment
pwsh -NoProfile -File setup\build.ps1           # build bin\*.exe + dashboard\fxMationDashboard.exe (-Compiler auto|llvm-mingw|msvc)
pwsh -NoProfile -File setup\build.ps1 -Render   # redraw face & icons, embed face_data.h, refresh dashboard/, build

# From repo root: build + run all 13 C++20 test suites and parity_check.py
pwsh -NoProfile -File dev-tests\run-tests.ps1
pwsh -NoProfile -File dev-tests\run-tests.ps1 -Compiler msvc
```

- After rebuilding: stop the running dashboard (`.\bin\fxMation-dashboard.exe --stop`) and restart Claude Code / Antigravity sessions.
- Keep builds warning-free (`-Wall -Wextra` / `/W4`) on both `llvm-mingw` and `MSVC`.
- All tests live in repo-root `dev-tests/` (never inside `plugins/`). Live Emulator tests run automatically when the Emulator is open and skip cleanly when closed.

---

## 13. License

- **Source code & `nlohmann/json`:** **MIT**, see [LICENSE](../../LICENSE).
- **`fxMation Keys` fonts and fxMation-drawn calculator face & icons:** **SIL Open Font License 1.1**, see [src/keycaps/OFL.txt](src/keycaps/OFL.txt). Built from **Rajdhani** (`Copyright (c) 2014, Indian Type Foundry`) and **STIX Two** (`Copyright 2001-2021 The STIX Fonts Project Authors`), also under SIL OFL 1.1.

---

## 14. Contact

- **Email:** [xxorleans0@gmail.com](mailto:xxorleans0@gmail.com)
