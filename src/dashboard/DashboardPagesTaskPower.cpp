#include "DashboardPages.h"
#include "../core/WinUtils.h"
#include "../graphics/D2DContext.h"
#include "../graphics/GraphRenderer.h"
#include "../graphics/ProcessIconCache.h"
#include "../monitoring/ProcessMonitor.h"
#include "../monitoring/StartupAppsManager.h"
#include "../monitoring/ServiceMonitor.h"

#include <wrl/client.h>
#include <shellapi.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <unordered_set>
#include <vector>

namespace byteon {

namespace {
void CopyTextToClipboard(const std::wstring& text) {
    if (!OpenClipboard(GetForegroundWindow())) return;
    EmptyClipboard();
    const size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (hMem) {
        void* p = GlobalLock(hMem);
        if (p) {
            std::memcpy(p, text.c_str(), bytes);
            GlobalUnlock(hMem);
            SetClipboardData(CF_UNICODETEXT, hMem);
        }
    }
    CloseClipboard();
}
void DrawHeader(
    ID2D1RenderTarget* rt,
    float x, float y, float w,
    const std::wstring& title,
    const std::wstring& subtitle,
    const DashboardState& st) {
    const auto& ds = st.config->typography.ResolveFor(FontTarget::Dashboard);
    UiToolkit::DrawLabel(rt, title, D2D1::RectF(x, y, x + w, y + 26), st.activeTheme.palette.foreground, ds, 15.0f, 700);
    UiToolkit::DrawLabel(rt, subtitle, D2D1::RectF(x, y + 26, x + w, y + 46), st.activeTheme.palette.secondaryText, ds, 9.5f, 400);
}

void DrawFallbackAppIcon(ID2D1RenderTarget* rt, const D2D1_RECT_F& iconRc, ColorRGBA tint) {
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> br;
    rt->CreateSolidColorBrush(ToD2D(tint.WithOpacity(0.18f)), &br);
    if (!br) return;
    rt->FillRoundedRectangle(D2D1::RoundedRect(iconRc, 3.0f, 3.0f), br.Get());
    br->SetColor(ToD2D(tint.WithOpacity(0.85f)));
    rt->DrawRoundedRectangle(D2D1::RoundedRect(iconRc, 3.0f, 3.0f), br.Get(), 1.0f);
    rt->DrawLine(
        D2D1::Point2F(iconRc.left + 2.0f, iconRc.top + 4.5f),
        D2D1::Point2F(iconRc.right - 2.0f, iconRc.top + 4.5f),
        br.Get(), 1.0f);
}

void DrawAppIcon(
    ID2D1RenderTarget* rt,
    const D2D1_RECT_F& iconRc,
    const std::wstring& exePath,
    ColorRGBA fallbackTint) {
    if (ID2D1Bitmap* bmp = ProcessIconCache::Instance().GetIcon(rt, exePath)) {
        rt->DrawBitmap(bmp, iconRc, 1.0f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    } else {
        DrawFallbackAppIcon(rt, iconRc, fallbackTint);
    }
}
} // namespace

float DashboardPages::RenderProcesses(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState& in) {
    const auto& ps = st.snapshot->processes;
    const auto& ds = st.config->typography.ResolveFor(FontTarget::Dashboard);
    const bool lowEnd = st.config && st.config->monitoring.lowEndMode;
    ProcessIconCache::Instance().BeginFrame(rt, st.hwnd == nullptr ? 64 : (lowEnd ? 2 : 6), lowEnd ? 128 : 192);

    DrawHeader(rt, x, y, w, L"Processes & Task Manager",
        L"Search running apps, manage startup programs & Windows services, adjust priority, pause, or End All", st);
    float curY = y + 52.0f;

    // Sub-tabs: Running Apps | Startup Apps | Services
    const wchar_t* subTabs[] = {L"Running Apps", L"Startup Apps", L"Windows Services"};
    float stx = x;
    for (int i = 0; i < 3; ++i) {
        if (UiToolkit::DrawButton(rt, D2D1::RectF(stx, curY, stx + 148.0f, curY + 30.0f),
                subTabs[i], st.activeTheme, st.config->typography, in, false,
                static_cast<int>(st.processesTab) == i, false, 8.6f)) {
            st.processesTab = static_cast<ProcessesSubTab>(i);
        }
        stx += 156.0f;
    }
    curY += 38.0f;

    if (st.processesTab == ProcessesSubTab::Startup) {
        static std::vector<StartupAppItem> s_startupCache;
        static bool s_startupLoaded = false;
        if (!s_startupLoaded) {
            s_startupCache = StartupAppsManager::Enumerate();
            s_startupLoaded = true;
        }

        size_t enabledCount = 0;
        for (const auto& it : s_startupCache) if (it.enabled) ++enabledCount;
        D2D1_RECT_F topBar = D2D1::RectF(x, curY, x + w, curY + 46.0f);
        UiToolkit::DrawCard(rt, topBar, st.activeTheme);
        UiToolkit::DrawLabel(rt, L"Windows Startup Applications (" + std::to_wstring(s_startupCache.size()) + L" found, " +
            std::to_wstring(enabledCount) + L" enabled)  \u2022  Impact is estimated from the startup program file size",
            D2D1::RectF(x + 16, curY + 8, x + w - 140, curY + 38), st.activeTheme.palette.foreground, ds, 9.2f, 600);
        if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 124, curY + 8, x + w - 12, curY + 38),
                L"Refresh", st.activeTheme, st.config->typography, in, true, false, false, 8.6f)) {
            s_startupCache = StartupAppsManager::Enumerate();
        }
        curY += 56.0f;

        const float rowH = 38.0f;
        const float tblH = 36.0f + std::max<size_t>(1, s_startupCache.size()) * rowH;
        UiToolkit::DrawCard(rt, D2D1::RectF(x, curY, x + w, curY + tblH), st.activeTheme);
        UiToolkit::DrawLabel(rt, L"Application", D2D1::RectF(x + 16, curY + 6, x + 196, curY + 30), st.activeTheme.palette.secondaryText, ds, 8.8f, 600);
        UiToolkit::DrawLabel(rt, L"Impact", D2D1::RectF(x + 200, curY + 6, x + 262, curY + 30), st.activeTheme.palette.secondaryText, ds, 8.8f, 600);
        UiToolkit::DrawLabel(rt, L"Location", D2D1::RectF(x + 268, curY + 6, x + 392, curY + 30), st.activeTheme.palette.secondaryText, ds, 8.8f, 600);
        UiToolkit::DrawLabel(rt, L"Command", D2D1::RectF(x + 398, curY + 6, x + w - 118, curY + 30), st.activeTheme.palette.secondaryText, ds, 8.8f, 600);
        UiToolkit::DrawLabel(rt, L"Action", D2D1::RectF(x + w - 112, curY + 6, x + w - 16, curY + 30), st.activeTheme.palette.secondaryText, ds, 8.8f, 600, DWRITE_TEXT_ALIGNMENT_CENTER);

