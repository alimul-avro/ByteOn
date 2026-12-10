<p align="center">
  <img src="branding/png/byteon-banner-1200x400.png" alt="ByteOn – System Monitor Banner" width="800">
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Platform-Windows%2010%20%2F%2011%20x64-0078D4?style=flat-square&logo=windows" alt="Windows 10 / 11 x64">
  <img src="https://img.shields.io/badge/Language-C%2B%2B20%20%2B%20Direct2D-00599C?style=flat-square&logo=cplusplus" alt="C++20 + Direct2D">
  <img src="https://img.shields.io/badge/Kernel%20Drivers-Zero%20(.sys%20Free)-16A34A?style=flat-square" alt="Zero Kernel Drivers">
  <img src="https://img.shields.io/badge/Tests-65%20Passed-22C55E?style=flat-square" alt="65 Tests Passing">
  <img src="https://img.shields.io/badge/License-Anti--996%20v1.0-6366F1?style=flat-square" alt="Anti-996 License v1.0">
</p>

# ByteOn – System Monitor

**Every Byte. Every Detail.**

ByteOn is a modern, lightweight, pure **C++20 + Direct2D** Windows 10 / Windows 11 system monitor featuring a deeply customizable Windows taskbar monitor, a 14-page native dashboard, a built-in Task Manager, real-time CPU/GPU/System Power Consumption telemetry, 27 built-in themes, 8 coordinated visual presets, 7 switchable profiles, DirectWrite per-module typography, 10 configurable hover effects, customizable tooltips, an optional floating desktop widget, and a hardware-backed laptop battery engine — with **zero kernel drivers** and **zero `.NET` dependencies**.

---

## Screenshots

### System Overview & Windows Taskbar Showcase
<p align="center">
  <img src="docs/screenshots/qa_dashboard_overview.png" alt="ByteOn System Overview" width="820">
</p>
<p align="center">
  <img src="docs/screenshots/qa_taskbar_themes.png" alt="ByteOn Taskbar Monitor Variations" width="760">
</p>

### Built-in Task Manager (`Processes`) & Power Consumption (`Power`)
<p align="center">
  <img src="docs/screenshots/qa_dashboard_processes.png" alt="ByteOn Task Manager Processes View" width="48%">
  &nbsp;
  <img src="docs/screenshots/qa_dashboard_power.png" alt="ByteOn Power Consumption View" width="48%">
</p>

---

## Key Highlights

- **Windows Taskbar Monitor (Primary Experience)**
  - **7 Independent Modules:** CPU, RAM, GPU, Network, Battery (auto-hidden on desktops), Storage, and **Power** (`PWR` total Watts, optional CPU/GPU breakdown, mini sparkline, and rich hover tooltip).
  - **11 Built-in Layouts:** Minimal, Compact, Standard, Detailed, Horizontal, Vertical (2-Row), Icon Only, Text Only, Icon + Percentage, Icon + Value + Graph, and Custom.
  - **Full Visual Customization:** Module reordering, sub-metric toggles, spacing, padding, height override, separators, alignment, custom widths, click/double-click/middle-click actions, and a **Live Taskbar Preview** inside the Dashboard.
  - **Dual Windows 10/11 Integration:** `DockedOverlay` (seamless on Windows 11 XAML taskbar with fullscreen auto-hide) and `EmbeddedChild` (`Shell_TrayWnd` on Windows 10), plus automatic `TaskbarCreated` Explorer restart recovery.
