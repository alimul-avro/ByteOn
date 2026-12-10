#pragma once

#include "Snapshot.h"
#include <memory>

namespace byteon {

class StorageMonitor {
public:
    StorageMonitor();
    ~StorageMonitor();

    void Sample(StorageSnapshot& out);
    void Reinit();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace byteon
