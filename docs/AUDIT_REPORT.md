# ByteOn – System Monitor: Phase 1 Repository & Architecture Audit

**Foundation Audited:** `https://github.com/zhongyang219/TrafficMonitor` (cloned to `reference/TrafficMonitor/`)  
**Pre-Existing Workspace Artifacts Archived:** `reference/legacy_release/`  
**Audit Host:** Windows 11 Pro 64-bit (`10.0.26300`, Build 26300), Visual Studio 2022 Community (`MSVC 14.44.35207`, Windows SDK `10.0.26100.0`)

---

## 1. Original Project Build Attempt & Toolchain Findings

Both upstream solution configurations were tested with VS 2022 `MSBuild.exe`:

| Target | Command | Result | Observed Root Cause |
|---|---|---|---|
| `Release (lite)\|x64` | `MSBuild TrafficMonitor.sln /p:Configuration="Release (lite)" /p:Platform=x64` | Failed (`MSB8041`) | VS 2022 Community on this workstation has ATL (`atls.lib`) installed without the optional **C++ MFC for latest v143 build tools** component required by `<Keyword>MFCProj</Keyword>` / `<UseOfMfc>Dynamic</UseOfMfc>`. |
| `Release\|x64` | `MSBuild TrafficMonitor.sln /p:Configuration="Release" /p:Platform=x64` | Failed (`MSB8041` + `MSB3644`) | Same MFC dependency plus `OpenHardwareMonitorApi.vcxproj` requires `.NETFramework,Version=v4.7.2` Targeting Pack (C++/CLI mixed-mode wrapper around `LibreHardwareMonitorLib.dll`). |
| Pre-built Release Binary | `dumpbin /dependents reference/legacy_release/TrafficMonitor.exe` | Inspected | Confirmed runtime dependency on `mfc140u.dll`, `OpenHardwareMonitorApi.dll`, `LibreHardwareMonitorLib.dll`, `gdiplus.dll`, `d2d1.dll`, `d3d10_1.dll`, and `TrafficMonitor.sys`. |

**Architectural Conclusion:** Coupling a lightweight desktop utility to legacy **MFC**, **C++/CLI (.NET Framework 4.7.2)**, and a **2007 kernel-mode driver** makes builds fragile, inflates runtime surface area, and triggers security warnings. ByteOn replaces this stack with pure **C++20 + Win32 + Direct2D + DirectWrite + DXGI + Windows SDK** (zero MFC, zero .NET CLR, zero kernel drivers).

---

## 2. Original Source & Dependency Audit

### 2.1 Programming Languages & UI Framework
- **Core (`TrafficMonitor.vcxproj`)**: C++ with **MFC (`CDialog`, `CDialogEx`, `CFont`, `CDC`, `CToolTipCtrl`)** and a complex dual/triple rendering bridge (`CDrawCommon` GDI, `GDI+`, `D2D1` via `D3D10_1`, and `DComposition`) added incrementally over time.
- **Hardware Bridge (`OpenHardwareMonitorApi.vcxproj`)**: C++/CLI managed/unmanaged bridge calling `LibreHardwareMonitorLib.dll` (.NET assembly).
- **Plugins (`PluginInterface.h`)**: Native C++ `ITMPlugin` / `IPluginItem` DLLs using raw `HDC` custom draw.

### 2.2 Taskbar Integration (`TaskBarDlg.cpp`, `Win11TaskbarDlg.cpp`, `ClassicalTaskbarDlg.cpp`)
- **Windows 10 / Classical (`CClassicalTaskbarDlg`)**: Finds `Shell_TrayWnd` -> `ReBarWindow32` -> `MSTaskSwWClass`/`MSTaskListWClass`, resizes the task list window (`::MoveWindow(m_hMin, ...)`), and attaches `CTaskBarDlg` as a child window (`GetParentHwnd() = m_hBar`).
- **Windows 11 (`CWin11TaskbarDlg`)**: Locates `Shell_TrayWnd`, `TrayNotifyWnd`, and `Start`, computes available space next to `TrayNotifyWnd` or `Start`, and parents `CTaskBarDlg` to `Shell_TrayWnd`.
- **Rendering**: Uses `UpdateLayeredWindowIndirect` / `D2D1` / `DComposition` fallback, logging `CTaskBarDlgDrawCommonSupport::RecreateAll` notices repeatedly in `reference/legacy_release/error.log` (observed 27 KB of recreate/connection-recovery notices).
- **Limitations**:
  - Limited visual customization (basic foreground/background colors, single font, horizontal/vertical toggle, simple bar/graph).
  - No rich per-module hover effects, no custom styled modern tooltips, no theme engine, no profile presets, and no live visual layout preview.