- **Task Manager & Process Control (`Processes` Page)**
  - Live enumeration via Toolhelp32 + `GetProcessTimes` + `GetProcessMemoryInfo` + `GetProcessIoCounters` showing **CPU %**, **Working Set / Private RAM**, **Disk I/O (B/s)**, **Threads**, and full executable path inspection.
  - One-click column sorting (`CPU %`, `Memory`, `Disk I/O`, `Name`, `PID` ascending/descending), filters (`All`, `Active`, `>100MB`), and safe **End Task** termination (protects Idle PID `0`, System PID `4`, and ByteOn's own PID).
- **Power Consumption Telemetry (`Power` Page & Tooltips)**
  - **CPU Power:** Real-time Intel/AMD RAPL energy rails via Windows PDH `\Energy Meter(*)\Power` (Package, Cores/IA, iGPU/Uncore, DRAM).
  - **GPU Power:** Optional user-mode NVIDIA NVML (`nvml.dll`) live power draw and board power limit (reports `N/A` cleanly when hardware omits a power sensor).
  - **Total System Power:** Priority-selected reading (Battery Discharge -> ACPI `\Power Meter(*)\Power` -> Measured CPU + DRAM + GPU sum), cumulative session energy (`Wh`), and multi-series power history chart.
- **27 Built-in Themes & Custom HEX/RGB Editor**
  - 7 Light, 7 Dark, 8 Colorful, and 5 Special themes + unlimited Custom themes with JSON import/export and Manual / Follow Windows / Scheduled appearance modes.
- **DirectWrite Per-Module Typography & 10 Hover Effects**
  - Enumerates all installed Windows fonts (`Segoe UI Variable`, `Segoe UI`, `Cascadia Code`, `Consolas`, `Inter`, `Aptos`, etc.) with size, weight, italic, letter spacing, tabular monospaced figures, and per-module overrides, paired with 10 configurable hover effects and Direct2D tooltips.
- **Zero-Driver Hardware & Battery Engine**
  - Pure documented Windows user-mode APIs (`GetSystemTimes`, `NtQuerySystemInformation`, `CallNtPowerInformation`, `GlobalMemoryStatusEx`, `DXGI`, `PDH`, `GetIfTable2`, `SetupAPI` + `IOCTL_BATTERY_*`, `Toolhelp32`/`PSAPI`).
  - Real laptop battery health (`Full Charge / Design × 100`), wear (`100 - Health`), cycle count, discharge rate, time on battery, and event-driven charging history (`battery_history.json`).
  - Completely eliminates legacy `WinRing0.sys` (`TrafficMonitor.sys`) and `.NET Framework` bridges.
- **14-Page Dashboard, Floating Monitor, Tray & Startup**
  - Full 14-page Direct2D Dashboard (`Overview`, `CPU`, `Memory`, `GPU`, `Network`, `Storage`, `Battery`, `Processes`, `Power`, `Taskbar`, `Floating Monitor`, `Themes`, `Settings`, `About`), always-on-top Floating Desktop Monitor, adaptive light/dark System Tray icon, **Start with Windows**, and **Start Minimized** (`--minimized`).

---

## Quick Start & Distribution

- **Installer (`dist/ByteOn-1.0.0-win64-setup.exe`):** Clean per-user Win32 installer (no elevation required, preserves existing config on upgrade, creates Start Menu shortcut, optional Startup registration, clean `ByteOnUninstall.exe`).
- **Portable (`dist/ByteOn-1.0.0-win64-portable.zip`):** Extract anywhere and run `ByteOn.exe`. Includes `portable.flag` so config, profiles, themes, and logs stay inside `./data/`.

### Building from Source

```bat
scripts\build.cmd
build\ByteOnTests.exe
```

To package both the portable ZIP and LZMS installer with SHA-256 checksums:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\package_release.ps1
```

### Documentation

- [Build Instructions](docs/BUILD_INSTRUCTIONS.md)
- [TrafficMonitor Audit Report](docs/AUDIT_REPORT.md)
- [Security & Performance Audit](docs/SECURITY_AND_PERFORMANCE_AUDIT.md)
- [Changelog](CHANGELOG.md)
- [Contributing Guide](CONTRIBUTING.md)
- [Security Policy](SECURITY.md)
- [Code of Conduct](CODE_OF_CONDUCT.md)

---

## License & Attribution

Inspired by and transforming [TrafficMonitor](https://github.com/zhongyang219/TrafficMonitor) (Copyright © 2019 zhongyang219). See [LICENSE](LICENSE) and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
