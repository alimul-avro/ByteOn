#include "DashboardPages.h"
#include "../core/WinUtils.h"
#include "../graphics/GraphRenderer.h"
#include "../graphics/VectorIcons.h"

#include <algorithm>
#include <cstdio>

namespace byteon {

namespace {
void DrawSectionTitle(
    ID2D1RenderTarget* rt,
    float x, float y, float w,
    const std::wstring& title,
    const std::wstring& subtitle,
    const DashboardState& st) {
    const auto& ds = st.config->typography.ResolveFor(FontTarget::Dashboard);
    UiToolkit::DrawLabel(rt, title, D2D1::RectF(x, y, x + w, y + 26), st.activeTheme.palette.foreground, ds, 15.0f, 700);
    if (!subtitle.empty()) {
        UiToolkit::DrawLabel(rt, subtitle, D2D1::RectF(x, y + 26, x + w, y + 46), st.activeTheme.palette.secondaryText, ds, 9.5f, 400);
    }
}

void DrawMetricCard(
    ID2D1RenderTarget* rt,
    const D2D1_RECT_F& rect,
    MetricKind kind,
    const std::wstring& title,
    const std::wstring& heroVal,
    const std::wstring& subVal,
    ColorRGBA accentCol,
    const std::vector<float>& hist,
    float histMax,
    const DashboardState& st,
    UiInputState& in,
    DashboardPage targetPage) {
    UiToolkit::DrawCard(rt, rect, st.activeTheme);
    const auto& ds = st.config->typography.ResolveFor(FontTarget::Dashboard);

    const float pad = 14.0f;
    VectorIcons::DrawMetricIcon(rt, kind, D2D1::RectF(rect.left + pad, rect.top + pad, rect.left + pad + 18, rect.top + pad + 18), accentCol);
    UiToolkit::DrawLabel(rt, title, D2D1::RectF(rect.left + pad + 24, rect.top + pad - 1, rect.right - pad - 56, rect.top + pad + 19),
        st.activeTheme.palette.secondaryText, ds, 9.5f, 600);

    if (UiToolkit::DrawButton(rt, D2D1::RectF(rect.right - pad - 54, rect.top + pad - 3, rect.right - pad, rect.top + pad + 20),
            L"Open", st.activeTheme, st.config->typography, in, false, false, false, 8.5f)) {
        const_cast<DashboardState&>(st).activePage = targetPage;
    }

    UiToolkit::DrawLabel(rt, heroVal, D2D1::RectF(rect.left + pad, rect.top + 38, rect.right - pad, rect.top + 68),
        st.activeTheme.palette.foreground, ds, 18.0f, 700);
    UiToolkit::DrawLabel(rt, subVal, D2D1::RectF(rect.left + pad, rect.top + 68, rect.right - pad, rect.top + 86),
        st.activeTheme.palette.secondaryText, ds, 8.8f, 400);

    D2D1_RECT_F gRc = D2D1::RectF(rect.left + pad, rect.top + 92, rect.right - pad, rect.bottom - pad);
    GraphRenderConfig gc = st.config->graphs;
    gc.style = GraphVisualStyle::Area;
    gc.showGrid = false;
    if (st.config->monitoring.lowEndMode) {
        gc.smoothCurves = false;
        gc.gradientFill = false;
    }
    GraphRenderer::Draw(rt, gRc, {{hist, accentCol}}, 0.0f, histMax, gc, st.activeTheme, false);
}
} // namespace

float DashboardPages::RenderActivePage(
    ID2D1RenderTarget* rt,
    const D2D1_RECT_F& contentRect,
    float scrollY,
    DashboardState& state,
    UiInputState& input) {
    const float pad = 20.0f;
    const float x = contentRect.left + pad;
    const float y = contentRect.top + pad - scrollY;
    const float w = std::max(320.0f, (contentRect.right - contentRect.left) - pad * 2.0f);

    float bottomY = y;
    switch (state.activePage) {
    case DashboardPage::Overview: bottomY = RenderOverview(rt, x, y, w, state, input); break;
    case DashboardPage::Cpu:      bottomY = RenderCpu(rt, x, y, w, state, input); break;
    case DashboardPage::Memory:   bottomY = RenderMemory(rt, x, y, w, state, input); break;
    case DashboardPage::Gpu:      bottomY = RenderGpu(rt, x, y, w, state, input); break;
    case DashboardPage::Network:  bottomY = RenderNetwork(rt, x, y, w, state, input); break;
    case DashboardPage::Storage:  bottomY = RenderStorage(rt, x, y, w, state, input); break;
    case DashboardPage::Battery:  bottomY = RenderBattery(rt, x, y, w, state, input); break;
    case DashboardPage::Processes: bottomY = RenderProcesses(rt, x, y, w, state, input); break;
    case DashboardPage::Power:    bottomY = RenderPower(rt, x, y, w, state, input); break;
    case DashboardPage::Taskbar:  bottomY = RenderTaskbar(rt, x, y, w, state, input); break;
    case DashboardPage::Floating: bottomY = RenderFloating(rt, x, y, w, state, input); break;
    case DashboardPage::Themes:   bottomY = RenderThemes(rt, x, y, w, state, input); break;
    case DashboardPage::Settings: bottomY = RenderSettings(rt, x, y, w, state, input); break;
    case DashboardPage::About:    bottomY = RenderAbout(rt, x, y, w, state, input); break;
    case DashboardPage::Analyzer: bottomY = RenderAnalyzer(rt, x, y, w, state, input); break;
    default: break;
    }
    return std::max(0.0f, (bottomY - y) + pad * 2.0f);
}

float DashboardPages::RenderOverview(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState& in) {
    DrawSectionTitle(rt, x, y, w, L"System Overview", L"Real-time hardware telemetry, active appearance, and quick monitor toggles", st);
    float curY = y + 56.0f;
    const auto& s = *st.snapshot;
    const auto& ds = st.config->typography.ResolveFor(FontTarget::Dashboard);

    // Quick status & controls bar (2x2 grid: Monitor toggles + Startup options)
    D2D1_RECT_F barRc = D2D1::RectF(x, curY, x + w, curY + 104.0f);
    UiToolkit::DrawCard(rt, barRc, st.activeTheme);
    bool tbOn = st.config->taskbar.enabled;
    bool flOn = st.config->floating.enabled;
    bool swOn = st.config->general.startWithWindows;
    bool smOn = st.config->general.startMinimized;
    const float halfW = (w - 48.0f) * 0.5f;
    if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, curY + 8, x + 16 + halfW, curY + 46),
            L"Taskbar Monitor", L"Show live telemetry in Windows taskbar", tbOn, st.activeTheme, st.config->typography, in)) {
        st.config->taskbar.enabled = tbOn;
        if (st.onConfigChanged) st.onConfigChanged();
    }
    if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 32 + halfW, curY + 8, x + w - 16, curY + 46),
            L"Floating Monitor", L"Independent always-on-top desktop widget", flOn, st.activeTheme, st.config->typography, in)) {
        st.config->floating.enabled = flOn;
        if (st.onConfigChanged) st.onConfigChanged();
    }
    if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, curY + 56, x + 16 + halfW, curY + 94),
            L"Start with Windows", L"Launch automatically on Windows sign-in", swOn, st.activeTheme, st.config->typography, in)) {
        st.config->general.startWithWindows = swOn;
        st.statusBanner = swOn ? L"Start with Windows enabled." : L"Start with Windows disabled.";
        if (st.onConfigChanged) st.onConfigChanged();
    }
    if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 32 + halfW, curY + 56, x + w - 16, curY + 94),
            L"Start Minimized", L"Start hidden in tray while taskbar monitor runs", smOn, st.activeTheme, st.config->typography, in)) {
        st.config->general.startMinimized = smOn;
        st.statusBanner = smOn ? L"Start Minimized enabled." : L"Start Minimized disabled.";
        if (st.onConfigChanged) st.onConfigChanged();
    }
    curY += 118.0f;

    // 2-column grid of metric cards
    const float gap = 14.0f;
    const float cardW = (w - gap) * 0.5f;
    const float cardH = 166.0f;

    std::wstring cpuSub = s.cpu.modelName;
    if (s.cpu.frequencyMhz > 0) cpuSub += L" · " + FormatFrequencyMhz(s.cpu.frequencyMhz);
    if (s.cpu.temperatureC) cpuSub += L" · " + FormatTempC(*s.cpu.temperatureC);
    if (s.cpu.packagePowerWatts) cpuSub += L" · " + FormatWatts(*s.cpu.packagePowerWatts, 1);

    DrawMetricCard(rt, D2D1::RectF(x, curY, x + cardW, curY + cardH),
        MetricKind::Cpu, L"CPU", FormatPercent(s.cpu.utilizationPct, 1), cpuSub,
        st.activeTheme.palette.cpuGraph, s.history.cpuPct.ToVector(60), 100.0f, st, in, DashboardPage::Cpu);

    std::wstring ramSub = FormatBytes(s.memory.usedBytes, 1) + L" used of " + FormatBytes(s.memory.totalBytes, 1);
    DrawMetricCard(rt, D2D1::RectF(x + cardW + gap, curY, x + w, curY + cardH),
        MetricKind::Ram, L"Memory", FormatPercent(s.memory.utilizationPct, 1), ramSub,
        st.activeTheme.palette.ramGraph, s.history.ramPct.ToVector(60), 100.0f, st, in, DashboardPage::Memory);
    curY += cardH + gap;

    const auto* gpu = s.gpu.Primary();
    std::wstring gpuHero = gpu ? FormatPercent(gpu->utilizationPct, 1) : L"N/A";
    std::wstring gpuSub = gpu ? gpu->name : L"No hardware GPU detected";
    if (gpu && gpu->dedicatedTotalBytes > 0) {
        gpuSub += L" · " + FormatBytes(gpu->dedicatedUsedBytes, 1) + L"/" + FormatBytes(gpu->dedicatedTotalBytes, 1);
    }
    if (gpu && gpu->powerWatts) {
        gpuSub += L" · " + FormatWatts(*gpu->powerWatts, 1);
    }
    DrawMetricCard(rt, D2D1::RectF(x, curY, x + cardW, curY + cardH),
        MetricKind::Gpu, L"GPU", gpuHero, gpuSub,
        st.activeTheme.palette.gpuGraph, s.history.gpuPct.ToVector(60), 100.0f, st, in, DashboardPage::Gpu);

    auto netHist = s.history.netDownKbps.ToVector(60);
    float netMax = 64.0f;
    for (float v : netHist) netMax = std::max(netMax, v * 1.15f);
    std::wstring netHero = L"↓ " + FormatSpeed(s.network.downBytesPerSec);
    std::wstring netSub = L"↑ " + FormatSpeed(s.network.upBytesPerSec) + L" · " + s.network.activeAdapterName;
    DrawMetricCard(rt, D2D1::RectF(x + cardW + gap, curY, x + w, curY + cardH),
        MetricKind::Network, L"Network", netHero, netSub,
        st.activeTheme.palette.netDownGraph, netHist, netMax, st, in, DashboardPage::Network);
    curY += cardH + gap;

    std::wstring diskHero = FormatPercent(s.storage.activeTimePct, 1);
    std::wstring diskSub = L"R: " + FormatSpeed(s.storage.readBytesPerSec) + L" · W: " + FormatSpeed(s.storage.writeBytesPerSec);
    DrawMetricCard(rt, D2D1::RectF(x, curY, x + cardW, curY + cardH),
        MetricKind::Storage, L"Storage", diskHero, diskSub,
        st.activeTheme.palette.storageGraph, s.history.diskActivePct.ToVector(60), 100.0f, st, in, DashboardPage::Storage);

    if (s.battery.present) {
        std::wstring batHero = FormatPercent(s.battery.percentage, 0);
        std::wstring batSub = s.battery.acOnline ? L"AC Connected" : L"On Battery";
        if (s.battery.healthPercent) batSub += L" · Health " + FormatPercent(*s.battery.healthPercent, 1);
        DrawMetricCard(rt, D2D1::RectF(x + cardW + gap, curY, x + w, curY + cardH),
            MetricKind::Battery, L"Battery", batHero, batSub,
            st.activeTheme.palette.batteryGraph, s.history.batteryPct.ToVector(60), 100.0f, st, in, DashboardPage::Battery);
    } else {
        D2D1_RECT_F infoRc = D2D1::RectF(x + cardW + gap, curY, x + w, curY + cardH);
        UiToolkit::DrawCard(rt, infoRc, st.activeTheme);
        UiToolkit::DrawLabel(rt, L"Desktop Power Mode", D2D1::RectF(infoRc.left + 16, infoRc.top + 16, infoRc.right - 16, infoRc.top + 40),
            st.activeTheme.palette.foreground, ds, 11.5f, 600);
        UiToolkit::DrawLabel(rt, L"No system battery detected. Battery taskbar indicator is automatically hidden. Active Theme: " +
            Utf8ToWide(st.activeTheme.name),
            D2D1::RectF(infoRc.left + 16, infoRc.top + 44, infoRc.right - 16, infoRc.bottom - 48),
            st.activeTheme.palette.secondaryText, ds, 9.5f, 400, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, true);
        if (UiToolkit::DrawButton(rt, D2D1::RectF(infoRc.left + 16, infoRc.bottom - 42, infoRc.left + 166, infoRc.bottom - 14),
                L"Customize Taskbar", st.activeTheme, st.config->typography, in, true)) {
            st.activePage = DashboardPage::Taskbar;
        }
    }
    curY += cardH;
    return curY;
}

