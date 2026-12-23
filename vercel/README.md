# fxMation — Vercel Multi-Page Static Website

Multi-page static product & documentation website for **fxMation**, separating **Part 1 (AI Plugin)** and **Part 2 (`fxMation Keys` Font)** into dedicated pages using the **fxMation Dashboard color palette**.

## Pages

Served directly by Vercel with `"cleanUrls": true` in `vercel.json`:

- `index.html` (`/`) — **Giới thiệu / Introduction:** Overview, live hardware showcase, contrasting Plugin vs Font gateway cards, signal-path schematic, and comparison table.
- `features.html` (`/features`) — **Tính năng · Phần 1 (Plugin AI):** 7 `fx-*` AI skills, 10 MCP tools, GIF/MP4/PNG keylog & C++20 renderer, headless mode, and 5-tab Dashboard.
- `features-font.html` (`/features-font`) — **Tính năng · Phần 2 (Bộ font `fxMation Keys`):** Interactive Font Studio with virtual keypad, 3 font styles, preview media, and 121 standalone SVG/PNG assets.
- `guide.html` (`/guide`) — **Hướng dẫn · Phần 1 (Plugin AI):** Requirements, Claude Code & Antigravity setup, first-time `fx-setup` timeline, Dashboard/CLI commands, and Plugin diagnostics.
- `guide-font.html` (`/guide-font`) — **Hướng dẫn · Phần 2 (Bộ font `fxMation Keys`):** Standalone 3-step Word/PowerPoint setup, clickable key syntax cheat-sheet, KEYMAP PDFs, and Font troubleshooting.
- `supportme.html` (`/supportme`) — **Ủng hộ / Donate:** Dedicated support page with scannable Donate QR card and author contact links.

## Run locally

```powershell
npx --yes serve vercel -l 3000
```

## Deploy to Vercel

Set **Root Directory** to `vercel`, **Framework Preset** to `Other`, and leave Build Command empty (or run `npx vercel` inside `vercel/`).

## Contact

- **Email:** [xxorleans0@gmail.com](mailto:xxorleans0@gmail.com)
