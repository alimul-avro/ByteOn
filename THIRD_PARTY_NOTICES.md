# Third-Party Notices & Attributions

ByteOn – System Monitor uses pure Windows system APIs at runtime and avoids bundling
vulnerable kernel drivers or managed runtimes. Upstream inspiration and legacy
reference attributions are listed below.

---

## 1. TrafficMonitor (Upstream Foundation & Reference)
- **Repository:** https://github.com/zhongyang219/TrafficMonitor
- **Copyright:** Copyright (c) 2019 zhongyang219
- **License:** "Anti 996" License Version 1.0 (Draft)

Per Section 1 of the upstream license, the full notice is preserved verbatim below:

> Copyright (c) <2019> <copyright zhongyang219>
>
> "Anti 996" License Version 1.0 (Draft)
>
> Permission is hereby granted to any individual or legal entity
> obtaining a copy of this licensed work (including the source code,
> documentation and/or related items, hereinafter collectively referred
> to as the "licensed work"), free of charge, to deal with the licensed
> work for any purpose, including without limitation, the rights to use,
> reproduce, modify, prepare derivative works of, distribute, publish
> and sublicense the licensed work, subject to the following conditions:
>
> 1. The individual or the legal entity must conspicuously display,
> without modification, this License and the notice on each redistributed
> or derivative copy of the Licensed Work.
>
> 2. The individual or the legal entity must strictly comply with all
> applicable laws, regulations, rules and standards of the jurisdiction
> relating to labor and employment where the individual is physically
> located or where the individual was born or naturalized; or where the
> legal entity is registered or is operating (whichever is stricter). In
> case that the jurisdiction has no such laws, regulations, rules and
> standards or its laws, regulations, rules and standards are
> unenforceable, the individual or the legal entity are required to
> comply with Core International Labor Standards.
>
> 3. The individual or the legal entity shall not induce, suggest or force
> its employee(s), whether full-time or part-time, or its independent
> contractor(s), in any methods, to agree in oral or written form, to
> directly or indirectly restrict, weaken or relinquish his or her
> rights or remedies under such laws, regulations, rules and standards
> relating to labor and employment as mentioned above, no matter whether
> such written or oral agreements are enforceable under the laws of the
> said jurisdiction, nor shall such individual or the legal entity
> limit, in any methods, the rights of its employee(s) or independent
> contractor(s) from reporting or complaining to the copyright holder or
> relevant authorities monitoring the compliance of the license about
> its violation(s) of the said license.
>
> THE LICENSED WORK IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
> EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
> MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
> IN NO EVENT SHALL THE COPYRIGHT HOLDER BE LIABLE FOR ANY CLAIM,
> DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
> OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE LICENSED WORK
> OR THE USE OR OTHER DEALINGS IN THE LICENSED WORK.

---

## 2. Removed Legacy Dependencies (Not Redistributed by ByteOn)
During the Phase 1 security audit, the following legacy components present in the
archived `reference/legacy_release/` directory were **removed** and are **not**
compiled, linked, or redistributed by ByteOn:
- `TrafficMonitor.sys` (`WinRing0.sys` v1.2.0.5, OpenLibSys.org — expired 2007–2008 signature, CVE-2020-14979).
- `OpenHardwareMonitorApi.dll` & `LibreHardwareMonitorLib.dll` (.NET Framework 4.7.2 C++/CLI bridge).

## 3. Windows Platform & Optional Driver Libraries
- **Windows SDK / Win32 / Direct2D / DirectWrite / DXGI / PDH / IP Helper / SetupAPI / Cabinet Compression API**: Standard Microsoft Windows OS components dynamically linked from `%SystemRoot%\System32`.
- **NVIDIA Management Library (`nvml.dll`)**: Optional dynamic runtime lookup (`LoadLibraryW`) on systems with NVIDIA drivers installed; not bundled or redistributed.
- **Typography**: Enumerates fonts already installed on the user's Windows system via DirectWrite; no copyrighted or unlicensed font files are bundled.