float DashboardPages::RenderCpu(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState&) {
    const auto& c = st.snapshot->cpu;
    const auto& ds = st.config->typography.ResolveFor(FontTarget::Dashboard);
    DrawSectionTitle(rt, x, y, w, L"Processor (CPU)", c.modelName, st);
    float curY = y + 56.0f;

    // Hero stats card
    D2D1_RECT_F heroRc = D2D1::RectF(x, curY, x + w, curY + 210.0f);
    UiToolkit::DrawCard(rt, heroRc, st.activeTheme);
    UiToolkit::DrawLabel(rt, FormatPercent(c.utilizationPct, 1), D2D1::RectF(x + 18, curY + 14, x + 220, curY + 52),
        st.activeTheme.palette.cpuGraph, ds, 24.0f, 700);
    std::wstring meta = L"Clock: " + (c.frequencyMhz > 0 ? FormatFrequencyMhz(c.frequencyMhz) : L"N/A") +
        L" (Base " + FormatFrequencyMhz(c.baseFrequencyMhz) + L")   •   Temp: " +
        (c.temperatureC ? FormatTempC(*c.temperatureC) : L"N/A (ACPI sensor not exposed)") +
        L"   •   Power: " + (c.packagePowerWatts ? FormatWatts(*c.packagePowerWatts, 1) : L"N/A") +
        L"   •   " + std::to_wstring(c.physicalCores) + L"C/" + std::to_wstring(c.logicalCores) + L"T";
    UiToolkit::DrawLabel(rt, meta, D2D1::RectF(x + 18, curY + 50, x + w - 18, curY + 72),
        st.activeTheme.palette.secondaryText, ds, 9.5f, 400);

    GraphRenderConfig cpuGc = st.config->graphs;
    if (st.config->monitoring.lowEndMode) { cpuGc.smoothCurves = false; cpuGc.gradientFill = false; }
    GraphRenderer::Draw(rt, D2D1::RectF(x + 18, curY + 80, x + w - 18, curY + 194),
        {{st.snapshot->history.cpuPct.ToVector(120), st.activeTheme.palette.cpuGraph}},
        0.0f, 100.0f, cpuGc, st.activeTheme, false);
    curY += 224.0f;

    // Per-core utilization grid
    const size_t n = c.perCorePct.size();
    const float rows = static_cast<float>((n + 1) / 2);
    const float coreCardH = 44.0f + rows * 34.0f;
    D2D1_RECT_F coreRc = D2D1::RectF(x, curY, x + w, curY + coreCardH);
    UiToolkit::DrawCard(rt, coreRc, st.activeTheme);
    UiToolkit::DrawLabel(rt, L"Logical Processor Utilization", D2D1::RectF(x + 16, curY + 12, x + w - 16, curY + 34),
        st.activeTheme.palette.foreground, ds, 11.0f, 600);

    const float colW = (w - 48.0f) * 0.5f;
    for (size_t i = 0; i < n; ++i) {
        size_t col = i % 2;
        size_t row = i / 2;
        float cx = x + 16.0f + static_cast<float>(col) * (colW + 16.0f);
        float cy = curY + 42.0f + static_cast<float>(row) * 34.0f;
        std::wstring lbl = L"Core " + std::to_wstring(i);
        if (i < c.perCoreMhz.size() && c.perCoreMhz[i] > 0) {
            lbl += L" (" + FormatFrequencyMhz(c.perCoreMhz[i]) + L")";
        }
        UiToolkit::DrawLabel(rt, lbl, D2D1::RectF(cx, cy, cx + colW - 54, cy + 16),
            st.activeTheme.palette.secondaryText, ds, 8.8f, 500);
        UiToolkit::DrawLabel(rt, FormatPercent(c.perCorePct[i], 0), D2D1::RectF(cx + colW - 50, cy, cx + colW, cy + 16),
            st.activeTheme.palette.foreground, ds, 8.8f, 600, DWRITE_TEXT_ALIGNMENT_TRAILING);
        UiToolkit::DrawProgressBar(rt, D2D1::RectF(cx, cy + 18, cx + colW, cy + 25),
            static_cast<float>(c.perCorePct[i] / 100.0), st.activeTheme.palette.cpuGraph, st.activeTheme);
    }
    return curY + coreCardH;
}

