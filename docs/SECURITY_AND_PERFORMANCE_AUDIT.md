# ByteOn – System Monitor: Security & Performance Audit

**Product Version:** `1.0.0.0` (x64 Native Win32 + Direct2D)  
**Audit Host:** Windows 11 Pro 64-bit (`10.0.26300`, Build 26300), Intel Core i3-10100 (4C/8T), 15.8 GB RAM, NVIDIA GeForce GTX 1050 Ti + Intel UHD Graphics 630

---

## 1. Security & Driver Dependency Audit

### 1.1 Elimination of Legacy Kernel Driver & Managed Runtime
Upstream TrafficMonitor (Standard edition) ships with:
- `TrafficMonitor.sys` (`WinRing0.sys` v1.2.0.5, OpenLibSys.org, Authenticode certificate expired 2008-09-24, public vulnerability **CVE-2020-14979** permitting arbitrary physical memory / I/O / MSR access from user mode)
- `OpenHardwareMonitorApi.dll` (C++/CLI mixed-mode assembly) + `LibreHardwareMonitorLib.dll` (.NET Framework 4.7.2)
- `mfc140u.dll` + `gdiplus.dll`

**ByteOn eliminates 100% of these dependencies.** ByteOn ships **zero kernel-mode drivers**, **zero Windows services**, **zero `.NET` CLR assemblies**, and runs strictly at **`asInvoker`** standard user privilege level (`resources/ByteOn.manifest`).

### 1.2 Verified Import Table (`dumpbin /dependents ByteOn.exe`)
Every dynamic library linked by `ByteOn.exe` is a standard Microsoft Windows OS system component or MSVC C++20 CRT library:

- **Graphics & UI:** `d2d1.dll`, `DWrite.dll`, `dxgi.dll`, `dwmapi.dll`, `COMDLG32.dll`, `SHELL32.dll`, `USER32.dll`, `GDI32.dll`
- **Hardware & Telemetry:** `pdh.dll`, `IPHLPAPI.DLL`, `WS2_32.dll`, `SETUPAPI.dll`, `POWRPROF.dll`
- **COM / Core OS / CRT:** `ole32.dll`, `OLEAUT32.dll`, `KERNEL32.dll`, `ADVAPI32.dll`, `MSVCP140.dll`, `VCRUNTIME140.dll`, `VCRUNTIME140_1.dll`, `api-ms-win-crt-*.dll`

Optional runtime lookup (never bundled):
- `nvml.dll`: Dynamically probed via `LoadLibraryW` only when present from the user's installed NVIDIA graphics driver for GPU temperature and clock sensors.
- `root\WMI` (`MSAcpi_ThermalZoneTemperature`): Read-only WMI query for ACPI thermal zones when exposed by OEM firmware.

### 1.3 Data Honesty & Anti-Tamper Posture
- No unavailable hardware metrics are ever fabricated (e.g., OEMs without ACPI thermal zones show `N/A`, desktop PCs without batteries show `No Battery Detected` and hide the taskbar battery module).
- No executable packers, UPX, obfuscation, or anti-analysis techniques are used.

### 1.4 Local Antivirus Verification
Scanned locally on the build host using Microsoft Defender (`MpCmdRun.exe -Scan -ScanType 3`):
- **`ByteOn.exe`:** `found no threats` (exit code `0`).
- **`ByteOn-1.0.0-win64-setup.exe`:** `found no threats` (exit code `0`).
- **`ByteOnUninstall.exe`:** `found no threats` (exit code `0`).
- *(Scope note: Only local Microsoft Defender verification was performed on this host; no external multi-vendor cloud scan claims are made.)*

---

## 2. Resource Consumption & Performance Benchmark

Measured on `ByteOn.exe` running continuously with active Taskbar Monitor (`DockedOverlay`), Floating Desktop Monitor, Dashboard Overview (`ID2D1HwndRenderTarget`), System Tray icon, and 1000ms centralized `MonitoringEngine` polling:

| Metric | Measured Value (15.15s Window) |
|---|---|
| **Sustained CPU Utilization** | **0.219%** (across 8 logical processors) |
| **Average Working Set RAM** | **82.14 MB** |
| **Private Commit Memory** | **87.57 MB** |
| **OS Handle Count** | **665** |

### Architecture Efficiency Highlights
1. **Single Centralized Polling Thread:** `MonitoringEngine` samples all active subsystems once per interval into an immutable `SystemSnapshot`, eliminating duplicate polling across Taskbar, Floating Monitor, Tray, Tooltip, and Dashboard.
2. **Cached Static Identifiers:** CPU brand string, logical/physical topology, DXGI adapter names, and battery design capacities are queried once or infrequently rather than every second.
3. **Event-Driven Disk Persistence:** `BatteryHistoryStore` flushes only on real AC/charging state transitions; `NetworkMonitor` batches cumulative traffic writes every 60 seconds and on shutdown using atomic `MoveFileExW` swaps.
4. **Power-Aware:** Handles `WM_POWERBROADCAST` (`PBT_APMSUSPEND` / `PBT_APMRESUMEAUTOMATIC`) to pause polling during sleep and cleanly reinitialize PDH/network counters on resume.
