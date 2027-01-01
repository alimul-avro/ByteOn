#include "DashboardPages.h"
#include "../../resources/resource.h"
#include "../config/PresetGallery.h"
#include "../core/StartupManager.h"
#include "../core/WinUtils.h"
#include "../graphics/D2DContext.h"
#include "../graphics/GraphRenderer.h"
#include "../graphics/VectorIcons.h"
#include "../taskbar/TaskbarMonitorWindow.h"
#include "../taskbar/TaskbarRenderer.h"
#include "../typography/TypographyEngine.h"

#include <commdlg.h>
#include <wrl/client.h>
#include <algorithm>
#include <cstdio>

namespace byteon {

namespace {

void DrawPageHeader(
    ID2D1RenderTarget* rt,
    float x, float y, float w,
    const std::wstring& title,
    const std::wstring& subtitle,
    const DashboardState& st) {
    const auto& ds = st.config->typography.ResolveFor(FontTarget::Dashboard);
    UiToolkit::DrawLabel(rt, title, D2D1::RectF(x, y, x + w, y + 26), st.activeTheme.palette.foreground, ds, 15.0f, 700);
    UiToolkit::DrawLabel(rt, subtitle, D2D1::RectF(x, y + 26, x + w, y + 46), st.activeTheme.palette.secondaryText, ds, 9.5f, 400);
}

std::wstring OpenJsonDialog(HWND owner, bool saveMode, const wchar_t* defName) {
    wchar_t fileBuf[MAX_PATH]{};
    if (defName) wcscpy_s(fileBuf, defName);
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = L"JSON Files (*.json)\0*.json\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = L"json";
    ofn.Flags = saveMode ? (OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST) : (OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST);
    BOOL ok = saveMode ? GetSaveFileNameW(&ofn) : GetOpenFileNameW(&ofn);
    return ok ? std::wstring(fileBuf) : std::wstring();
}

const wchar_t* SubMetricNames(MetricKind k, int idx) {
    switch (k) {
    case MetricKind::Cpu: return idx == 0 ? L"CPU %" : (idx == 1 ? L"Temp" : L"Freq");
    case MetricKind::Ram: return idx == 0 ? L"RAM %" : (idx == 1 ? L"Used GB" : L"Commit");
    case MetricKind::Gpu: return idx == 0 ? L"GPU %" : (idx == 1 ? L"Temp" : L"VRAM");
    case MetricKind::Network: return idx == 0 ? L"Down" : (idx == 1 ? L"Up" : L"Combined");
    case MetricKind::Battery: return idx == 0 ? L"Bat %" : (idx == 1 ? L"Status" : L"Time");
    case MetricKind::Storage: return idx == 0 ? L"Active %" : (idx == 1 ? L"R/W Speed" : L"Temp");
    case MetricKind::Power: return idx == 0 ? L"Total W" : (idx == 1 ? L"CPU W" : L"GPU W");
    default: return L"";
    }
}

} // namespace

float DashboardPages::RenderTaskbar(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState& in) {
    DrawPageHeader(rt, x, y, w, L"Taskbar Monitor & Profiles",
        L"Customize taskbar layout, modules, ordering, spacing, and switchable profiles with live preview", st);
    float curY = y + 54.0f;
    const auto& ds = st.config->typography.ResolveFor(FontTarget::Dashboard);
    auto& tb = st.config->taskbar;

    // 1. LIVE TASKBAR PREVIEW STRIP
    D2D1_RECT_F prevCard = D2D1::RectF(x, curY, x + w, curY + 104.0f);
    UiToolkit::DrawCard(rt, prevCard, st.activeTheme);
    UiToolkit::DrawLabel(rt, L"Live Taskbar Preview", D2D1::RectF(x + 16, curY + 10, x + 220, curY + 30),
        st.activeTheme.palette.foreground, ds, 10.5f, 600);
    if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 166, curY + 8, x + w - 14, curY + 32),
            st.previewLightTaskbar ? L"Backdrop: Light Win11" : L"Backdrop: Dark Win11",
            st.activeTheme, st.config->typography, in, false, st.previewLightTaskbar, false, 8.2f)) {
        st.previewLightTaskbar = !st.previewLightTaskbar;
    }

    // Simulated Windows 11 taskbar strip
    D2D1_RECT_F simBar = D2D1::RectF(x + 14, curY + 38, x + w - 14, curY + 88);
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> br;
    const bool simLight = st.previewLightTaskbar;
    ColorRGBA simBg = simLight ? ColorRGBA(228, 234, 244, 255) : ColorRGBA(20, 24, 34, 255);
    rt->CreateSolidColorBrush(ToD2D(simBg), &br);
    rt->FillRoundedRectangle(D2D1::RoundedRect(simBar, 8.0f, 8.0f), br.Get());
    br->SetColor(ToD2D(simLight ? ColorRGBA(185, 196, 214, 180) : ColorRGBA(58, 70, 92, 160)));
    rt->DrawRoundedRectangle(D2D1::RoundedRect(simBar, 8.0f, 8.0f), br.Get(), 1.0f);

    // Simulated Windows 11 Start glyph on far left
    {
        float sx = simBar.left + 16.0f;
        float sy = simBar.top + 17.0f;
        br->SetColor(ToD2D(ColorRGBA(37, 150, 245, 255)));
        rt->FillRectangle(D2D1::RectF(sx, sy, sx + 7.0f, sy + 7.0f), br.Get());
        rt->FillRectangle(D2D1::RectF(sx + 8.5f, sy, sx + 15.5f, sy + 7.0f), br.Get());
        rt->FillRectangle(D2D1::RectF(sx, sy + 8.5f, sx + 7.0f, sy + 15.5f), br.Get());
        rt->FillRectangle(D2D1::RectF(sx + 8.5f, sy + 8.5f, sx + 15.5f, sy + 15.5f), br.Get());
    }

    // Render live TaskbarRenderer inside simulated taskbar (adapt theme.style.isDark when testing SeamlessBlend/AccentBar)
    ThemeDefinition simTheme = st.activeTheme;
    if (tb.surfaceStyle == TaskbarSurfaceStyle::SeamlessBlend || tb.surfaceStyle == TaskbarSurfaceStyle::AccentBar) {
        simTheme.style.isDark = !simLight;
    }
    const float barH = 40.0f;
    auto measured = TaskbarRenderer::Measure(barH, *st.snapshot, *st.config);
    const float availSimW = std::max(60.0f, (simBar.right - simBar.left) - 104.0f);
    const float drawW = std::min(measured.widthDip, availSimW);
    const float simX = (tb.position == TaskbarPosition::Left)
        ? (simBar.left + 44.0f) : (simBar.right - 56.0f - drawW);
    const float simY = simBar.top + (50.0f - barH) * 0.5f;

    D2D1_MATRIX_3X2_F oldXf;
    rt->GetTransform(&oldXf);
    rt->SetTransform(D2D1::Matrix3x2F::Translation(simX, simY) * oldXf);
    TaskbarRenderer::Render(rt, drawW, barH, *st.snapshot, *st.config, simTheme, nullptr, true);
    rt->SetTransform(oldXf);

    // Simulated tray clock on far right
    UiToolkit::DrawLabel(rt, L"15:46", D2D1::RectF(simBar.right - 52, simBar.top + 6, simBar.right - 8, simBar.bottom - 6),
        simLight ? ColorRGBA(26, 36, 52, 255) : ColorRGBA(228, 234, 244, 255),
        ds, 8.6f, 500, DWRITE_TEXT_ALIGNMENT_CENTER);
    curY += 116.0f;

    // 2. PROFILE MANAGER BAR
    D2D1_RECT_F profCard = D2D1::RectF(x, curY, x + w, curY + 98.0f);
    UiToolkit::DrawCard(rt, profCard, st.activeTheme);
    UiToolkit::DrawLabel(rt, L"Taskbar & Monitoring Profiles", D2D1::RectF(x + 16, curY + 10, x + 280, curY + 32),
        st.activeTheme.palette.foreground, ds, 11.0f, 600);

    auto profiles = st.profileManager->GetAllProfiles();
    std::vector<std::wstring> profNames;
    int activeProfIdx = 0;
    for (size_t i = 0; i < profiles.size(); ++i) {
        profNames.push_back(Utf8ToWide(profiles[i].name));
        if (profiles[i].id == st.config->activeProfileId) activeProfIdx = static_cast<int>(i);
    }
    UiToolkit::DrawDropdown(rt, 2001, D2D1::RectF(x + 16, curY + 38, x + 260, curY + 68),
        profNames, activeProfIdx, st.activeTheme, st.config->typography, in, [&st, profiles](int idx) {
            if (idx >= 0 && idx < static_cast<int>(profiles.size()) && st.onApplyProfile) {
                st.onApplyProfile(profiles[static_cast<size_t>(idx)].id);
            }
        });

    float px = x + 270.0f;
    if (UiToolkit::DrawButton(rt, D2D1::RectF(px, curY + 38, px + 88, curY + 68), L"Save New",
            st.activeTheme, st.config->typography, in, true, false, false, 8.8f)) {
        std::string newId = st.profileManager->CreateProfileFromCurrent(
            "Custom " + std::to_string(profiles.size() + 1), *st.config);
        st.config->activeProfileId = newId;
        st.statusBanner = L"Saved new custom profile.";
        if (st.onConfigChanged) st.onConfigChanged();
    }
    px += 96.0f;
    if (UiToolkit::DrawButton(rt, D2D1::RectF(px, curY + 38, px + 84, curY + 68), L"Duplicate",
            st.activeTheme, st.config->typography, in, false, false, false, 8.8f)) {
        std::string dupId = st.profileManager->DuplicateProfile(st.config->activeProfileId, "");
        if (!dupId.empty()) {
            st.config->activeProfileId = dupId;
            st.statusBanner = L"Profile duplicated.";
            if (st.onConfigChanged) st.onConfigChanged();
        }
    }
    px += 92.0f;
    if (UiToolkit::DrawButton(rt, D2D1::RectF(px, curY + 38, px + 72, curY + 68), L"Import",
            st.activeTheme, st.config->typography, in, false, false, false, 8.8f)) {
        auto path = OpenJsonDialog(st.hwnd, false, nullptr);
        if (!path.empty()) {
            if (auto imp = ProfileManager::ImportProfileFromFile(path)) {
                std::string newId = st.profileManager->CreateProfileFromCurrent(imp->name, imp->config);
                if (st.onApplyProfile) st.onApplyProfile(newId);
                st.statusBanner = L"Imported profile: " + Utf8ToWide(imp->name);
            }
        }
    }
    px += 80.0f;
    if (UiToolkit::DrawButton(rt, D2D1::RectF(px, curY + 38, px + 72, curY + 68), L"Export",
            st.activeTheme, st.config->typography, in, false, false, false, 8.8f)) {
        if (auto curP = st.profileManager->FindById(st.config->activeProfileId)) {
            auto path = OpenJsonDialog(st.hwnd, true, L"byteon_profile.json");
            if (!path.empty()) {
                ProfileEntry outP = *curP;
                outP.config = *st.config;
                if (ProfileManager::ExportProfileToFile(outP, path)) {
                    st.statusBanner = L"Profile exported cleanly.";
                }
            }
        }
    }
    if (activeProfIdx >= 0 && !profiles[static_cast<size_t>(activeProfIdx)].builtin) {
        if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 88, curY + 38, x + w - 16, curY + 68), L"Delete",
                st.activeTheme, st.config->typography, in, false, false, true, 8.8f)) {
            st.profileManager->DeleteProfile(st.config->activeProfileId);
            if (st.onApplyProfile) st.onApplyProfile("standard");
        }
    }
    curY += 110.0f;

    // 3. LAYOUT, BLENDING, COLOR & GRAPH CONTROLS
    D2D1_RECT_F layCard = D2D1::RectF(x, curY, x + w, curY + 506.0f);
    UiToolkit::DrawCard(rt, layCard, st.activeTheme);
    float ly = curY + 12.0f;
    if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, ly, x + w - 16, ly + 34),
            L"Enable Taskbar Monitor", L"Display hardware indicators directly on the Windows taskbar",
            tb.enabled, st.activeTheme, st.config->typography, in)) {
        if (st.onConfigChanged) st.onConfigChanged();
    }
    ly += 38.0f;

    // Layout selector + Integration mode + Position + Separator
    std::vector<std::wstring> layoutOpts;
    for (int i = 0; i <= 10; ++i) layoutOpts.push_back(Utf8ToWide(TaskbarLayoutName(static_cast<TaskbarLayoutType>(i))));
    UiToolkit::DrawLabel(rt, L"Built-in Layout", D2D1::RectF(x + 16, ly, x + 170, ly + 30), st.activeTheme.palette.foreground, ds, 9.5f, 500);
    UiToolkit::DrawDropdown(rt, 2002, D2D1::RectF(x + 175, ly, x + w * 0.5f - 8, ly + 30),
        layoutOpts, static_cast<int>(tb.layout), st.activeTheme, st.config->typography, in, [&tb, &st](int idx) {
            tb.layout = static_cast<TaskbarLayoutType>(idx);
            if (st.onConfigChanged) st.onConfigChanged();
        });

    std::vector<std::wstring> modeOpts{L"Auto (Win11 Overlay / Win10 Embedded)", L"Docked Overlay (Always Reliable)", L"Embedded Child (Shell_TrayWnd)"};
    UiToolkit::DrawLabel(rt, L"Integration Mode", D2D1::RectF(x + w * 0.5f + 8, ly, x + w * 0.5f + 130, ly + 30), st.activeTheme.palette.foreground, ds, 9.5f, 500);
    UiToolkit::DrawDropdown(rt, 2003, D2D1::RectF(x + w * 0.5f + 135, ly, x + w - 16, ly + 30),
        modeOpts, static_cast<int>(tb.integrationMode), st.activeTheme, st.config->typography, in, [&tb, &st](int idx) {
            tb.integrationMode = static_cast<TaskbarIntegrationMode>(idx);
            if (st.onConfigChanged) st.onConfigChanged();
        });
    ly += 38.0f;

    std::vector<std::wstring> posOpts{L"Auto (Near Tray)", L"Left Side", L"Right Side"};
    UiToolkit::DrawLabel(rt, L"Taskbar Position", D2D1::RectF(x + 16, ly, x + 170, ly + 30), st.activeTheme.palette.foreground, ds, 9.5f, 500);
    UiToolkit::DrawDropdown(rt, 2004, D2D1::RectF(x + 175, ly, x + w * 0.5f - 8, ly + 30),
        posOpts, static_cast<int>(tb.position), st.activeTheme, st.config->typography, in, [&tb, &st](int idx) {
            tb.position = static_cast<TaskbarPosition>(idx);
            if (st.onConfigChanged) st.onConfigChanged();
        });

    std::vector<std::wstring> sepOpts{L"None", L"Vertical Pipe (|)", L"Center Dot (•)", L"Wide Space"};
    UiToolkit::DrawLabel(rt, L"Module Separator", D2D1::RectF(x + w * 0.5f + 8, ly, x + w * 0.5f + 130, ly + 30), st.activeTheme.palette.foreground, ds, 9.5f, 500);
    UiToolkit::DrawDropdown(rt, 2005, D2D1::RectF(x + w * 0.5f + 135, ly, x + w - 16, ly + 30),
        sepOpts, static_cast<int>(tb.separator), st.activeTheme, st.config->typography, in, [&tb, &st](int idx) {
            tb.separator = static_cast<TaskbarSeparatorStyle>(idx);
            if (st.onConfigChanged) st.onConfigChanged();
        });
    ly += 38.0f;

    // Blending Style + Text Color Style
    std::vector<std::wstring> surfOpts{
        L"Seamless Blend (TrafficMonitor)", L"Frosted Glass Pill",
        L"Solid Theme Card", L"Accent Underline Bar"
    };
    UiToolkit::DrawLabel(rt, L"Taskbar Blend Style", D2D1::RectF(x + 16, ly, x + 170, ly + 30), st.activeTheme.palette.foreground, ds, 9.5f, 500);
    UiToolkit::DrawDropdown(rt, 2006, D2D1::RectF(x + 175, ly, x + w * 0.5f - 8, ly + 30),
        surfOpts, static_cast<int>(tb.surfaceStyle), st.activeTheme, st.config->typography, in, [&tb, &st](int idx) {
            tb.surfaceStyle = static_cast<TaskbarSurfaceStyle>(idx);
            if (st.onConfigChanged) st.onConfigChanged();
        });

    std::vector<std::wstring> colOpts{
        L"Metric Colored (TrafficMonitor)", L"Theme Foreground",
        L"Adaptive Taskbar Ink", L"Threshold Heatmap"
    };
    UiToolkit::DrawLabel(rt, L"Text Color Style", D2D1::RectF(x + w * 0.5f + 8, ly, x + w * 0.5f + 130, ly + 30), st.activeTheme.palette.foreground, ds, 9.5f, 500);
    UiToolkit::DrawDropdown(rt, 2007, D2D1::RectF(x + w * 0.5f + 135, ly, x + w - 16, ly + 30),
        colOpts, static_cast<int>(tb.colorMode), st.activeTheme, st.config->typography, in, [&tb, &st](int idx) {
            tb.colorMode = static_cast<TaskbarColorMode>(idx);
            if (st.onConfigChanged) st.onConfigChanged();
        });
    ly += 38.0f;

    // Graph View Variation + Bold Quick Toggle
    std::vector<std::wstring> grOpts{
        L"None", L"Sparkline Area", L"Sparkline Line",
        L"Mini Equalizer Bars", L"Inline Progress Meter", L"Backdrop Fill Graph",
        L"Backdrop Bars (Low/High)"
    };
    UiToolkit::DrawLabel(rt, L"Graph Variation", D2D1::RectF(x + 16, ly, x + 170, ly + 30), st.activeTheme.palette.foreground, ds, 9.5f, 500);
    UiToolkit::DrawDropdown(rt, 2008, D2D1::RectF(x + 175, ly, x + w * 0.5f - 8, ly + 30),
        grOpts, static_cast<int>(tb.graphStyle), st.activeTheme, st.config->typography, in, [&tb, &st](int idx) {
            tb.graphStyle = static_cast<TaskbarGraphStyle>(idx);
            tb.showMiniGraph = (tb.graphStyle == TaskbarGraphStyle::SparklineArea ||
                                tb.graphStyle == TaskbarGraphStyle::SparklineLine ||
                                tb.graphStyle == TaskbarGraphStyle::MiniBars);
            if (st.onConfigChanged) st.onConfigChanged();
        });

    if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 166, ly, x + w - 16, ly + 30),
            L"All Font Settings →", st.activeTheme, st.config->typography, in, false, false, false, 8.6f)) {
        st.activePage = DashboardPage::Settings;
        st.settingsTab = SettingsSubTab::Fonts;
    }
    bool boldNum = (st.config->typography.global.weight >= 600);
    if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + w * 0.5f + 8, ly, x + w - 178, ly + 30),
            L"Bold Font", L"", boldNum, st.activeTheme, st.config->typography, in)) {
        st.config->typography.global.weight = boldNum ? 600 : 400;
        if (st.onConfigChanged) st.onConfigChanged();
    }
    ly += 38.0f;

    if (UiToolkit::DrawSlider(rt, 2104, D2D1::RectF(x + 16, ly, x + w - 16, ly + 28),
            L"Taskbar Font Size", st.config->typography.global.sizePt, 7.5f, 16.0f, L" pt", 1,
            st.activeTheme, st.config->typography, in)) {
        if (st.onConfigChanged) st.onConfigChanged();
    }
    ly += 34.0f;

    // Visual checkboxes row (with crisp column separation)
    const float togW = (w - 64.0f) / 3.0f;
    if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, ly, x + 16 + togW - 12, ly + 30), L"Show Icons", L"", tb.showIcons, st.activeTheme, st.config->typography, in)) {
        if (st.onConfigChanged) st.onConfigChanged();
    }
    if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 32 + togW, ly, x + 32 + togW * 2 - 12, ly + 30), L"Show Labels", L"", tb.showLabels, st.activeTheme, st.config->typography, in)) {
        if (st.onConfigChanged) st.onConfigChanged();
    }
    if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 48 + togW * 2, ly, x + w - 16, ly + 30), L"Mini Graphs", L"", tb.showMiniGraph, st.activeTheme, st.config->typography, in)) {
        if (tb.showMiniGraph && (tb.graphStyle == TaskbarGraphStyle::None || tb.graphStyle == TaskbarGraphStyle::InlineMeter || tb.graphStyle == TaskbarGraphStyle::BackdropGraph || tb.graphStyle == TaskbarGraphStyle::BackdropBars)) {
            tb.graphStyle = TaskbarGraphStyle::SparklineArea;
        } else if (!tb.showMiniGraph && (tb.graphStyle == TaskbarGraphStyle::SparklineArea || tb.graphStyle == TaskbarGraphStyle::SparklineLine || tb.graphStyle == TaskbarGraphStyle::MiniBars)) {
            tb.graphStyle = TaskbarGraphStyle::BackdropBars;
        }
        if (st.onConfigChanged) st.onConfigChanged();
    }
    ly += 36.0f;

    float sp = static_cast<float>(tb.spacingPx);
    if (UiToolkit::DrawSlider(rt, 2101, D2D1::RectF(x + 16, ly, x + w - 16, ly + 28), L"Module Spacing", sp, 0.0f, 32.0f, L" px", 0, st.activeTheme, st.config->typography, in)) {
        tb.spacingPx = static_cast<int>(sp);
        if (st.onConfigChanged) st.onConfigChanged();
    }
    ly += 32.0f;

    float pad = static_cast<float>(tb.paddingPx);
    if (UiToolkit::DrawSlider(rt, 2102, D2D1::RectF(x + 16, ly, x + w - 16, ly + 28), L"Panel Padding", pad, 2.0f, 24.0f, L" px", 0, st.activeTheme, st.config->typography, in)) {
        tb.paddingPx = static_cast<int>(pad);
        if (st.onConfigChanged) st.onConfigChanged();
    }
    ly += 32.0f;

    float hOv = static_cast<float>(tb.heightOverridePx);
    if (UiToolkit::DrawSlider(rt, 2103, D2D1::RectF(x + 16, ly, x + w - 16, ly + 28), L"Height Override (0=Auto)", hOv, 0.0f, 64.0f, L" px", 0, st.activeTheme, st.config->typography, in)) {
        tb.heightOverridePx = static_cast<int>(hOv);
        if (st.onConfigChanged) st.onConfigChanged();
    }
    ly += 34.0f;

    if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, ly, x + w * 0.55f, ly + 30),
            L"Auto-Hide in Fullscreen", L"", tb.hideInFullscreen, st.activeTheme, st.config->typography, in)) {
        if (st.onConfigChanged) st.onConfigChanged();
    }
    if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 170, ly, x + w - 16, ly + 30),
            L"Restore Default Layout", st.activeTheme, st.config->typography, in)) {
        tb = TaskbarConfig();
        if (st.onConfigChanged) st.onConfigChanged();
    }
    ly += 38.0f;

    auto displayLabels = TaskbarMonitorWindow::EnumerateDisplayLabels();
    int monIdx = std::clamp(tb.targetMonitorIndex, 0, static_cast<int>(displayLabels.size()) - 1);
    UiToolkit::DrawLabel(rt, L"Target Display", D2D1::RectF(x + 16, ly, x + 170, ly + 30), st.activeTheme.palette.foreground, ds, 9.5f, 500);
    UiToolkit::DrawDropdown(rt, 2009, D2D1::RectF(x + 175, ly, x + w - 16, ly + 30),
        displayLabels, monIdx, st.activeTheme, st.config->typography, in, [&tb, &st](int idx) {
            tb.targetMonitorIndex = idx;
            if (st.onConfigChanged) st.onConfigChanged();
        });
    curY += 518.0f;

    // 4. MODULE ORDER & PER-MODULE SUB-METRICS EDITOR
    const float modCardH = 54.0f + static_cast<float>(tb.modules.size()) * 48.0f;
    UiToolkit::DrawCard(rt, D2D1::RectF(x, curY, x + w, curY + modCardH), st.activeTheme);
    UiToolkit::DrawLabel(rt, L"Monitoring Modules (Enable, Reorder, & Sub-Metrics)",
        D2D1::RectF(x + 16, curY + 12, x + w - 16, curY + 34), st.activeTheme.palette.foreground, ds, 11.0f, 600);

    float my = curY + 44.0f;
    for (size_t i = 0; i < tb.modules.size(); ++i) {
        auto& mod = tb.modules[i];
        D2D1_RECT_F row = D2D1::RectF(x + 14, my, x + w - 14, my + 42.0f);
        UiToolkit::DrawCard(rt, row, st.activeTheme, true, false);

        VectorIcons::DrawMetricIcon(rt, mod.kind, D2D1::RectF(row.left + 10, row.top + 12, row.left + 28, row.top + 30),
            st.activeTheme.palette.accent);

        std::wstring mName = MetricKindFullName(mod.kind);
        if (mod.kind == MetricKind::Battery && !st.snapshot->battery.present) mName += L" (No Battery)";
        UiToolkit::DrawLabel(rt, mName, D2D1::RectF(row.left + 34, row.top, row.left + 185, row.bottom),
            st.activeTheme.palette.foreground, ds, 9.5f, 600);

        // Sub-metric toggle pills
        float bx = row.left + 190.0f;
        if (UiToolkit::DrawButton(rt, D2D1::RectF(bx, row.top + 7, bx + 78, row.bottom - 7),
                SubMetricNames(mod.kind, 0), st.activeTheme, st.config->typography, in, false, mod.showPrimary, false, 8.2f)) {
            mod.showPrimary = !mod.showPrimary;
            if (st.onConfigChanged) st.onConfigChanged();
        }
        bx += 84.0f;
        if (UiToolkit::DrawButton(rt, D2D1::RectF(bx, row.top + 7, bx + 78, row.bottom - 7),
                SubMetricNames(mod.kind, 1), st.activeTheme, st.config->typography, in, false, mod.showSecondary, false, 8.2f)) {
            mod.showSecondary = !mod.showSecondary;
            if (st.onConfigChanged) st.onConfigChanged();
        }
        bx += 84.0f;
        if (UiToolkit::DrawButton(rt, D2D1::RectF(bx, row.top + 7, bx + 78, row.bottom - 7),
                SubMetricNames(mod.kind, 2), st.activeTheme, st.config->typography, in, false, mod.showTertiary, false, 8.2f)) {
            mod.showTertiary = !mod.showTertiary;
            if (st.onConfigChanged) st.onConfigChanged();
        }

        // Up / Down / Enable
        if (i > 0 && UiToolkit::DrawButton(rt, D2D1::RectF(row.right - 132, row.top + 7, row.right - 98, row.bottom - 7),
                L"↑", st.activeTheme, st.config->typography, in, false, false, false, 9.5f)) {
            std::swap(tb.modules[i], tb.modules[i - 1]);
            if (st.onConfigChanged) st.onConfigChanged();
            break;
        }
        if (i + 1 < tb.modules.size() && UiToolkit::DrawButton(rt, D2D1::RectF(row.right - 94, row.top + 7, row.right - 60, row.bottom - 7),
                L"↓", st.activeTheme, st.config->typography, in, false, false, false, 9.5f)) {
            std::swap(tb.modules[i], tb.modules[i + 1]);
            if (st.onConfigChanged) st.onConfigChanged();
            break;
        }
        if (UiToolkit::DrawButton(rt, D2D1::RectF(row.right - 54, row.top + 7, row.right - 8, row.bottom - 7),
                mod.enabled ? L"On" : L"Off", st.activeTheme, st.config->typography, in, mod.enabled, false, false, 8.5f)) {
            mod.enabled = !mod.enabled;
            if (st.onConfigChanged) st.onConfigChanged();
        }

        my += 48.0f;
    }
    return curY + modCardH;
}

