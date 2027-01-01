# Changelog

All notable changes to **ByteOn – System Monitor** are documented in this file.

## [1.6.0] - 2027-01-01

### Added
- **Internet Access switch:** ByteOn makes no connection until you allow it, and contacts only GitHub, for updates only. Change it any time in Settings > General.
- **Update Automatically switch:** ByteOn looks for a new version once a day and installs it when it closes, or at its next start after Windows was shut down. Your settings and **Start with Windows** stay as they are.
- **What's new:** The update prompt shows what changed.
- Portable copies now update in place too.

### Security
- Updates are installed only when they are signed with the project's own key. A failed update leaves the old version in place.

### Fixed
- Updating no longer turns off **Start with Windows**.

## [1.5.0] - 2026-12-27

### Added
- **Process Copy and Folder actions:** The selected process bar now has **Copy** (copies name, PID, path, CPU, memory and thread count) and **Folder** (opens Explorer with the process file selected). App groups also have a **Folder** button.
- **F5 refresh:** Press F5 in the Dashboard to refresh the current page and request a new sample.
- **Low disk space alert:** New Disk alert switch and threshold slider (free %, default 10%) in Settings > Monitoring. The alert row now has CPU, RAM, Temp, Battery and Disk switches.
- **Alert sound:** New **Play Sound on Alerts** switch. ByteOn plays a short Windows sound when an alert fires and alerts are not muted.
- **Daily summary notification:** New option and hour slider (default 20:00) in Settings > General. ByteOn shows one tray summary each day.
- **Safe mode:** `ByteOn.exe --safe-mode` starts with default settings, turns off startup changes and updates, and does not save over `config.json`.

## [1.4.0] - 2026-12-27

### Added
- **Command-line status:** `ByteOn.exe --status` prints a one-line system summary. `ByteOn.exe --json` prints a JSON snapshot (CPU, RAM, GPU, network, battery, processes and volumes). Both exit without opening a window or taking the single-instance lock.
- **Per-alert switches:** Turn CPU, RAM, Temperature and Battery alerts on or off one by one in Settings > Monitoring.
- **Export Alert History CSV:** Save the alert history to a CSV file from Settings > Monitoring.
- **Mute Alerts for 1 Hour:** New tray menu item stops alert balloons for one hour. Alerts still show in the status and history.
- **Keep Awake:** New button on the Power page asks Windows to stay awake while ByteOn runs. The setting is saved.
- **Remember Last Page:** Option in Settings > General opens the Dashboard on the page you used last time.
- **Clean Temp on Start:** Option in Settings > General deletes Temp items older than 7 days when ByteOn starts.
- **Config backup and log cleanup:** ByteOn copies `config.json` to `config.backup.json` at each start and removes old log files by the retention days setting.

## [1.3.0] - 2026-12-27

### Added
- **Disk Analyzer tools:** **Large Files (>100 MB)** lists the biggest files in the scan. **Find Duplicates** groups equal files by size and quick hash. **Temp Cleanup** lists %TEMP% items older than 7 days. Each row can open Explorer or move the item to the Recycle Bin. Tools run only when clicked and can be cancelled.
- **Startup impact report:** The Startup Apps tab shows an estimated impact (High / Medium / Low / Unknown) from the startup program file size, a running marker, and enabled counts.
- **Tray quick actions:** The tray popover now has **Free RAM**, **Empty Temp**, **Task Manager** and **Updates** buttons. Free RAM and Empty Temp run in the background and show a tray notification.
- **Process tree view:** New **Tree** button shows parent and child processes as an indented tree.
- **Network per-process view:** The Network page lists the top apps by open TCP/UDP connections.
- **Alert history and quiet hours:** Alerts are saved to `alerts_history.log` and the last 5 show in Settings > Monitoring. Quiet hours stop tray balloons at night.
- **Export / Import All Settings:** One JSON file holds config, custom profiles and custom themes (Settings > Advanced).
- **Update channel:** Choose **Stable** or **Beta**, or **Skip** a version from the update prompt.

### Changed
- Background work (update check, download, analyzer tools, tray quick actions) runs at below-normal thread priority.
- Automated test suite extended to 118 checks.

## [1.2.0] - 2026-12-27