        float ry = curY + 36.0f;
        if (s_startupCache.empty()) {
            UiToolkit::DrawLabel(rt, L"No Windows Run or Startup folder entries detected.",
                D2D1::RectF(x + 16, ry, x + w - 16, ry + rowH), st.activeTheme.palette.secondaryText, ds, 9.2f, 400);
        }
        for (size_t i = 0; i < s_startupCache.size(); ++i) {
            const auto& item = s_startupCache[i];
            UiToolkit::DrawLabel(rt, item.name, D2D1::RectF(x + 16, ry, x + 196, ry + rowH), st.activeTheme.palette.foreground, ds, 9.2f, 600);
            ColorRGBA impCol = st.activeTheme.palette.secondaryText;
            if (item.impact == StartupImpact::High) impCol = st.activeTheme.palette.statusCritical;
            else if (item.impact == StartupImpact::Medium) impCol = st.activeTheme.palette.statusWarn;
            else if (item.impact == StartupImpact::Low) impCol = st.activeTheme.palette.statusGood;
            std::wstring imp = StartupAppsManager::ImpactLabel(item.impact);
            if (item.runningNow) imp += L"\u2022";
            UiToolkit::DrawLabel(rt, imp, D2D1::RectF(x + 200, ry, x + 262, ry + rowH), impCol, ds, 8.6f, 600);
            UiToolkit::DrawLabel(rt, item.location, D2D1::RectF(x + 268, ry, x + 392, ry + rowH), st.activeTheme.palette.secondaryText, ds, 8.4f, 400);
            UiToolkit::DrawLabel(rt, item.command, D2D1::RectF(x + 398, ry, x + w - 118, ry + rowH), st.activeTheme.palette.secondaryText, ds, 8.2f, 400);
            if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 108, ry + 5, x + w - 16, ry + rowH - 5),
                    item.enabled ? L"Disable" : L"Enable",
                    st.activeTheme, st.config->typography, in, !item.enabled, false, item.enabled, 8.4f)) {
                std::wstring err;
                if (StartupAppsManager::ToggleStartupApp(item, !item.enabled, err)) {
                    st.statusBanner = item.name + (item.enabled ? L" startup disabled." : L" startup enabled.");
                    s_startupCache = StartupAppsManager::Enumerate();
                } else {
                    st.statusBanner = err;
                }
            }
            ry += rowH;
        }
        return curY + tblH;
    }

    if (st.processesTab == ProcessesSubTab::Services) {
        static std::vector<ServiceItem> s_svcCache;
        static bool s_svcLoaded = false;
        if (!s_svcLoaded) {
            s_svcCache = ServiceMonitor::Enumerate();
            s_svcLoaded = true;
        }

        D2D1_RECT_F sCard = D2D1::RectF(x, curY, x + w, curY + 52.0f);
        UiToolkit::DrawCard(rt, sCard, st.activeTheme);
        const float searchW = std::max(180.0f, w - 360.0f);
        UiToolkit::DrawSearchBox(rt, 7002, D2D1::RectF(x + 12, curY + 10, x + 12 + searchW, curY + 42),
            st.processSearchQuery, L"Filter Windows services...", st.activeTheme, st.config->typography, in);
        const wchar_t* svcF[] = {L"All", L"Running", L"Stopped"};
        float sfx = x + 22.0f + searchW;
        for (int i = 0; i < 3; ++i) {
            if (UiToolkit::DrawButton(rt, D2D1::RectF(sfx, curY + 11, sfx + 68.0f, curY + 41),
                    svcF[i], st.activeTheme, st.config->typography, in, false, st.serviceFilterMode == i, false, 8.4f)) {
                st.serviceFilterMode = i;
            }
            sfx += 74.0f;
        }
        if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 98, curY + 11, x + w - 12, curY + 41),
                L"Refresh", st.activeTheme, st.config->typography, in, true, false, false, 8.5f)) {
            s_svcCache = ServiceMonitor::Enumerate();
        }
        curY += 62.0f;

        std::wstring qLower = st.processSearchQuery;
        for (auto& c : qLower) c = static_cast<wchar_t>(towlower(c));
        std::vector<const ServiceItem*> shown;
        shown.reserve(80);
        for (const auto& s : s_svcCache) {
            if (st.serviceFilterMode == 1 && !s.running) continue;
            if (st.serviceFilterMode == 2 && s.running) continue;
            if (!qLower.empty()) {
                std::wstring dn = s.displayName;
                std::wstring sn = s.serviceName;
                for (auto& c : dn) c = static_cast<wchar_t>(towlower(c));
                for (auto& c : sn) c = static_cast<wchar_t>(towlower(c));
                if (dn.find(qLower) == std::wstring::npos && sn.find(qLower) == std::wstring::npos) continue;
            }
            shown.push_back(&s);
            if (shown.size() >= 80) break;
        }

        const float rowH = 32.0f;
        const float tblH = 36.0f + std::max<size_t>(1, shown.size()) * rowH;
        UiToolkit::DrawCard(rt, D2D1::RectF(x, curY, x + w, curY + tblH), st.activeTheme);
        UiToolkit::DrawLabel(rt, L"Service Display Name", D2D1::RectF(x + 16, curY + 6, x + w - 340, curY + 30), st.activeTheme.palette.secondaryText, ds, 8.8f, 600);
        UiToolkit::DrawLabel(rt, L"Service Key", D2D1::RectF(x + w - 336, curY + 6, x + w - 190, curY + 30), st.activeTheme.palette.secondaryText, ds, 8.8f, 600);
        UiToolkit::DrawLabel(rt, L"Status", D2D1::RectF(x + w - 186, curY + 6, x + w - 102, curY + 30), st.activeTheme.palette.secondaryText, ds, 8.8f, 600);
        UiToolkit::DrawLabel(rt, L"Action", D2D1::RectF(x + w - 98, curY + 6, x + w - 14, curY + 30), st.activeTheme.palette.secondaryText, ds, 8.8f, 600, DWRITE_TEXT_ALIGNMENT_CENTER);

        float ry = curY + 36.0f;
        for (const auto* s : shown) {
            UiToolkit::DrawLabel(rt, s->displayName, D2D1::RectF(x + 16, ry, x + w - 340, ry + rowH), st.activeTheme.palette.foreground, ds, 9.0f, 500);
            UiToolkit::DrawLabel(rt, s->serviceName, D2D1::RectF(x + w - 336, ry, x + w - 190, ry + rowH), st.activeTheme.palette.secondaryText, ds, 8.5f, 400);
            UiToolkit::DrawLabel(rt, s->running ? L"Running" : L"Stopped", D2D1::RectF(x + w - 186, ry, x + w - 102, ry + rowH),
                s->running ? st.activeTheme.palette.statusGood : st.activeTheme.palette.secondaryText, ds, 8.8f, 600);
            if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 96, ry + 3, x + w - 14, ry + rowH - 3),
                    s->running ? L"Stop" : L"Start",
                    st.activeTheme, st.config->typography, in, !s->running, false, s->running, 8.2f)) {
                std::wstring err;
                if (ServiceMonitor::ControlServiceByName(s->serviceName, !s->running, err)) {
                    st.statusBanner = s->displayName + (s->running ? L" stop requested." : L" start requested.");
                    s_svcCache = ServiceMonitor::Enumerate();
                } else {
                    st.statusBanner = err;
                }
            }
            ry += rowH;
        }
        return curY + tblH;
    }

    // 1. Filter by search query + pill filter
    std::vector<ProcessEntry> filtered;
    filtered.reserve(ps.processes.size());
    for (const auto& e : ps.processes) {
        if (st.processFilterMode == 1 && e.cpuPct < 0.1) continue;
        if (st.processFilterMode == 2 && e.workingSetBytes < 100ULL * 1024 * 1024) continue;
        if (!ProcessMonitor::MatchesSearch(e, st.processSearchQuery)) continue;
        filtered.push_back(e);
    }

    auto groups = ProcessMonitor::GroupProcesses(filtered, st.processSortBy, st.processSortDesc);
    if (!st.processGroupByApp) {
        ProcessMonitor::SortProcesses(filtered, st.processSortBy, st.processSortDesc);
    }

    std::wstring topCpu = L"--";
    std::wstring topRam = L"--";
    if (!ps.processes.empty()) {
        auto byCpu = ps.processes;
        ProcessMonitor::SortProcesses(byCpu, ProcessSortBy::Cpu, true);
        topCpu = byCpu.front().name + L" (" + FormatPercent(byCpu.front().cpuPct, 1) + L")";

        auto byRam = ps.processes;
        ProcessMonitor::SortProcesses(byRam, ProcessSortBy::Memory, true);
        topRam = byRam.front().name + L" (" + FormatBytes(byRam.front().workingSetBytes, 0) + L")";
    }

    D2D1_RECT_F sumCard = D2D1::RectF(x, curY, x + w, curY + 50.0f);
    UiToolkit::DrawCard(rt, sumCard, st.activeTheme);
    std::wstring sumLine = L"Apps: " + std::to_wstring(groups.size()) +
        L"   •   Processes: " + std::to_wstring(ps.totalProcesses) +
        L"   •   Threads: " + std::to_wstring(ps.totalThreads) +
        L"   •   Top CPU: " + topCpu +
        L"   •   Top RAM: " + topRam;
    UiToolkit::DrawLabel(rt, sumLine, D2D1::RectF(x + 16, curY + 6, x + w - 16, curY + 44),
        st.activeTheme.palette.foreground, ds, 9.4f, 600);
    curY += 62.0f;

    // 2. Search Bar + View Mode + Filter Row
    D2D1_RECT_F searchCard = D2D1::RectF(x, curY, x + w, curY + 52.0f);
    UiToolkit::DrawCard(rt, searchCard, st.activeTheme);

    const float viewBlockW = 208.0f; // Grouped + Flat + Tree
    const float filterBlockW = 196.0f; // All + Active + >100MB
    const float searchW = std::max(180.0f, w - viewBlockW - filterBlockW - 44.0f);
    UiToolkit::DrawSearchBox(rt, 7001, D2D1::RectF(x + 12, curY + 10, x + 12 + searchW, curY + 42),
        st.processSearchQuery, L"Search apps, processes, or PID... (Ctrl+F)",
        st.activeTheme, st.config->typography, in);

    float vx = x + 22.0f + searchW;
    if (UiToolkit::DrawButton(rt, D2D1::RectF(vx, curY + 11, vx + 72.0f, curY + 41),
            L"Grouped", st.activeTheme, st.config->typography, in, false, st.processGroupByApp, false, 8.4f)) {
        st.processGroupByApp = true;
        st.processTreeMode = false;
    }
    if (UiToolkit::DrawButton(rt, D2D1::RectF(vx + 76.0f, curY + 11, vx + 126.0f, curY + 41),
            L"Flat", st.activeTheme, st.config->typography, in, false, !st.processGroupByApp && !st.processTreeMode, false, 8.4f)) {
        st.processGroupByApp = false;
        st.processTreeMode = false;
    }
    if (UiToolkit::DrawButton(rt, D2D1::RectF(vx + 130.0f, curY + 11, vx + 180.0f, curY + 41),
            L"Tree", st.activeTheme, st.config->typography, in, false, st.processTreeMode, false, 8.4f)) {
        st.processGroupByApp = false;
        st.processTreeMode = true;
    }

    const wchar_t* fLabels[] = {L"All", L"Active", L">100MB"};
    float fx = x + w - 12.0f - (52.0f + 60.0f + 68.0f + 12.0f);
    float fWidths[] = {52.0f, 60.0f, 68.0f};
    for (int i = 0; i < 3; ++i) {
        if (UiToolkit::DrawButton(rt, D2D1::RectF(fx, curY + 11, fx + fWidths[i], curY + 41),
                fLabels[i], st.activeTheme, st.config->typography, in, false, st.processFilterMode == i, false, 8.4f)) {
            st.processFilterMode = i;
        }
        fx += fWidths[i] + 6.0f;
    }
    curY += 62.0f;

    // 3. Sort Controls Bar
    D2D1_RECT_F ctrlCard = D2D1::RectF(x, curY, x + w, curY + 48.0f);
    UiToolkit::DrawCard(rt, ctrlCard, st.activeTheme);
    UiToolkit::DrawLabel(rt, L"Sort:", D2D1::RectF(x + 14, curY + 9, x + 56, curY + 39),
        st.activeTheme.palette.secondaryText, ds, 9.2f, 600);

    struct SortOpt { ProcessSortBy mode; const wchar_t* label; float btnW; };
    SortOpt sortOpts[] = {
        {ProcessSortBy::Cpu, L"CPU %", 68.0f},
        {ProcessSortBy::Memory, L"Memory", 74.0f},
        {ProcessSortBy::DiskIo, L"Disk I/O", 74.0f},
        {ProcessSortBy::Name, L"Name", 64.0f},
        {ProcessSortBy::Pid, L"PID", 54.0f}
    };
    float bx = x + 56.0f;
    for (const auto& so : sortOpts) {
        bool active = (st.processSortBy == so.mode);
        if (UiToolkit::DrawButton(rt, D2D1::RectF(bx, curY + 9, bx + so.btnW, curY + 39),
                so.label, st.activeTheme, st.config->typography, in, false, active, false, 8.6f)) {
            if (st.processSortBy == so.mode) st.processSortDesc = !st.processSortDesc;
            else {
                st.processSortBy = so.mode;
                st.processSortDesc = (so.mode != ProcessSortBy::Name && so.mode != ProcessSortBy::Pid);
            }
        }
        bx += so.btnW + 6.0f;
    }

    if (UiToolkit::DrawButton(rt, D2D1::RectF(bx, curY + 9, bx + 68.0f, curY + 39),
            st.processSortDesc ? L"↓ Desc" : L"↑ Asc",
            st.activeTheme, st.config->typography, in, false, false, false, 8.4f)) {
        st.processSortDesc = !st.processSortDesc;
    }

    std::wstring matchCount = st.processGroupByApp
        ? (std::to_wstring(groups.size()) + L" apps (" + std::to_wstring(filtered.size()) + L" procs)")
        : (std::to_wstring(filtered.size()) + L" processes");
    UiToolkit::DrawLabel(rt, matchCount, D2D1::RectF(bx + 76.0f, curY + 9, x + w - 14.0f, curY + 39),
        st.activeTheme.palette.secondaryText, ds, 8.8f, 500, DWRITE_TEXT_ALIGNMENT_TRAILING);
    curY += 58.0f;

    // 4. Selected App Group or Single Process Action Bar
    const ProcessGroup* selectedGroup = nullptr;
    if (st.processGroupByApp && !st.selectedProcessGroupKey.empty()) {
        for (const auto& g : groups) {
            if (g.groupKey == st.selectedProcessGroupKey) {
                selectedGroup = &g;
                break;
            }
        }
    }
    const ProcessEntry* selectedEntry = nullptr;
    if (st.selectedProcessPid != 0) {
        for (const auto& e : ps.processes) {
            if (e.pid == st.selectedProcessPid) {
                selectedEntry = &e;
                break;
            }
        }
    }

    static std::unordered_set<uint32_t> s_suspendedPids;
    static std::unordered_map<uint32_t, int> s_prioIdxMap;
    static const DWORD kPrioClasses[] = {NORMAL_PRIORITY_CLASS, ABOVE_NORMAL_PRIORITY_CLASS, HIGH_PRIORITY_CLASS, BELOW_NORMAL_PRIORITY_CLASS, IDLE_PRIORITY_CLASS};
    static const wchar_t* kPrioNames[] = {L"Prio: Normal", L"Prio: Above", L"Prio: High", L"Prio: Below", L"Prio: Idle"};

    D2D1_RECT_F selCard = D2D1::RectF(x, curY, x + w, curY + 48.0f);
    UiToolkit::DrawCard(rt, selCard, st.activeTheme, false, (selectedGroup != nullptr || selectedEntry != nullptr));
    if (selectedGroup && selectedGroup->members.size() > 1) {
        const uint32_t priPid = selectedGroup->primaryPid;
        const bool isSusp = (s_suspendedPids.find(priPid) != s_suspendedPids.end());
        const int prioIdx = s_prioIdxMap[priPid] % 5;

        std::wstring selTxt = selectedGroup->displayName + L" (" + std::to_wstring(selectedGroup->members.size()) +
            L" procs \u00B7 PID " + std::to_wstring(priPid) + L")";
        if (!selectedGroup->primaryExePath.empty()) selTxt += L"  \u2014  " + selectedGroup->primaryExePath;
        UiToolkit::DrawLabel(rt, selTxt, D2D1::RectF(x + 14, curY + 8, x + w - 444, curY + 40),
            st.activeTheme.palette.foreground, ds, 8.7f, 500);

        if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 436, curY + 9, x + w - 342, curY + 39),
                L"Folder", st.activeTheme, st.config->typography, in, false, false, false, 8.2f)) {
            if (selectedGroup->primaryExePath.empty()) {
                st.statusBanner = L"No file path for this app.";
            } else {
                std::wstring params = L"/select,\"" + selectedGroup->primaryExePath + L"\"";
                ShellExecuteW(nullptr, L"open", L"explorer.exe", params.c_str(), nullptr, SW_SHOWNORMAL);
            }
        }
        if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 336, curY + 9, x + w - 234, curY + 39),
                kPrioNames[prioIdx], st.activeTheme, st.config->typography, in, false, false, false, 8.2f)) {
            int nextIdx = (prioIdx + 1) % 5;
            std::wstring err;
            if (ProcessMonitor::SetProcessPriorityByPid(priPid, kPrioClasses[nextIdx], err)) {
                s_prioIdxMap[priPid] = nextIdx;
                st.statusBanner = selectedGroup->displayName + L": priority updated.";
            } else st.statusBanner = err;
        }
        if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 228, curY + 9, x + w - 132, curY + 39),
                isSusp ? L"Resume" : L"Pause", st.activeTheme, st.config->typography, in, isSusp, isSusp, false, 8.4f)) {
            std::wstring err;
            if (ProcessMonitor::SuspendOrResumeProcessByPid(priPid, !isSusp, err)) {
                if (isSusp) s_suspendedPids.erase(priPid); else s_suspendedPids.insert(priPid);
                st.statusBanner = selectedGroup->displayName + (isSusp ? L": resumed." : L": suspended.");
            } else st.statusBanner = err;
        }

        std::wstring btnLbl = L"End All (" + std::to_wstring(selectedGroup->members.size()) + L")";
        if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 124, curY + 9, x + w - 12, curY + 39),
                btnLbl, st.activeTheme, st.config->typography, in, false, false, true, 8.6f)) {
            std::vector<uint32_t> pids;
            pids.reserve(selectedGroup->members.size());
            for (const auto& m : selectedGroup->members) pids.push_back(m.pid);
            uint32_t killed = 0, failed = 0;
            std::wstring summary;
            ProcessMonitor::TerminateProcessGroup(pids, selectedGroup->primaryPid, killed, failed, summary);
            st.statusBanner = selectedGroup->displayName + L": " + summary;
            st.selectedProcessGroupKey.clear();
            st.selectedProcessPid = 0;
            if (st.onRequestProcessRefresh) st.onRequestProcessRefresh();
        }
    } else if (selectedEntry) {
        const uint32_t pid = selectedEntry->pid;
        const bool isSusp = (s_suspendedPids.find(pid) != s_suspendedPids.end());
        const int prioIdx = s_prioIdxMap[pid] % 5;

        std::wstring selTxt = selectedEntry->name + L" (PID " + std::to_wstring(pid) + L")";
        if (!selectedEntry->exePath.empty()) selTxt += L"  \u2014  " + selectedEntry->exePath;
        UiToolkit::DrawLabel(rt, selTxt, D2D1::RectF(x + 14, curY + 8, x + w - 506, curY + 40),
            st.activeTheme.palette.foreground, ds, 8.7f, 500);

        if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 498, curY + 9, x + w - 430, curY + 39),
                L"Copy", st.activeTheme, st.config->typography, in, false, false, false, 8.2f)) {
            std::wstring details = L"Name: " + selectedEntry->name + L"\nPID: " + std::to_wstring(pid) +
                L"\nPath: " + selectedEntry->exePath +
                L"\nCPU: " + FormatPercent(selectedEntry->cpuPct, 1) +
                L"\nMemory: " + FormatBytes(selectedEntry->workingSetBytes, 1) +
                L"\nThreads: " + std::to_wstring(selectedEntry->threadCount);
            CopyTextToClipboard(details);
            st.statusBanner = L"Process details copied to the clipboard.";
        }
        if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 424, curY + 9, x + w - 338, curY + 39),
                L"Folder", st.activeTheme, st.config->typography, in, false, false, false, 8.2f)) {
            if (selectedEntry->exePath.empty()) {
                st.statusBanner = L"No file path for this process.";
            } else {
                std::wstring params = L"/select,\"" + selectedEntry->exePath + L"\"";
                ShellExecuteW(nullptr, L"open", L"explorer.exe", params.c_str(), nullptr, SW_SHOWNORMAL);
            }
        }
        if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 328, curY + 9, x + w - 226, curY + 39),
                kPrioNames[prioIdx], st.activeTheme, st.config->typography, in, false, false, false, 8.2f)) {
            int nextIdx = (prioIdx + 1) % 5;
            std::wstring err;
            if (ProcessMonitor::SetProcessPriorityByPid(pid, kPrioClasses[nextIdx], err)) {
                s_prioIdxMap[pid] = nextIdx;
                st.statusBanner = selectedEntry->name + L": priority updated.";
            } else st.statusBanner = err;
        }
        if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 220, curY + 9, x + w - 124, curY + 39),
                isSusp ? L"Resume" : L"Pause", st.activeTheme, st.config->typography, in, isSusp, isSusp, false, 8.4f)) {
            std::wstring err;
            if (ProcessMonitor::SuspendOrResumeProcessByPid(pid, !isSusp, err)) {
                if (isSusp) s_suspendedPids.erase(pid); else s_suspendedPids.insert(pid);
                st.statusBanner = selectedEntry->name + (isSusp ? L": resumed." : L": suspended.");
            } else st.statusBanner = err;
        }
        if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 116, curY + 9, x + w - 12, curY + 39),
                L"End Task", st.activeTheme, st.config->typography, in, false, false, true, 8.8f)) {
            std::wstring err;
            if (ProcessMonitor::TerminateProcessByPid(pid, err)) {
                st.statusBanner = L"Ended " + selectedEntry->name + L" (PID " + std::to_wstring(pid) + L").";
                st.selectedProcessPid = 0;
                if (st.onRequestProcessRefresh) st.onRequestProcessRefresh();
            } else {
                st.statusBanner = err;
            }
        }
    } else {
        UiToolkit::DrawLabel(rt,
            st.processGroupByApp
                ? L"Click an app to manage Priority / Pause / End All, or click \u25B8 to expand child processes."
                : L"Click a process row to manage Priority / Pause / End Task.",
            D2D1::RectF(x + 14, curY + 8, x + w - 14, curY + 40),
            st.activeTheme.palette.secondaryText, ds, 8.9f, 400);
    }
    curY += 58.0f;

    // 5. Build visual rows (grouped or flat, up to 70 rows)
    struct DisplayRow {
        bool isGroup = false;
        const ProcessGroup* group = nullptr;
        const ProcessEntry* entry = nullptr;
        bool isChild = false;
        bool isParentMember = false;
        int depth = 0;
    };
    std::vector<DisplayRow> rows;
    rows.reserve(72);

    if (st.processTreeMode) {
        std::unordered_map<uint32_t, const ProcessEntry*> byPid;
        byPid.reserve(filtered.size());
        for (const auto& e : filtered) byPid[e.pid] = &e;
        std::unordered_map<uint32_t, std::vector<const ProcessEntry*>> children;
        std::vector<const ProcessEntry*> roots;
        for (const auto& e : filtered) {
            const auto it = byPid.find(e.parentPid);
            if (e.parentPid != 0 && e.parentPid != e.pid && it != byPid.end()) {
                children[e.parentPid].push_back(&e);
            } else {
                roots.push_back(&e);
            }
        }
        std::unordered_set<uint32_t> visited;
        auto addNode = [&](auto&& self, const ProcessEntry* e, int depth) -> void {
            if (rows.size() >= 65 || visited.count(e->pid)) return;
            visited.insert(e->pid);
            rows.push_back({false, nullptr, e, depth > 0, false, depth});
            const auto kt = children.find(e->pid);
            if (kt != children.end()) {
                auto kids = kt->second;
                std::sort(kids.begin(), kids.end(), [](const ProcessEntry* a, const ProcessEntry* b) {
                    if (a->cpuPct != b->cpuPct) return a->cpuPct > b->cpuPct;
                    return a->workingSetBytes > b->workingSetBytes;
                });
                for (const auto* k : kids) {
                    self(self, k, depth + 1);
                }
            }
        };
        for (const auto* r : roots) {
            if (rows.size() >= 65) break;
            addNode(addNode, r, 0);
        }
    } else if (st.processGroupByApp) {
        const size_t maxGroups = std::min<size_t>(groups.size(), 60);
        for (size_t gi = 0; gi < maxGroups && rows.size() < 90; ++gi) {
            const auto& g = groups[gi];
            rows.push_back({true, &g, &g.members.front(), false, true});
            if (g.members.size() > 1 && st.expandedProcessGroups.find(g.groupKey) != st.expandedProcessGroups.end()) {
                for (const auto& m : g.members) {
                    if (rows.size() >= 90) break;
                    rows.push_back({false, &g, &m, true, m.pid == g.primaryPid});
                }
            }
        }
    } else {
        const size_t maxFlat = std::min<size_t>(filtered.size(), 65);
        for (size_t fi = 0; fi < maxFlat; ++fi) {
            rows.push_back({false, nullptr, &filtered[fi], false, false});
        }
    }

    const float headerH = 34.0f;
    const float rowH = 32.0f;
    const float tableH = headerH + 10.0f + std::max<size_t>(1, rows.size()) * rowH;
    D2D1_RECT_F tblCard = D2D1::RectF(x, curY, x + w, curY + tableH);
    UiToolkit::DrawCard(rt, tblCard, st.activeTheme);

    // Column layout
    const float colNameW = std::max(140.0f, w - 548.0f);
    const float xName = x + 14.0f;
    const float xPid  = xName + colNameW;
    const float xCpu  = xPid + 60.0f;
    const float xRam  = xCpu + 72.0f;
    const float xIo   = xRam + 82.0f;
    const float xThr  = xIo + 88.0f;
    const float xNet  = xThr + 58.0f;
    const float xAct  = x + w - 82.0f;

    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> br;
    rt->CreateSolidColorBrush(ToD2D(st.activeTheme.palette.surfaceAlt), &br);
    rt->FillRoundedRectangle(D2D1::RoundedRect(
        D2D1::RectF(x + 4, curY + 4, x + w - 4, curY + headerH), 6.0f, 6.0f), br.Get());

    auto headerSortClick = [&](const D2D1_RECT_F& r, const wchar_t* lbl, ProcessSortBy sb, DWRITE_TEXT_ALIGNMENT align) {
        bool active = (st.processSortBy == sb);
        std::wstring txt = lbl;
        if (active) txt += (st.processSortDesc ? L" ↓" : L" ↑");
        UiToolkit::DrawLabel(rt, txt, r, active ? st.activeTheme.palette.accent : st.activeTheme.palette.secondaryText,
            ds, 8.8f, 600, align);
        if (!in.consumed && in.mouseJustReleased &&
            in.mouseX >= r.left && in.mouseX <= r.right && in.mouseY >= r.top && in.mouseY <= r.bottom) {
            in.consumed = true;
            if (st.processSortBy == sb) st.processSortDesc = !st.processSortDesc;
            else {
                st.processSortBy = sb;
                st.processSortDesc = (sb != ProcessSortBy::Name && sb != ProcessSortBy::Pid);
            }
        }
    };

    headerSortClick(D2D1::RectF(xName, curY + 4, xPid - 4, curY + headerH),
        st.processGroupByApp ? L"App / Process" : L"Process", ProcessSortBy::Name, DWRITE_TEXT_ALIGNMENT_LEADING);
    headerSortClick(D2D1::RectF(xPid, curY + 4, xCpu - 4, curY + headerH), L"PID", ProcessSortBy::Pid, DWRITE_TEXT_ALIGNMENT_TRAILING);
    headerSortClick(D2D1::RectF(xCpu, curY + 4, xRam - 4, curY + headerH), L"CPU", ProcessSortBy::Cpu, DWRITE_TEXT_ALIGNMENT_TRAILING);
    headerSortClick(D2D1::RectF(xRam, curY + 4, xIo - 4, curY + headerH), L"Memory", ProcessSortBy::Memory, DWRITE_TEXT_ALIGNMENT_TRAILING);
    headerSortClick(D2D1::RectF(xIo, curY + 4, xThr - 4, curY + headerH), L"Disk I/O", ProcessSortBy::DiskIo, DWRITE_TEXT_ALIGNMENT_TRAILING);
    UiToolkit::DrawLabel(rt, L"Thr", D2D1::RectF(xThr, curY + 4, xNet - 4, curY + headerH),
        st.activeTheme.palette.secondaryText, ds, 8.8f, 600, DWRITE_TEXT_ALIGNMENT_TRAILING);
    UiToolkit::DrawLabel(rt, L"Net", D2D1::RectF(xNet, curY + 4, xAct - 6, curY + headerH),
        st.activeTheme.palette.secondaryText, ds, 8.8f, 600, DWRITE_TEXT_ALIGNMENT_TRAILING);
    UiToolkit::DrawLabel(rt, L"Action", D2D1::RectF(xAct, curY + 4, x + w - 12, curY + headerH),
        st.activeTheme.palette.secondaryText, ds, 8.8f, 600, DWRITE_TEXT_ALIGNMENT_CENTER);

    float ry = curY + headerH + 4.0f;
    if (rows.empty()) {
        UiToolkit::DrawLabel(rt,
            st.processSearchQuery.empty() ? L"No processes match the current filter."
                                          : (L"No apps or processes matching \"" + st.processSearchQuery + L"\"."),
            D2D1::RectF(xName, ry, x + w - 14, ry + rowH), st.activeTheme.palette.secondaryText, ds, 9.2f, 400);
    }

    for (size_t i = 0; i < rows.size(); ++i) {
        const auto& r = rows[i];
        D2D1_RECT_F rowRc = D2D1::RectF(x + 6, ry, x + w - 6, ry + rowH - 2);
        const bool isSel = r.isGroup
            ? (st.selectedProcessGroupKey == r.group->groupKey)
            : (r.entry->pid == st.selectedProcessPid && st.selectedProcessGroupKey.empty());
        const bool isHov = !in.consumed && in.mouseX >= rowRc.left && in.mouseX <= rowRc.right &&
                           in.mouseY >= rowRc.top && in.mouseY <= rowRc.bottom;

        if (isSel || isHov || (i % 2 == 1)) {
            ColorRGBA bg = isSel ? st.activeTheme.palette.selection
                : (isHov ? st.activeTheme.palette.hover.WithOpacity(0.55f)
                         : st.activeTheme.palette.surfaceAlt.WithOpacity(r.isChild ? 0.30f : 0.45f));
            rt->CreateSolidColorBrush(ToD2D(bg), &br);
            rt->FillRoundedRectangle(D2D1::RoundedRect(rowRc, 4.0f, 4.0f), br.Get());
        }

        const float midY = (rowRc.top + rowRc.bottom) * 0.5f;

        if (r.isGroup) {
            const ProcessGroup& g = *r.group;
            const bool multi = g.members.size() > 1;
            const bool expanded = multi && (st.expandedProcessGroups.find(g.groupKey) != st.expandedProcessGroups.end());

            D2D1_RECT_F chevRc = D2D1::RectF(xName - 2.0f, rowRc.top + 2.0f, xName + 18.0f, rowRc.bottom - 2.0f);
            bool chevClicked = false;
            if (multi) {
                UiToolkit::DrawLabel(rt, expanded ? L"▾" : L"▸", chevRc,
                    st.activeTheme.palette.accent, ds, 9.5f, 700, DWRITE_TEXT_ALIGNMENT_CENTER);
                if (!in.consumed && in.mouseJustReleased &&
                    in.mouseX >= chevRc.left && in.mouseX <= chevRc.right &&
                    in.mouseY >= chevRc.top && in.mouseY <= chevRc.bottom) {
                    if (expanded) st.expandedProcessGroups.erase(g.groupKey);
                    else st.expandedProcessGroups.insert(g.groupKey);
                    in.consumed = true;
                    chevClicked = true;
                }
            }

            const float iconLeft = xName + 20.0f;
            DrawAppIcon(rt, D2D1::RectF(iconLeft, midY - 8.0f, iconLeft + 16.0f, midY + 8.0f),
                g.primaryExePath, st.activeTheme.palette.accent);

            std::wstring label = g.displayName;
            if (multi) label += L"  (" + std::to_wstring(g.members.size()) + L")";
            UiToolkit::DrawLabel(rt, label, D2D1::RectF(iconLeft + 22.0f, rowRc.top, xPid - 6, rowRc.bottom),
                st.activeTheme.palette.foreground, ds, 9.2f, multi ? 600 : 500);

            UiToolkit::DrawLabel(rt, std::to_wstring(g.primaryPid), D2D1::RectF(xPid, rowRc.top, xCpu - 4, rowRc.bottom),
                st.activeTheme.palette.secondaryText, ds, 8.8f, 400, DWRITE_TEXT_ALIGNMENT_TRAILING);

            ColorRGBA cpuCol = st.activeTheme.palette.foreground;
            if (g.totalCpuPct >= 25.0) cpuCol = st.activeTheme.palette.statusCritical;
            else if (g.totalCpuPct >= 8.0) cpuCol = st.activeTheme.palette.statusWarn;
            UiToolkit::DrawLabel(rt, FormatPercent(g.totalCpuPct, 1), D2D1::RectF(xCpu, rowRc.top, xRam - 4, rowRc.bottom),
                cpuCol, ds, 9.0f, 600, DWRITE_TEXT_ALIGNMENT_TRAILING);

            UiToolkit::DrawLabel(rt, FormatBytes(g.totalWorkingSetBytes, 0), D2D1::RectF(xRam, rowRc.top, xIo - 4, rowRc.bottom),
                st.activeTheme.palette.foreground, ds, 9.0f, 500, DWRITE_TEXT_ALIGNMENT_TRAILING);

            double ioTotal = g.totalIoReadBytesPerSec + g.totalIoWriteBytesPerSec;
            UiToolkit::DrawLabel(rt, ioTotal > 1024.0 ? FormatSpeed(ioTotal, true) : L"0 K",
                D2D1::RectF(xIo, rowRc.top, xThr - 4, rowRc.bottom),
                st.activeTheme.palette.secondaryText, ds, 8.8f, 400, DWRITE_TEXT_ALIGNMENT_TRAILING);

            UiToolkit::DrawLabel(rt, std::to_wstring(g.totalThreads), D2D1::RectF(xThr, rowRc.top, xNet - 4, rowRc.bottom),
                st.activeTheme.palette.secondaryText, ds, 8.8f, 400, DWRITE_TEXT_ALIGNMENT_TRAILING);
            UiToolkit::DrawLabel(rt, g.totalNetConnections > 0 ? std::to_wstring(g.totalNetConnections) : L"-",
                D2D1::RectF(xNet, rowRc.top, xAct - 6, rowRc.bottom),
                g.totalNetConnections > 0 ? st.activeTheme.palette.accent : st.activeTheme.palette.secondaryText,
                ds, 8.8f, g.totalNetConnections > 0 ? 600 : 400, DWRITE_TEXT_ALIGNMENT_TRAILING);

            const wchar_t* btnTxt = multi ? L"End All" : L"End";
            if (UiToolkit::DrawButton(rt, D2D1::RectF(xAct + 4, rowRc.top + 3, x + w - 14, rowRc.bottom - 3),
                    btnTxt, st.activeTheme, st.config->typography, in, false, false, true, 8.2f)) {
                if (multi) {
                    std::vector<uint32_t> pids;
                    pids.reserve(g.members.size());
                    for (const auto& m : g.members) pids.push_back(m.pid);
                    uint32_t killed = 0, failed = 0;
                    std::wstring summary;
                    ProcessMonitor::TerminateProcessGroup(pids, g.primaryPid, killed, failed, summary);
                    st.statusBanner = g.displayName + L": " + summary;
                    if (st.selectedProcessGroupKey == g.groupKey) st.selectedProcessGroupKey.clear();
                } else {
                    std::wstring err;
                    if (ProcessMonitor::TerminateProcessByPid(g.primaryPid, err)) {
                        st.statusBanner = L"Ended " + g.displayName + L" (PID " + std::to_wstring(g.primaryPid) + L").";
                        if (st.selectedProcessGroupKey == g.groupKey) st.selectedProcessGroupKey.clear();
                    } else {
                        st.statusBanner = err;
                    }
                }
                if (st.onRequestProcessRefresh) st.onRequestProcessRefresh();
            } else if (!chevClicked && isHov && in.mouseJustReleased && !in.consumed) {
                st.selectedProcessGroupKey = g.groupKey;
                st.selectedProcessPid = g.primaryPid;
                in.consumed = true;
            }
        } else {
            const ProcessEntry& p = *r.entry;
            float iconLeft = xName + (r.isChild ? 26.0f : 2.0f);
            if (st.processTreeMode) {
                iconLeft = xName + 2.0f + static_cast<float>(std::min(r.depth, 8)) * 15.0f;
            } else if (r.isChild) {
                UiToolkit::DrawLabel(rt, L"└", D2D1::RectF(xName + 10.0f, rowRc.top, iconLeft, rowRc.bottom),
                    st.activeTheme.palette.secondaryText, ds, 8.8f, 400);
            }
            DrawAppIcon(rt, D2D1::RectF(iconLeft, midY - 8.0f, iconLeft + 16.0f, midY + 8.0f),
                p.exePath, st.activeTheme.palette.secondaryText);

            std::wstring rowName = (r.isChild && !st.processTreeMode)
                ? (p.name + (r.isParentMember ? L" (Parent)" : L""))
                : p.name;
            UiToolkit::DrawLabel(rt, rowName, D2D1::RectF(iconLeft + 22.0f, rowRc.top, xPid - 6, rowRc.bottom),
                (r.isChild && !st.processTreeMode) ? st.activeTheme.palette.secondaryText : st.activeTheme.palette.foreground,
                ds, (r.isChild && !st.processTreeMode) ? 8.8f : 9.2f, isSel ? 600 : (r.isParentMember ? 600 : 400));
            UiToolkit::DrawLabel(rt, std::to_wstring(p.pid), D2D1::RectF(xPid, rowRc.top, xCpu - 4, rowRc.bottom),
                st.activeTheme.palette.secondaryText, ds, 8.8f, 400, DWRITE_TEXT_ALIGNMENT_TRAILING);

            ColorRGBA cpuCol = st.activeTheme.palette.foreground;
            if (p.cpuPct >= 25.0) cpuCol = st.activeTheme.palette.statusCritical;
            else if (p.cpuPct >= 8.0) cpuCol = st.activeTheme.palette.statusWarn;
            UiToolkit::DrawLabel(rt, FormatPercent(p.cpuPct, 1), D2D1::RectF(xCpu, rowRc.top, xRam - 4, rowRc.bottom),
                cpuCol, ds, 9.0f, 600, DWRITE_TEXT_ALIGNMENT_TRAILING);

            UiToolkit::DrawLabel(rt, FormatBytes(p.workingSetBytes, 0), D2D1::RectF(xRam, rowRc.top, xIo - 4, rowRc.bottom),
                st.activeTheme.palette.foreground, ds, 9.0f, 500, DWRITE_TEXT_ALIGNMENT_TRAILING);

            double ioTotal = p.ioReadBytesPerSec + p.ioWriteBytesPerSec;
            UiToolkit::DrawLabel(rt, ioTotal > 1024.0 ? FormatSpeed(ioTotal, true) : L"0 K",
                D2D1::RectF(xIo, rowRc.top, xThr - 4, rowRc.bottom),
                st.activeTheme.palette.secondaryText, ds, 8.8f, 400, DWRITE_TEXT_ALIGNMENT_TRAILING);

            UiToolkit::DrawLabel(rt, std::to_wstring(p.threadCount), D2D1::RectF(xThr, rowRc.top, xNet - 4, rowRc.bottom),
                st.activeTheme.palette.secondaryText, ds, 8.8f, 400, DWRITE_TEXT_ALIGNMENT_TRAILING);
            UiToolkit::DrawLabel(rt, p.netConnections > 0 ? std::to_wstring(p.netConnections) : L"-",
                D2D1::RectF(xNet, rowRc.top, xAct - 6, rowRc.bottom),
                p.netConnections > 0 ? st.activeTheme.palette.accent : st.activeTheme.palette.secondaryText,
                ds, 8.8f, p.netConnections > 0 ? 600 : 400, DWRITE_TEXT_ALIGNMENT_TRAILING);

            if (UiToolkit::DrawButton(rt, D2D1::RectF(xAct + 4, rowRc.top + 3, x + w - 14, rowRc.bottom - 3),
                    L"End", st.activeTheme, st.config->typography, in, false, false, true, 8.2f)) {
                std::wstring err;
                if (ProcessMonitor::TerminateProcessByPid(p.pid, err)) {
                    st.statusBanner = L"Ended " + p.name + L" (PID " + std::to_wstring(p.pid) + L").";
                    if (st.selectedProcessPid == p.pid) st.selectedProcessPid = 0;
                    if (st.onRequestProcessRefresh) st.onRequestProcessRefresh();
                } else {
                    st.statusBanner = err;
                }
            } else if (isHov && in.mouseJustReleased && !in.consumed) {
                st.selectedProcessGroupKey.clear();
                st.selectedProcessPid = p.pid;
                in.consumed = true;
            }
        }

        ry += rowH;
    }

    return curY + tableH;
}

