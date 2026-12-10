# ByteOn – System Monitor v1.0.0 Release Notes

**Tagline:** *Every Byte. Every Detail.*  
**Target Platform:** Windows 10 & Windows 11 (x64)

---

## What's New in v1.0.0

### Brand & Visual Identity
- Original geometric **ByteOn** `B` mark + telemetry pulse design across app icon, light/dark adaptive tray icons, taskbar icon, installer icon, and Dashboard header.

### Windows Taskbar Monitor
- 6 independent hardware modules (CPU, RAM, GPU, Network, Battery, Storage) with sub-metric controls and drag/button reordering.
- 11 built-in layouts (`Minimal`, `Compact`, `Standard`, `Detailed`, `Horizontal`, `Vertical (2-Row)`, `Icon Only`, `Text Only`, `Icon + Percentage`, `Icon + Value + Graph`, `Custom`).
- Live pixel-faithful Taskbar Preview in the Dashboard.
- 7 switchable profiles (`Minimal`, `Gaming`, `Productivity`, `Laptop`, `Battery Saving`, `Full Monitoring`, `Default`) with JSON import/export.
- Explorer restart (`TaskbarCreated`) recovery and fullscreen app auto-hide.

### Theme, Typography, Hover, & Graph Engines
- 27 built-in themes (7 Light, 7 Dark, 8 Colorful, 5 Special) + Custom Theme HEX/RGB Editor + JSON import/export + Manual / Follow Windows / Scheduled appearance modes.
- 8 coordinated visual presets (`Minimal Blue`, `Midnight`, `Cyber`, `Professional`, `AMOLED`, `Frost`, `Terminal`, `Battery Saver`).
- DirectWrite system font browser with per-module typography overrides and tabular monospaced figures.
- 10 configurable hover effects, smooth optional animations, custom Direct2D hover tooltip cards, and customizable line/area/sparkline graphs.

### Zero-Driver Hardware & Laptop Battery Monitoring
- Completely replaces legacy `WinRing0.sys` and `.NET Framework` bridges with pure documented Windows user-mode APIs (`DXGI`, `PDH`, `GetIfTable2`, `GetSystemTimes`, `CallNtPowerInformation`, `SetupAPI`, `IOCTL_BATTERY_*`, optional dynamic user-mode `nvml.dll`).
- Desktop systems automatically detect no battery and hide battery taskbar clutter; laptops receive real-time Battery Health, Wear %, cycle count, discharge rate, time on battery, and event-driven charging history.

### Platform Notes
- CPU temperature uses documented WMI `MSAcpi_ThermalZoneTemperature` when exposed by OEM ACPI; systems without exposed ACPI thermal zones display `N/A` rather than fabricating estimates.
- On Windows 11 Build 22000+, `Auto` integration defaults to `DockedOverlay` for reliable rendering and mouse interaction alongside the XAML taskbar; Windows 10 uses `EmbeddedChild`.