float DashboardPages::RenderMemory(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState&) {
    const auto& m = st.snapshot->memory;
    const auto& ds = st.config->typography.ResolveFor(FontTarget::Dashboard);
    DrawSectionTitle(rt, x, y, w, L"Memory (RAM)", L"Physical memory allocation, available headroom, and commit/pagefile usage", st);
    float curY = y + 56.0f;

    D2D1_RECT_F card = D2D1::RectF(x, curY, x + w, curY + 220.0f);
    UiToolkit::DrawCard(rt, card, st.activeTheme);
    UiToolkit::DrawLabel(rt, FormatPercent(m.utilizationPct, 1), D2D1::RectF(x + 18, curY + 14, x + 200, curY + 52),
        st.activeTheme.palette.ramGraph, ds, 24.0f, 700);
    std::wstring line = L"Used: " + FormatBytes(m.usedBytes, 2) + L"   •   Available: " + FormatBytes(m.availableBytes, 2) +
        L"   •   Total: " + FormatBytes(m.totalBytes, 2);
    UiToolkit::DrawLabel(rt, line, D2D1::RectF(x + 18, curY + 50, x + w - 18, curY + 72),
        st.activeTheme.palette.secondaryText, ds, 9.5f, 400);
    GraphRenderConfig memGc = st.config->graphs;
    if (st.config->monitoring.lowEndMode) { memGc.smoothCurves = false; memGc.gradientFill = false; }
    GraphRenderer::Draw(rt, D2D1::RectF(x + 18, curY + 80, x + w - 18, curY + 204),
        {{st.snapshot->history.ramPct.ToVector(120), st.activeTheme.palette.ramGraph}},
        0.0f, 100.0f, memGc, st.activeTheme, false);
    curY += 234.0f;

    D2D1_RECT_F pfCard = D2D1::RectF(x, curY, x + w, curY + 110.0f);
    UiToolkit::DrawCard(rt, pfCard, st.activeTheme);
    UiToolkit::DrawLabel(rt, L"System Commit / Pagefile", D2D1::RectF(x + 18, curY + 14, x + w - 18, curY + 36),
        st.activeTheme.palette.foreground, ds, 11.0f, 600);
    UiToolkit::DrawLabel(rt, FormatBytes(m.pagefileUsedBytes, 2) + L" committed of " + FormatBytes(m.pagefileTotalBytes, 2) + L" limit",
        D2D1::RectF(x + 18, curY + 42, x + w - 18, curY + 62),
        st.activeTheme.palette.secondaryText, ds, 9.5f, 400);
    float pfPct = (m.pagefileTotalBytes > 0)
        ? static_cast<float>(m.pagefileUsedBytes) / static_cast<float>(m.pagefileTotalBytes) : 0.0f;
    UiToolkit::DrawProgressBar(rt, D2D1::RectF(x + 18, curY + 72, x + w - 18, curY + 84),
        pfPct, st.activeTheme.palette.ramGraph, st.activeTheme);
    return curY + 110.0f;
}

