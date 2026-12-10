#include "DashboardPages.h"
#include "../core/WinUtils.h"
#include "../graphics/D2DContext.h"
#include "../graphics/GraphRenderer.h"
#include "../monitoring/ProcessMonitor.h"

#include <wrl/client.h>
#include <algorithm>
#include <cstdio>
#include <vector>

namespace byteon {

namespace {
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
} // namespace

float DashboardPages::RenderProcesses(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState& in) {
    const auto& ps = st.snapshot->processes;
    const auto& ds = st.config->typography.ResolveFor(FontTarget::Dashboard);
    DrawHeader(rt, x, y, w, L"Processes & Task Manager",
        L"Live running applications, resource sorting by CPU/RAM/Disk I/O, and safe task termination", st);
    float curY = y + 54.0f;

    // 1. Summary Bar
    std::vector<ProcessEntry> list = ps.processes;
    if (st.processFilterMode == 1) {
        std::erase_if(list, [](const ProcessEntry& e) { return e.cpuPct < 0.1; });
    } else if (st.processFilterMode == 2) {
        std::erase_if(list, [](const ProcessEntry& e) { return e.workingSetBytes < 100ULL * 1024 * 1024; });
    }
    ProcessMonitor::SortProcesses(list, st.processSortBy, st.processSortDesc);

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

    D2D1_RECT_F sumCard = D2D1::RectF(x, curY, x + w, curY + 54.0f);
    UiToolkit::DrawCard(rt, sumCard, st.activeTheme);
    std::wstring sumLine = L"Processes: " + std::to_wstring(ps.totalProcesses) +
        L"   •   Threads: " + std::to_wstring(ps.totalThreads) +
        L"   •   Top CPU: " + topCpu +
        L"   •   Top RAM: " + topRam;
    UiToolkit::DrawLabel(rt, sumLine, D2D1::RectF(x + 16, curY + 8, x + w - 16, curY + 46),
        st.activeTheme.palette.foreground, ds, 9.6f, 600);
    curY += 66.0f;

    // 2. Sort & Filter Controls
    D2D1_RECT_F ctrlCard = D2D1::RectF(x, curY, x + w, curY + 52.0f);
    UiToolkit::DrawCard(rt, ctrlCard, st.activeTheme);
    UiToolkit::DrawLabel(rt, L"Sort:", D2D1::RectF(x + 14, curY + 11, x + 56, curY + 41),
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
        if (UiToolkit::DrawButton(rt, D2D1::RectF(bx, curY + 11, bx + so.btnW, curY + 41),
                so.label, st.activeTheme, st.config->typography, in, false, active, false, 8.6f)) {
            if (st.processSortBy == so.mode) st.processSortDesc = !st.processSortDesc;
            else {
                st.processSortBy = so.mode;
                st.processSortDesc = (so.mode != ProcessSortBy::Name && so.mode != ProcessSortBy::Pid);
            }
        }
        bx += so.btnW + 6.0f;
    }

    if (UiToolkit::DrawButton(rt, D2D1::RectF(bx, curY + 11, bx + 68.0f, curY + 41),
            st.processSortDesc ? L"↓ Desc" : L"↑ Asc",
            st.activeTheme, st.config->typography, in, false, false, false, 8.4f)) {
        st.processSortDesc = !st.processSortDesc;
    }

    // Filter pills right-aligned
    const wchar_t* fLabels[] = {L"All", L"Active", L">100MB"};
    float fx = x + w - 14.0f - (54.0f + 62.0f + 68.0f + 12.0f);
    float fWidths[] = {54.0f, 62.0f, 68.0f};
    for (int i = 0; i < 3; ++i) {
        if (UiToolkit::DrawButton(rt, D2D1::RectF(fx, curY + 11, fx + fWidths[i], curY + 41),
                fLabels[i], st.activeTheme, st.config->typography, in, false, st.processFilterMode == i, false, 8.4f)) {
            st.processFilterMode = i;
        }
        fx += fWidths[i] + 6.0f;
    }
    curY += 64.0f;

    // 3. Selected Process Action Bar
    const ProcessEntry* selectedEntry = nullptr;
    for (const auto& e : ps.processes) {
        if (e.pid == st.selectedProcessPid) {
            selectedEntry = &e;
            break;
        }
    }

    D2D1_RECT_F selCard = D2D1::RectF(x, curY, x + w, curY + 48.0f);
    UiToolkit::DrawCard(rt, selCard, st.activeTheme, false, selectedEntry != nullptr);
    if (selectedEntry) {
        std::wstring selTxt = selectedEntry->name + L" (PID " + std::to_wstring(selectedEntry->pid) + L")";
        if (!selectedEntry->exePath.empty()) selTxt += L"  —  " + selectedEntry->exePath;
        UiToolkit::DrawLabel(rt, selTxt, D2D1::RectF(x + 14, curY + 8, x + w - 126, curY + 40),
            st.activeTheme.palette.foreground, ds, 8.8f, 500);
        if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 116, curY + 9, x + w - 12, curY + 39),
                L"End Task", st.activeTheme, st.config->typography, in, false, false, true, 8.8f)) {
            std::wstring err;
            if (ProcessMonitor::TerminateProcessByPid(selectedEntry->pid, err)) {
                st.statusBanner = L"Ended " + selectedEntry->name + L" (PID " + std::to_wstring(selectedEntry->pid) + L").";
                st.selectedProcessPid = 0;
            } else {
                st.statusBanner = err;
            }
        }
    } else {
        UiToolkit::DrawLabel(rt, L"Click a process row to inspect its executable path or click End to close an application.",
            D2D1::RectF(x + 14, curY + 8, x + w - 14, curY + 40),
            st.activeTheme.palette.secondaryText, ds, 9.0f, 400);
    }
    curY += 60.0f;

    // 4. Process Table
    const size_t maxRows = std::min<size_t>(list.size(), 60);
    const float headerH = 34.0f;
    const float rowH = 32.0f;
    const float tableH = headerH + 10.0f + std::max<size_t>(1, maxRows) * rowH;
    D2D1_RECT_F tblCard = D2D1::RectF(x, curY, x + w, curY + tableH);
    UiToolkit::DrawCard(rt, tblCard, st.activeTheme);

    // Column layout
    const float colNameW = std::max(140.0f, w - 488.0f);
    const float xName = x + 14.0f;
    const float xPid  = xName + colNameW;
    const float xCpu  = xPid + 64.0f;
    const float xRam  = xCpu + 76.0f;
    const float xIo   = xRam + 88.0f;
    const float xThr  = xIo + 98.0f;
    const float xAct  = x + w - 74.0f;

    // Table Header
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

    headerSortClick(D2D1::RectF(xName, curY + 4, xPid - 4, curY + headerH), L"Process", ProcessSortBy::Name, DWRITE_TEXT_ALIGNMENT_LEADING);
    headerSortClick(D2D1::RectF(xPid, curY + 4, xCpu - 4, curY + headerH), L"PID", ProcessSortBy::Pid, DWRITE_TEXT_ALIGNMENT_TRAILING);
    headerSortClick(D2D1::RectF(xCpu, curY + 4, xRam - 4, curY + headerH), L"CPU", ProcessSortBy::Cpu, DWRITE_TEXT_ALIGNMENT_TRAILING);
    headerSortClick(D2D1::RectF(xRam, curY + 4, xIo - 4, curY + headerH), L"Memory", ProcessSortBy::Memory, DWRITE_TEXT_ALIGNMENT_TRAILING);
    headerSortClick(D2D1::RectF(xIo, curY + 4, xThr - 4, curY + headerH), L"Disk I/O", ProcessSortBy::DiskIo, DWRITE_TEXT_ALIGNMENT_TRAILING);
    UiToolkit::DrawLabel(rt, L"Threads", D2D1::RectF(xThr, curY + 4, xAct - 6, curY + headerH),
        st.activeTheme.palette.secondaryText, ds, 8.8f, 600, DWRITE_TEXT_ALIGNMENT_TRAILING);
    UiToolkit::DrawLabel(rt, L"Action", D2D1::RectF(xAct, curY + 4, x + w - 12, curY + headerH),
        st.activeTheme.palette.secondaryText, ds, 8.8f, 600, DWRITE_TEXT_ALIGNMENT_CENTER);

    float ry = curY + headerH + 4.0f;
    if (maxRows == 0) {
        UiToolkit::DrawLabel(rt, L"No processes match the current filter.",
            D2D1::RectF(xName, ry, x + w - 14, ry + rowH), st.activeTheme.palette.secondaryText, ds, 9.2f, 400);
    }

    for (size_t i = 0; i < maxRows; ++i) {
        const auto& p = list[i];
        D2D1_RECT_F rowRc = D2D1::RectF(x + 6, ry, x + w - 6, ry + rowH - 2);
        const bool isSel = (p.pid == st.selectedProcessPid);
        const bool isHov = !in.consumed && in.mouseX >= rowRc.left && in.mouseX <= rowRc.right &&
                           in.mouseY >= rowRc.top && in.mouseY <= rowRc.bottom;

        if (isSel || isHov || (i % 2 == 1)) {
            ColorRGBA bg = isSel ? st.activeTheme.palette.selection
                : (isHov ? st.activeTheme.palette.hover.WithOpacity(0.55f)
                         : st.activeTheme.palette.surfaceAlt.WithOpacity(0.45f));
            rt->CreateSolidColorBrush(ToD2D(bg), &br);
            rt->FillRoundedRectangle(D2D1::RoundedRect(rowRc, 4.0f, 4.0f), br.Get());
        }

        UiToolkit::DrawLabel(rt, p.name, D2D1::RectF(xName, rowRc.top, xPid - 6, rowRc.bottom),
            st.activeTheme.palette.foreground, ds, 9.2f, isSel ? 600 : 500);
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

        UiToolkit::DrawLabel(rt, std::to_wstring(p.threadCount), D2D1::RectF(xThr, rowRc.top, xAct - 6, rowRc.bottom),
            st.activeTheme.palette.secondaryText, ds, 8.8f, 400, DWRITE_TEXT_ALIGNMENT_TRAILING);

        if (UiToolkit::DrawButton(rt, D2D1::RectF(xAct + 4, rowRc.top + 3, x + w - 14, rowRc.bottom - 3),
                L"End", st.activeTheme, st.config->typography, in, false, false, true, 8.2f)) {
            std::wstring err;
            if (ProcessMonitor::TerminateProcessByPid(p.pid, err)) {
                st.statusBanner = L"Ended " + p.name + L" (PID " + std::to_wstring(p.pid) + L").";
                if (st.selectedProcessPid == p.pid) st.selectedProcessPid = 0;
            } else {
                st.statusBanner = err;
            }
        } else if (isHov && in.mouseJustReleased && !in.consumed) {
            st.selectedProcessPid = p.pid;
            in.consumed = true;
        }

        ry += rowH;
    }

    return curY + tableH;
}