### Added
- **Background auto-updater:** When a new release is found (on startup or from **Check for Updates**), ByteOn downloads the installer in the background and shows progress in the status bar. When the file is ready, ByteOn sends a tray notification and asks if you want to install now.
- **Install ready:** The downloaded installer stays in `%LOCALAPPDATA%\ByteOn\updates`. If you choose Later, click **Check for Updates** again to install it. No GitHub page is opened.
- **Safe downloads:** Files are written to a `.part` file and verified against the release size before use. A download stops cleanly when ByteOn exits.

### Changed
- The update prompt no longer blocks the UI while downloading. Update check, download and cancel run on one background thread.
- Settings label changed to **Automatic Updates**. Automated test suite extended to 113 checks.

## [1.1.0] - 2026-12-27

### Added
- **Disk Analyzer (TreeSize-style storage analyzer):** New Dashboard page with an expandable size-sorted tree view, per-row size, percent of parent, item count and usage bar, plus a storage-consumed summary card for the scanned drive.
- **Row actions:** **Explorer** selects the item in File Explorer; **Delete** asks for confirmation, moves the item to the Recycle Bin and updates the tree totals.
- **Background scan control:** Scans start only on user request, run on a single background thread with live progress, support **Cancel Scan**, and **Clear Results** frees the tree from memory.

### Changed
- Version bumped to 1.1.0. Automated test suite extended to 110 checks.
- CMake now supports MinGW-w64 builds in addition to MSVC.

## [1.0.0] - 2026-12-10

### Added
- **Modern C++20 + Direct2D Architecture:** Complete modernization away from legacy MFC, `.NET`, and kernel drivers (`WinRing0.sys`) to pure documented Windows user-mode APIs.
- **ByteOn Brand Identity & Assets:** Custom geometric monogram vector icon (`branding/`), multi-resolution `ByteOn.ico` (`16`–`256` px), light/dark/monochrome variants, and banner assets.
- **Windows Taskbar Monitor (Primary Experience):**
  - 7 independent modules (`CPU`, `RAM`, `GPU`, `Network`, `Battery`, `Storage`, `Power`), 11 layouts (`Minimal` through `Custom`), TrafficMonitor-style `SeamlessBlend`, `FrostedPill`, `SolidCard`, and `AccentBar` surface blending, 4 color/front ink modes (`MetricColored`, `ThemeForeground`, `AdaptiveTaskbar`, `ThresholdHeatmap`), and 7 graph variations (`None`, `SparklineArea`, `SparklineLine`, `MiniBars`, `InlineMeter`, `BackdropGraph`, `BackdropBars`).
  - Live Dark/Light Windows 11 taskbar preview, quick font size/bold controls, per-module click/double-click/middle-click actions, `DockedOverlay` (Windows 11) and `EmbeddedChild` (Windows 10) modes, plus `TaskbarCreated` Explorer recovery.
- **Collapsible Processes-First Dashboard Navigation:**
  - `Processes` promoted to the top primary tab (`Processes`, `Overview`, `Power`, hardware tabs, customization tabs) with persistent `«` / `»` collapsible icon rail (`sidebarCollapsed`) and hover tooltips.
- **Task Manager & Process Control (`Processes` page):**
  - Live enumeration via Toolhelp32 + `GetProcessTimes` + `GetProcessMemoryInfo` + `GetProcessIoCounters` showing CPU %, Working Set / Private memory, Disk I/O B/s, thread count, executable path inspection, usage sorting (`CPU %`, `Memory`, `Disk I/O`, `Name`, `PID`), active/>100 MB filtering, and safe **End Task** termination (blocking PID `0`, `4`, and self PID).
  - **App Grouping & One-Click Group Kill (`End All`):** Groups multi-process apps under their root parent process with summed resource usage, expandable `▸` worker rows, and parent-first `TerminateProcessGroup`.
  - **Instant Search (`Ctrl+F`) & Real App Icons:** Real-time search box filtering by app name, executable name, full path, or PID, paired with a bounded 16×16 Windows shell icon cache (`ProcessIconCache`).
