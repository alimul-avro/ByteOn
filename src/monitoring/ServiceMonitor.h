#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace byteon {

struct ServiceItem {
    std::wstring serviceName;
    std::wstring displayName;
    uint32_t currentState = 0; // SERVICE_RUNNING, SERVICE_STOPPED, etc.
    uint32_t startType = 0;    // SERVICE_AUTO_START, SERVICE_DEMAND_START, SERVICE_DISABLED
    uint32_t pid = 0;
    bool running = false;
};

class ServiceMonitor {
public:
    static std::vector<ServiceItem> Enumerate(const std::wstring& filterQuery = L"");
    static bool ControlServiceByName(const std::wstring& serviceName, bool start, std::wstring& errOut);
};

} // namespace byteon
