# Security Policy

## Architecture & Trust Boundary

ByteOn is engineered specifically to eliminate high-privilege hardware drivers:

- **No kernel drivers:** ByteOn does not install, unpack, or load any `.sys` kernel driver (completely replacing legacy `WinRing0.sys` / `TrafficMonitor.sys` dependencies).
- **No elevated service:** Both monitoring and per-user installation run strictly at standard user privileges (`asInvoker`).
- **Safe process control:** The built-in Task Manager (`ProcessMonitor::TerminateProcessByPid`) explicitly blocks termination of kernel/system PIDs (`0` and `4`) as well as ByteOn's own process ID, and relies strictly on standard OS user permissions (`OpenProcess(PROCESS_TERMINATE)`).
- **No telemetry exfiltration:** ByteOn reads hardware metrics locally and does not send usage data. ByteOn goes online only after the person turns on **Internet Access**, and then contacts only GitHub to find and download new versions. An update is installed only when its `SHA256SUMS.txt` carries a valid ECDSA P-256 signature of the project's own key.

See [docs/SECURITY_AND_PERFORMANCE_AUDIT.md](docs/SECURITY_AND_PERFORMANCE_AUDIT.md) for the full dependency and API audit.

## Supported Versions

| Version | Supported | Notes |
| --- | --- | --- |
| `1.6.x` (Win10/Win11 x64) | Yes | Active maintenance |

## Reporting a Vulnerability

Please **do not** open a public GitHub issue for security vulnerabilities (such as installer privilege escalation, DLL search-order hijacking, or arbitrary file write bugs).

Instead, report vulnerabilities privately via **GitHub Security Advisories** (**Security -> Advisories -> Report a vulnerability**) on the repository, including:
- Affected component (`ByteOn.exe`, `ByteOnSetup.exe`, `ByteOnUninstall.exe`, `ProcessMonitor`, etc.)
- ByteOn version and Windows build
- Clear reproduction steps or proof of concept

Reports will be acknowledged and investigated promptly before coordinated disclosure.
