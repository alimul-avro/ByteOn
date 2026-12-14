<p align="center">
  <img src="branding/png/byteon-banner-1200x400.png" alt="ByteOn – System Monitor Banner" width="800">
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Platform-Windows%2010%20%2F%2011%20x64-0078D4?style=flat-square&logo=windows" alt="Windows 10 / 11 x64">
  <img src="https://img.shields.io/badge/Language-C%2B%2B20%20%2B%20Direct2D-00599C?style=flat-square&logo=cplusplus" alt="C++20 + Direct2D">
  <img src="https://img.shields.io/badge/Kernel%20Drivers-Zero%20(.sys%20Free)-16A34A?style=flat-square" alt="Zero Kernel Drivers">
  <img src="https://img.shields.io/badge/Tests-87%20Passed-22C55E?style=flat-square" alt="87 Tests Passing">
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
  - **TrafficMonitor-Style Blending & Text Modes:** Choose from `Seamless Blend (TrafficMonitor)` (transparent over Windows 10/11 taskbar), `Frosted Glass Pill`, `Solid Theme Card`, or `Accent Underline Bar`, paired with `Metric Colored`, `Theme Foreground`, `Adaptive Taskbar Ink`, or `Threshold Heatmap` text modes.
  - **7 Graph Variations & 11 Layouts:** Display `Backdrop Bars (Low/High)` in the number background, `Inline Progress Meter`, `Backdrop Fill Graph`, `Mini Equalizer Bars`, `Sparkline Area`, `Sparkline Line`, or `None` alongside Minimal through Custom layouts, with quick Dark/Light Win11 taskbar preview, inline font sizing/bold controls, and automatic `TaskbarCreated` Explorer recovery.
- **Grouped Task Manager with Search & App Icons (`Processes` Page)**
  - **Smart App Grouping:** Automatically groups multi-process apps (e.g., `Antigravity (10)`, `chrome (13)`, `steamwebhelper (6)`) under their root parent process with summed CPU %, Working Set RAM, Disk I/O, and thread totals — expand `▸` to inspect individual workers or click **`End All`** to close the parent and all worker processes together.
  - **Instant Search (`Ctrl+F`):** Real-time filtering by application name, executable name, full install path, or PID, plus `All` / `Active` / `>100MB` pills and one-click `Grouped` / `Flat` view switching.
  - **Real Windows App Icons:** Extracts crisp 16×16 application icons via a bounded cache (`ProcessIconCache`) so running apps stand out immediately.
  - **Safe System Protection:** Blocks accidental termination of Idle PID `0`, System PID `4`, and ByteOn's own PID.
- **Power Consumption Telemetry (`Power` Page, Overview & Tooltips)**
  - **CPU Power:** Real-time Intel/AMD RAPL energy rails via Windows PDH `\Energy Meter(*)\Power` (Package, Cores/IA, iGPU/Uncore, DRAM).
  - **GPU Power:** Multi-path detection using user-mode NVIDIA NVML (`nvmlDeviceGetPowerUsage` + `nvmlDeviceGetFieldValues`), NVIDIA NVAPI `ClientPowerTopologyGetStatus`, and Intel integrated GPU RAPL `PP1` fallback (reporting `N/A` with board TDP limit honestly when discrete GPUs omit a PCB power sensor).
  - **Total System Power:** Priority-selected reading (Battery Discharge -> ACPI `\Power Meter(*)\Power` -> Measured CPU + DRAM + GPU sum), cumulative session energy (`Wh`), and multi-series power history chart.
- **Optimized for Low-End & Legacy Devices**
  - **Dedicated Low-End / Eco Performance Mode** (available in `Settings -> General`, `Settings -> Monitoring`, and the `Battery Saving` preset): relaxes polling to >=2000 ms, pauses background process-tree snapshots whenever the `Processes` tab is hidden/minimized, uses linear polylines & flat fills instead of Bezier gradients, eliminates 16ms hover animation timers, throttles hover repaints (`45ms`), caps shell icon extraction to 2/frame with FIFO bounds, and runs sampling at `THREAD_PRIORITY_BELOW_NORMAL`.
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
