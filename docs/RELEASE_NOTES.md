# ByteOn – System Monitor v1.6.0 Release Notes

**Tagline:** *Every Byte. Every Detail.*
**Target Platform:** Windows 10 & Windows 11 (x64)

---

## What's New in v1.6.0

### Added
- **Internet Access switch:** ByteOn makes no connection until you allow it, and contacts only GitHub, for updates only. Change it any time in Settings > General.
- **Update Automatically switch:** ByteOn looks for a new version once a day and installs it when it closes, or at its next start after Windows was shut down. Your settings and **Start with Windows** stay as they are.
- **What's new:** The update prompt shows what changed.
- Portable copies now update in place too.

### Security
- Updates are installed only when they are signed with the project's own key. A failed update leaves the old version in place.

### Fixed
- Updating no longer turns off **Start with Windows**.

---

## What's New in v1.5.0

### Processes
- **Copy:** Copies the selected process name, PID, path, CPU, memory and thread count to the clipboard.
- **Folder:** Opens Explorer with the process file selected. App groups also have a Folder button.
- **F5 refresh:** Press F5 in the Dashboard to refresh the page and request a new sample.

### Alerts
- **Low disk space alert:** New Disk switch and threshold slider (free %, default 10%) in Settings > Monitoring.
- **Alert sound:** New switch to play a short Windows sound when an alert fires.

### General
- **Daily summary notification:** New switch and hour slider in Settings > General. Shows one tray summary each day.
- **Safe mode:** Start with `ByteOn.exe --safe-mode` to use default settings. Safe mode turns off startup changes and updates, and does not save over `config.json`.

### Tests
- Automated test suite: **118 checks**. Build, smoke and QA render passed.

---

## What's New in v1.4.0

### Command-line output
- `ByteOn.exe --status` prints a one-line summary: CPU, RAM, network, processes and battery.
- `ByteOn.exe --json` prints a JSON snapshot with CPU, RAM, GPU, network, battery, processes and volumes.
- Both modes return at once and do not open a window.

### Alerts
- **Per-alert switches:** CPU, RAM, Temperature and Battery alerts can be turned on or off in Settings > Monitoring.
- **Export Alert History CSV:** New button in Settings > Monitoring.
- **Mute Alerts for 1 Hour:** New tray menu item. Balloons stop for one hour, but alerts still show in the status and history.

### General
- **Keep Awake:** New button on the Power page. ByteOn asks Windows to stay awake and keeps the setting after restart.
- **Remember Last Page:** New option in Settings > General.
- **Clean Temp on Start:** New option in Settings > General. Deletes Temp items older than 7 days at startup.
- **Config backup and log cleanup:** ByteOn saves `config.backup.json` at each start and removes old log files by the retention days setting.

### Tests
- Automated test suite: **118 checks**. `--status` and `--json` verified by running the built app.

---

## What's New in v1.3.0

### Disk Analyzer tools
- **Large Files (>100 MB):** Lists the largest files in the current scan. Open Explorer or move a file to the Recycle Bin.
- **Find Duplicates:** Groups equal files by size and a quick content hash. Keep the first copy and delete the others.
- **Temp Cleanup:** Lists Temp folder items older than 7 days. Delete moves them to the Recycle Bin.
- Tools run only when clicked. Duplicate and Temp scans run on a background thread and can be cancelled.

### Other new features
- **Startup impact report:** Startup Apps shows High / Medium / Low / Unknown impact from file size, a marker for running apps, and enabled counts.
- **Tray quick actions:** Free RAM, Empty Temp, Task Manager and Updates in the tray popover.
- **Process tree:** New Tree view shows parent and child processes indented.
- **Network per-process view:** Top apps by open TCP/UDP connections on the Network page.
- **Alert history and quiet hours:** Last 5 alerts in Settings > Monitoring, full log in `alerts_history.log`, quiet hours to stop night balloons.
- **Export / Import All Settings:** One JSON file for config, custom profiles and custom themes.
- **Update channel and skip:** Stable or Beta channel, and a Skip option in the update prompt.

### Tests
- Automated test suite now has **118 checks**.

---

## What's New in v1.2.0

### Background auto-update
- **Automatic check and download:** On startup (if enabled), or when you click **Check for Updates** in Settings or About, ByteOn checks GitHub Releases. If a new version exists, it downloads the installer in the background. The status bar shows the download percent.
- **Install ready:** When the download finishes, the installer is ready in `%LOCALAPPDATA%\ByteOn\updates`. ByteOn sends a tray notification and asks: **Install now?** Choose Yes to close ByteOn, install and start the new version. Choose No to install later from **Check for Updates**.
- **No GitHub links:** The updater never opens a browser page. It downloads the release installer directly.
- **Safe and light:** The download runs on one background thread and does not block the UI. A partial file is removed if the download fails or ByteOn exits. A complete cached installer is reused after a restart.

### Packaging and tests
- Automated test suite now has **113 checks**, including installer file naming, ready-installer detection and download cancel.

---

## What's New in v1.1.0

### Disk Analyzer (TreeSize-style storage analyzer)
- **Tree view:** Scan a folder or a fixed drive from the new **Disk Analyzer** page. Rows are sorted largest first and expand with the arrow or a click on the folder name.
- **Storage consumed view:** Each row shows the size, the percent of its parent folder and a usage bar. The summary card shows total folder size, file and folder counts, and the drive's used, total and free space with a used-space bar.
- **Explorer and Delete:** The **Explorer** button opens File Explorer with the item selected. **Delete** asks for confirmation and moves the item to the Recycle Bin, then updates the tree totals.
- **Light by design:** No scan runs in the background. A scan starts only when you click **Analyze Folder**, a drive quick pick or **Rescan**. It runs on one background thread, can be stopped with **Cancel Scan**, and **Clear Results** frees the tree from memory.
- **Safe scanning:** Junction points and symbolic links are listed but not followed, so scans do not loop. Protected folders that cannot be read are skipped without errors.
- Large folders show the first 800 rows to keep the UI fast. Collapse branches or scan a smaller folder to see more.

### Packaging and tests
- Automated test suite now has **110 checks**, including the disk scanner, tree sorting, node removal and background scan state.
- Optional MinGW-w64 builds are supported by CMake in addition to MSVC.

### Fixes
- Release workflow version check: the tag must match the version in `CMakeLists.txt` (now `1.1.0`).

---

## Highlights from v1.0.0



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
