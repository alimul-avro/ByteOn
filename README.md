<p align="center">
  <img src="branding/png/byteon-banner-1200x400.png" alt="ByteOn – System Monitor Banner" width="800">
</p>

# ByteOn – System Monitor

**Every Byte. Every Detail.**

ByteOn is a modern, lightweight, pure C++20 + Direct2D Windows 10 / Windows 11 system monitor featuring a deeply customizable Windows taskbar monitor, 27 built-in themes, 8 coordinated visual presets, 7 switchable profiles, DirectWrite per-module typography, 10 configurable hover effects, customizable tooltips, real-time graphs, an optional floating desktop widget, and a hardware-backed laptop battery engine — with **zero kernel drivers** and **zero `.NET` dependencies**.

---

## Key Highlights

- **Windows Taskbar Monitor (Primary Experience)**
  - **6 Independent Modules:** CPU, RAM, GPU, Network, Battery (auto-hidden on desktops), and Storage.
  - **11 Built-in Layouts:** Minimal, Compact, Standard, Detailed, Horizontal, Vertical (2-Row), Icon Only, Text Only, Icon + Percentage, Icon + Value + Graph, and Custom.
  - **Full Visual Customization:** Module reordering, sub-metric toggles, spacing, padding, height override, separators, alignment, custom widths, click/double-click/middle-click actions, and a **Live Taskbar Preview** inside the Dashboard.
  - **Dual Windows 10/11 Integration:** `DockedOverlay` (seamless on Windows 11 XAML taskbar with fullscreen auto-hide) and `EmbeddedChild` (`Shell_TrayWnd` on Windows 10), plus automatic `TaskbarCreated` Explorer restart recovery.
- **27 Built-in Themes & Custom HEX/RGB Editor**
  - 7 Light, 7 Dark, 8 Colorful, 5 Special themes + unlimited Custom themes with JSON import/export and Manual / Follow Windows / Scheduled appearance modes.
- **DirectWrite Per-Module Typography**
  - Enumerates all installed Windows fonts (`Segoe UI Variable`, `Segoe UI`, `Cascadia Code`, `Consolas`, `Inter`, `Aptos`, etc.) with size, weight, italic, letter spacing, tabular monospaced figures, and per-module overrides.
- **10 Hover Effects & Modern Tooltips**
  - Subtle Background, Accent Underline, Border Highlight, Soft Glow, Text Color Transition, Icon Color Transition, Opacity Transition, Rounded Background, Minimal Hover, and None — plus rich rounded Direct2D hover tooltip cards.
- **Zero-Driver Hardware & Battery Engine**
  - Pure documented Windows user-mode APIs (`GetSystemTimes`, `NtQuerySystemInformation`, `CallNtPowerInformation`, `GlobalMemoryStatusEx`, `DXGI`, `PDH`, optional user-mode `nvml.dll`, 64-bit `GetIfTable2`, `SetupAPI` + `IOCTL_BATTERY_*`).
  - Real laptop battery health (`Full Charge / Design × 100`), wear (`100 - Health`), cycle count, discharge rate, time on battery, and event-driven charging history (`battery_history.json`).
  - Completely eliminates legacy `WinRing0.sys` (`TrafficMonitor.sys`) and `.NET Framework` bridges.
- **Windows 11-Inspired Dashboard & Floating Monitor**
  - 12-page Direct2D Dashboard + optional always-on-top draggable/resizable Floating Desktop Monitor + adaptive light/dark System Tray icon.

---

## Quick Start & Distribution

- **Installer (`dist/ByteOn-1.0.0-win64-setup.exe`):** Clean per-user Win32 installer (no elevation required, preserves existing config on upgrade, creates Start Menu shortcut, optional Startup toggle, clean `ByteOnUninstall.exe`).
- **Portable (`dist/ByteOn-1.0.0-win64-portable.zip`):** Extract anywhere and run `ByteOn.exe`. Contains `portable.flag` so all config, profiles, themes, and logs stay inside `./data/`.

See [docs/BUILD_INSTRUCTIONS.md](docs/BUILD_INSTRUCTIONS.md) to build from source, [docs/AUDIT_REPORT.md](docs/AUDIT_REPORT.md) for the TrafficMonitor audit, and [docs/SECURITY_AND_PERFORMANCE_AUDIT.md](docs/SECURITY_AND_PERFORMANCE_AUDIT.md) for security & resource benchmarks.

---

## License & Attribution

Inspired by and transforming [TrafficMonitor](https://github.com/zhongyang219/TrafficMonitor) (Copyright © 2019 zhongyang219). See [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
