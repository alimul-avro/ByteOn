#include "ProcessMonitor.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <iphlpapi.h>
#include <psapi.h>
#include <tlhelp32.h>

#include <algorithm>
#include <cwchar>
#include <unordered_set>
#include <vector>

namespace byteon {

namespace {
uint64_t FtToU64(const FILETIME& ft) {
    return (static_cast<uint64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
}

std::wstring ToLowerCopy(std::wstring s) {
    for (auto& c : s) c = static_cast<wchar_t>(towlower(c));
    return s;
}
} // namespace

ProcessMonitor::ProcessMonitor() {
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    logicalCores_ = std::max<uint32_t>(1, si.dwNumberOfProcessors);

    LARGE_INTEGER fq{};
    QueryPerformanceFrequency(&fq);
    qpcFreq_ = fq.QuadPart > 0 ? fq.QuadPart : 1;

    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    lastQpc_ = now.QuadPart;
}

void ProcessMonitor::Reinit() {
    prev_.clear();
    accessDeniedPids_.clear();
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    lastQpc_ = now.QuadPart;
}

namespace {
void AccumulateTcpConnections(ULONG af, std::unordered_map<uint32_t, uint32_t>& outCounts) {
    ULONG size = 0;
    if (GetExtendedTcpTable(nullptr, &size, FALSE, af, TCP_TABLE_OWNER_PID_ALL, 0) != ERROR_INSUFFICIENT_BUFFER || size == 0) {
        return;
    }
    std::vector<BYTE> buf(size);
    if (GetExtendedTcpTable(buf.data(), &size, FALSE, af, TCP_TABLE_OWNER_PID_ALL, 0) != NO_ERROR) {
        return;
    }
    if (af == AF_INET) {
        auto* tbl = reinterpret_cast<const MIB_TCPTABLE_OWNER_PID*>(buf.data());
        for (DWORD i = 0; i < tbl->dwNumEntries; ++i) {
            if (tbl->table[i].dwOwningPid > 0) {
                ++outCounts[tbl->table[i].dwOwningPid];
            }
        }
    } else if (af == AF_INET6) {
        auto* tbl = reinterpret_cast<const MIB_TCP6TABLE_OWNER_PID*>(buf.data());
        for (DWORD i = 0; i < tbl->dwNumEntries; ++i) {
            if (tbl->table[i].dwOwningPid > 0) {
                ++outCounts[tbl->table[i].dwOwningPid];
            }
        }
    }
}

void AccumulateUdpEndpoints(ULONG af, std::unordered_map<uint32_t, uint32_t>& outCounts) {
    ULONG size = 0;
    if (GetExtendedUdpTable(nullptr, &size, FALSE, af, UDP_TABLE_OWNER_PID, 0) != ERROR_INSUFFICIENT_BUFFER || size == 0) {
        return;
    }
    std::vector<BYTE> buf(size);
    if (GetExtendedUdpTable(buf.data(), &size, FALSE, af, UDP_TABLE_OWNER_PID, 0) != NO_ERROR) {
        return;
    }
    if (af == AF_INET) {
        auto* tbl = reinterpret_cast<const MIB_UDPTABLE_OWNER_PID*>(buf.data());
        for (DWORD i = 0; i < tbl->dwNumEntries; ++i) {
            if (tbl->table[i].dwOwningPid > 0) {
                ++outCounts[tbl->table[i].dwOwningPid];
            }
        }
    } else if (af == AF_INET6) {
        auto* tbl = reinterpret_cast<const MIB_UDP6TABLE_OWNER_PID*>(buf.data());
        for (DWORD i = 0; i < tbl->dwNumEntries; ++i) {
            if (tbl->table[i].dwOwningPid > 0) {
                ++outCounts[tbl->table[i].dwOwningPid];
            }
        }
    }
}
} // namespace

void ProcessMonitor::Sample(ProcessSnapshot& out) {
    out.processes.clear();
    out.totalProcesses = 0;
    out.totalThreads = 0;

    std::unordered_map<uint32_t, uint32_t> socketCounts;
    socketCounts.reserve(128);
    AccumulateTcpConnections(AF_INET, socketCounts);
    AccumulateTcpConnections(AF_INET6, socketCounts);
    AccumulateUdpEndpoints(AF_INET, socketCounts);
    AccumulateUdpEndpoints(AF_INET6, socketCounts);

    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    double dt = static_cast<double>(now.QuadPart - lastQpc_) / static_cast<double>(qpcFreq_);
    lastQpc_ = now.QuadPart;
    if (dt < 0.05) dt = 1.0;

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return;

    const size_t reserveCount = prev_.empty() ? 160 : prev_.size() + 32;
    out.processes.reserve(reserveCount);
    std::unordered_set<uint32_t> alivePids;
    alivePids.reserve(reserveCount);
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            const uint32_t pid = pe.th32ProcessID;
            ++out.totalProcesses;
            out.totalThreads += pe.cntThreads;
            if (pid == 0) continue; // System Idle Process

            alivePids.insert(pid);
            ProcessEntry entry;
            entry.pid = pid;
            entry.parentPid = pe.th32ParentProcessID;
            entry.name = pe.szExeFile;
            entry.threadCount = pe.cntThreads;
            if (auto sit = socketCounts.find(pid); sit != socketCounts.end()) {
                entry.netConnections = sit->second;
            }

            if (accessDeniedPids_.find(pid) == accessDeniedPids_.end()) {
                auto& prevEntry = prev_[pid];
                HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
                if (hp) {
                    if (prevEntry.cachedPath.empty()) {
                        wchar_t pathBuf[MAX_PATH * 2]{};
                        DWORD pLen = static_cast<DWORD>(std::size(pathBuf));
                        if (QueryFullProcessImageNameW(hp, 0, pathBuf, &pLen)) {
                            prevEntry.cachedPath.assign(pathBuf, pLen);
                        }
                    }
                    entry.exePath = prevEntry.cachedPath;

                    PROCESS_MEMORY_COUNTERS_EX pmc{};
                    pmc.cb = sizeof(pmc);
                    if (GetProcessMemoryInfo(hp, reinterpret_cast<PPROCESS_MEMORY_COUNTERS>(&pmc), sizeof(pmc))) {
                        entry.workingSetBytes = pmc.WorkingSetSize;
                        entry.privateBytes = pmc.PrivateUsage;
                    }

                    FILETIME ftCreate{}, ftExit{}, ftKernel{}, ftUser{};
                    if (GetProcessTimes(hp, &ftCreate, &ftExit, &ftKernel, &ftUser)) {
                        const uint64_t totalTime = FtToU64(ftKernel) + FtToU64(ftUser);
                        if (prevEntry.procTime100ns > 0 && totalTime >= prevEntry.procTime100ns) {
                            double secCpu = static_cast<double>(totalTime - prevEntry.procTime100ns) / 10000000.0;
                            entry.cpuPct = std::clamp((secCpu / (dt * static_cast<double>(logicalCores_))) * 100.0, 0.0, 100.0);
                        }
                        prevEntry.procTime100ns = totalTime;
                    }

                    IO_COUNTERS ioc{};
                    if (GetProcessIoCounters(hp, &ioc)) {
                        if (prevEntry.ioReadBytes > 0 && ioc.ReadTransferCount >= prevEntry.ioReadBytes) {
                            entry.ioReadBytesPerSec = static_cast<double>(ioc.ReadTransferCount - prevEntry.ioReadBytes) / dt;
                        }
                        if (prevEntry.ioWriteBytes > 0 && ioc.WriteTransferCount >= prevEntry.ioWriteBytes) {
                            entry.ioWriteBytesPerSec = static_cast<double>(ioc.WriteTransferCount - prevEntry.ioWriteBytes) / dt;
                        }
                        prevEntry.ioReadBytes = ioc.ReadTransferCount;
                        prevEntry.ioWriteBytes = ioc.WriteTransferCount;
                    }
                    CloseHandle(hp);
                } else if (GetLastError() == ERROR_ACCESS_DENIED) {
                    accessDeniedPids_.insert(pid);
                }
            }

            out.processes.push_back(std::move(entry));
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);

