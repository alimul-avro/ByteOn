## Summary
Describe what this PR changes and why.

## Changes
- [ ] Core monitoring / Task Manager / Power telemetry
- [ ] Taskbar / Floating monitor / Dashboard UI
- [ ] Themes, typography, profiles, or installer
- [ ] Tests & documentation

## Checklist
- [ ] Compiles cleanly with MSVC C++20 (`/W4 /permissive-`) via `scripts/build.cmd`
- [ ] All tests pass in `build\ByteOnTests.exe` (zero failed assertions)
- [ ] Preserves zero kernel-mode driver / zero `.NET` / zero MFC architecture
- [ ] Never fabricates unavailable hardware sensor readings (`N/A` / `std::nullopt` when absent)
- [ ] Tested on Windows 10 and/or Windows 11 (note DPI / taskbar mode if UI changed)