- **Low-End Device & Eco Mode Optimizations:**
  - `lowEndMode` option (in Settings -> General, Settings -> Monitoring, and Battery Saving profile) that sets >=2000 ms polling, pauses background process enumeration when the `Processes` tab is closed, disables Bezier graph smoothing/gradient brushes, removes 16ms hover timers, throttles hover repaints (`45ms`), caps per-frame icon extractions, and runs worker sampling at `THREAD_PRIORITY_BELOW_NORMAL`.
- **Power Consumption Telemetry (`Power` page & Tooltips/Overview):**
  - Real-time CPU RAPL energy meter monitoring via Windows PDH `\Energy Meter(*)\Power` (Package, Cores/IA, iGPU/Uncore, DRAM).
  - Multi-path GPU power telemetry probing user-mode NVIDIA NVML (`nvmlDeviceGetPowerUsage`, `nvmlDeviceGetFieldValues`), NVIDIA NVAPI (`ClientPowerTopologyGetStatus`), and Intel iGPU RAPL `PP1` fallback (with clean `N/A` + TDP limit notice when hardware lacks a board power shunt).
  - Priority total system power aggregator (`Battery Discharge -> ACPI Power Meter -> Measured Rail Sum`), cumulative session energy (`Wh`), and multi-series power history graph.
  - PDH `\Thermal Zone Information(*)\Temperature` fallback for CPU thermal readouts.
- **Customization Engine:** 27 built-in themes (Light, Dark, Colorful, Special) + live HEX/RGB Custom Theme Editor, 8 coordinated visual presets, 7 switchable profiles with JSON import/export, DirectWrite per-module font customization, 10 hover effects, and customizable rounded Direct2D hover tooltips.
- **Laptop Battery Engine & Persistent History:** Real SMBIOS/IOCTL capacity, wear (`100 - Health`), cycle count, AC/battery session tracking, and local `battery_history.json` logging.
- **Floating Monitor, System Tray & Startup Options:** Independent always-on-top floating widget, adaptive system tray icon, **Start with Windows** (`HKCU\...\Run` via `StartupManager`), and **Start Minimized** (`--minimized`).
- **Dropdown Interaction Fix & Staged Settings Workflow:**
  - Fixed popup dropdowns bleeding clicks through to underlying buttons/sliders/toggles (`UiToolkit::HandleActiveDropdownInput` runs before page controls and added mousewheel scrolling for long font/theme dropdowns).
  - Added staged configuration editing with a sticky **Apply / Discard / Restore Defaults** bottom bar in `DashboardWindow` whenever pending changes exist.
- **Extended Task Manager, Power Telemetry & Windows Utilities:**
  - Added **Process Priority** cycling, **Pause / Resume** (`NtSuspendProcess` / `NtResumeProcess`), and live per-app **Net** TCP/UDP socket counts (`GetExtendedTcpTable` / `GetExtendedUdpTable`) to `Processes`.
  - Added **Startup Apps** (`StartupAppsManager` for `HKCU`/`HKLM` `Run` & StartupApproved) and **Windows Services** (`ServiceMonitor` via `SCManager`) sub-tabs inside `Processes`.
  - Added sustained **Threshold Resource Alerts** (CPU %, RAM %, Temp °C, Battery Low % with 60s cooldown tray balloon notifications), **Multi-Monitor Taskbar Placement** (`Shell_SecondaryTrayWnd` target display selector), **Click-Through Gaming HUD** (`WS_EX_TRANSPARENT`), **Telemetry Benchmark Recorder** (`CSV` / `JSON` export on `Power`), **Quick Summary Tray Popover** (`TrayPopoverWindow`), and toggleable **Global Hotkeys** (`Ctrl+Alt+B/M/F/O`).
- **Universal PC Optimization Engine:**
  - Bounded `TypographyEngine` layout & measurement caches, stack-allocated `RingBuffer::CopyRecent` taskbar graph sampling, deterministic `ComputeRenderSignature` dirty-frame skipping, `SetWinEventHook` fullscreen detection, and `ERROR_ACCESS_DENIED` PID caching in `ProcessMonitor`.
- **Distribution & Installer:** Standalone portable package (`ByteOn-1.0.0-win64-portable.zip`), custom LZMS Win32 per-user installer (`ByteOn-1.0.0-win64-setup.exe`), clean uninstaller (`ByteOnUninstall.exe`), automated test suite (`ByteOnTests.exe`, 102 checks), and GitHub Actions CI/CD workflow.
