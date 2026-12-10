# Reproducible Build Instructions — ByteOn System Monitor

## Prerequisites (Windows 10 / 11 x64)
- **Visual Studio 2022** (Community, Professional, or Enterprise) with the **Desktop development with C++** workload:
  - MSVC v143 x64/x86 build tools (`14.44` or newer)
  - Windows 10/11 SDK (`10.0.22621.0` or `10.0.26100.0`)
  - CMake & Ninja tools (included with Visual Studio 2022)
- **Python 3.10+** with `Pillow` (only needed if regenerating `branding/` assets from `branding/generate_branding.py`).
- **No MFC libraries, no .NET Framework targeting packs, and no WDK/driver SDKs are required.**

---

## 1. (Optional) Regenerate Branding Assets
```powershell
py branding/generate_branding.py
```

## 2. Build Binaries (`ByteOn.exe`, `ByteOnTests.exe`, `ByteOnUninstall.exe`, `ByteOnPacker.exe`)
From the repository root:
```cmd
scripts\build.cmd clean
```
This initializes the VS 2022 x64 MSVC environment (`vcvars64.bat`), configures CMake with Ninja in `Release` mode, and compiles all binaries into `build\`.

## 3. Run Automated Unit & Hardware Integration Tests
```powershell
.\build\ByteOnTests.exe
```

## 4. Build Native Installer & Release Distribution (`dist\`)
```powershell
powershell -ExecutionPolicy Bypass -File scripts\package_release.ps1
```
This stages `dist\ByteOn-x64\`, packs the LZMS-compressed payload via `ByteOnPacker.exe`, compiles `ByteOnSetup.exe` -> `dist\ByteOn-1.0.0-win64-setup.exe`, packages `dist\ByteOn-1.0.0-win64-portable.zip`, and generates `dist\SHA256SUMS.txt`.

*(Optional Inno Setup build: compile `installer\ByteOn.iss` with Inno Setup 6 after staging `dist\ByteOn-x64\`.)*
