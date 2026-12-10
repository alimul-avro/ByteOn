#include "NetworkMonitor.h"
#include "../core/Json.h"
#include "../core/WinUtils.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <netioapi.h>

#include <algorithm>
#include <cstdio>

namespace byteon {

namespace {
std::string GuidToId(const GUID& g) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X",
        g.Data1, g.Data2, g.Data3,
        g.Data4[0], g.Data4[1], g.Data4[2], g.Data4[3],
        g.Data4[4], g.Data4[5], g.Data4[6], g.Data4[7]);
    return buf;
}
} // namespace

NetworkMonitor::NetworkMonitor() {
    LARGE_INTEGER fq{};
    QueryPerformanceFrequency(&fq);
    qpcFreq_ = fq.QuadPart > 0 ? fq.QuadPart : 1;
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    lastQpc_ = now.QuadPart;
    historyPath_ = GetAppDataDir() / L"network_history.json";
    LoadHistory();
}

NetworkMonitor::~NetworkMonitor() {
    FlushHistory();
}

void NetworkMonitor::Reinit() {
    for (auto& [id, c] : counters_) {
        c.initialized = false;
    }
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    lastQpc_ = now.QuadPart;
}

void NetworkMonitor::LoadHistory() {
    auto txt = ReadTextFileUtf8(historyPath_);
    if (!txt) return;
    auto parsed = JsonValue::Parse(*txt);
    if (!parsed || !parsed->IsObject()) return;
    persistedDownBase_ = parsed->Get("totalDownBytes").AsUInt64(0);
    persistedUpBase_ = parsed->Get("totalUpBytes").AsUInt64(0);
}

void NetworkMonitor::FlushHistory() {
    SaveHistory();
}

void NetworkMonitor::SaveHistory() {
    JsonValue v = JsonValue::MakeObject();
    v.Set("totalDownBytes", persistedDownBase_ + totalSessionDown_);
    v.Set("totalUpBytes", persistedUpBase_ + totalSessionUp_);
    WriteTextFileUtf8Atomic(historyPath_, v.Dump(2));
}

