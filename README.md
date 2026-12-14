<p align="center">
  <img src="branding/png/byteon-banner-1200x400.png" alt="ByteOn – System Monitor Banner" width="800">
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Platform-Windows%2010%20%2F%2011%20x64-0078D4?style=flat-square&logo=windows" alt="Windows 10 / 11 x64">
  <img src="https://img.shields.io/badge/Language-C%2B%2B20%20%2B%20Direct2D-00599C?style=flat-square&logo=cplusplus" alt="C++20 + Direct2D">
  <img src="https://img.shields.io/badge/Kernel%20Drivers-Zero%20(.sys%20Free)-16A34A?style=flat-square" alt="Zero Kernel Drivers">
  <img src="https://img.shields.io/badge/Tests-102%20Passed-22C55E?style=flat-square" alt="102 Tests Passing">
  <img src="https://img.shields.io/badge/License-Anti--996%20v1.0-6366F1?style=flat-square" alt="Anti-996 License v1.0">
</p>

# ByteOn – System Monitor

**Every Byte. Every Detail.**

---

## What Is ByteOn?

**ByteOn – System Monitor** is a lightweight, native **C++20 + Direct2D** hardware monitor, taskbar telemetry widget, power meter, and task manager built for **Windows 10 and Windows 11 (x64)**.

Instead of relying on heavy web runtimes (`.NET` / Electron / WebView2) or high-risk kernel drivers like `WinRing0.sys`, ByteOn uses strictly documented **Windows user-mode APIs** and hardware-accelerated Direct2D rendering to give you real-time visibility into your PC straight from your Windows taskbar — including an **eco-optimized Low-End Mode** designed to stay snappy on older dual-core laptops and HDDs.

