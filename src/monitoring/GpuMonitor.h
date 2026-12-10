#pragma once

#include "Snapshot.h"
#include <memory>

namespace byteon {

class GpuMonitor {
public:
    GpuMonitor();
    ~GpuMonitor();

    void Sample(GpuSnapshot& out);
    void Reinit();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace byteon