float DashboardPages::RenderFloating(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState& in) {
    DrawPageHeader(rt, x, y, w, L"Floating Desktop Monitor",
        L"Configure the optional draggable, resizable overlay widget independently or synced with the taskbar", st);
    float curY = y + 56.0f;
    auto& fl = st.config->floating;
    const auto& ds = st.config->typography.ResolveFor(FontTarget::Dashboard);

    D2D1_RECT_F card = D2D1::RectF(x, curY, x + w, curY + 378.0f);
    UiToolkit::DrawCard(rt, card, st.activeTheme);
    float cy = curY + 14.0f;

    auto changed = [&]() { if (st.onConfigChanged) st.onConfigChanged(); };

    if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, cy, x + w - 16, cy + 34),
            L"Show Floating Monitor", L"Display draggable hardware widget on your desktop", fl.enabled, st.activeTheme, st.config->typography, in)) changed();
    cy += 38.0f;
    if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, cy, x + w - 16, cy + 34),
            L"Always on Top", L"Keep floating monitor above other application windows", fl.alwaysOnTop, st.activeTheme, st.config->typography, in)) changed();
    cy += 38.0f;
    if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, cy, x + w - 16, cy + 34),
            L"Synchronize Appearance with Taskbar", L"Share active theme & font styling, or pick an independent theme", fl.syncWithTaskbar, st.activeTheme, st.config->typography, in)) changed();
    cy += 38.0f;

    if (!fl.syncWithTaskbar) {
        auto allThemes = st.themeEngine->GetAllThemes();
        std::vector<std::wstring> tNames;
        int sel = 0;
        for (size_t i = 0; i < allThemes.size(); ++i) {
            tNames.push_back(Utf8ToWide(allThemes[i].name));
            if (allThemes[i].id == fl.themeId) sel = static_cast<int>(i);
        }
        UiToolkit::DrawLabel(rt, L"Floating Theme", D2D1::RectF(x + 16, cy, x + 170, cy + 30), st.activeTheme.palette.foreground, ds, 9.5f, 500);
        UiToolkit::DrawDropdown(rt, 3001, D2D1::RectF(x + 180, cy, x + w - 16, cy + 30), tNames, sel,
            st.activeTheme, st.config->typography, in, [&fl, allThemes, changed](int idx) {
                if (idx >= 0 && idx < static_cast<int>(allThemes.size())) {
                    fl.themeId = allThemes[static_cast<size_t>(idx)].id;
                    changed();
                }
            });
        cy += 38.0f;
    }

    float opPct = fl.opacity * 100.0f;
    if (UiToolkit::DrawSlider(rt, 3101, D2D1::RectF(x + 16, cy, x + w - 16, cy + 28),
            L"Window Opacity", opPct, 25.0f, 100.0f, L"%", 0, st.activeTheme, st.config->typography, in)) {
        fl.opacity = opPct / 100.0f;
        changed();
    }
    cy += 34.0f;

    const float third = (w - 48.0f) / 3.0f;
    if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, cy, x + 16 + third, cy + 30), L"Compact Mode", L"", fl.compactMode, st.activeTheme, st.config->typography, in)) changed();
    if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 24 + third, cy, x + 24 + third * 2, cy + 30), L"Show Graphs", L"", fl.showGraphs, st.activeTheme, st.config->typography, in)) changed();
    if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 32 + third * 2, cy, x + w - 16, cy + 30), L"Remember Pos", L"", fl.rememberPosition, st.activeTheme, st.config->typography, in)) changed();
    cy += 40.0f;

    UiToolkit::DrawLabel(rt, L"Visible Modules:", D2D1::RectF(x + 16, cy, x + 150, cy + 28), st.activeTheme.palette.foreground, ds, 9.5f, 600);
    float mx = x + 150.0f;
    for (size_t i = 0; i < static_cast<size_t>(MetricKind::Count); ++i) {
        MetricKind k = static_cast<MetricKind>(i);
        if (UiToolkit::DrawButton(rt, D2D1::RectF(mx, cy, mx + 64, cy + 28),
                MetricKindLabel(k), st.activeTheme, st.config->typography, in, false, fl.moduleEnabled[i], false, 8.8f)) {
            fl.moduleEnabled[i] = !fl.moduleEnabled[i];
            changed();
        }
        mx += 70.0f;
    }
    cy += 38.0f;

    if (UiToolkit::DrawButton(rt, D2D1::RectF(x + 16, cy, x + 186, cy + 30),
            L"Reset Position (Top-Left)", st.activeTheme, st.config->typography, in)) {
        fl.posX = 48;
        fl.posY = 48;
        changed();
    }
    if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 206, cy, x + w - 16, cy + 30),
            L"Click-Through Gaming HUD (Ctrl+Alt+O)", L"", fl.clickThrough, st.activeTheme, st.config->typography, in)) {
        changed();
    }
    return curY + 388.0f;
}

