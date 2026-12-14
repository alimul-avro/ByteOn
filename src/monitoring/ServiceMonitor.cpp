#include "ServiceMonitor.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cwchar>
#include <vector>

namespace byteon {

namespace {
std::wstring ToLowerW(std::wstring s) {
    for (auto& c : s) c = static_cast<wchar_t>(towlower(c));
    return s;
}
} // namespace

std::vector<ServiceItem> ServiceMonitor::Enumerate(const std::wstring& filterQuery) {
    std::vector<ServiceItem> out;
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_ENUMERATE_SERVICE);
    if (!scm) return out;

    DWORD bytesNeeded = 0;
    DWORD serviceCount = 0;
    DWORD resumeHandle = 0;
    EnumServicesStatusExW(scm, SC_ENUM_PROCESS_INFO, SERVICE_WIN32, SERVICE_STATE_ALL,
        nullptr, 0, &bytesNeeded, &serviceCount, &resumeHandle, nullptr);
    if (bytesNeeded == 0) {
        CloseServiceHandle(scm);
        return out;
    }

    std::vector<BYTE> buf(bytesNeeded);
    if (EnumServicesStatusExW(scm, SC_ENUM_PROCESS_INFO, SERVICE_WIN32, SERVICE_STATE_ALL,
            buf.data(), bytesNeeded, &bytesNeeded, &serviceCount, &resumeHandle, nullptr)) {
        const std::wstring q = ToLowerW(filterQuery);
        auto* list = reinterpret_cast<const ENUM_SERVICE_STATUS_PROCESSW*>(buf.data());
        out.reserve(serviceCount);
        for (DWORD i = 0; i < serviceCount; ++i) {
            ServiceItem item;
            item.serviceName = list[i].lpServiceName ? list[i].lpServiceName : L"";
            item.displayName = list[i].lpDisplayName ? list[i].lpDisplayName : item.serviceName;
            item.currentState = list[i].ServiceStatusProcess.dwCurrentState;
            item.pid = list[i].ServiceStatusProcess.dwProcessId;
            item.running = (item.currentState == SERVICE_RUNNING);

            if (!q.empty()) {
                if (ToLowerW(item.serviceName).find(q) == std::wstring::npos &&
                    ToLowerW(item.displayName).find(q) == std::wstring::npos) {
                    continue;
                }
            }
            out.push_back(std::move(item));
        }
    }
    CloseServiceHandle(scm);

    std::stable_sort(out.begin(), out.end(), [](const ServiceItem& a, const ServiceItem& b) {
        if (a.running != b.running) return a.running;
        return _wcsicmp(a.displayName.c_str(), b.displayName.c_str()) < 0;
    });
    return out;
}

bool ServiceMonitor::ControlServiceByName(const std::wstring& serviceName, bool start, std::wstring& errOut) {
    if (serviceName.empty()) {
        errOut = L"Empty service name.";
        return false;
    }
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!scm) {
        DWORD err = GetLastError();
        errOut = (err == ERROR_ACCESS_DENIED)
            ? L"Administrator privileges are required to control Windows services."
            : L"Unable to open Service Control Manager (error " + std::to_wstring(err) + L").";
        return false;
    }

    const DWORD access = start ? (SERVICE_START | SERVICE_QUERY_STATUS) : (SERVICE_STOP | SERVICE_QUERY_STATUS);
    SC_HANDLE svc = OpenServiceW(scm, serviceName.c_str(), access);
    if (!svc) {
        DWORD err = GetLastError();
        CloseServiceHandle(scm);
        errOut = (err == ERROR_ACCESS_DENIED)
            ? L"Administrator privileges are required to modify this service."
            : L"Unable to open service (error " + std::to_wstring(err) + L").";
        return false;
    }

    bool ok = false;
    if (start) {
        if (StartServiceW(svc, 0, nullptr)) {
            ok = true;
        } else {
            DWORD err = GetLastError();
            if (err == ERROR_SERVICE_ALREADY_RUNNING) {
                ok = true;
            } else {
                errOut = L"Start failed (error " + std::to_wstring(err) + L").";
            }
        }
    } else {
        SERVICE_STATUS status{};
        if (ControlService(svc, SERVICE_CONTROL_STOP, &status)) {
            ok = true;
        } else {
            DWORD err = GetLastError();
            if (err == ERROR_SERVICE_NOT_ACTIVE) {
                ok = true;
            } else if (err == ERROR_ACCESS_DENIED) {
                errOut = L"Access denied stopping protected/system service.";
            } else {
                errOut = L"Stop failed (error " + std::to_wstring(err) + L").";
            }
        }
    }

    CloseServiceHandle(svc);
    CloseServiceHandle(scm);
    if (ok) errOut.clear();
    return ok;
}

} // namespace byteon