float DashboardPages::RenderPower(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState& in) {
    const auto& pw = st.snapshot->power;
    const auto& ds = st.config->typography.ResolveFor(FontTarget::Dashboard);
    DrawHeader(rt, x, y, w - 210.0f, L"Power Consumption",
        L"Real-time CPU RAPL, GPU NVML, Battery, and System power draw (measured sensors only)", st);
    if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 322.0f, y + 6.0f, x + w - 212.0f, y + 38.0f),
            st.config->general.keepAwake ? L"Keep Awake: On" : L"Keep Awake: Off",
            st.activeTheme, st.config->typography, in, false, st.config->general.keepAwake, false, 8.2f)) {
        st.config->general.keepAwake = !st.config->general.keepAwake;
        st.statusBanner = st.config->general.keepAwake
            ? L"Keep awake enabled. ByteOn will ask Windows to stay on."
            : L"Keep awake disabled.";
        if (st.onConfigChanged) st.onConfigChanged();
    }
    std::wstring recLabel = st.isRecordingBenchmark
        ? (L"Stop & Save (" + std::to_wstring(st.recordedBenchmarkSamples) + L")")
        : L"Record Benchmark (CSV)";
    if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 202.0f, y + 6.0f, x + w, y + 38.0f),
            recLabel, st.activeTheme, st.config->typography, in, !st.isRecordingBenchmark, false, st.isRecordingBenchmark, 8.6f)) {
        if (st.onToggleBenchmarkRecord) st.onToggleBenchmarkRecord();
    }
    float curY = y + 54.0f;

    // 1. 3-Column Hero Cards (CPU Power | GPU Power | Total System Power)
    const float gap = 14.0f;
    const float cardW = (w - gap * 2.0f) / 3.0f;
    const float cardH = 112.0f;

    // Card 1: CPU Power
    {
        D2D1_RECT_F rc = D2D1::RectF(x, curY, x + cardW, curY + cardH);
        UiToolkit::DrawCard(rt, rc, st.activeTheme);
        UiToolkit::DrawLabel(rt, L"CPU Package Power", D2D1::RectF(rc.left + 16, rc.top + 12, rc.right - 16, rc.top + 32),
            st.activeTheme.palette.secondaryText, ds, 9.5f, 600);
        UiToolkit::DrawLabel(rt, pw.cpuPackageWatts ? FormatWatts(*pw.cpuPackageWatts, 1) : L"N/A",
            D2D1::RectF(rc.left + 16, rc.top + 34, rc.right - 16, rc.top + 68),
            st.activeTheme.palette.cpuGraph, ds, 20.0f, 700);
        std::wstring sub = pw.cpuCoresWatts ? (L"Cores: " + FormatWatts(*pw.cpuCoresWatts, 1)) : L"RAPL EMI";
        if (pw.dramWatts) sub += L" · DRAM: " + FormatWatts(*pw.dramWatts, 1);
        else if (pw.igpuWatts) sub += L" · iGPU: " + FormatWatts(*pw.igpuWatts, 1);
        UiToolkit::DrawLabel(rt, sub, D2D1::RectF(rc.left + 16, rc.top + 74, rc.right - 16, rc.bottom - 10),
            st.activeTheme.palette.secondaryText, ds, 8.6f, 400);
    }

    // Card 2: GPU Power
    {
        D2D1_RECT_F rc = D2D1::RectF(x + cardW + gap, curY, x + cardW * 2.0f + gap, curY + cardH);
        UiToolkit::DrawCard(rt, rc, st.activeTheme);
        UiToolkit::DrawLabel(rt, L"GPU Power Draw", D2D1::RectF(rc.left + 16, rc.top + 12, rc.right - 16, rc.top + 32),
            st.activeTheme.palette.secondaryText, ds, 9.5f, 600);
        UiToolkit::DrawLabel(rt, pw.gpuWatts ? FormatWatts(*pw.gpuWatts, 1) : L"N/A",
            D2D1::RectF(rc.left + 16, rc.top + 34, rc.right - 16, rc.top + 68),
            st.activeTheme.palette.gpuGraph, ds, 20.0f, 700);
        std::wstring sub = !pw.gpuPowerSource.empty() ? pw.gpuPowerSource
            : (pw.gpuWatts ? L"Measured GPU Power"
            : (pw.gpuPowerLimitWatts ? (L"No board power sensor (Limit " + FormatWatts(*pw.gpuPowerLimitWatts, 0) + L")")
                                     : L"No GPU power telemetry exposed"));
        UiToolkit::DrawLabel(rt, sub, D2D1::RectF(rc.left + 16, rc.top + 74, rc.right - 16, rc.bottom - 10),
            st.activeTheme.palette.secondaryText, ds, 8.2f, 400);
    }

    // Card 3: Total System Power
    {
        D2D1_RECT_F rc = D2D1::RectF(x + (cardW + gap) * 2.0f, curY, x + w, curY + cardH);
        UiToolkit::DrawCard(rt, rc, st.activeTheme, false, true);
        UiToolkit::DrawLabel(rt, L"Total System Power", D2D1::RectF(rc.left + 16, rc.top + 12, rc.right - 16, rc.top + 32),
            st.activeTheme.palette.secondaryText, ds, 9.5f, 600);
        UiToolkit::DrawLabel(rt, pw.totalSystemWatts ? FormatWatts(*pw.totalSystemWatts, 1) : L"N/A",
            D2D1::RectF(rc.left + 16, rc.top + 34, rc.right - 16, rc.top + 68),
            st.activeTheme.palette.statusWarn, ds, 20.0f, 700);
        std::wstring srcLine = pw.totalSourceLabel.empty() ? L"No total power sensor active" : pw.totalSourceLabel;
        UiToolkit::DrawLabel(rt, srcLine, D2D1::RectF(rc.left + 16, rc.top + 70, rc.right - 16, rc.top + 88),
            st.activeTheme.palette.secondaryText, ds, 8.2f, 400);
        wchar_t whBuf[48];
        std::swprintf(whBuf, std::size(whBuf), L"Session Energy: %.3f Wh", pw.sessionEnergyWh);
        UiToolkit::DrawLabel(rt, whBuf, D2D1::RectF(rc.left + 16, rc.top + 88, rc.right - 16, rc.bottom - 6),
            st.activeTheme.palette.secondaryText, ds, 8.2f, 400);
    }
    curY += cardH + 14.0f;

    // 2. Multi-Series Power History Graph
    auto totV = st.snapshot->history.totalPowerW.ToVector(120);
    auto cpuV = st.snapshot->history.cpuPowerW.ToVector(120);
    auto gpuV = st.snapshot->history.gpuPowerW.ToVector(120);
    float maxW = 25.0f;
    for (float v : totV) maxW = std::max(maxW, v * 1.25f);
    for (float v : cpuV) maxW = std::max(maxW, v * 1.25f);
    for (float v : gpuV) maxW = std::max(maxW, v * 1.25f);

    D2D1_RECT_F gCard = D2D1::RectF(x, curY, x + w, curY + 205.0f);
    UiToolkit::DrawCard(rt, gCard, st.activeTheme);
    UiToolkit::DrawLabel(rt, L"Power Consumption History (Watts)", D2D1::RectF(x + 18, curY + 12, x + w * 0.55f, curY + 34),
        st.activeTheme.palette.foreground, ds, 11.0f, 600);
    UiToolkit::DrawLabel(rt, L"Total (Amber)  •  CPU (Blue)  •  GPU (Cyan)",
        D2D1::RectF(x + w * 0.55f, curY + 12, x + w - 18, curY + 34),
        st.activeTheme.palette.secondaryText, ds, 8.8f, 500, DWRITE_TEXT_ALIGNMENT_TRAILING);

    GraphRenderConfig powerGc = st.config->graphs;
    if (st.config->monitoring.lowEndMode) {
        powerGc.smoothCurves = false;
        powerGc.gradientFill = false;
    }
    GraphRenderer::Draw(rt, D2D1::RectF(x + 18, curY + 42, x + w - 18, curY + 190),
        {{totV, st.activeTheme.palette.statusWarn},
         {cpuV, st.activeTheme.palette.cpuGraph},
         {gpuV, st.activeTheme.palette.gpuGraph}},
        0.0f, maxW, powerGc, st.activeTheme, false);
    curY += 220.0f;

    // 3. Hardware Power Rails & Sources Table
    const size_t railRows = std::max<size_t>(1, pw.rails.size());
    const float railCardH = 48.0f + static_cast<float>(railRows) * 32.0f;
    UiToolkit::DrawCard(rt, D2D1::RectF(x, curY, x + w, curY + railCardH), st.activeTheme);
    UiToolkit::DrawLabel(rt, L"Hardware Power Rails & Telemetry Sources",
        D2D1::RectF(x + 18, curY + 12, x + w - 18, curY + 34),
        st.activeTheme.palette.foreground, ds, 11.0f, 600);

    float ry = curY + 42.0f;
    if (pw.rails.empty()) {
        UiToolkit::DrawLabel(rt, L"No RAPL, NVML, ACPI Power Meter, or Battery discharge sensors exposed on this system.",
            D2D1::RectF(x + 18, ry, x + w - 18, ry + 26), st.activeTheme.palette.secondaryText, ds, 9.2f, 400);
    } else {
        for (const auto& r : pw.rails) {
            UiToolkit::DrawLabel(rt, r.name, D2D1::RectF(x + 18, ry, x + w * 0.45f, ry + 26),
                st.activeTheme.palette.foreground, ds, 9.4f, 500);
            UiToolkit::DrawLabel(rt, r.source, D2D1::RectF(x + w * 0.45f, ry, x + w - 110, ry + 26),
                st.activeTheme.palette.secondaryText, ds, 9.0f, 400);
            UiToolkit::DrawLabel(rt, FormatWatts(r.watts, 2), D2D1::RectF(x + w - 108, ry, x + w - 18, ry + 26),
                st.activeTheme.palette.foreground, ds, 9.4f, 600, DWRITE_TEXT_ALIGNMENT_TRAILING);
            ry += 32.0f;
        }
    }
    return curY + railCardH;
}

} // namespace byteon