float DashboardPages::RenderThemes(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState& in) {
    DrawPageHeader(rt, x, y, w, L"Themes & Preset Gallery",
        L"27 handcrafted themes, 8 coordinated presets, automatic Windows appearance, and custom theme editor", st);
    float curY = y + 54.0f;
    const auto& ds = st.config->typography.ResolveFor(FontTarget::Dashboard);

    // 1. COORDINATED PRESET GALLERY (8 cards)
    UiToolkit::DrawLabel(rt, L"Coordinated Visual Presets (Theme + Layout + Typography + Hover)",
        D2D1::RectF(x, curY, x + w, curY + 22), st.activeTheme.palette.foreground, ds, 11.0f, 600);
    curY += 28.0f;

    const auto& presets = PresetGallery::GetPresets();
    const float pGap = 10.0f;
    const float pW = (w - pGap * 3.0f) / 4.0f;
    const float pH = 74.0f;
    for (size_t i = 0; i < presets.size(); ++i) {
        size_t col = i % 4;
        size_t row = i / 4;
        float px = x + static_cast<float>(col) * (pW + pGap);
        float py = curY + static_cast<float>(row) * (pH + pGap);
        D2D1_RECT_F pr = D2D1::RectF(px, py, px + pW, py + pH);
        auto thOpt = st.themeEngine->FindById(presets[i].themeId);
        bool isCur = (st.config->theme.activeThemeId == presets[i].themeId &&
                      st.config->taskbar.layout == presets[i].layout);
        UiToolkit::DrawCard(rt, pr, st.activeTheme, false, isCur);

        if (thOpt) {
            Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> br;
            rt->CreateSolidColorBrush(ToD2D(thOpt->palette.background), &br);
            rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(px + 10, py + 10, px + 34, py + 24), 3, 3), br.Get());
            rt->CreateSolidColorBrush(ToD2D(thOpt->palette.accent), &br);
            rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(px + 38, py + 10, px + 54, py + 24), 3, 3), br.Get());
        }
        UiToolkit::DrawLabel(rt, Utf8ToWide(presets[i].name), D2D1::RectF(px + 60, py + 8, px + pW - 8, py + 26),
            st.activeTheme.palette.foreground, ds, 9.5f, 600);
        UiToolkit::DrawLabel(rt, Utf8ToWide(presets[i].subtitle), D2D1::RectF(px + 10, py + 28, px + pW - 10, py + pH - 6),
            st.activeTheme.palette.secondaryText, ds, 8.0f, 400, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, true);

        if (!in.consumed && in.mouseJustReleased &&
            in.mouseX >= pr.left && in.mouseX <= pr.right && in.mouseY >= pr.top && in.mouseY <= pr.bottom) {
            in.consumed = true;
            if (st.onApplyPreset) st.onApplyPreset(presets[i].id);
        }
    }
    curY += 2.0f * (pH + pGap) + 12.0f;

    // 2. AUTOMATIC APPEARANCE CARD
    D2D1_RECT_F autoCard = D2D1::RectF(x, curY, x + w, curY + 96.0f);
    UiToolkit::DrawCard(rt, autoCard, st.activeTheme);
    UiToolkit::DrawLabel(rt, L"Automatic Appearance Mode", D2D1::RectF(x + 16, curY + 10, x + 260, curY + 32),
        st.activeTheme.palette.foreground, ds, 10.5f, 600);

    std::vector<std::wstring> appModes{L"Manual Selection", L"Follow Windows Light/Dark", L"Scheduled Day / Night"};
    UiToolkit::DrawDropdown(rt, 4001, D2D1::RectF(x + 16, curY + 40, x + 260, curY + 70), appModes,
        static_cast<int>(st.config->theme.appearanceMode), st.activeTheme, st.config->typography, in, [&st](int idx) {
            st.config->theme.appearanceMode = static_cast<ThemeAppearanceMode>(idx);
            if (st.onConfigChanged) st.onConfigChanged();
        });

    auto allThemes = st.themeEngine->GetAllThemes();
    std::vector<std::wstring> allNames;
    int lightIdx = 0, darkIdx = 0;
    for (size_t i = 0; i < allThemes.size(); ++i) {
        allNames.push_back(Utf8ToWide(allThemes[i].name));
        if (allThemes[i].id == st.config->theme.lightThemeId) lightIdx = static_cast<int>(i);
        if (allThemes[i].id == st.config->theme.darkThemeId) darkIdx = static_cast<int>(i);
    }
    UiToolkit::DrawLabel(rt, L"Light Theme", D2D1::RectF(x + 276, curY + 14, x + 460, curY + 34), st.activeTheme.palette.secondaryText, ds, 8.8f, 500);
    UiToolkit::DrawDropdown(rt, 4002, D2D1::RectF(x + 276, curY + 40, x + 470, curY + 70), allNames, lightIdx,
        st.activeTheme, st.config->typography, in, [&st, allThemes](int idx) {
            if (idx >= 0 && idx < static_cast<int>(allThemes.size())) {
                st.config->theme.lightThemeId = allThemes[static_cast<size_t>(idx)].id;
                if (st.onConfigChanged) st.onConfigChanged();
            }
        });
    UiToolkit::DrawLabel(rt, L"Dark Theme", D2D1::RectF(x + 482, curY + 14, x + w - 16, curY + 34), st.activeTheme.palette.secondaryText, ds, 8.8f, 500);
    UiToolkit::DrawDropdown(rt, 4003, D2D1::RectF(x + 482, curY + 40, x + w - 16, curY + 70), allNames, darkIdx,
        st.activeTheme, st.config->typography, in, [&st, allThemes](int idx) {
            if (idx >= 0 && idx < static_cast<int>(allThemes.size())) {
                st.config->theme.darkThemeId = allThemes[static_cast<size_t>(idx)].id;
                if (st.onConfigChanged) st.onConfigChanged();
            }
        });
    curY += 108.0f;

    // 3. CATEGORY FILTER + THEME BROWSER
    const ThemeCategory cats[] = {ThemeCategory::Light, ThemeCategory::Dark, ThemeCategory::Colorful, ThemeCategory::Special, ThemeCategory::Custom};
    const wchar_t* catLabels[] = {L"Light (7)", L"Dark (7)", L"Colorful (8)", L"Special (5)", L"Custom"};
    float cx = x;
    for (int i = 0; i < 5; ++i) {
        if (UiToolkit::DrawButton(rt, D2D1::RectF(cx, curY, cx + 106, curY + 30), catLabels[i],
                st.activeTheme, st.config->typography, in, false, st.themeFilterCat == cats[i], false, 9.0f)) {
            st.themeFilterCat = cats[i];
        }
        cx += 112.0f;
    }
    if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 210, curY, x + w - 110, curY + 30), L"Import JSON",
            st.activeTheme, st.config->typography, in, false, false, false, 8.8f)) {
        auto p = OpenJsonDialog(st.hwnd, false, nullptr);
        if (!p.empty()) {
            if (auto imp = ThemeEngine::ImportThemeFromFile(p)) {
                st.themeEngine->SaveCustomTheme(*imp);
                st.config->theme.appearanceMode = ThemeAppearanceMode::Manual;
                st.config->theme.activeThemeId = imp->id;
                st.themeFilterCat = ThemeCategory::Custom;
                if (st.onConfigChanged) st.onConfigChanged();
            }
        }
    }
    if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 102, curY, x + w, curY + 30), L"Export JSON",
            st.activeTheme, st.config->typography, in, false, false, false, 8.8f)) {
        auto p = OpenJsonDialog(st.hwnd, true, L"byteon_theme.json");
        if (!p.empty()) {
            ThemeEngine::ExportThemeToFile(st.activeTheme, p);
            st.statusBanner = L"Theme exported.";
        }
    }
    curY += 40.0f;

    auto catThemes = st.themeEngine->GetThemesByCategory(st.themeFilterCat);
    const float tGap = 10.0f;
    const float tW = (w - tGap * 2.0f) / 3.0f;
    const float tH = 66.0f;
    if (catThemes.empty()) {
        UiToolkit::DrawCard(rt, D2D1::RectF(x, curY, x + w, curY + 56.0f), st.activeTheme);
        UiToolkit::DrawLabel(rt, L"No custom themes saved yet. Click 'Customize Active Theme' below to create one.",
            D2D1::RectF(x + 16, curY + 12, x + w - 16, curY + 44), st.activeTheme.palette.secondaryText, ds, 9.5f, 400);
        curY += 68.0f;
    } else {
        for (size_t i = 0; i < catThemes.size(); ++i) {
            size_t col = i % 3;
            size_t row = i / 3;
            float tx = x + static_cast<float>(col) * (tW + tGap);
            float ty = curY + static_cast<float>(row) * (tH + tGap);
            D2D1_RECT_F tr = D2D1::RectF(tx, ty, tx + tW, ty + tH);
            bool sel = (st.activeTheme.id == catThemes[i].id);
            UiToolkit::DrawCard(rt, tr, st.activeTheme, false, sel);

            Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> br;
            ColorRGBA sw[4] = {catThemes[i].palette.background, catThemes[i].palette.surface, catThemes[i].palette.accent, catThemes[i].palette.cpuGraph};
            for (int k = 0; k < 4; ++k) {
                rt->CreateSolidColorBrush(ToD2D(sw[k]), &br);
                rt->FillRoundedRectangle(D2D1::RoundedRect(
                    D2D1::RectF(tx + 12 + k * 20, ty + 36, tx + 28 + k * 20, ty + 52), 4, 4), br.Get());
            }
            UiToolkit::DrawLabel(rt, Utf8ToWide(catThemes[i].name), D2D1::RectF(tx + 12, ty + 8, tx + tW - 12, ty + 30),
                st.activeTheme.palette.foreground, ds, 10.0f, sel ? 700 : 600);

            if (!in.consumed && in.mouseJustReleased &&
                in.mouseX >= tr.left && in.mouseX <= tr.right && in.mouseY >= tr.top && in.mouseY <= tr.bottom) {
                in.consumed = true;
                st.config->theme.appearanceMode = ThemeAppearanceMode::Manual;
                st.config->theme.activeThemeId = catThemes[i].id;
                st.hasDraftTheme = false;
                if (st.onConfigChanged) st.onConfigChanged();
            }
        }
        size_t rows = (catThemes.size() + 2) / 3;
        curY += static_cast<float>(rows) * (tH + tGap) + 8.0f;
    }

    // 4. CUSTOM THEME EDITOR (live HEX/color picker + style sliders)
    if (!st.hasDraftTheme || st.editingThemeId != st.activeTheme.id) {
        st.draftTheme = st.activeTheme;
        st.editingThemeId = st.activeTheme.id;
        st.hasDraftTheme = true;
    }

    D2D1_RECT_F edCard = D2D1::RectF(x, curY, x + w, curY + 340.0f);
    UiToolkit::DrawCard(rt, edCard, st.activeTheme);
    float ey = curY + 12.0f;
    UiToolkit::DrawLabel(rt, L"Custom Theme Editor — " + Utf8ToWide(st.draftTheme.name),
        D2D1::RectF(x + 16, ey, x + w - 260, ey + 26), st.activeTheme.palette.foreground, ds, 11.0f, 600);

    if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 250, ey - 2, x + w - 134, ey + 26),
            L"Save as Custom", st.activeTheme, st.config->typography, in, true, false, false, 8.8f)) {
        std::string newId = st.draftTheme.builtin
            ? st.themeEngine->DuplicateTheme(st.draftTheme.id, st.draftTheme.name + " Custom")
            : st.draftTheme.id;
        st.draftTheme.id = newId;
        st.draftTheme.builtin = false;
        st.draftTheme.category = ThemeCategory::Custom;
        st.themeEngine->SaveCustomTheme(st.draftTheme);
        st.config->theme.appearanceMode = ThemeAppearanceMode::Manual;
        st.config->theme.activeThemeId = newId;
        st.editingThemeId = newId;
        st.themeFilterCat = ThemeCategory::Custom;
        if (st.onConfigChanged) st.onConfigChanged();
    }
    if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 126, ey - 2, x + w - 16, ey + 26),
            L"Reset Midnight", st.activeTheme, st.config->typography, in, false, false, false, 8.8f)) {
        st.config->theme.appearanceMode = ThemeAppearanceMode::Manual;
        st.config->theme.activeThemeId = "midnight";
        st.hasDraftTheme = false;
        if (st.onConfigChanged) st.onConfigChanged();
    }
    ey += 36.0f;

    auto applyDraft = [&]() {
        if (st.draftTheme.builtin) {
            std::string newId = st.themeEngine->DuplicateTheme(st.draftTheme.id, st.draftTheme.name + " Custom");
            st.draftTheme.id = newId;
            st.draftTheme.name += " Custom";
            st.draftTheme.builtin = false;
            st.draftTheme.category = ThemeCategory::Custom;
        }
        st.themeEngine->SaveCustomTheme(st.draftTheme);
        st.config->theme.appearanceMode = ThemeAppearanceMode::Manual;
        st.config->theme.activeThemeId = st.draftTheme.id;
        st.editingThemeId = st.draftTheme.id;
        if (st.onConfigChanged) st.onConfigChanged();
    };

    const float cW = (w - 48.0f) * 0.5f;
    struct ColorItem { const wchar_t* lbl; ColorRGBA* ptr; };
    ColorItem cItems[] = {
        {L"Background", &st.draftTheme.palette.background},
        {L"Surface", &st.draftTheme.palette.surface},
        {L"Foreground Text", &st.draftTheme.palette.foreground},
        {L"Secondary Text", &st.draftTheme.palette.secondaryText},
        {L"Accent Color", &st.draftTheme.palette.accent},
        {L"Border Color", &st.draftTheme.palette.border},
        {L"Hover Color", &st.draftTheme.palette.hover},
        {L"CPU / Graph Color", &st.draftTheme.palette.cpuGraph}
    };
    for (int i = 0; i < 8; ++i) {
        float colX = x + 16.0f + static_cast<float>(i % 2) * (cW + 16.0f);
        float rowY = ey + static_cast<float>(i / 2) * 34.0f;
        if (UiToolkit::DrawColorRow(rt, st.hwnd, D2D1::RectF(colX, rowY, colX + cW, rowY + 30),
                cItems[i].lbl, *cItems[i].ptr, st.activeTheme, st.config->typography, in)) {
            applyDraft();
        }
    }
    ey += 4.0f * 34.0f + 8.0f;

    float op = st.draftTheme.style.backgroundOpacity * 100.0f;
    if (UiToolkit::DrawSlider(rt, 4101, D2D1::RectF(x + 16, ey, x + w - 16, ey + 28),
            L"Background Opacity", op, 20.0f, 100.0f, L"%", 0, st.activeTheme, st.config->typography, in)) {
        st.draftTheme.style.backgroundOpacity = op / 100.0f;
        applyDraft();
    }
    ey += 32.0f;
    if (UiToolkit::DrawSlider(rt, 4102, D2D1::RectF(x + 16, ey, x + w - 16, ey + 28),
            L"Corner Radius", st.draftTheme.style.cornerRadius, 0.0f, 20.0f, L" px", 0, st.activeTheme, st.config->typography, in)) {
        applyDraft();
    }
    ey += 32.0f;
    if (UiToolkit::DrawSlider(rt, 4103, D2D1::RectF(x + 16, ey, x + w - 16, ey + 28),
            L"Border Thickness", st.draftTheme.style.borderThickness, 0.0f, 3.0f, L" px", 1, st.activeTheme, st.config->typography, in)) {
        applyDraft();
    }
    return curY + 340.0f;
}

