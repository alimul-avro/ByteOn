#include "TooltipWindow.h"
#include "../core/WinUtils.h"
#include "../graphics/VectorIcons.h"
#include "../typography/TypographyEngine.h"
#include <algorithm>
#include <cstdio>

namespace byteon {

namespace {
constexpr const wchar_t* kTooltipClass = L"ByteOnTooltipWindowClass";
}

TooltipWindow::~TooltipWindow() {
    Destroy();
}

bool TooltipWindow::Create(HINSTANCE hInst) {
    if (hwnd_) return true;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = TooltipWindow::WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = kTooltipClass;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);

    hwnd_ = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT,
        kTooltipClass,
        L"ByteOn Tooltip",
        WS_POPUP,
        0, 0, 260, 120,
        nullptr, nullptr, hInst, this);

    return hwnd_ != nullptr;
}

void TooltipWindow::Destroy() {
    if (hwnd_) {
        KillTimer(hwnd_, kDelayTimerId);
        KillTimer(hwnd_, kAnimTimerId);
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
}

void TooltipWindow::ScheduleShow(MetricKind metric, RECT anchorScreenRect) {
    if (!hwnd_ || !cfg_.enabled) return;
    anchorRect_ = anchorScreenRect;
    pendingMetric_ = metric;

    if (visible_ && activeMetric_ == metric) {
        RenderAndPresent();
        return;
    }

    KillTimer(hwnd_, kDelayTimerId);
    if (visible_ || cfg_.delayMs <= 0) {
        activeMetric_ = metric;
        visible_ = true;
        targetVisible_ = true;
        lastStepTick_ = GetTickCount64();
        if (!animCfg_.enabled || animCfg_.tooltipFadeInMs <= 0) alpha_ = 1.0f;
        SetTimer(hwnd_, kAnimTimerId, 16, nullptr);
        RenderAndPresent();
        ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    } else {
        SetTimer(hwnd_, kDelayTimerId, static_cast<UINT>(cfg_.delayMs), nullptr);
    }
}

void TooltipWindow::Hide() {
    if (!hwnd_) return;
    KillTimer(hwnd_, kDelayTimerId);
    pendingMetric_.reset();
    if (!visible_ && !targetVisible_) return;
    targetVisible_ = false;
    lastStepTick_ = GetTickCount64();
    if (!animCfg_.enabled || animCfg_.tooltipFadeOutMs <= 0 ||
        (animCfg_.respectReducedMotion && IsReducedMotionPreferred())) {
        alpha_ = 0.0f;
        visible_ = false;
        KillTimer(hwnd_, kAnimTimerId);
        ShowWindow(hwnd_, SW_HIDE);
    } else {
        SetTimer(hwnd_, kAnimTimerId, 16, nullptr);
    }
}

void TooltipWindow::UpdateData(
    const std::shared_ptr<const SystemSnapshot>& snap,
    const ThemeDefinition& theme,
    const TypographyConfig& typo,
    const TooltipConfig& cfg,
    const AnimationConfig& animCfg) {
    snapshot_ = snap;
    theme_ = theme;
    typo_ = typo;
    cfg_ = cfg;
    animCfg_ = animCfg;
    if (visible_ && activeMetric_) {
        RenderAndPresent();
    }
}

LRESULT CALLBACK TooltipWindow::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        auto* self = static_cast<TooltipWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->hwnd_ = hwnd;
    }
    auto* self = reinterpret_cast<TooltipWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self) return self->HandleMessage(msg, wParam, lParam);
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT TooltipWindow::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_TIMER) {
        if (wParam == kDelayTimerId) {
            KillTimer(hwnd_, kDelayTimerId);
            if (pendingMetric_ && cfg_.enabled) {
                activeMetric_ = pendingMetric_;
                visible_ = true;
                targetVisible_ = true;
                lastStepTick_ = GetTickCount64();
                if (!animCfg_.enabled || animCfg_.tooltipFadeInMs <= 0 ||
                    (animCfg_.respectReducedMotion && IsReducedMotionPreferred())) {
                    alpha_ = 1.0f;
                } else {
                    alpha_ = std::max(alpha_, 0.05f);
                    SetTimer(hwnd_, kAnimTimerId, 16, nullptr);
                }
                RenderAndPresent();
                ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
            }
            return 0;
        }
        if (wParam == kAnimTimerId) {
            ULONGLONG now = GetTickCount64();
            float dt = static_cast<float>(now - lastStepTick_) / 1000.0f;
            lastStepTick_ = now;
            dt = std::clamp(dt, 0.001f, 0.1f);

            if (targetVisible_) {
                float dur = std::max(0.02f, static_cast<float>(animCfg_.tooltipFadeInMs) / 1000.0f);
                alpha_ = std::min(1.0f, alpha_ + dt / dur);
                RenderAndPresent();
                if (alpha_ >= 1.0f) KillTimer(hwnd_, kAnimTimerId);
            } else {
                float dur = std::max(0.02f, static_cast<float>(animCfg_.tooltipFadeOutMs) / 1000.0f);
                alpha_ = std::max(0.0f, alpha_ - dt / dur);
                if (alpha_ <= 0.0f) {
                    visible_ = false;
                    KillTimer(hwnd_, kAnimTimerId);
                    ShowWindow(hwnd_, SW_HIDE);
                } else {
                    RenderAndPresent();
                }
            }
            return 0;
        }
    }
    return DefWindowProcW(hwnd_, msg, wParam, lParam);
}