void NetworkMonitor::Sample(NetworkSnapshot& out, const std::string& selectedAdapterId) {
    out.activeAdapterId = selectedAdapterId.empty() ? "auto" : selectedAdapterId;
    out.activeAdapterName = L"All Active Adapters";
    out.adapters.clear();

    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    double dt = static_cast<double>(now.QuadPart - lastQpc_) / static_cast<double>(qpcFreq_);
    lastQpc_ = now.QuadPart;
    if (dt < 0.05) dt = 1.0;

    // 1. Gather IPv4 + friendly names via GetAdaptersAddresses
    std::unordered_map<std::string, std::pair<std::wstring, std::wstring>> addrMap;
    ULONG aaLen = 16384;
    std::vector<uint8_t> aaBuf(aaLen);
    ULONG rc = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_PREFIX, nullptr,
        reinterpret_cast<PIP_ADAPTER_ADDRESSES>(aaBuf.data()), &aaLen);
    if (rc == ERROR_BUFFER_OVERFLOW) {
        aaBuf.resize(aaLen);
        rc = GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_PREFIX, nullptr,
            reinterpret_cast<PIP_ADAPTER_ADDRESSES>(aaBuf.data()), &aaLen);
    }
    if (rc == ERROR_SUCCESS) {
        for (auto* aa = reinterpret_cast<PIP_ADAPTER_ADDRESSES>(aaBuf.data()); aa; aa = aa->Next) {
            if (aa->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
            std::wstring ip;
            for (auto* ua = aa->FirstUnicastAddress; ua; ua = ua->Next) {
                if (ua->Address.lpSockaddr && ua->Address.lpSockaddr->sa_family == AF_INET) {
                    wchar_t ipBuf[64]{};
                    auto* sin = reinterpret_cast<sockaddr_in*>(ua->Address.lpSockaddr);
                    InetNtopW(AF_INET, &sin->sin_addr, ipBuf, static_cast<DWORD>(std::size(ipBuf)));
                    ip = ipBuf;
                    break;
                }
            }
            std::string id = GuidToId(aa->NetworkGuid);
            addrMap[id] = {aa->FriendlyName ? aa->FriendlyName : L"", ip};
        }
    }

    // 2. Read 64-bit interface counters via GetIfTable2
    PMIB_IF_TABLE2 pTable = nullptr;
    if (GetIfTable2(&pTable) == NO_ERROR && pTable) {
        double sumDownBps = 0.0;
        double sumUpBps = 0.0;

        for (ULONG i = 0; i < pTable->NumEntries; ++i) {
            const MIB_IF_ROW2& row = pTable->Table[i];
            if (row.Type == IF_TYPE_SOFTWARE_LOOPBACK || row.Type == IF_TYPE_TUNNEL) continue;
            if (!row.InterfaceAndOperStatusFlags.HardwareInterface &&
                row.MediaConnectState != MediaConnectStateConnected) continue;

            // Filter out sub-layer virtual filter interfaces so traffic isn't double-counted
            if (row.InterfaceAndOperStatusFlags.FilterInterface) continue;

            std::string id = GuidToId(row.InterfaceGuid);
            const bool isUp = (row.OperStatus == IfOperStatusUp &&
                               row.MediaConnectState == MediaConnectStateConnected);

            auto& ctr = counters_[id];
            double downBps = 0.0;
            double upBps = 0.0;
            if (ctr.initialized) {
                uint64_t dIn = (row.InOctets >= ctr.lastIn) ? (row.InOctets - ctr.lastIn) : 0;
                uint64_t dOut = (row.OutOctets >= ctr.lastOut) ? (row.OutOctets - ctr.lastOut) : 0;
                downBps = static_cast<double>(dIn) / dt;
                upBps = static_cast<double>(dOut) / dt;
                ctr.sessionIn += dIn;
                ctr.sessionOut += dOut;
                totalSessionDown_ += dIn;
                totalSessionUp_ += dOut;
            }
            ctr.lastIn = row.InOctets;
            ctr.lastOut = row.OutOctets;
            ctr.initialized = true;

            NetworkAdapterInfo info;
            info.id = id;
            info.description = row.Description;
            info.friendlyName = row.Alias;
            auto it = addrMap.find(id);
            if (it != addrMap.end()) {
                if (!it->second.first.empty()) info.friendlyName = it->second.first;
                info.ipv4 = it->second.second;
            }
            if (info.friendlyName.empty()) info.friendlyName = info.description;
            info.linkSpeedBps = row.ReceiveLinkSpeed;
            info.downBytesPerSec = downBps;
            info.upBytesPerSec = upBps;
            info.sessionDownBytes = ctr.sessionIn;
            info.sessionUpBytes = ctr.sessionOut;
            info.isUp = isUp;

            if (out.activeAdapterId == "auto") {
                if (isUp) {
                    sumDownBps += downBps;
                    sumUpBps += upBps;
                }
            } else if (out.activeAdapterId == id) {
                sumDownBps = downBps;
                sumUpBps = upBps;
                out.activeAdapterName = info.friendlyName;
            }

            out.adapters.push_back(std::move(info));
        }
        FreeMibTable(pTable);

        out.downBytesPerSec = sumDownBps;
        out.upBytesPerSec = sumUpBps;
        out.combinedBytesPerSec = sumDownBps + sumUpBps;
    }

    out.sessionDownBytes = totalSessionDown_;
    out.sessionUpBytes = totalSessionUp_;
    out.totalDownBytes = persistedDownBase_ + totalSessionDown_;
    out.totalUpBytes = persistedUpBase_ + totalSessionUp_;

    if (++ticksSinceFlush_ >= 60) {
        ticksSinceFlush_ = 0;
        SaveHistory();
    }
}

} // namespace byteon