    for (auto it = prev_.begin(); it != prev_.end();) {
        if (alivePids.find(it->first) == alivePids.end()) {
            it = prev_.erase(it);
        } else {
            ++it;
        }
    }
    for (auto it = accessDeniedPids_.begin(); it != accessDeniedPids_.end();) {
        if (alivePids.find(*it) == alivePids.end()) {
            it = accessDeniedPids_.erase(it);
        } else {
            ++it;
        }
    }
}

std::wstring ProcessMonitor::FriendlyAppName(const std::wstring& exeName) {
    if (exeName.size() > 4) {
        std::wstring tail = ToLowerCopy(exeName.substr(exeName.size() - 4));
        if (tail == L".exe") {
            return exeName.substr(0, exeName.size() - 4);
        }
    }
    return exeName;
}

bool ProcessMonitor::MatchesSearch(const ProcessEntry& entry, const std::wstring& query) {
    // Trim whitespace
    size_t start = 0;
    while (start < query.size() && query[start] == L' ') ++start;
    size_t end = query.size();
    while (end > start && query[end - 1] == L' ') --end;
    if (start >= end) return true;

    const std::wstring q = ToLowerCopy(query.substr(start, end - start));
    if (ToLowerCopy(entry.name).find(q) != std::wstring::npos) return true;
    if (ToLowerCopy(FriendlyAppName(entry.name)).find(q) != std::wstring::npos) return true;
    if (!entry.exePath.empty() && ToLowerCopy(entry.exePath).find(q) != std::wstring::npos) return true;
    if (std::to_wstring(entry.pid).find(q) != std::wstring::npos) return true;
    return false;
}

std::vector<ProcessGroup> ProcessMonitor::GroupProcesses(
    const std::vector<ProcessEntry>& list, ProcessSortBy by, bool descending) {
    std::unordered_map<std::wstring, size_t> keyToIdx;
    std::vector<ProcessGroup> groups;
    groups.reserve(list.size() / 2 + 1);

    for (const auto& e : list) {
        std::wstring key = ToLowerCopy(e.name);
        if (key.empty()) key = L"unknown";
        auto it = keyToIdx.find(key);
        if (it == keyToIdx.end()) {
            size_t idx = groups.size();
            keyToIdx.emplace(key, idx);
            ProcessGroup g;
            g.groupKey = key;
            g.exeName = e.name;
            g.displayName = FriendlyAppName(e.name);
            g.members.push_back(e);
            groups.push_back(std::move(g));
        } else {
            groups[it->second].members.push_back(e);
        }
    }

    for (auto& g : groups) {
        std::unordered_set<uint32_t> groupPids;
        groupPids.reserve(g.members.size());
        for (const auto& m : g.members) groupPids.insert(m.pid);

        const ProcessEntry* rootCandidate = nullptr;
        const ProcessEntry* fallbackCandidate = &g.members.front();
        double sumCpu = 0.0;

        for (const auto& m : g.members) {
            sumCpu += m.cpuPct;
            g.totalWorkingSetBytes += m.workingSetBytes;
            g.totalPrivateBytes += m.privateBytes;
            g.totalIoReadBytesPerSec += m.ioReadBytesPerSec;
            g.totalIoWriteBytesPerSec += m.ioWriteBytesPerSec;
            g.totalThreads += m.threadCount;
            g.totalNetConnections += m.netConnections;

            if (g.primaryExePath.empty() && !m.exePath.empty()) {
                g.primaryExePath = m.exePath;
            }
            const bool isRoot = (groupPids.find(m.parentPid) == groupPids.end());
            if (isRoot && (!rootCandidate || m.pid < rootCandidate->pid)) {
                rootCandidate = &m;
            }
            if (m.pid < fallbackCandidate->pid) {
                fallbackCandidate = &m;
            }
        }

        const ProcessEntry* primary = rootCandidate ? rootCandidate : fallbackCandidate;
        g.primaryPid = primary->pid;
        if (!primary->exePath.empty()) {
            g.primaryExePath = primary->exePath;
        }
        g.totalCpuPct = std::clamp(sumCpu, 0.0, 100.0);

        const uint32_t priPid = g.primaryPid;
        std::stable_sort(g.members.begin(), g.members.end(), [priPid](const ProcessEntry& a, const ProcessEntry& b) {
            if ((a.pid == priPid) != (b.pid == priPid)) return a.pid == priPid;
            if (a.cpuPct != b.cpuPct) return a.cpuPct > b.cpuPct;
            return a.workingSetBytes > b.workingSetBytes;
        });
    }

    std::stable_sort(groups.begin(), groups.end(), [by, descending](const ProcessGroup& a, const ProcessGroup& b) {
        int cmp = 0;
        switch (by) {
        case ProcessSortBy::Cpu:
            cmp = (a.totalCpuPct < b.totalCpuPct) ? -1 : ((a.totalCpuPct > b.totalCpuPct) ? 1 : 0);
            if (cmp == 0) cmp = (a.totalWorkingSetBytes < b.totalWorkingSetBytes) ? -1 : ((a.totalWorkingSetBytes > b.totalWorkingSetBytes) ? 1 : 0);
            break;
        case ProcessSortBy::Memory:
            cmp = (a.totalWorkingSetBytes < b.totalWorkingSetBytes) ? -1 : ((a.totalWorkingSetBytes > b.totalWorkingSetBytes) ? 1 : 0);
            break;
        case ProcessSortBy::DiskIo: {
            const double ioA = a.totalIoReadBytesPerSec + a.totalIoWriteBytesPerSec;
            const double ioB = b.totalIoReadBytesPerSec + b.totalIoWriteBytesPerSec;
            cmp = (ioA < ioB) ? -1 : ((ioA > ioB) ? 1 : 0);
            if (cmp == 0) cmp = (a.totalCpuPct < b.totalCpuPct) ? -1 : ((a.totalCpuPct > b.totalCpuPct) ? 1 : 0);
            break;
        }
        case ProcessSortBy::Name: {
            const std::wstring la = ToLowerCopy(a.displayName);
            const std::wstring lb = ToLowerCopy(b.displayName);
            cmp = (la < lb) ? -1 : ((la > lb) ? 1 : 0);
            break;
        }
        case ProcessSortBy::Pid:
            cmp = (a.primaryPid < b.primaryPid) ? -1 : ((a.primaryPid > b.primaryPid) ? 1 : 0);
            break;
        }
        return descending ? (cmp > 0) : (cmp < 0);
    });

    return groups;
}

void ProcessMonitor::SortProcesses(std::vector<ProcessEntry>& list, ProcessSortBy by, bool descending) {
    std::stable_sort(list.begin(), list.end(), [by, descending](const ProcessEntry& a, const ProcessEntry& b) {
        int cmp = 0;
        switch (by) {
        case ProcessSortBy::Cpu:
            cmp = (a.cpuPct < b.cpuPct) ? -1 : ((a.cpuPct > b.cpuPct) ? 1 : 0);
            if (cmp == 0) cmp = (a.workingSetBytes < b.workingSetBytes) ? -1 : ((a.workingSetBytes > b.workingSetBytes) ? 1 : 0);
            break;
        case ProcessSortBy::Memory:
            cmp = (a.workingSetBytes < b.workingSetBytes) ? -1 : ((a.workingSetBytes > b.workingSetBytes) ? 1 : 0);
            break;
        case ProcessSortBy::DiskIo: {
            const double ioA = a.ioReadBytesPerSec + a.ioWriteBytesPerSec;
            const double ioB = b.ioReadBytesPerSec + b.ioWriteBytesPerSec;
            cmp = (ioA < ioB) ? -1 : ((ioA > ioB) ? 1 : 0);
            if (cmp == 0) cmp = (a.cpuPct < b.cpuPct) ? -1 : ((a.cpuPct > b.cpuPct) ? 1 : 0);
            break;
        }
        case ProcessSortBy::Name: {
            const std::wstring la = ToLowerCopy(a.name);
            const std::wstring lb = ToLowerCopy(b.name);
            cmp = (la < lb) ? -1 : ((la > lb) ? 1 : 0);
            break;
        }
        case ProcessSortBy::Pid:
            cmp = (a.pid < b.pid) ? -1 : ((a.pid > b.pid) ? 1 : 0);
            break;
        }
        return descending ? (cmp > 0) : (cmp < 0);
    });
}

bool ProcessMonitor::TerminateProcessByPid(uint32_t pid, std::wstring& errOut) {
    if (pid == 0 || pid == 4) {
        errOut = L"Cannot terminate critical Windows kernel process.";
        return false;
    }
    if (pid == GetCurrentProcessId()) {
        errOut = L"Use Exit ByteOn to close ByteOn itself.";
        return false;
    }
    HANDLE hp = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
    if (!hp) {
        DWORD err = GetLastError();
        if (err == ERROR_ACCESS_DENIED) {
            errOut = L"Access denied (elevated or protected Windows process).";
        } else {
            errOut = L"Process not found or already exited (code " + std::to_wstring(err) + L").";
        }
        return false;
    }
    BOOL ok = TerminateProcess(hp, 1);
    DWORD err = ok ? 0 : GetLastError();
    CloseHandle(hp);
    if (!ok) {
        errOut = L"Failed to end process (error " + std::to_wstring(err) + L").";
        return false;
    }
    errOut.clear();
    return true;
}

bool ProcessMonitor::TerminateProcessGroup(
    const std::vector<uint32_t>& pids,
    uint32_t primaryPid,
    uint32_t& killedOut,
    uint32_t& failedOut,
    std::wstring& summaryOut) {
    killedOut = 0;
    failedOut = 0;

    std::vector<uint32_t> ordered;
    ordered.reserve(pids.size() + 1);
    std::unordered_set<uint32_t> seen;
    seen.reserve(pids.size() + 1);

    if (primaryPid != 0 && seen.insert(primaryPid).second) {
        ordered.push_back(primaryPid);
    }
    for (uint32_t pid : pids) {
        if (seen.insert(pid).second) {
            ordered.push_back(pid);
        }
    }

    const uint32_t selfPid = GetCurrentProcessId();
    std::wstring lastErr;
    uint32_t exitedByParent = 0;

    for (uint32_t pid : ordered) {
        if (pid == 0 || pid == 4 || pid == selfPid) {
            ++failedOut;
            lastErr = (pid == selfPid) ? L"Use Exit ByteOn to close ByteOn itself."
                                       : L"Cannot terminate critical Windows kernel process.";
            continue;
        }
        HANDLE hp = OpenProcess(PROCESS_TERMINATE, FALSE, pid);
        if (!hp) {
            DWORD err = GetLastError();
            if (err == ERROR_INVALID_PARAMETER) {
                // Already exited (commonly terminated cleanly alongside parent process)
                ++exitedByParent;
            } else {
                ++failedOut;
                lastErr = (err == ERROR_ACCESS_DENIED)
                    ? L"Access denied (elevated or protected Windows process)."
                    : (L"Error " + std::to_wstring(err));
            }
            continue;
        }
        BOOL ok = TerminateProcess(hp, 1);
        DWORD err = ok ? 0 : GetLastError();
        CloseHandle(hp);
        if (ok) {
            ++killedOut;
        } else {
            ++failedOut;
            lastErr = L"Error " + std::to_wstring(err);
        }
    }

    const uint32_t totalEnded = killedOut + exitedByParent;
    if (totalEnded > 0 && failedOut == 0) {
        summaryOut = L"Ended " + std::to_wstring(totalEnded) + L" process(es).";
    } else if (totalEnded > 0) {
        summaryOut = L"Ended " + std::to_wstring(totalEnded) + L" process(es); " +
                     std::to_wstring(failedOut) + L" could not be closed.";
    } else if (!lastErr.empty()) {
        summaryOut = lastErr;
    } else {
        summaryOut = L"No processes were ended.";
    }
    return totalEnded > 0;
}

bool ProcessMonitor::SetProcessPriorityByPid(uint32_t pid, uint32_t priorityClass, std::wstring& errOut) {
    if (pid == 0 || pid == 4) {
        errOut = L"Cannot change priority of critical Windows kernel process.";
        return false;
    }
    if (pid == GetCurrentProcessId()) {
        errOut = L"Cannot alter ByteOn self priority from Task Manager.";
        return false;
    }
    HANDLE hp = OpenProcess(PROCESS_SET_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hp) {
        DWORD err = GetLastError();
        errOut = (err == ERROR_ACCESS_DENIED)
            ? L"Access denied (elevated or protected Windows process)."
            : L"Process not found (error " + std::to_wstring(err) + L").";
        return false;
    }
    BOOL ok = SetPriorityClass(hp, static_cast<DWORD>(priorityClass));
    DWORD err = ok ? 0 : GetLastError();
    CloseHandle(hp);
    if (!ok) {
        errOut = L"Failed to set priority (error " + std::to_wstring(err) + L").";
        return false;
    }
    errOut.clear();
    return true;
}

bool ProcessMonitor::SuspendOrResumeProcessByPid(uint32_t pid, bool suspend, std::wstring& errOut) {
    if (pid == 0 || pid == 4) {
        errOut = L"Cannot suspend critical Windows kernel process.";
        return false;
    }
    if (pid == GetCurrentProcessId()) {
        errOut = L"Cannot suspend ByteOn itself.";
        return false;
    }
    using NtSuspendResumeFn = LONG(NTAPI*)(HANDLE);
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    auto fn = ntdll ? reinterpret_cast<NtSuspendResumeFn>(
        GetProcAddress(ntdll, suspend ? "NtSuspendProcess" : "NtResumeProcess")) : nullptr;
    if (!fn) {
        errOut = L"NtSuspendProcess / NtResumeProcess unavailable on this OS.";
        return false;
    }
    HANDLE hp = OpenProcess(PROCESS_SUSPEND_RESUME, FALSE, pid);
    if (!hp) {
        DWORD err = GetLastError();
        errOut = (err == ERROR_ACCESS_DENIED)
            ? L"Access denied (elevated or protected Windows process)."
            : L"Process not found (error " + std::to_wstring(err) + L").";
        return false;
    }
    LONG status = fn(hp);
    CloseHandle(hp);
    if (status < 0) {
        errOut = std::wstring(suspend ? L"Failed to suspend process" : L"Failed to resume process") +
                 L" (NTSTATUS 0x" + std::to_wstring(static_cast<uint32_t>(status)) + L").";
        return false;
    }
    errOut.clear();
    return true;
}

} // namespace byteon