void TooltipWindow::BuildContent(MetricKind metric, std::wstring& title, std::vector<Row>& rows) const {
    rows.clear();
    if (!snapshot_) {
        title = MetricKindFullName(metric);
        rows.push_back({L"Status", L"Sampling..."});
        return;
    }
    const auto& s = *snapshot_;
    switch (metric) {
    case MetricKind::Cpu: {
        title = L"CPU • " + s.cpu.modelName;
        rows.push_back({L"Utilization", FormatPercent(s.cpu.utilizationPct, 1)});
        rows.push_back({L"Frequency", s.cpu.frequencyMhz > 0 ? FormatFrequencyMhz(s.cpu.frequencyMhz) : L"N/A"});
        rows.push_back({L"Temperature", s.cpu.temperatureC ? FormatTempC(*s.cpu.temperatureC) : L"N/A (no ACPI sensor)"});
        if (s.cpu.packagePowerWatts) {
            rows.push_back({L"Package Power", FormatWatts(*s.cpu.packagePowerWatts, 1)});
        }
        rows.push_back({L"Cores / Threads", std::to_wstring(s.cpu.physicalCores) + L"C / " + std::to_wstring(s.cpu.logicalCores) + L"T"});
        break;
    }
    case MetricKind::Ram: {
        title = L"Memory (RAM)";
        rows.push_back({L"Utilization", FormatPercent(s.memory.utilizationPct, 1)});
        rows.push_back({L"Used", FormatBytes(s.memory.usedBytes, 2)});
        rows.push_back({L"Available", FormatBytes(s.memory.availableBytes, 2)});
        rows.push_back({L"Total", FormatBytes(s.memory.totalBytes, 2)});
        if (s.memory.pagefileTotalBytes > 0) {
            rows.push_back({L"Commit", FormatBytes(s.memory.pagefileUsedBytes, 1) + L" / " + FormatBytes(s.memory.pagefileTotalBytes, 1)});
        }
        break;
    }
    case MetricKind::Gpu: {
        const auto* g = s.gpu.Primary();
        title = g ? (L"GPU • " + g->name) : L"GPU";
        if (!g) {
            rows.push_back({L"Status", L"No hardware GPU detected"});
        } else {
            rows.push_back({L"Utilization", FormatPercent(g->utilizationPct, 1)});
            if (g->dedicatedTotalBytes > 0) {
                rows.push_back({L"Dedicated VRAM", FormatBytes(g->dedicatedUsedBytes, 1) + L" / " + FormatBytes(g->dedicatedTotalBytes, 1)});
            }
            if (g->temperatureC) rows.push_back({L"Temperature", FormatTempC(*g->temperatureC)});
            if (g->powerWatts) rows.push_back({L"Power Draw", FormatWatts(*g->powerWatts, 1)});
            else if (g->powerLimitWatts) rows.push_back({L"Power Limit", FormatWatts(*g->powerLimitWatts, 0)});
            if (g->coreClockMhz) rows.push_back({L"Core Clock", FormatFrequencyMhz(*g->coreClockMhz)});
            if (s.gpu.adapters.size() > 1) {
                rows.push_back({L"GPUs Detected", std::to_wstring(s.gpu.adapters.size())});
            }
        }
        break;
    }
    case MetricKind::Network: {
        title = L"Network • " + s.network.activeAdapterName;
        rows.push_back({L"Download", FormatSpeed(s.network.downBytesPerSec)});
        rows.push_back({L"Upload", FormatSpeed(s.network.upBytesPerSec)});
        rows.push_back({L"Session RX / TX", FormatBytes(s.network.sessionDownBytes, 1) + L" / " + FormatBytes(s.network.sessionUpBytes, 1)});
        rows.push_back({L"Total RX / TX", FormatBytes(s.network.totalDownBytes, 1) + L" / " + FormatBytes(s.network.totalUpBytes, 1)});
        break;
    }
    case MetricKind::Battery: {
        title = L"Battery";
        if (!s.battery.present) {
            rows.push_back({L"Status", L"No battery detected (Desktop)"});
        } else {
            rows.push_back({L"Charge", FormatPercent(s.battery.percentage, 0)});
            std::wstring stStr = L"On Battery";
            if (s.battery.state == BatteryChargeState::Charging) stStr = L"Charging";
            else if (s.battery.state == BatteryChargeState::FullOnAC) stStr = L"Fully Charged (AC)";
            rows.push_back({L"Status", stStr});
            if (s.battery.healthPercent) {
                rows.push_back({L"Health / Wear", FormatPercent(*s.battery.healthPercent, 1) + L" / " +
                    FormatPercent(s.battery.wearPercent.value_or(0.0), 1)});
            }
            if (!s.battery.acOnline && s.battery.timeOnBatterySeconds > 0) {
                rows.push_back({L"Time on Battery", FormatDuration(s.battery.timeOnBatterySeconds)});
            }
            if (s.battery.estimatedRemainingSeconds && *s.battery.estimatedRemainingSeconds > 0) {
                rows.push_back({L"Est. Remaining", FormatDuration(*s.battery.estimatedRemainingSeconds)});
            }
        }
        break;
    }
    case MetricKind::Power: {
        title = L"Power Consumption";
        rows.push_back({L"Total System", s.power.totalSystemWatts ? FormatWatts(*s.power.totalSystemWatts, 1) : L"N/A"});
        if (!s.power.totalSourceLabel.empty()) {
            rows.push_back({L"Source", s.power.totalSourceLabel});
        }
        if (s.power.cpuPackageWatts) {
            rows.push_back({L"CPU Package", FormatWatts(*s.power.cpuPackageWatts, 1)});
        }
        if (s.power.cpuCoresWatts) {
            rows.push_back({L"CPU Cores", FormatWatts(*s.power.cpuCoresWatts, 1)});
        }
        if (s.power.gpuWatts) {
            rows.push_back({L"GPU Power", FormatWatts(*s.power.gpuWatts, 1)});
        } else if (s.power.gpuPowerLimitWatts) {
            rows.push_back({L"GPU Power", L"N/A (Limit " + FormatWatts(*s.power.gpuPowerLimitWatts, 0) + L")"});
        }
        wchar_t whBuf[48];
        std::swprintf(whBuf, std::size(whBuf), L"%.3f Wh", s.power.sessionEnergyWh);
        rows.push_back({L"Session Energy", whBuf});
        break;
    }
    case MetricKind::Storage:
    default: {
        title = L"Storage";
        rows.push_back({L"Active Time", FormatPercent(s.storage.activeTimePct, 1)});
        rows.push_back({L"Read Speed", FormatSpeed(s.storage.readBytesPerSec)});
        rows.push_back({L"Write Speed", FormatSpeed(s.storage.writeBytesPerSec)});
        if (!s.storage.volumes.empty()) {
            const auto& v = s.storage.volumes.front();
            rows.push_back({v.rootPath + L" Free", FormatBytes(v.freeBytes, 1) + L" / " + FormatBytes(v.totalBytes, 1)});
        }
        break;
    }
    }
}

