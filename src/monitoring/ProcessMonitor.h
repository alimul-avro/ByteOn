#pragma once

#include "Snapshot.h"
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace byteon {

enum class ProcessSortBy : uint8_t {
    Cpu = 0,
    Memory = 1,
    DiskIo = 2,
    Name = 3,
    Pid = 4
};

class ProcessMonitor {
public:
    ProcessMonitor();

    void Sample(ProcessSnapshot& out);
    void Reinit();

    static void SortProcesses(std::vector<ProcessEntry>& list, ProcessSortBy by, bool descending = true);
    static bool TerminateProcessByPid(uint32_t pid, std::wstring& errOut);

private:
    struct PrevCounters {
        uint64_t procTime100ns = 0;
        uint64_t ioReadBytes = 0;
        uint64_t ioWriteBytes = 0;
        std::wstring cachedPath;
    };

    std::unordered_map<uint32_t, PrevCounters> prev_;
    int64_t lastQpc_ = 0;
    int64_t qpcFreq_ = 1;
    uint32_t logicalCores_ = 1;
};

} // namespace byteon