float DashboardPages::RenderGpu(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState& in) {
    const auto& g = st.snapshot->gpu;
    const auto& ds = st.config->typography.ResolveFor(FontTarget::Dashboard);
    DrawSectionTitle(rt, x, y, w, L"Graphics (GPU)", L"Multi-GPU DXGI memory tracking, engine utilization, and sensor readout", st);
    float curY = y + 56.0f;

    if (g.adapters.empty()) {
        UiToolkit::DrawCard(rt, D2D1::RectF(x, curY, x + w, curY + 80.0f), st.activeTheme);
        UiToolkit::DrawLabel(rt, L"No hardware DXGI graphics adapters detected.", D2D1::RectF(x + 18, curY + 20, x + w - 18, curY + 60),
            st.activeTheme.palette.secondaryText, ds, 10.5f, 500);
        return curY + 80.0f;
    }

    // Adapter selector pills
    float bx = x;
    for (size_t i = 0; i < g.adapters.size(); ++i) {
        if (UiToolkit::DrawButton(rt, D2D1::RectF(bx, curY, bx + 220, curY + 30),
                g.adapters[i].name, st.activeTheme, st.config->typography, in, false, st.selectedGpuIdx == i, false, 8.8f)) {
            st.selectedGpuIdx = i;
        }
        bx += 228.0f;
        if (bx + 220 > x + w) { bx = x; curY += 36.0f; }
    }
    curY += 42.0f;

    size_t idx = (st.selectedGpuIdx < g.adapters.size()) ? st.selectedGpuIdx : 0;
    const auto& dev = g.adapters[idx];

    D2D1_RECT_F card = D2D1::RectF(x, curY, x + w, curY + 245.0f);
    UiToolkit::DrawCard(rt, card, st.activeTheme);
    UiToolkit::DrawLabel(rt, dev.name, D2D1::RectF(x + 18, curY + 14, x + w - 18, curY + 38),
        st.activeTheme.palette.foreground, ds, 12.0f, 600);
    UiToolkit::DrawLabel(rt, FormatPercent(dev.utilizationPct, 1), D2D1::RectF(x + 18, curY + 42, x + 180, curY + 78),
        st.activeTheme.palette.gpuGraph, ds, 22.0f, 700);

    std::wstring info = L"Temp: " + (dev.temperatureC ? FormatTempC(*dev.temperatureC) : L"N/A") +
        L"   •   Power: " + (dev.powerWatts ? FormatWatts(*dev.powerWatts, 1) : (dev.powerLimitWatts ? (L"N/A (Limit " + FormatWatts(*dev.powerLimitWatts, 0) + L")") : L"N/A")) +
        L"   •   Core: " + (dev.coreClockMhz ? FormatFrequencyMhz(*dev.coreClockMhz) : L"N/A") +
        L"   •   Mem: " + (dev.memoryClockMhz ? FormatFrequencyMhz(*dev.memoryClockMhz) : L"N/A");
    UiToolkit::DrawLabel(rt, info, D2D1::RectF(x + 18, curY + 78, x + w - 18, curY + 98),
        st.activeTheme.palette.secondaryText, ds, 9.5f, 400);

    if (dev.dedicatedTotalBytes > 0) {
        UiToolkit::DrawLabel(rt, L"Dedicated VRAM: " + FormatBytes(dev.dedicatedUsedBytes, 2) + L" / " + FormatBytes(dev.dedicatedTotalBytes, 2),
            D2D1::RectF(x + 18, curY + 104, x + w - 18, curY + 122), st.activeTheme.palette.foreground, ds, 9.5f, 500);
        UiToolkit::DrawProgressBar(rt, D2D1::RectF(x + 18, curY + 125, x + w - 18, curY + 135),
            static_cast<float>(dev.memoryUtilizationPct / 100.0), st.activeTheme.palette.gpuGraph, st.activeTheme);
    }

    GraphRenderConfig gpuGc = st.config->graphs;
    if (st.config->monitoring.lowEndMode) { gpuGc.smoothCurves = false; gpuGc.gradientFill = false; }
    GraphRenderer::Draw(rt, D2D1::RectF(x + 18, curY + 144, x + w - 18, curY + 232),
        {{st.snapshot->history.gpuPct.ToVector(120), st.activeTheme.palette.gpuGraph}},
        0.0f, 100.0f, gpuGc, st.activeTheme, false);
    return curY + 245.0f;
}

