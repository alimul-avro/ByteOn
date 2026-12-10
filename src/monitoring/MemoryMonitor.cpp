#include "MemoryMonitor.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>

namespace byteon {

void MemoryMonitor::Sample(MemorySnapshot& out) {
    MEMORYSTATUSEX ms{};
    ms.dwLength = sizeof(ms);
    if (GlobalMemoryStatusEx(&ms)) {
        out.totalBytes = ms.ullTotalPhys;
        out.availableBytes = ms.ullAvailPhys;
        out.usedBytes = (ms.ullTotalPhys >= ms.ullAvailPhys) ? (ms.ullTotalPhys - ms.ullAvailPhys) : 0;
        out.utilizationPct = static_cast<double>(ms.dwMemoryLoad);
    }

    PERFORMANCE_INFORMATION pi{};
    pi.cb = sizeof(pi);
    if (GetPerformanceInfo(&pi, sizeof(pi))) {
        const uint64_t ps = static_cast<uint64_t>(pi.PageSize);
        out.pagefileTotalBytes = static_cast<uint64_t>(pi.CommitLimit) * ps;
        out.pagefileUsedBytes = static_cast<uint64_t>(pi.CommitTotal) * ps;
    }
}

} // namespace byteon
