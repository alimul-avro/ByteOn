#include "ProcessMonitor.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>

#include <algorithm>
#include <cwchar>
#include <unordered_set>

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
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    lastQpc_ = now.QuadPart;
}

void ProcessMonitor::Sample(ProcessSnapshot& out) {
    out.processes.clear();
    out.totalProcesses = 0;
    out.totalThreads = 0;

    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    double dt = static_cast<double>(now.QuadPart - lastQpc_) / static_cast<double>(qpcFreq_);
    lastQpc_ = now.QuadPart;
    if (dt < 0.05) dt = 1.0;

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return;

    std::unordered_set<uint32_t> alivePids;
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
            entry.name = pe.szExeFile;
            entry.threadCount = pe.cntThreads;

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

} // namespace byteon
