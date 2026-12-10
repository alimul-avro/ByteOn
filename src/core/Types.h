#pragma once

#include <cstdint>
#include <string>

namespace byteon {

enum class MetricKind : uint8_t {
    Cpu = 0,
    Ram = 1,
    Gpu = 2,
    Network = 3,
    Battery = 4,
    Storage = 5,
    Count = 6
};

inline const char* MetricKindId(MetricKind k) {
    switch (k) {
    case MetricKind::Cpu: return "cpu";
    case MetricKind::Ram: return "ram";
    case MetricKind::Gpu: return "gpu";
    case MetricKind::Network: return "network";
    case MetricKind::Battery: return "battery";
    case MetricKind::Storage: return "storage";
    default: return "unknown";
    }
}

inline MetricKind MetricKindFromId(const std::string& id) {
    if (id == "cpu") return MetricKind::Cpu;
    if (id == "ram") return MetricKind::Ram;
    if (id == "gpu") return MetricKind::Gpu;
    if (id == "network") return MetricKind::Network;
    if (id == "battery") return MetricKind::Battery;
    if (id == "storage") return MetricKind::Storage;
    return MetricKind::Cpu;
}

inline const wchar_t* MetricKindLabel(MetricKind k) {
    switch (k) {
    case MetricKind::Cpu: return L"CPU";
    case MetricKind::Ram: return L"RAM";
    case MetricKind::Gpu: return L"GPU";
    case MetricKind::Network: return L"NET";
    case MetricKind::Battery: return L"BAT";
    case MetricKind::Storage: return L"DISK";
    default: return L"";
    }
}

inline const wchar_t* MetricKindFullName(MetricKind k) {
    switch (k) {
    case MetricKind::Cpu: return L"Processor (CPU)";
    case MetricKind::Ram: return L"Memory (RAM)";
    case MetricKind::Gpu: return L"Graphics (GPU)";
    case MetricKind::Network: return L"Network";
    case MetricKind::Battery: return L"Battery";
    case MetricKind::Storage: return L"Storage";
    default: return L"Unknown";
    }
}

} // namespace byteon