float DashboardPages::RenderNetwork(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState& in) {
    const auto& n = st.snapshot->network;
    const auto& ds = st.config->typography.ResolveFor(FontTarget::Dashboard);
    DrawSectionTitle(rt, x, y, w, L"Network", L"64-bit interface throughput, adapter selection, and cumulative traffic", st);
    float curY = y + 56.0f;

    // Adapter picker
    std::vector<std::wstring> adLabels{L"All Active Adapters (Auto)"};
    std::vector<std::string> adIds{"auto"};
    int selIdx = 0;
    for (const auto& a : n.adapters) {
        adIds.push_back(a.id);
        adLabels.push_back(a.friendlyName + (a.isUp ? L" [Connected]" : L" [Disconnected]"));
        if (a.id == st.config->monitoring.selectedNetworkAdapterId) {
            selIdx = static_cast<int>(adIds.size() - 1);
        }
    }

    D2D1_RECT_F pickCard = D2D1::RectF(x, curY, x + w, curY + 54.0f);
    UiToolkit::DrawCard(rt, pickCard, st.activeTheme);
    UiToolkit::DrawLabel(rt, L"Monitored Network Adapter", D2D1::RectF(x + 16, curY + 12, x + 230, curY + 42),
        st.activeTheme.palette.foreground, ds, 10.0f, 500);
    UiToolkit::DrawDropdown(rt, 1001, D2D1::RectF(x + 240, curY + 11, x + w - 16, curY + 43), adLabels, selIdx,
        st.activeTheme, st.config->typography, in, [&st, adIds](int chosen) {
            if (chosen >= 0 && chosen < static_cast<int>(adIds.size())) {
                st.config->monitoring.selectedNetworkAdapterId = adIds[static_cast<size_t>(chosen)];
                if (st.onConfigChanged) st.onConfigChanged();
            }
        });
    curY += 68.0f;

    // Throughput & dual-series graph
    D2D1_RECT_F gCard = D2D1::RectF(x, curY, x + w, curY + 230.0f);
    UiToolkit::DrawCard(rt, gCard, st.activeTheme);
    UiToolkit::DrawLabel(rt, L"↓ " + FormatSpeed(n.downBytesPerSec), D2D1::RectF(x + 18, curY + 14, x + w * 0.5f, curY + 48),
        st.activeTheme.palette.netDownGraph, ds, 18.0f, 700);
    UiToolkit::DrawLabel(rt, L"↑ " + FormatSpeed(n.upBytesPerSec), D2D1::RectF(x + w * 0.5f, curY + 14, x + w - 18, curY + 48),
        st.activeTheme.palette.netUpGraph, ds, 18.0f, 700, DWRITE_TEXT_ALIGNMENT_TRAILING);

    std::wstring totals = L"Session: ↓ " + FormatBytes(n.sessionDownBytes, 2) + L" / ↑ " + FormatBytes(n.sessionUpBytes, 2) +
        L"   •   Lifetime Total: ↓ " + FormatBytes(n.totalDownBytes, 2) + L" / ↑ " + FormatBytes(n.totalUpBytes, 2);
    UiToolkit::DrawLabel(rt, totals, D2D1::RectF(x + 18, curY + 52, x + w - 18, curY + 72),
        st.activeTheme.palette.secondaryText, ds, 9.2f, 400);

    auto downV = st.snapshot->history.netDownKbps.ToVector(120);
    auto upV = st.snapshot->history.netUpKbps.ToVector(120);
    float maxK = 64.0f;
    for (float v : downV) maxK = std::max(maxK, v * 1.15f);
    for (float v : upV) maxK = std::max(maxK, v * 1.15f);
    GraphRenderConfig netGc = st.config->graphs;
    if (st.config->monitoring.lowEndMode) { netGc.smoothCurves = false; netGc.gradientFill = false; }
    GraphRenderer::Draw(rt, D2D1::RectF(x + 18, curY + 80, x + w - 18, curY + 214),
        {{downV, st.activeTheme.palette.netDownGraph}, {upV, st.activeTheme.palette.netUpGraph}},
        0.0f, maxK, netGc, st.activeTheme, false);
    curY += 244.0f;

    // Adapter table
    const float listH = 44.0f + static_cast<float>(n.adapters.size()) * 36.0f;
    UiToolkit::DrawCard(rt, D2D1::RectF(x, curY, x + w, curY + listH), st.activeTheme);
    UiToolkit::DrawLabel(rt, L"Network Interfaces", D2D1::RectF(x + 16, curY + 12, x + w - 16, curY + 34),
        st.activeTheme.palette.foreground, ds, 11.0f, 600);
    float ay = curY + 40.0f;
    for (const auto& a : n.adapters) {
        std::wstring line = a.friendlyName;
        if (!a.ipv4.empty()) line += L" (" + a.ipv4 + L")";
        UiToolkit::DrawLabel(rt, line, D2D1::RectF(x + 16, ay, x + w * 0.58f, ay + 28),
            a.isUp ? st.activeTheme.palette.foreground : st.activeTheme.palette.secondaryText, ds, 9.2f, 500);
        std::wstring spd = L"↓ " + FormatSpeed(a.downBytesPerSec) + L"   ↑ " + FormatSpeed(a.upBytesPerSec);
        UiToolkit::DrawLabel(rt, spd, D2D1::RectF(x + w * 0.58f, ay, x + w - 16, ay + 28),
            st.activeTheme.palette.secondaryText, ds, 9.2f, 500, DWRITE_TEXT_ALIGNMENT_TRAILING);
        ay += 36.0f;
    }
    curY += listH + 12.0f;

    // Top apps by open network connections (per-process network activity)
    auto allProcs = st.snapshot->processes.processes;
    auto netGroups = ProcessMonitor::GroupProcesses(allProcs, ProcessSortBy::Cpu, true);
    std::sort(netGroups.begin(), netGroups.end(), [](const ProcessGroup& a, const ProcessGroup& b) {
        if (a.totalNetConnections != b.totalNetConnections) return a.totalNetConnections > b.totalNetConnections;
        return a.totalWorkingSetBytes > b.totalWorkingSetBytes;
    });
    std::vector<const ProcessGroup*> netRows;
    for (const auto& g : netGroups) {
        if (g.totalNetConnections > 0 && netRows.size() < 8) netRows.push_back(&g);
    }
    const float netCardH = 66.0f + std::max<size_t>(1, netRows.size()) * 26.0f;
    UiToolkit::DrawCard(rt, D2D1::RectF(x, curY, x + w, curY + netCardH), st.activeTheme);
    UiToolkit::DrawLabel(rt, L"Top Apps by Open Network Connections (TCP/UDP)",
        D2D1::RectF(x + 16, curY + 12, x + w - 16, curY + 34),
        st.activeTheme.palette.foreground, ds, 11.0f, 600);
    UiToolkit::DrawLabel(rt, L"Per-app connection count sampled with the process table",
        D2D1::RectF(x + 16, curY + 34, x + w - 16, curY + 54),
        st.activeTheme.palette.secondaryText, ds, 8.6f, 400);
    float nry = curY + 58.0f;
    if (netRows.empty()) {
        UiToolkit::DrawLabel(rt, L"No process has an open network connection right now.",
            D2D1::RectF(x + 16, nry, x + w - 16, nry + 24),
            st.activeTheme.palette.secondaryText, ds, 9.0f, 400);
    } else {
        for (const auto* g : netRows) {
            UiToolkit::DrawLabel(rt, g->displayName, D2D1::RectF(x + 16, nry, x + w * 0.6f, nry + 24),
                st.activeTheme.palette.foreground, ds, 9.0f, 500);
            UiToolkit::DrawLabel(rt, std::to_wstring(g->totalNetConnections) + L" connections",
                D2D1::RectF(x + w * 0.6f, nry, x + w - 16, nry + 24),
                st.activeTheme.palette.accent, ds, 9.0f, 600, DWRITE_TEXT_ALIGNMENT_TRAILING);
            nry += 26.0f;
        }
    }
    return curY + netCardH;
}