float DashboardPages::RenderSettings(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState& in) {
    DrawPageHeader(rt, x, y, w, L"Settings Center",
        L"Configure startup behavior, typography, hover styles, animations, graphs, polling, and diagnostics", st);
    float curY = y + 54.0f;
    const auto& ds = st.config->typography.ResolveFor(FontTarget::Dashboard);

    const wchar_t* tabs[] = {L"General", L"Fonts", L"Hover & Tooltip", L"Animations", L"Graphs", L"Monitoring", L"Advanced"};
    float tx = x;
    const float tabW = (w - 36.0f) / 7.0f;
    for (int i = 0; i < 7; ++i) {
        if (UiToolkit::DrawButton(rt, D2D1::RectF(tx, curY, tx + tabW, curY + 30), tabs[i],
                st.activeTheme, st.config->typography, in, false,
                static_cast<int>(st.settingsTab) == i, false, 8.6f)) {
            st.settingsTab = static_cast<SettingsSubTab>(i);
        }
        tx += tabW + 6.0f;
    }
    curY += 42.0f;

    auto changed = [&]() { if (st.onConfigChanged) st.onConfigChanged(); };

    if (st.settingsTab == SettingsSubTab::General) {
        D2D1_RECT_F card = D2D1::RectF(x, curY, x + w, curY + 528.0f);
        UiToolkit::DrawCard(rt, card, st.activeTheme);
        float gy = curY + 14.0f;
        if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, gy, x + w - 16, gy + 36),
                L"Start with Windows", L"Launch ByteOn automatically when you sign in (HKCU Run, no services)",
                st.config->general.startWithWindows, st.activeTheme, st.config->typography, in)) {
            st.statusBanner = st.config->general.startWithWindows
                ? L"Start with Windows enabled." : L"Start with Windows disabled.";
            changed();
        }
        gy += 42.0f;
        if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, gy, x + w - 16, gy + 36),
                L"Start Minimized to Tray", L"Keep Dashboard hidden on startup while Taskbar Monitor remains active",
                st.config->general.startMinimized, st.activeTheme, st.config->typography, in)) {
            st.statusBanner = st.config->general.startMinimized
                ? L"Start Minimized enabled." : L"Start Minimized disabled.";
            changed();
        }
        gy += 42.0f;
        if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, gy, x + w - 16, gy + 36),
                L"Minimize to System Tray on Close", L"Closing Dashboard hides the window instead of exiting ByteOn",
                st.config->general.minimizeToTray, st.activeTheme, st.config->typography, in)) changed();
        gy += 42.0f;
        if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, gy, x + w - 16, gy + 36),
                L"Global Keyboard Shortcuts", L"Ctrl+Alt+B Dashboard \u00B7 Ctrl+Alt+M Taskbar \u00B7 Ctrl+Alt+F Floating \u00B7 Ctrl+Alt+O HUD",
                st.config->general.globalHotkeys, st.activeTheme, st.config->typography, in)) changed();
        gy += 42.0f;
        if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, gy, x + w - 16, gy + 36),
                L"Low-End / Eco Performance Mode", L"Reduces polling rate (>=2s), disables Bezier graph curves/timers, and limits disk icon reads",
                st.config->monitoring.lowEndMode, st.activeTheme, st.config->typography, in)) {
            st.statusBanner = st.config->monitoring.lowEndMode
                ? L"Low-End / Eco Performance Mode enabled." : L"Low-End / Eco Performance Mode disabled.";
            changed();
        }
        gy += 42.0f;
        if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, gy, x + w - 210, gy + 36),
                L"Internet Access", L"Off: ByteOn never goes online. On: it contacts only GitHub, for updates only",
                st.internetOn, st.activeTheme, st.config->typography, in)) {
            if (st.onSetInternet) st.onSetInternet(st.internetOn);
        }
        if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 196, gy + 3, x + w - 16, gy + 33),
                L"Check for Updates", st.activeTheme, st.config->typography, in, true, false, false, 8.6f)) {
            if (st.onCheckUpdates) st.onCheckUpdates();
        }
        gy += 42.0f;
        if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, gy, x + w - 16, gy + 36),
                L"Update Automatically", L"Look once a day and install when ByteOn closes or starts again",
                st.autoUpdateOn, st.activeTheme, st.config->typography, in)) {
            if (st.onSetAutoUpdate) st.onSetAutoUpdate(st.autoUpdateOn);
        }
        gy += 42.0f;
        auto& gen = st.config->general;
        UiToolkit::DrawLabel(rt, L"Update channel", D2D1::RectF(x + 16, gy, x + 140, gy + 30),
            st.activeTheme.palette.foreground, ds, 9.4f, 500);
        if (UiToolkit::DrawButton(rt, D2D1::RectF(x + 140, gy + 2, x + 218, gy + 32), L"Stable",
                st.activeTheme, st.config->typography, in, false, gen.updateChannel == 0, false, 8.4f)) {
            gen.updateChannel = 0;
            changed();
        }
        if (UiToolkit::DrawButton(rt, D2D1::RectF(x + 224, gy + 2, x + 292, gy + 32), L"Beta",
                st.activeTheme, st.config->typography, in, false, gen.updateChannel == 1, false, 8.4f)) {
            gen.updateChannel = 1;
            changed();
        }
        if (!gen.skippedUpdateTag.empty()) {
            UiToolkit::DrawLabel(rt, L"Skipped version: " + Utf8ToWide(gen.skippedUpdateTag),
                D2D1::RectF(x + 306, gy, x + w - 96, gy + 30), st.activeTheme.palette.secondaryText, ds, 8.6f, 500);
            if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 90, gy + 2, x + w - 16, gy + 32), L"Clear",
                    st.activeTheme, st.config->typography, in, false, false, false, 8.2f)) {
                gen.skippedUpdateTag.clear();
                changed();
            }
        } else {
            UiToolkit::DrawLabel(rt, L"Beta channel also offers pre-releases",
                D2D1::RectF(x + 306, gy, x + w - 16, gy + 30), st.activeTheme.palette.secondaryText, ds, 8.6f, 400);
        }
        gy += 42.0f;
        if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, gy, x + w - 16, gy + 36),
                L"Clean Temp on Start", L"Delete Temp items older than 7 days in the background when ByteOn starts",
                gen.cleanTempOnStart, st.activeTheme, st.config->typography, in)) changed();
        gy += 42.0f;
        if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, gy, x + w - 16, gy + 36),
                L"Remember Last Page", L"Open the Dashboard on the page you used last time",
                gen.rememberLastPage, st.activeTheme, st.config->typography, in)) changed();
        gy += 42.0f;
        if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, gy, x + w - 16, gy + 36),
                L"Daily Summary Notification", L"Show one tray summary each day at the chosen hour",
                gen.dailySummary, st.activeTheme, st.config->typography, in)) changed();
        gy += 42.0f;
        {
            float dsHour = static_cast<float>(gen.dailySummaryHour);
            if (UiToolkit::DrawSlider(rt, 5408, D2D1::RectF(x + 16, gy, x + w - 16, gy + 28),
                    L"Daily Summary Hour", dsHour, 0.0f, 23.0f, L" h", 0, st.activeTheme, st.config->typography, in)) {
                gen.dailySummaryHour = static_cast<int>(dsHour);
                changed();
            }
        }
        return curY + 542.0f;
    }

    if (st.settingsTab == SettingsSubTab::Fonts) {
        D2D1_RECT_F card = D2D1::RectF(x, curY, x + w, curY + 375.0f);
        UiToolkit::DrawCard(rt, card, st.activeTheme);
        float fy = curY + 14.0f;

        std::vector<std::wstring> targets{
            L"Global Default", L"CPU Module", L"RAM Module", L"GPU Module",
            L"Network Module", L"Battery Module", L"Storage Module", L"Power Module",
            L"Floating Panel", L"Dashboard UI", L"Tooltip"
        };
        UiToolkit::DrawLabel(rt, L"Typography Target", D2D1::RectF(x + 16, fy, x + 170, fy + 30), st.activeTheme.palette.foreground, ds, 9.5f, 600);
        UiToolkit::DrawDropdown(rt, 5001, D2D1::RectF(x + 175, fy, x + w - 16, fy + 30),
            targets, static_cast<int>(st.selectedFontTarget), st.activeTheme, st.config->typography, in, [&st](int idx) {
                st.selectedFontTarget = static_cast<FontTarget>(idx);
            });
        fy += 38.0f;

        FontSpec& spec = st.config->typography.MutableFor(st.selectedFontTarget);
        if (st.selectedFontTarget != FontTarget::Global) {
            if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, fy, x + w - 16, fy + 32),
                    L"Use Custom Font for This Target", L"Override the global font settings independently",
                    spec.overrideGlobal, st.activeTheme, st.config->typography, in)) changed();
            fy += 36.0f;
        }

        const auto& fonts = TypographyEngine::Instance().GetInstalledFonts();
        int fontIdx = 0;
        for (size_t i = 0; i < fonts.size(); ++i) {
            if (fonts[i] == spec.family) { fontIdx = static_cast<int>(i); break; }
        }
        UiToolkit::DrawLabel(rt, L"Installed Font Family", D2D1::RectF(x + 16, fy, x + 170, fy + 30), st.activeTheme.palette.foreground, ds, 9.5f, 500);
        UiToolkit::DrawDropdown(rt, 5002, D2D1::RectF(x + 175, fy, x + w - 16, fy + 30),
            fonts, fontIdx, st.activeTheme, st.config->typography, in, [&spec, &fonts, changed](int idx) {
                if (idx >= 0 && idx < static_cast<int>(fonts.size())) {
                    spec.family = fonts[static_cast<size_t>(idx)];
                    changed();
                }
            });
        fy += 38.0f;

        if (UiToolkit::DrawSlider(rt, 5101, D2D1::RectF(x + 16, fy, x + w - 16, fy + 28), L"Font Size", spec.sizePt, 7.0f, 20.0f, L" pt", 1, st.activeTheme, st.config->typography, in)) changed();
        fy += 32.0f;
        float wt = static_cast<float>(spec.weight);
        if (UiToolkit::DrawSlider(rt, 5102, D2D1::RectF(x + 16, fy, x + w - 16, fy + 28), L"Font Weight", wt, 300.0f, 800.0f, L"", 0, st.activeTheme, st.config->typography, in)) {
            spec.weight = (static_cast<int>(wt) / 100) * 100;
            changed();
        }
        fy += 32.0f;
        if (UiToolkit::DrawSlider(rt, 5103, D2D1::RectF(x + 16, fy, x + w - 16, fy + 28), L"Letter Spacing", spec.letterSpacing, -1.0f, 4.0f, L" px", 1, st.activeTheme, st.config->typography, in)) changed();
        fy += 32.0f;
        if (UiToolkit::DrawSlider(rt, 5104, D2D1::RectF(x + 16, fy, x + w - 16, fy + 28), L"Text Scale", spec.textScale, 0.75f, 1.45f, L"x", 2, st.activeTheme, st.config->typography, in)) changed();
        fy += 36.0f;

        const float half = (w - 48.0f) * 0.5f;
        if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, fy, x + 16 + half, fy + 30), L"Italic", L"", spec.italic, st.activeTheme, st.config->typography, in)) changed();
        if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 32 + half, fy, x + w - 16, fy + 30), L"Monospaced Tabular Numbers", L"", spec.tabularNumbers, st.activeTheme, st.config->typography, in)) changed();
        fy += 40.0f;

        // Live font preview box
        D2D1_RECT_F prev = D2D1::RectF(x + 16, fy, x + w - 16, fy + 44);
        UiToolkit::DrawCard(rt, prev, st.activeTheme, true);
        UiToolkit::DrawLabel(rt, L"Preview:  CPU 35.8%  |  RAM 12.4 GB  |  ↓ 4.2 MB/s  ↑ 840 KB/s  |  BAT 86%",
            D2D1::RectF(prev.left + 12, prev.top, prev.right - 12, prev.bottom),
            st.activeTheme.palette.foreground, spec);
        return curY + 375.0f;
    }

    if (st.settingsTab == SettingsSubTab::Hover) {
        D2D1_RECT_F card = D2D1::RectF(x, curY, x + w, curY + 320.0f);
        UiToolkit::DrawCard(rt, card, st.activeTheme);
        float hy = curY + 14.0f;

        std::vector<std::wstring> hovNames;
        for (int i = 0; i <= 9; ++i) hovNames.push_back(Utf8ToWide(HoverEffectName(static_cast<HoverEffectType>(i))));
        UiToolkit::DrawLabel(rt, L"Global Hover Effect", D2D1::RectF(x + 16, hy, x + 180, hy + 30), st.activeTheme.palette.foreground, ds, 9.5f, 600);
        UiToolkit::DrawDropdown(rt, 5003, D2D1::RectF(x + 190, hy, x + w - 16, hy + 30), hovNames,
            static_cast<int>(st.config->hover.globalHover), st.activeTheme, st.config->typography, in, [&st, changed](int idx) {
                st.config->hover.globalHover = static_cast<HoverEffectType>(idx);
                changed();
            });
        hy += 38.0f;

        std::vector<std::wstring> clickOpts{L"Open Module Details", L"Toggle Floating Monitor", L"Open Settings", L"Open Task Manager", L"Switch Next Profile", L"Do Nothing"};
        UiToolkit::DrawLabel(rt, L"Single-Click Action", D2D1::RectF(x + 16, hy, x + 180, hy + 30), st.activeTheme.palette.foreground, ds, 9.5f, 500);
        UiToolkit::DrawDropdown(rt, 5004, D2D1::RectF(x + 190, hy, x + w - 16, hy + 30), clickOpts,
            static_cast<int>(st.config->hover.singleClick), st.activeTheme, st.config->typography, in, [&st, changed](int idx) {
                st.config->hover.singleClick = static_cast<ModuleClickAction>(idx);
                changed();
            });
        hy += 38.0f;

        UiToolkit::DrawLabel(rt, L"Double-Click Action", D2D1::RectF(x + 16, hy, x + 180, hy + 30), st.activeTheme.palette.foreground, ds, 9.5f, 500);
        UiToolkit::DrawDropdown(rt, 5005, D2D1::RectF(x + 190, hy, x + w - 16, hy + 30), clickOpts,
            static_cast<int>(st.config->hover.doubleClick), st.activeTheme, st.config->typography, in, [&st, changed](int idx) {
                st.config->hover.doubleClick = static_cast<ModuleClickAction>(idx);
                changed();
            });
        hy += 42.0f;

        if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, hy, x + w - 16, hy + 32),
                L"Enable Modern Hover Tooltips", L"Show detailed hardware telemetry card when hovering taskbar metrics",
                st.config->tooltip.enabled, st.activeTheme, st.config->typography, in)) changed();
        hy += 36.0f;

        float delay = static_cast<float>(st.config->tooltip.delayMs);
        if (UiToolkit::DrawSlider(rt, 5105, D2D1::RectF(x + 16, hy, x + w - 16, hy + 28), L"Tooltip Delay", delay, 0.0f, 1000.0f, L" ms", 0, st.activeTheme, st.config->typography, in)) {
            st.config->tooltip.delayMs = static_cast<int>(delay);
            changed();
        }
        hy += 32.0f;

        float tOp = st.config->tooltip.opacity * 100.0f;
        if (UiToolkit::DrawSlider(rt, 5106, D2D1::RectF(x + 16, hy, x + w - 16, hy + 28), L"Tooltip Opacity", tOp, 40.0f, 100.0f, L"%", 0, st.activeTheme, st.config->typography, in)) {
            st.config->tooltip.opacity = tOp / 100.0f;
            changed();
        }
        hy += 32.0f;

        float maxW = static_cast<float>(st.config->tooltip.maxWidthPx);
        if (UiToolkit::DrawSlider(rt, 5107, D2D1::RectF(x + 16, hy, x + w - 16, hy + 28), L"Tooltip Max Width", maxW, 240.0f, 480.0f, L" px", 0, st.activeTheme, st.config->typography, in)) {
            st.config->tooltip.maxWidthPx = static_cast<int>(maxW);
            changed();
        }
        return curY + 320.0f;
    }

    if (st.settingsTab == SettingsSubTab::Animations) {
        D2D1_RECT_F card = D2D1::RectF(x, curY, x + w, curY + 250.0f);
        UiToolkit::DrawCard(rt, card, st.activeTheme);
        float ay = curY + 14.0f;
        auto& an = st.config->animations;
        if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, ay, x + w - 16, ay + 34),
                L"Enable Smooth Animations", L"Restrained transitions with minimal CPU overhead", an.enabled, st.activeTheme, st.config->typography, in)) changed();
        ay += 38.0f;
        if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, ay, x + w - 16, ay + 34),
                L"Respect Windows Reduced Motion", L"Automatically disables animations when OS animations are off", an.respectReducedMotion, st.activeTheme, st.config->typography, in)) changed();
        ay += 40.0f;

        float hd = static_cast<float>(an.hoverDurationMs);
        if (UiToolkit::DrawSlider(rt, 5201, D2D1::RectF(x + 16, ay, x + w - 16, ay + 28), L"Hover Transition", hd, 0.0f, 400.0f, L" ms", 0, st.activeTheme, st.config->typography, in)) {
            an.hoverDurationMs = static_cast<int>(hd);
            changed();
        }
        ay += 32.0f;
        float tfi = static_cast<float>(an.tooltipFadeInMs);
        if (UiToolkit::DrawSlider(rt, 5202, D2D1::RectF(x + 16, ay, x + w - 16, ay + 28), L"Tooltip Fade-In", tfi, 0.0f, 400.0f, L" ms", 0, st.activeTheme, st.config->typography, in)) {
            an.tooltipFadeInMs = static_cast<int>(tfi);
            changed();
        }
        ay += 32.0f;
        float tfo = static_cast<float>(an.tooltipFadeOutMs);
        if (UiToolkit::DrawSlider(rt, 5203, D2D1::RectF(x + 16, ay, x + w - 16, ay + 28), L"Tooltip Fade-Out", tfo, 0.0f, 400.0f, L" ms", 0, st.activeTheme, st.config->typography, in)) {
            an.tooltipFadeOutMs = static_cast<int>(tfo);
            changed();
        }
        return curY + 250.0f;
    }

    if (st.settingsTab == SettingsSubTab::Graphs) {
        D2D1_RECT_F card = D2D1::RectF(x, curY, x + w, curY + 350.0f);
        UiToolkit::DrawCard(rt, card, st.activeTheme);
        float gy = curY + 14.0f;
        auto& g = st.config->graphs;

        std::vector<std::wstring> gStyles{L"Line Graph", L"Area Graph", L"Mini Sparkline", L"Historical Grid"};
        UiToolkit::DrawLabel(rt, L"Graph Style", D2D1::RectF(x + 16, gy, x + 170, gy + 30), st.activeTheme.palette.foreground, ds, 9.5f, 500);
        UiToolkit::DrawDropdown(rt, 5006, D2D1::RectF(x + 175, gy, x + w - 16, gy + 30), gStyles,
            static_cast<int>(g.style), st.activeTheme, st.config->typography, in, [&g, changed](int idx) {
                g.style = static_cast<GraphVisualStyle>(idx);
                changed();
            });
        gy += 38.0f;

        if (UiToolkit::DrawSlider(rt, 5301, D2D1::RectF(x + 16, gy, x + w - 16, gy + 28), L"Line Thickness", g.lineThickness, 0.8f, 4.0f, L" px", 1, st.activeTheme, st.config->typography, in)) changed();
        gy += 32.0f;
        float fo = g.fillOpacity * 100.0f;
        if (UiToolkit::DrawSlider(rt, 5302, D2D1::RectF(x + 16, gy, x + w - 16, gy + 28), L"Fill Opacity", fo, 0.0f, 80.0f, L"%", 0, st.activeTheme, st.config->typography, in)) {
            g.fillOpacity = fo / 100.0f;
            changed();
        }
        gy += 34.0f;

        const float t3 = (w - 48.0f) / 3.0f;
        if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, gy, x + 16 + t3, gy + 30), L"Gradient Fill", L"", g.gradientFill, st.activeTheme, st.config->typography, in)) changed();
        if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 24 + t3, gy, x + 24 + t3 * 2, gy + 30), L"Show Grid", L"", g.showGrid, st.activeTheme, st.config->typography, in)) changed();
        if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 32 + t3 * 2, gy, x + w - 16, gy + 30), L"Smooth Curves", L"", g.smoothCurves, st.activeTheme, st.config->typography, in)) changed();
        gy += 38.0f;

        if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, gy, x + w - 16, gy + 30), L"Override Theme Graph Colors", L"", g.overrideColors, st.activeTheme, st.config->typography, in)) changed();
        gy += 34.0f;

        if (g.overrideColors) {
            const float cw = (w - 48.0f) * 0.5f;
            if (UiToolkit::DrawColorRow(rt, st.hwnd, D2D1::RectF(x + 16, gy, x + 16 + cw, gy + 28), L"CPU Graph", g.cpuColor, st.activeTheme, st.config->typography, in)) changed();
            if (UiToolkit::DrawColorRow(rt, st.hwnd, D2D1::RectF(x + 32 + cw, gy, x + w - 16, gy + 28), L"RAM Graph", g.ramColor, st.activeTheme, st.config->typography, in)) changed();
            gy += 32.0f;
        }

        // Live Graph Preview
        GraphRenderer::Draw(rt, D2D1::RectF(x + 16, gy, x + w - 16, curY + 334),
            {{st.snapshot->history.cpuPct.ToVector(60), g.overrideColors ? g.cpuColor : st.activeTheme.palette.cpuGraph},
             {st.snapshot->history.ramPct.ToVector(60), g.overrideColors ? g.ramColor : st.activeTheme.palette.ramGraph}},
            0.0f, 100.0f, g, st.activeTheme, false);
        return curY + 350.0f;
    }

    if (st.settingsTab == SettingsSubTab::Monitoring) {
        D2D1_RECT_F card = D2D1::RectF(x, curY, x + w, curY + 368.0f);
        UiToolkit::DrawCard(rt, card, st.activeTheme);
        float my = curY + 14.0f;
        auto& m = st.config->monitoring;
        float ri = static_cast<float>(m.refreshIntervalMs);
        if (UiToolkit::DrawSlider(rt, 5401, D2D1::RectF(x + 16, my, x + w - 16, my + 28),
                L"Sampling Interval", ri, 250.0f, 5000.0f, L" ms", 0, st.activeTheme, st.config->typography, in)) {
            m.refreshIntervalMs = (static_cast<int>(ri) / 50) * 50;
            changed();
        }
        my += 38.0f;
        if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, my, x + w - 16, my + 34),
                L"Low-End / Eco Mode (>=2s polling, static graphs)", L"", m.lowEndMode, st.activeTheme, st.config->typography, in)) changed();
        my += 38.0f;
        if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, my, x + w - 16, my + 32), L"Monitor CPU", L"", m.enableCpu, st.activeTheme, st.config->typography, in)) changed(); my += 34.0f;
        if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, my, x + w - 16, my + 32), L"Monitor RAM", L"", m.enableRam, st.activeTheme, st.config->typography, in)) changed(); my += 34.0f;
        if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, my, x + w - 16, my + 32), L"Monitor GPU", L"", m.enableGpu, st.activeTheme, st.config->typography, in)) changed(); my += 34.0f;
        if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, my, x + w - 16, my + 32), L"Monitor Network", L"", m.enableNetwork, st.activeTheme, st.config->typography, in)) changed(); my += 34.0f;
        if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, my, x + w - 16, my + 32), L"Monitor Storage", L"", m.enableStorage, st.activeTheme, st.config->typography, in)) changed(); my += 34.0f;
        if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, my, x + w - 16, my + 32), L"Monitor Processes (Task Manager)", L"", m.enableProcesses, st.activeTheme, st.config->typography, in)) changed(); my += 34.0f;
        if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, my, x + w - 16, my + 32), L"Monitor Power Consumption (RAPL / NVML)", L"", m.enablePower, st.activeTheme, st.config->typography, in)) changed();

        // Resource Alerts card
        const float alertY = curY + 382.0f;
        const float alertH = 660.0f;
        UiToolkit::DrawCard(rt, D2D1::RectF(x, alertY, x + w, alertY + alertH), st.activeTheme);
        float ay = alertY + 14.0f;
        auto& al = st.config->alerts;
        if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, ay, x + w - 16, ay + 34),
                L"Enable Threshold Resource Alerts", L"Notify when sustained CPU, RAM, Temperature, or Low Battery thresholds are exceeded",
                al.enabled, st.activeTheme, st.config->typography, in)) changed();
        ay += 38.0f;
        {
            const float atW = (w - 56.0f) / 5.0f;
            if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, ay, x + 16 + atW - 6, ay + 30),
                    L"CPU Alert", L"", al.alertCpu, st.activeTheme, st.config->typography, in)) changed();
            if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 20 + atW, ay, x + 20 + atW * 2 - 6, ay + 30),
                    L"RAM Alert", L"", al.alertRam, st.activeTheme, st.config->typography, in)) changed();
            if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 24 + atW * 2, ay, x + 24 + atW * 3 - 6, ay + 30),
                    L"Temp Alert", L"", al.alertTemp, st.activeTheme, st.config->typography, in)) changed();
            if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 28 + atW * 3, ay, x + 28 + atW * 4 - 6, ay + 30),
                    L"Battery Alert", L"", al.alertBattery, st.activeTheme, st.config->typography, in)) changed();
            if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 32 + atW * 4, ay, x + w - 16, ay + 30),
                    L"Disk Alert", L"", al.alertDisk, st.activeTheme, st.config->typography, in)) changed();
        }
        ay += 36.0f;
        if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, ay, x + w - 16, ay + 30),
                L"Windows Tray Balloon Notifications", L"Show native tray notification when sustained alerts trigger (60s cooldown)",
                al.trayNotifications, st.activeTheme, st.config->typography, in)) changed();
        ay += 34.0f;
        if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, ay, x + w - 16, ay + 30),
                L"Play Sound on Alerts", L"Play a short Windows sound when an alert fires",
                al.soundAlerts, st.activeTheme, st.config->typography, in)) changed();
        ay += 34.0f;
        float cpuTh = static_cast<float>(al.cpuThresholdPct);
        if (UiToolkit::DrawSlider(rt, 5402, D2D1::RectF(x + 16, ay, x + w - 16, ay + 28),
                L"CPU Alert Threshold", cpuTh, 50.0f, 100.0f, L"%", 0, st.activeTheme, st.config->typography, in)) {
            al.cpuThresholdPct = static_cast<int>(cpuTh);
            changed();
        }
        ay += 32.0f;
        float ramTh = static_cast<float>(al.ramThresholdPct);
        if (UiToolkit::DrawSlider(rt, 5403, D2D1::RectF(x + 16, ay, x + w - 16, ay + 28),
                L"RAM Alert Threshold", ramTh, 50.0f, 100.0f, L"%", 0, st.activeTheme, st.config->typography, in)) {
            al.ramThresholdPct = static_cast<int>(ramTh);
            changed();
        }
        ay += 32.0f;
        float tempTh = static_cast<float>(al.tempThresholdC);
        if (UiToolkit::DrawSlider(rt, 5404, D2D1::RectF(x + 16, ay, x + w - 16, ay + 28),
                L"Temperature Alert Threshold", tempTh, 55.0f, 100.0f, L" \u00B0C", 0, st.activeTheme, st.config->typography, in)) {
            al.tempThresholdC = static_cast<int>(tempTh);
            changed();
        }
        ay += 32.0f;
        float batTh = static_cast<float>(al.batteryLowPct);
        if (UiToolkit::DrawSlider(rt, 5405, D2D1::RectF(x + 16, ay, x + w - 16, ay + 28),
                L"Low Battery Alert Threshold", batTh, 5.0f, 50.0f, L"%", 0, st.activeTheme, st.config->typography, in)) {
            al.batteryLowPct = static_cast<int>(batTh);
            changed();
        }
        ay += 32.0f;
        float diskPct = static_cast<float>(al.diskLowPct);
        if (UiToolkit::DrawSlider(rt, 5409, D2D1::RectF(x + 16, ay, x + w - 16, ay + 28),
                L"Low Disk Alert Threshold (free %)", diskPct, 1.0f, 30.0f, L"%", 0, st.activeTheme, st.config->typography, in)) {
            al.diskLowPct = static_cast<int>(diskPct);
            changed();
        }
        ay += 36.0f;
        if (UiToolkit::DrawToggle(rt, D2D1::RectF(x + 16, ay, x + w - 16, ay + 30),
                L"Quiet Hours (no tray balloons)", L"Alerts still show in the status, but no tray balloon fires during quiet hours",
                al.quietHours, st.activeTheme, st.config->typography, in)) changed();
        ay += 36.0f;
        float qs = static_cast<float>(al.quietStartHour);
        if (UiToolkit::DrawSlider(rt, 5406, D2D1::RectF(x + 16, ay, x + w * 0.5f - 8, ay + 28),
                L"Quiet Start Hour", qs, 0.0f, 23.0f, L" h", 0, st.activeTheme, st.config->typography, in)) {
            al.quietStartHour = static_cast<int>(qs);
            changed();
        }
        float qe = static_cast<float>(al.quietEndHour);
        if (UiToolkit::DrawSlider(rt, 5407, D2D1::RectF(x + w * 0.5f + 8, ay, x + w - 16, ay + 28),
                L"Quiet End Hour", qe, 0.0f, 23.0f, L" h", 0, st.activeTheme, st.config->typography, in)) {
            al.quietEndHour = static_cast<int>(qe);
            changed();
        }
        ay += 38.0f;
        UiToolkit::DrawLabel(rt, L"Recent Alerts (also saved to alerts_history.log)",
            D2D1::RectF(x + 16, ay, x + w - 16, ay + 22), st.activeTheme.palette.foreground, ds, 9.2f, 600);
        ay += 24.0f;
        if (st.alertHistory.empty()) {
            UiToolkit::DrawLabel(rt, L"No alerts recorded yet. Threshold alerts appear here when they trigger.",
                D2D1::RectF(x + 16, ay, x + w - 16, ay + 40), st.activeTheme.palette.secondaryText, ds, 8.6f, 400);
        } else {
            const size_t count = std::min<size_t>(st.alertHistory.size(), 5);
            for (size_t i = 0; i < count; ++i) {
                const auto& line = st.alertHistory[st.alertHistory.size() - 1 - i];
                UiToolkit::DrawLabel(rt, line, D2D1::RectF(x + 16, ay, x + w - 16, ay + 22),
                    st.activeTheme.palette.secondaryText, ds, 8.3f, 400);
                ay += 22.0f;
            }
        }
        ay += 6.0f;
        if (UiToolkit::DrawButton(rt, D2D1::RectF(x + 16, ay, x + 216, ay + 30),
                L"Export Alert History CSV", st.activeTheme, st.config->typography, in, false, false, false, 8.4f)) {
            if (st.onExportAlertHistory) st.onExportAlertHistory();
        }
        return alertY + alertH;
    }

    // Advanced tab
    D2D1_RECT_F card = D2D1::RectF(x, curY, x + w, curY + 248.0f);
    UiToolkit::DrawCard(rt, card, st.activeTheme);
    float ay = curY + 14.0f;
    UiToolkit::DrawLabel(rt, L"Data Directory: " + GetAppDataDir().wstring(),
        D2D1::RectF(x + 16, ay, x + w - 16, ay + 24), st.activeTheme.palette.secondaryText, ds, 9.2f, 400);
    ay += 34.0f;
    float ret = static_cast<float>(st.config->advanced.historyRetentionDays);
    if (UiToolkit::DrawSlider(rt, 5501, D2D1::RectF(x + 16, ay, x + w - 16, ay + 28),
            L"History Retention", ret, 7.0f, 365.0f, L" days", 0, st.activeTheme, st.config->typography, in)) {
        st.config->advanced.historyRetentionDays = static_cast<int>(ret);
        changed();
    }
    ay += 44.0f;
    if (UiToolkit::DrawButton(rt, D2D1::RectF(x + 16, ay, x + 216, ay + 34), L"Export Diagnostic Report",
            st.activeTheme, st.config->typography, in, true)) {
        if (st.onExportDiagnostics) st.onExportDiagnostics();
    }
    if (UiToolkit::DrawButton(rt, D2D1::RectF(x + 232, ay, x + 422, ay + 34), L"Reset All Configuration",
            st.activeTheme, st.config->typography, in, false, false, true)) {
        if (st.onResetDefaults) st.onResetDefaults();
    }
    ay += 46.0f;
    if (UiToolkit::DrawButton(rt, D2D1::RectF(x + 16, ay, x + 206, ay + 34), L"Export All Settings",
            st.activeTheme, st.config->typography, in, true)) {
        if (st.onExportAllSettings) st.onExportAllSettings();
    }
    if (UiToolkit::DrawButton(rt, D2D1::RectF(x + 222, ay, x + 412, ay + 34), L"Import All Settings",
            st.activeTheme, st.config->typography, in, false)) {
        if (st.onImportAllSettings) st.onImportAllSettings();
    }
    UiToolkit::DrawLabel(rt, L"All settings includes config, custom profiles and custom themes.",
        D2D1::RectF(x + 428, ay, x + w - 16, ay + 34), st.activeTheme.palette.secondaryText, ds, 8.4f, 400);
    return curY + 248.0f;
}