Inspired by and completely modernizing [TrafficMonitor](https://github.com/zhongyang219/TrafficMonitor), ByteOn unifies customizable taskbar monitoring, live RAPL/NVML wattage telemetry, battery health analytics, and a grouped Task Manager with instant search and app icons in one fast native binary.

---

## Screenshots

### System Overview & Windows Taskbar Showcase
<p align="center">
  <img src="docs/screenshots/qa_dashboard_overview.png" alt="ByteOn System Overview" width="820">
</p>
<p align="center">
  <img src="docs/screenshots/qa_taskbar_themes.png" alt="ByteOn Taskbar Monitor Variations" width="820">
</p>

### Grouped Task Manager (`Processes`) & Power Consumption (`Power`)
<p align="center">
  <img src="docs/screenshots/qa_dashboard_processes.png" alt="ByteOn Grouped Task Manager with Search and App Icons" width="48%">
  &nbsp;
  <img src="docs/screenshots/qa_dashboard_power.png" alt="ByteOn Power Consumption View" width="48%">
</p>

---

## Key Features

- **Windows Taskbar Monitor (Primary Experience)**
  - **7 Independent Modules:** CPU, RAM, GPU, Network, Battery (auto-hidden on desktops), Storage, and **Power** (`PWR` total Watts, optional CPU/GPU breakdown, mini sparkline, and rich hover tooltip).
  - **Multi-Monitor Selection:** Dock seamlessly on your primary Windows taskbar (`Shell_TrayWnd`) or pick any secondary monitor taskbar (`Shell_SecondaryTrayWnd`) via `Target Display`.
  - **TrafficMonitor-Style Blending & Text Modes:** Choose from `Seamless Blend (TrafficMonitor)` (transparent over Windows 10/11 taskbar), `Frosted Glass Pill`, `Solid Theme Card`, or `Accent Underline Bar`, paired with `Metric Colored`, `Theme Foreground`, `Adaptive Taskbar Ink`, or `Threshold Heatmap` text modes.
  - **7 Graph Variations & 11 Layouts:** Display `Backdrop Bars (Low/High)` in the number background, `Inline Progress Meter`, `Backdrop Fill Graph`, `Mini Equalizer Bars`, `Sparkline Area`, `Sparkline Line`, or `None` alongside Minimal through Custom layouts, with quick Dark/Light Win11 taskbar preview, inline font sizing/bold controls, and automatic `TaskbarCreated` Explorer recovery.
- **Processes, Startup & Windows Services (`Processes` Page)**
  - **Smart App Grouping & Controls:** Automatically groups multi-process apps (e.g., `Antigravity (9)`, `chrome (35)`) under their root parent process with summed CPU %, RAM, Disk I/O, threads, and live active **Net** TCP/UDP socket counts (`GetExtendedTcpTable` / `GetExtendedUdpTable`). Expand `▸` to inspect workers, change process **Priority** (`Normal`, `Above`, `High`, `Below`, `Idle`), **Pause / Resume**, or click **`End All`** to close parent + workers cleanly.
  - **Startup Apps & Services Manager:** Built-in sub-tabs to inspect and toggle `HKCU\Run` / `StartupApproved` startup entries and start/stop Windows services (`SCManager`).
  - **Instant Search (`Ctrl+F`) & Real App Icons:** Real-time search by app name, executable, path, or PID, backed by cached 16×16 Windows shell icons (`ProcessIconCache`) and protected kernel/self-PID guards.
- **Power Telemetry & Benchmark Recorder (`Power` Page)**
  - **CPU & GPU Power:** Intel/AMD RAPL rails via PDH `\Energy Meter(*)\Power`, NVIDIA NVML/NVAPI discrete GPU telemetry, Intel iGPU `PP1` fallback, ACPI Power Meter, Battery discharge, and cumulative `Wh` energy.
  - **Telemetry Benchmark Recorder:** One-click **`Record Benchmark (CSV)`** captures hardware snapshots (CPU, CPU Temp, RAM, GPU, Network Mbps, Total Watts, Battery %) and exports clean CSV or JSON files.
- **Threshold Alerts, Quick Tray Popover, Floating HUD & Hotkeys**
  - **Sustained Resource Alerts:** Configurable CPU %, RAM %, Temperature °C, and Low Battery % alerts trigger native Windows tray notifications (with 60s cooldown) and visual alert status in Taskbar/Tray.
  - **Quick Tray Popover & Floating Gaming HUD:** Left-clicking the tray icon opens a live Direct2D summary popover with Top 3 apps and instant toggles; Floating Monitor includes **`Click-Through Gaming HUD`** (`WS_EX_TRANSPARENT`).
  - **Global Shortcuts & Staged Settings Bar:** System-wide hotkeys (`Ctrl+Alt+B` Dashboard, `Ctrl+Alt+M` Taskbar, `Ctrl+Alt+F` Floating, `Ctrl+Alt+O` Click-Through) plus scrollable popups and a sticky **Apply / Discard / Restore Defaults** bar whenever any setting changes.
- **Universal PC Optimization Stack**
  - Bounded `IDWriteTextLayout` & measurement caches (`TypographyEngine`), zero-allocation ring-buffer snapshots (`RingBuffer::CopyRecent`), dirty-signature taskbar frame skipping (skips `BeginDraw` / `UpdateLayeredWindow` when pixels are unchanged), event-driven `SetWinEventHook` fullscreen detection, `ERROR_ACCESS_DENIED` PID caching, and **Eco / Low-End Mode** for older dual-core laptops & HDDs.
- **27 Built-in Themes, Typography & Hover Effects**
  - 7 Light, 7 Dark, 8 Colorful, and 5 Special themes + HEX/RGB Custom Theme Editor, 8 coordinated visual presets, 7 switchable profiles (JSON import/export), DirectWrite per-module font selection, 10 hover effects, and rounded Direct2D hover tooltips.
- **Zero-Driver Hardware & Battery Engine**
  - Uses strictly documented Windows user-mode APIs (`GetSystemTimes`, `NtQuerySystemInformation`, `CallNtPowerInformation`, `GlobalMemoryStatusEx`, `DXGI`, `PDH`, `GetIfTable2`, `SetupAPI` + `IOCTL_BATTERY_*`, `Toolhelp32`/`PSAPI`).
  - Completely eliminates legacy `WinRing0.sys` (`TrafficMonitor.sys`) and `.NET Framework` bridges.
  - Real laptop battery health (`Full Charge / Design × 100`), wear (`100 - Health`), cycle count, discharge rate, time on battery, and event-driven charging history (`battery_history.json`).
- **Collapsible 14-Page Dashboard, Floating Monitor, Tray & Startup**
  - Starts directly on the **Processes** tab with a collapsible navigation sidebar (`«`/`»` rail with hover icon labels), 14 Direct2D pages (`Processes`, `Overview`, `Power`, `CPU`, `Memory`, `GPU`, `Network`, `Storage`, `Battery`, `Taskbar`, `Floating Monitor`, `Themes`, `Settings`, `About`), always-on-top Floating Desktop Monitor, adaptive light/dark System Tray icon, **Start with Windows**, and **Start Minimized** (`--minimized`).

---

## System Requirements & Installation

- **OS:** Windows 10 or Windows 11 (x64)
- **Runtime Dependencies:** None (native Win32 + Direct2D, zero `.NET`, zero kernel drivers)

### Quick Start
- **Installer (`dist/ByteOn-1.0.0-win64-setup.exe`):** Clean per-user Win32 installer (no administrator elevation required, preserves existing configuration on upgrade, creates Start Menu shortcut, optional Startup registration, clean `ByteOnUninstall.exe`).
- **Portable (`dist/ByteOn-1.0.0-win64-portable.zip`):** Extract anywhere and run `ByteOn.exe`. Includes `portable.flag` so config, profiles, themes, and logs stay inside `./data/`.

---

## Building from Source

Prerequisites: Visual Studio 2022 (Desktop development with C++ / Windows 10 or 11 SDK), CMake 3.22+, and Ninja.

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