### 2.3 Hardware & Network Monitoring
- **Network (`AdapterCommon.cpp`)**: Uses legacy `GetAdaptersInfo` and 32-bit `MIB_IFTABLE` (`dwInOctets` / `dwOutOctets`), which wraps every 4 GB of traffic, and indexes `pIfTable->table[index]` without guarding `index == -1` in `GetIfTableInfo` (`AdapterCommon.cpp:85-93`).
- **PDH Queries (`PdhHardwareQuery/`)**: Good user-mode foundation for CPU (`\Processor Information`), GPU (`\GPU Engine(*)\Utilization Percentage`), and Disk (`\PhysicalDisk`) using documented `pdh.dll` counters.
- **Battery**: **Absent** — TrafficMonitor provides no battery health, wear, cycle count, discharge rate, or time-on-battery history engine.
- **Storage**: Only basic usage percentage via PDH; no per-drive capacity/read/write breakdown in a modern dashboard.

### 2.4 Driver & Security Audit (`TrafficMonitor.sys`)
Inspected `reference/legacy_release/TrafficMonitor.sys` via PowerShell `VersionInfo` and `Get-AuthenticodeSignature`:
- **OriginalFilename**: `WinRing0.sys`
- **ProductName / CompanyName**: `WinRing0` / `OpenLibSys.org`
- **FileVersion**: `1.2.0.5`
- **Authenticode Signer**: `CN=Noriyuki MIYAZAKI, E=hiyohiyo@crystalmark.info` (issued by GlobalSign, **NotBefore: 2007-09-24, NotAfter: 2008-09-24** — expired 18 years ago).
- **Risk Assessment**: `WinRing0.sys` exposes arbitrary physical memory, I/O port, and MSR read/write primitives to user-mode callers (documented publicly as **CVE-2020-14979** and widely flagged by Windows Defender / EDR / anti-cheat engines as a vulnerable driver / LOLDriver). Requiring administrator elevation (`Standard` version) just to load an unmaintained 2007 Ring-0 driver is an unacceptable security and UX trade-off.
- **ByteOn Decision**: **100% remove `TrafficMonitor.sys` (`WinRing0.sys`), `OpenHardwareMonitorApi.dll`, and `LibreHardwareMonitorLib.dll`.** Replace all monitoring with documented Windows user-mode APIs (`GetSystemTimes`, `NtQuerySystemInformation`, `CallNtPowerInformation`, `GlobalMemoryStatusEx`, `DXGI`, `PDH`, optional dynamic user-mode `nvml.dll`, `GetIfTable2`, `SetupAPI` + `IOCTL_BATTERY_*`, `IOCTL_STORAGE_QUERY_PROPERTY`, and documented `root\WMI` thermal zones where exposed). Never fabricate unavailable sensors.

### 2.5 Configuration, Floating Window, & Tray
- **Configuration**: Flat `config.ini` + binary `history_traffic.dat` + legacy `.bmp`/`.png` skin folders (`skins/`). Hard to share complete visual/layout setups as portable profiles or custom themes.
- **Floating Window**: Fixed-skin dialog (`CTrafficMonitorDlg`) using bitmap skin backgrounds with rigid coordinate maps (`skin.ini`/`skin.xml`).
- **System Tray**: Basic `NOTIFYICONDATA` icon and dense nested Win32 text menu.

---

## 3. Preservation vs. Replacement Matrix

| Capability | Original TrafficMonitor | ByteOn Modernization Strategy |
|---|---|---|
| Core Purpose | Lightweight taskbar & floating system monitor | **Preserved & Elevated** as primary Windows 10/11 experience |
| Taskbar Integration | `Shell_TrayWnd` / `TrayNotifyWnd` detection, Explorer restart recovery | **Preserved & Modernized** with dual `DockedOverlay` + `EmbeddedChild` modes, fullscreen auto-hide, per-module hit-testing, 11 layouts, live preview |
| Floating Window | Bitmap-skin `CDialog` | **Replaced** with themeable, resizable, D2D layered `FloatingMonitorWindow` (sync or independent styling) |
| Network Engine | `GetAdaptersInfo` + 32-bit `MIB_IFTABLE` | **Replaced** with 64-bit `GetIfTable2` + `GetAdaptersAddresses` + JSON traffic history |
| CPU / RAM / Disk | PDH + `GetSystemTimes` + `GlobalMemoryStatusEx` | **Preserved & Expanded** with per-core stats, frequencies, pagefile, drive capacities, read/write throughput |
| GPU Monitoring | PDH GPU Engine + OHM | **Modernized** with multi-GPU DXGI + per-LUID PDH + optional user-mode `nvml.dll` |
| Battery Monitoring | None | **New** SetupAPI + `IOCTL_BATTERY_*` engine, health/wear formulas, desktop auto-hide, persistent history |
| Kernel Driver | `WinRing0.sys` (`TrafficMonitor.sys`) + `.NET 4.7.2` | **Removed Completely** (zero kernel drivers, zero `.NET`, `asInvoker` non-admin UAC) |
| Themes & Typography | Basic skin bitmaps + single `LOGFONT` | **New** 27 built-in themes + custom HEX/RGB editor + DirectWrite per-module typography + 10 hover effects + custom tooltips |
| Dashboard & Settings | Modal MFC property sheets | **New** Windows 11-inspired 12-page Direct2D Dashboard + instant zero-restart settings |
| Licensing | Anti-996 License v1.0 (`zhongyang219`) | **Respected & Preserved** in `LICENSE` and `THIRD_PARTY_NOTICES.md` |