float DashboardPages::RenderAbout(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState& in) {
    const auto& ds = st.config->typography.ResolveFor(FontTarget::Dashboard);
    D2D1_RECT_F card = D2D1::RectF(x, y, x + w, y + 320.0f);
    UiToolkit::DrawCard(rt, card, st.activeTheme);

    VectorIcons::DrawByteOnMark(rt, D2D1::RectF(x + 24, y + 24, x + 96, y + 96), true, true);
    UiToolkit::DrawLabel(rt, L"ByteOn – System Monitor", D2D1::RectF(x + 114, y + 26, x + w - 210, y + 58),
        st.activeTheme.palette.foreground, ds, 18.0f, 700);
    if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 196, y + 28, x + w - 24, y + 60),
            L"Check for Updates", st.activeTheme, st.config->typography, in, true, false, false, 8.8f)) {
        if (st.onCheckUpdates) st.onCheckUpdates();
    }
    UiToolkit::DrawLabel(rt, L"Every Byte. Every Detail.   •   Version " BYTEON_VERSION_WSTR L" (x64 Native Win32 + Direct2D)",
        D2D1::RectF(x + 114, y + 60, x + w - 24, y + 84), st.activeTheme.palette.accent, ds, 10.0f, 600);

    std::wstring body =
        L"Architecture & Security:\n"
        L"• Pure native C++20 desktop application powered by Direct2D, DirectWrite, DXGI, PDH, IP Helper (GetIfTable2), SetupAPI, and IOCTL_BATTERY.\n"
        L"• Zero kernel-mode drivers: WinRing0.sys / TrafficMonitor.sys and legacy .NET Framework bridges are completely eliminated.\n"
        L"• Runs under standard user privileges (asInvoker) with zero background services.\n\n"
        L"Open-Source Attribution:\n"
        L"• Inspired by and respecting TrafficMonitor (Copyright (c) 2019 zhongyang219) under the Anti-996 License v1.0. "
        L"See LICENSE and THIRD_PARTY_NOTICES.md distributed with ByteOn.";
    UiToolkit::DrawLabel(rt, body, D2D1::RectF(x + 24, y + 114, x + w - 24, y + 306),
        st.activeTheme.palette.secondaryText, ds, 9.5f, 400,
        DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, true);

    return y + 320.0f;
}

} // namespace byteon