void TooltipWindow::RenderAndPresent() {
    if (!hwnd_ || !activeMetric_) return;

    std::wstring title;
    std::vector<Row> rows;
    BuildContent(*activeMetric_, title, rows);

    HMONITOR mon = MonitorFromRect(&anchorRect_, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(mon, &mi);

    const UINT dpi = GetDpiForWindowSafe(hwnd_);
    const float dpiScale = static_cast<float>(dpi) / 96.0f;

    FontSpec titleSpec = typo_.ResolveFor(FontTarget::Tooltip);
    titleSpec.sizePt = 9.5f * cfg_.fontScale;
    titleSpec.weight = 600;
    FontSpec rowSpec = typo_.ResolveFor(FontTarget::Tooltip);
    rowSpec.sizePt = 9.0f * cfg_.fontScale;
    rowSpec.weight = 400;

    const float pad = 12.0f;
    const float rowH = 20.0f * cfg_.fontScale;
    const float headerH = 26.0f * cfg_.fontScale;
    const float dipW = static_cast<float>(std::clamp(cfg_.maxWidthPx, 220, 520));
    const float dipH = pad * 2.0f + headerH + 6.0f + static_cast<float>(rows.size()) * rowH;

    const int pxW = static_cast<int>(dipW * dpiScale + 0.5f);
    const int pxH = static_cast<int>(dipH * dpiScale + 0.5f);

    if (!surface_.Resize(pxW, pxH, static_cast<float>(dpi))) return;
    ID2D1DCRenderTarget* rt = surface_.BeginDraw();
    if (!rt) return;

    const ColorRGBA bg = cfg_.followTheme ? theme_.palette.tooltipBg : cfg_.customBg;
    const ColorRGBA fg = cfg_.followTheme ? theme_.palette.foreground : cfg_.customText;
    const ColorRGBA sec = cfg_.followTheme ? theme_.palette.secondaryText : cfg_.customText.WithOpacity(0.72f);
    const ColorRGBA brd = cfg_.followTheme ? theme_.palette.tooltipBorder : theme_.palette.border;

    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> br;
    rt->CreateSolidColorBrush(ToD2D(bg.WithOpacity(cfg_.opacity)), &br);

    const float r = std::max(6.0f, theme_.style.cornerRadius);
    D2D1_RECT_F cardRect = D2D1::RectF(1.0f, 1.0f, dipW - 1.0f, dipH - 1.0f);
    rt->FillRoundedRectangle(D2D1::RoundedRect(cardRect, r, r), br.Get());

    br->SetColor(ToD2D(brd.WithOpacity(0.85f)));
    rt->DrawRoundedRectangle(D2D1::RoundedRect(cardRect, r, r), br.Get(), 1.0f);

    // Header icon + title
    D2D1_RECT_F icoRect = D2D1::RectF(pad, pad + 3.0f, pad + 16.0f, pad + 19.0f);
    VectorIcons::DrawMetricIcon(rt, *activeMetric_, icoRect, theme_.palette.accent);

    if (auto tl = TypographyEngine::Instance().CreateLayout(
            title, titleSpec, dipW - pad * 2.0f - 22.0f, headerH,
            DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER)) {
        br->SetColor(ToD2D(fg));
        rt->DrawTextLayout(D2D1::Point2F(pad + 22.0f, pad), tl.Get(), br.Get());
    }

    // Divider
    br->SetColor(ToD2D(theme_.palette.border.WithOpacity(0.5f)));
    rt->DrawLine(D2D1::Point2F(pad, pad + headerH), D2D1::Point2F(dipW - pad, pad + headerH), br.Get(), 0.75f);

    // Rows
    float y = pad + headerH + 6.0f;
    const float labelW = (dipW - pad * 2.0f) * 0.45f;
    const float valW = (dipW - pad * 2.0f) * 0.55f;
    for (const auto& row : rows) {
        if (auto ll = TypographyEngine::Instance().CreateLayout(
                row.label, rowSpec, labelW, rowH,
                DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER)) {
            br->SetColor(ToD2D(sec));
            rt->DrawTextLayout(D2D1::Point2F(pad, y), ll.Get(), br.Get());
        }
        if (auto vl = TypographyEngine::Instance().CreateLayout(
                row.value, rowSpec, valW, rowH,
                DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER, -1.0f, 600)) {
            br->SetColor(ToD2D(fg));
            rt->DrawTextLayout(D2D1::Point2F(pad + labelW, y), vl.Get(), br.Get());
        }
        y += rowH;
    }

    surface_.EndDraw();

    // Smart placement relative to anchor rect & monitor bounds
    int anchorCx = (anchorRect_.left + anchorRect_.right) / 2;
    int dstX = anchorCx - pxW / 2;
    dstX = std::clamp(dstX, static_cast<int>(mi.rcMonitor.left) + 8, static_cast<int>(mi.rcMonitor.right) - pxW - 8);

    int dstY = anchorRect_.top - pxH - static_cast<int>(8 * dpiScale);
    if (dstY < mi.rcMonitor.top + 8) {
        dstY = anchorRect_.bottom + static_cast<int>(8 * dpiScale);
    }
    dstY = std::clamp(dstY, static_cast<int>(mi.rcMonitor.top) + 8, static_cast<int>(mi.rcMonitor.bottom) - pxH - 8);

    SetWindowPos(hwnd_, HWND_TOPMOST, dstX, dstY, pxW, pxH, SWP_NOACTIVATE);
    const BYTE masterAlpha = static_cast<BYTE>(std::clamp(alpha_, 0.0f, 1.0f) * 255.0f);
    surface_.Present(hwnd_, dstX, dstY, masterAlpha);
}

} // namespace byteon
