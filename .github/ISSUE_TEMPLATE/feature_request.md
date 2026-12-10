---
name: Feature Request
about: Suggest a new hardware metric, theme, taskbar layout, or capability for ByteOn
title: "[Feature]: "
labels: enhancement
---

### Summary
Briefly describe the feature or improvement you would like to see in ByteOn.

### Motivation / Use Case
Why would this be useful for everyday Windows taskbar or hardware monitoring?

### User-Mode Telemetry Constraints
ByteOn maintains a **zero kernel driver** architecture using documented Windows user-mode APIs (PDH, DXGI, NVML, IP Helper, SetupAPI, Win32). If your request adds a new sensor, note any known user-mode Windows API or vendor library that exposes it cleanly.

### Additional Context
Add sketches, layout ideas, or links if helpful.