float DashboardPages::RenderStorage(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState&) {
    const auto& s = st.snapshot->storage;
    const auto& ds = st.config->typography.ResolveFor(FontTarget::Dashboard);
    DrawSectionTitle(rt, x, y, w, L"Storage", L"Physical disk read/write throughput, active time, and mounted volumes", st);
    float curY = y + 56.0f;

    D2D1_RECT_F card = D2D1::RectF(x, curY, x + w, curY + 210.0f);
    UiToolkit::DrawCard(rt, card, st.activeTheme);
    UiToolkit::DrawLabel(rt, L"Active: " + FormatPercent(s.activeTimePct, 1) +
        L"   •   Read: " + FormatSpeed(s.readBytesPerSec) +
        L"   •   Write: " + FormatSpeed(s.writeBytesPerSec) +
        (s.primaryTempC ? (L"   •   Temp: " + FormatTempC(*s.primaryTempC)) : L""),
        D2D1::RectF(x + 18, curY + 14, x + w - 18, curY + 42), st.activeTheme.palette.foreground, ds, 11.5f, 600);

    GraphRenderConfig diskGc = st.config->graphs;
    if (st.config->monitoring.lowEndMode) { diskGc.smoothCurves = false; diskGc.gradientFill = false; }
    GraphRenderer::Draw(rt, D2D1::RectF(x + 18, curY + 52, x + w - 18, curY + 194),
        {{st.snapshot->history.diskActivePct.ToVector(120), st.activeTheme.palette.storageGraph}},
        0.0f, 100.0f, diskGc, st.activeTheme, false);
    curY += 224.0f;

    const float volH = 44.0f + static_cast<float>(s.volumes.size()) * 48.0f;
    UiToolkit::DrawCard(rt, D2D1::RectF(x, curY, x + w, curY + volH), st.activeTheme);
    UiToolkit::DrawLabel(rt, L"Mounted Volumes", D2D1::RectF(x + 16, curY + 12, x + w - 16, curY + 34),
        st.activeTheme.palette.foreground, ds, 11.0f, 600);
    float vy = curY + 42.0f;
    for (const auto& v : s.volumes) {
        std::wstring title = v.rootPath + L" " + (v.label.empty() ? L"Local Disk" : v.label) +
            L" (" + v.fileSystem + L")";
        std::wstring cap = FormatBytes(v.freeBytes, 1) + L" free of " + FormatBytes(v.totalBytes, 1) +
            L" (" + FormatPercent(v.usedPct, 0) + L" used)";
        UiToolkit::DrawLabel(rt, title, D2D1::RectF(x + 16, vy, x + w * 0.45f, vy + 20),
            st.activeTheme.palette.foreground, ds, 9.5f, 600);
        UiToolkit::DrawLabel(rt, cap, D2D1::RectF(x + w * 0.45f, vy, x + w - 16, vy + 20),
            st.activeTheme.palette.secondaryText, ds, 9.0f, 400, DWRITE_TEXT_ALIGNMENT_TRAILING);
        UiToolkit::DrawProgressBar(rt, D2D1::RectF(x + 16, vy + 24, x + w - 16, vy + 33),
            static_cast<float>(v.usedPct / 100.0), st.activeTheme.palette.storageGraph, st.activeTheme);
        vy += 48.0f;
    }
    return curY + volH;
}

