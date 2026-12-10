#include "BatteryMonitor.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <setupapi.h>
#include <devguid.h>
#include <batclass.h>
#include <winioctl.h>

#include <algorithm>
#include <vector>

namespace byteon {

BatteryMonitor::BatteryMonitor() = default;

BatteryMonitor::~BatteryMonitor() {
    FlushHistory();
}

void BatteryMonitor::FlushHistory() {
    history_.Flush();
}

std::optional<std::pair<double, double>> BatteryMonitor::ComputeHealthAndWear(
    uint32_t designCapacityMwh,
    uint32_t fullChargeCapacityMwh) {
    if (designCapacityMwh == 0 || fullChargeCapacityMwh == 0) {
        return std::nullopt;
    }
    double health = (static_cast<double>(fullChargeCapacityMwh) / static_cast<double>(designCapacityMwh)) * 100.0;
    double wear = std::clamp(100.0 - health, 0.0, 100.0);
    return std::make_pair(health, wear);
}

void BatteryMonitor::Sample(BatterySnapshot& out) {
    out = BatterySnapshot{};

    SYSTEM_POWER_STATUS sps{};
    if (!GetSystemPowerStatus(&sps)) {
        out.present = false;
        out.state = BatteryChargeState::NotPresent;
        return;
    }

    // BatteryFlag == 128 ("No system battery") or 255 ("Unknown status")
    if (sps.BatteryFlag == 128) {
        out.present = false;
        out.state = BatteryChargeState::NotPresent;
        return;
    }

    // Double-check presence via SetupAPI battery device class
    HDEVINFO hdev = SetupDiGetClassDevsW(
        &GUID_DEVCLASS_BATTERY,
        nullptr,
        nullptr,
        DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);

    bool foundHardwareBattery = false;
    if (hdev != INVALID_HANDLE_VALUE) {
        SP_DEVICE_INTERFACE_DATA did{};
        did.cbSize = sizeof(did);
        for (DWORD idx = 0; SetupDiEnumDeviceInterfaces(hdev, nullptr, &GUID_DEVCLASS_BATTERY, idx, &did); ++idx) {
            DWORD reqSize = 0;
            SetupDiGetDeviceInterfaceDetailW(hdev, &did, nullptr, 0, &reqSize, nullptr);
            if (reqSize == 0) continue;

            std::vector<uint8_t> detailBuf(reqSize);
            auto* detail = reinterpret_cast<PSP_DEVICE_INTERFACE_DETAIL_DATA_W>(detailBuf.data());
            detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
            if (!SetupDiGetDeviceInterfaceDetailW(hdev, &did, detail, reqSize, nullptr, nullptr)) {
                continue;
            }

            HANDLE hBat = CreateFileW(
                detail->DevicePath,
                GENERIC_READ | GENERIC_WRITE,
                FILE_SHARE_READ | FILE_SHARE_WRITE,
                nullptr,
                OPEN_EXISTING,
                FILE_ATTRIBUTE_NORMAL,
                nullptr);
            if (hBat == INVALID_HANDLE_VALUE) continue;

            BATTERY_QUERY_INFORMATION bqi{};
            DWORD waitTimeout = 0;
            DWORD bytesRet = 0;
            if (DeviceIoControl(hBat, IOCTL_BATTERY_QUERY_TAG,
                    &waitTimeout, sizeof(waitTimeout),
                    &bqi.BatteryTag, sizeof(bqi.BatteryTag), &bytesRet, nullptr) &&
                bqi.BatteryTag != 0) {
                foundHardwareBattery = true;

                // 1. Static BatteryInformation (Design & FullCharge capacity, CycleCount)
                bqi.InformationLevel = BatteryInformation;
                BATTERY_INFORMATION bi{};
                if (DeviceIoControl(hBat, IOCTL_BATTERY_QUERY_INFORMATION,
                        &bqi, sizeof(bqi), &bi, sizeof(bi), &bytesRet, nullptr)) {
                    if (bi.DesignedCapacity > 0 && bi.DesignedCapacity != BATTERY_UNKNOWN_CAPACITY) {
                        out.designCapacityMwh = bi.DesignedCapacity;
                    }
                    if (bi.FullChargedCapacity > 0 && bi.FullChargedCapacity != BATTERY_UNKNOWN_CAPACITY) {
                        out.fullChargeCapacityMwh = bi.FullChargedCapacity;
                    }
                    if (bi.CycleCount > 0) {
                        out.cycleCount = bi.CycleCount;
                    }
                    if (out.designCapacityMwh && out.fullChargeCapacityMwh) {
                        if (auto hw = ComputeHealthAndWear(*out.designCapacityMwh, *out.fullChargeCapacityMwh)) {
                            out.healthPercent = hw->first;
                            out.wearPercent = hw->second;
                        }
                    }
                }

                // 2. Manufacturer name
                bqi.InformationLevel = BatteryManufactureName;
                wchar_t mfgBuf[128]{};
                if (DeviceIoControl(hBat, IOCTL_BATTERY_QUERY_INFORMATION,
                        &bqi, sizeof(bqi), mfgBuf, sizeof(mfgBuf) - sizeof(wchar_t), &bytesRet, nullptr)) {
                    if (wcslen(mfgBuf) > 0) out.manufacturer = mfgBuf;
                }

                // 3. Dynamic BatteryStatus (Capacity, Voltage, Rate, PowerState)
                BATTERY_WAIT_STATUS bws{};
                bws.BatteryTag = bqi.BatteryTag;
                BATTERY_STATUS bs{};
                if (DeviceIoControl(hBat, IOCTL_BATTERY_QUERY_STATUS,
                        &bws, sizeof(bws), &bs, sizeof(bs), &bytesRet, nullptr)) {
                    if (bs.Capacity != BATTERY_UNKNOWN_CAPACITY) {
                        out.currentCapacityMwh = bs.Capacity;
                    }
                    if (bs.Voltage != BATTERY_UNKNOWN_VOLTAGE && bs.Voltage > 0) {
                        out.voltageMv = bs.Voltage;
                    }
                    if (bs.Rate != BATTERY_UNKNOWN_RATE) {
                        out.rateMw = static_cast<int32_t>(bs.Rate);
                    }
                    out.acOnline = (bs.PowerState & BATTERY_POWER_ON_LINE) != 0;
                    if (bs.PowerState & BATTERY_CHARGING) {
                        out.state = BatteryChargeState::Charging;
                    } else if (bs.PowerState & BATTERY_DISCHARGING) {
                        out.state = BatteryChargeState::Discharging;
                    } else if (out.acOnline) {
                        out.state = BatteryChargeState::FullOnAC;
                    } else {
                        out.state = BatteryChargeState::Unknown;
                    }
                }

                // 4. Estimated remaining time from Windows battery driver
                bqi.InformationLevel = BatteryEstimatedTime;
                ULONG estSec = 0;
                if (DeviceIoControl(hBat, IOCTL_BATTERY_QUERY_INFORMATION,
                        &bqi, sizeof(bqi), &estSec, sizeof(estSec), &bytesRet, nullptr) &&
                    estSec != BATTERY_UNKNOWN_TIME && estSec > 0 && estSec < 86400 * 7) {
                    out.estimatedRemainingSeconds = static_cast<int64_t>(estSec);
                }
            }

            CloseHandle(hBat);
            if (foundHardwareBattery) break; // Primary battery found
        }
        SetupDiDestroyDeviceInfoList(hdev);
    }

    if (!foundHardwareBattery && sps.BatteryFlag == 255) {
        out.present = false;
        out.state = BatteryChargeState::NotPresent;
        return;
    }

    out.present = foundHardwareBattery || (sps.BatteryLifePercent <= 100 && sps.BatteryFlag != 128);
    if (!out.present) {
        out.state = BatteryChargeState::NotPresent;
        return;
    }

    if (!foundHardwareBattery) {
        out.acOnline = (sps.ACLineStatus == 1);
        if (sps.BatteryFlag & 8) out.state = BatteryChargeState::Charging;
        else if (!out.acOnline) out.state = BatteryChargeState::Discharging;
        else out.state = BatteryChargeState::FullOnAC;
    }

    if (sps.BatteryLifePercent <= 100) {
        out.percentage = static_cast<double>(sps.BatteryLifePercent);
    } else if (out.currentCapacityMwh && out.fullChargeCapacityMwh && *out.fullChargeCapacityMwh > 0) {
        out.percentage = std::clamp(
            (static_cast<double>(*out.currentCapacityMwh) / static_cast<double>(*out.fullChargeCapacityMwh)) * 100.0,
            0.0, 100.0);
    }

    if (!out.estimatedRemainingSeconds && sps.BatteryLifeTime != 0xFFFFFFFF && sps.BatteryLifeTime > 0) {
        out.estimatedRemainingSeconds = static_cast<int64_t>(sps.BatteryLifeTime);
    }

    history_.ObserveState(out.present, out.acOnline, out.state, out.percentage, out.healthPercent);
    history_.PopulateSummary(out);
}

} // namespace byteon
