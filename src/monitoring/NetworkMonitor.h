#pragma once

#include "Snapshot.h"
#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>

namespace byteon {

class NetworkMonitor {
public:
    NetworkMonitor();
    ~NetworkMonitor();

    void Sample(NetworkSnapshot& out, const std::string& selectedAdapterId);
    void Reinit();
    void FlushHistory();

private:
    struct AdapterCounters {
        uint64_t lastIn = 0;
        uint64_t lastOut = 0;
        uint64_t sessionIn = 0;
        uint64_t sessionOut = 0;
        bool initialized = false;
    };

    void LoadHistory();
    void SaveHistory();

    std::unordered_map<std::string, AdapterCounters> counters_;
    int64_t lastQpc_ = 0;
    int64_t qpcFreq_ = 1;
    uint64_t persistedDownBase_ = 0;
    uint64_t persistedUpBase_ = 0;
    uint64_t totalSessionDown_ = 0;
    uint64_t totalSessionUp_ = 0;
    int ticksSinceFlush_ = 0;
    std::filesystem::path historyPath_;
};

} // namespace byteon
