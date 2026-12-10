#pragma once

#include "Snapshot.h"

namespace byteon {

class MemoryMonitor {
public:
    void Sample(MemorySnapshot& out);
};

} // namespace byteon