float DashboardPages::RenderBattery(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState&) {
    const auto& b = st.snapshot->battery;
    const auto& ds = st.config->typography.ResolveFor(FontTarget::Dashboard);
    DrawSectionTitle(rt, x, y, w, L"Battery & Power Health", L"Hardware battery telemetry, capacity wear calculation, and local event history", st);
    float curY = y + 56.0f;

    if (!b.present) {
        D2D1_RECT_F card = D2D1::RectF(x, curY, x + w, curY + 130.0f);
        UiToolkit::DrawCard(rt, card, st.activeTheme);
        UiToolkit::DrawLabel(rt, L"Desktop System — No Battery Detected",
            D2D1::RectF(x + 20, curY + 20, x + w - 20, curY + 46), st.activeTheme.palette.foreground, ds, 12.5f, 600);
        UiToolkit::DrawLabel(rt,
            L"ByteOn queried GetSystemPowerStatus and SetupAPI (GUID_DEVCLASS_BATTERY) and confirmed no physical battery is installed. "
            L"Battery indicators are automatically hidden from the taskbar. On laptops, this panel displays real-time Battery Health "
            L"(Full Charge / Design Capacity), Wear %, cycle count, discharge rate, time on battery, and ByteOn-observed charging sessions.",
            D2D1::RectF(x + 20, curY + 52, x + w - 20, curY + 118), st.activeTheme.palette.secondaryText, ds, 9.5f, 400,
            DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, true);
        return curY + 130.0f;
    }

    D2D1_RECT_F hero = D2D1::RectF(x, curY, x + w, curY + 225.0f);
    UiToolkit::DrawCard(rt, hero, st.activeTheme);
    std::wstring stText = b.state == BatteryChargeState::Charging ? L"Charging"
        : (b.state == BatteryChargeState::FullOnAC ? L"Fully Charged (AC)"
        : (b.state == BatteryChargeState::Discharging ? L"Discharging (On Battery)" : L"AC Power"));
    UiToolkit::DrawLabel(rt, FormatPercent(b.percentage, 0) + L"  •  " + stText,
        D2D1::RectF(x + 18, curY + 14, x + w - 18, curY + 48), st.activeTheme.palette.batteryGraph, ds, 18.0f, 700);

    std::wstring specs;
    if (b.healthPercent) specs += L"Health: " + FormatPercent(*b.healthPercent, 1) + L" (Wear: " + FormatPercent(b.wearPercent.value_or(0.0), 1) + L")   •   ";
    if (b.designCapacityMwh && b.fullChargeCapacityMwh) {
        specs += L"Full / Design: " + std::to_wstring(*b.fullChargeCapacityMwh) + L" / " + std::to_wstring(*b.designCapacityMwh) + L" mWh   •   ";
    }
    if (b.cycleCount) specs += L"Cycles: " + std::to_wstring(*b.cycleCount) + L"   •   ";
    if (b.voltageMv) specs += L"Voltage: " + std::to_wstring(*b.voltageMv) + L" mV";
    if (specs.empty()) specs = L"Windows battery driver telemetry active";
    UiToolkit::DrawLabel(rt, specs, D2D1::RectF(x + 18, curY + 52, x + w - 18, curY + 74),
        st.activeTheme.palette.secondaryText, ds, 9.2f, 400);

    GraphRenderConfig batGc = st.config->graphs;
    if (st.config->monitoring.lowEndMode) { batGc.smoothCurves = false; batGc.gradientFill = false; }
    GraphRenderer::Draw(rt, D2D1::RectF(x + 18, curY + 84, x + w - 18, curY + 210),
        {{st.snapshot->history.batteryPct.ToVector(120), st.activeTheme.palette.batteryGraph}},
        0.0f, 100.0f, batGc, st.activeTheme, false);
    curY += 238.0f;

    // Session & event log
    const size_t evCount = std::min<size_t>(b.recentEvents.size(), 8);
    const float evH = 68.0f + static_cast<float>(evCount) * 26.0f;
    UiToolkit::DrawCard(rt, D2D1::RectF(x, curY, x + w, curY + evH), st.activeTheme);
    UiToolkit::DrawLabel(rt, L"Recorded Power & Charging Observations", D2D1::RectF(x + 18, curY + 12, x + w - 18, curY + 34),
        st.activeTheme.palette.foreground, ds, 11.0f, 600);
    std::wstring timeLine = L"Time on Battery: " + FormatDuration(b.timeOnBatterySeconds) +
        L"   •   Est. Remaining: " + (b.estimatedRemainingSeconds ? FormatDuration(*b.estimatedRemainingSeconds) : L"N/A");
    UiToolkit::DrawLabel(rt, timeLine, D2D1::RectF(x + 18, curY + 36, x + w - 18, curY + 56),
        st.activeTheme.palette.secondaryText, ds, 9.0f, 400);

    float ey = curY + 60.0f;
    for (size_t i = 0; i < evCount; ++i) {
        const auto& ev = b.recentEvents[b.recentEvents.size() - 1 - i];
        std::wstring row = Utf8ToWide(ev.timestampIso + "  —  " + ev.eventType + " (" + ev.source + ")");
        if (ev.durationSeconds >= 0) row += L"  [" + FormatDuration(ev.durationSeconds) + L"]";
        UiToolkit::DrawLabel(rt, row, D2D1::RectF(x + 18, ey, x + w - 18, ey + 24),
            st.activeTheme.palette.foreground, ds, 8.8f, 400);
        ey += 26.0f;
    }
    return curY + evH;
}

} // namespace byteon