float DashboardPages::RenderPower(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState&) {
    const auto& pw = st.snapshot->power;
    const auto& ds = st.config->typography.ResolveFor(FontTarget::Dashboard);
    DrawHeader(rt, x, y, w, L"Power Consumption",
        L"Real-time CPU RAPL, GPU NVML, Battery, and System power draw (measured sensors only)", st);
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
        std::wstring sub = pw.gpuWatts ? L"Measured via NVML"
            : (pw.gpuPowerLimitWatts ? (L"Sensor not exposed (Limit " + FormatWatts(*pw.gpuPowerLimitWatts, 0) + L")")
                                     : L"No GPU power telemetry exposed");
        UiToolkit::DrawLabel(rt, sub, D2D1::RectF(rc.left + 16, rc.top + 74, rc.right - 16, rc.bottom - 10),
            st.activeTheme.palette.secondaryText, ds, 8.6f, 400);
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

    GraphRenderer::Draw(rt, D2D1::RectF(x + 18, curY + 42, x + w - 18, curY + 190),
        {{totV, st.activeTheme.palette.statusWarn},
         {cpuV, st.activeTheme.palette.cpuGraph},
         {gpuV, st.activeTheme.palette.gpuGraph}},
        0.0f, maxW, st.config->graphs, st.activeTheme, false);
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
