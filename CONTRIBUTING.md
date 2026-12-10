# Contributing to ByteOn – System Monitor

Thank you for helping improve **ByteOn – System Monitor**!

## Core Engineering Principles

1. **Zero Kernel Drivers & Zero Heavy Runtimes:** ByteOn relies exclusively on documented Windows user-mode APIs (Direct2D, DirectWrite, PDH, DXGI, optional user-mode `nvml.dll`, IP Helper, SetupAPI, Toolhelp32/PSAPI). Do not introduce `WinRing0`, custom kernel drivers, `.NET`, or Chromium/Electron runtimes.
2. **Real Hardware Data Only:** Never fabricate missing sensor readings. Return `std::nullopt` and display `N/A` or hide unsupported controls cleanly (for example, GPUs without power sensors or desktops without batteries).
3. **Lightweight Performance:** Avoid duplicate polling across modules, keep Direct2D rendering lightweight without continuous blur loops, and treat thread/handle cleanup carefully (`SafeHandle`, RAII).
4. **Preserve Attribution & Licensing:** Keep the upstream [TrafficMonitor](https://github.com/zhongyang219/TrafficMonitor) Anti-996 License v1.0 notice intact in `LICENSE` and `THIRD_PARTY_NOTICES.md`.

## Local Development Setup

### Prerequisites
- Windows 10 or Windows 11 (x64)
- Visual Studio 2022 (MSVC v143 C++20 desktop workload) + Windows 10/11 SDK
- CMake 3.22+ and Ninja (bundled with Visual Studio 2022 C++ CMake tools)

### Build & Test
```bat
scripts\build.cmd
build\ByteOnTests.exe
```

To inspect visual Direct2D rendering offline:
```bat
build\ByteOnTests.exe --render-qa docs\screenshots
```

To generate release packages (`dist/`):
```powershell
powershell -ExecutionPolicy Bypass -File scripts\package_release.ps1
```

## Pull Request Workflow

1. Fork the repository and create a feature branch from `master`.
2. Keep changes focused and add unit tests in `tests/TestMain.cpp` for new parsing, sorting, aggregation, or persistence logic.
3. Ensure `scripts\build.cmd` builds with `/W4 /permissive-` and `build\ByteOnTests.exe` passes 100%.
4. Open a Pull Request using `.github/PULL_REQUEST_TEMPLATE.md`.
