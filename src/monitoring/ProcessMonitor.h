#pragma once

#include "Snapshot.h"
#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace byteon {

enum class ProcessSortBy : uint8_t {
    Cpu = 0,
    Memory = 1,
    DiskIo = 2,
    Name = 3,
    Pid = 4
};

struct ProcessGroup {
    std::wstring groupKey;
    std::wstring displayName;
    std::wstring exeName;
    std::wstring primaryExePath;
    uint32_t primaryPid = 0;
    double totalCpuPct = 0.0;
    uint64_t totalWorkingSetBytes = 0;
    uint64_t totalPrivateBytes = 0;
    double totalIoReadBytesPerSec = 0.0;
    double totalIoWriteBytesPerSec = 0.0;
    uint32_t totalThreads = 0;
    uint32_t totalNetConnections = 0;
    std::vector<ProcessEntry> members;
};

class ProcessMonitor {
public:
    ProcessMonitor();

    void Sample(ProcessSnapshot& out);
    void Reinit();

    static std::wstring FriendlyAppName(const std::wstring& exeName);
    static bool MatchesSearch(const ProcessEntry& entry, const std::wstring& query);
    static void SortProcesses(std::vector<ProcessEntry>& list, ProcessSortBy by, bool descending = true);
    static std::vector<ProcessGroup> GroupProcesses(
        const std::vector<ProcessEntry>& list, ProcessSortBy by, bool descending = true);
    static bool TerminateProcessByPid(uint32_t pid, std::wstring& errOut);
    static bool TerminateProcessGroup(
        const std::vector<uint32_t>& pids,
        uint32_t primaryPid,
        uint32_t& killedOut,
        uint32_t& failedOut,
        std::wstring& summaryOut);
    static bool SetProcessPriorityByPid(uint32_t pid, uint32_t priorityClass, std::wstring& errOut);
    static bool SuspendOrResumeProcessByPid(uint32_t pid, bool suspend, std::wstring& errOut);

private:
    struct PrevCounters {
        uint64_t procTime100ns = 0;
        uint64_t ioReadBytes = 0;
        uint64_t ioWriteBytes = 0;
        std::wstring cachedPath;
    };

    std::unordered_map<uint32_t, PrevCounters> prev_;
    std::unordered_set<uint32_t> accessDeniedPids_;
    int64_t lastQpc_ = 0;
    int64_t qpcFreq_ = 1;
    uint32_t logicalCores_ = 1;
};

} // namespace byteon
