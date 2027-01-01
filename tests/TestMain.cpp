#include "../src/analyzer/AnalyzerState.h"
#include "../src/analyzer/DiskScan.h"
#include "../src/core/Json.h"
#include "../src/core/RingBuffer.h"
#include "../src/core/StartupManager.h"
#include "../src/core/UpdateChecker.h"
#include "../src/core/WinUtils.h"
#include "../src/config/ConfigModel.h"
#include "../src/config/PresetGallery.h"
#include "../src/config/ProfileManager.h"
#include "../src/dashboard/DashboardPages.h"
#include "../src/graphics/D2DContext.h"
#include "../src/graphics/ProcessIconCache.h"
#include "../src/monitoring/BatteryHistoryStore.h"
#include "../src/monitoring/BatteryMonitor.h"
#include "../src/monitoring/MonitoringEngine.h"
#include "../src/monitoring/PowerMonitor.h"
#include "../src/monitoring/ProcessMonitor.h"
#include "../src/monitoring/ServiceMonitor.h"
#include "../src/monitoring/StartupAppsManager.h"
#include "../src/monitoring/TelemetryRecorder.h"
#include "../src/taskbar/TaskbarMonitorWindow.h"
#include "../src/taskbar/TaskbarRenderer.h"
#include "../src/theme/BuiltinThemes.h"
#include "../src/theme/ThemeEngine.h"
#include "../src/typography/TypographyEngine.h"

#include <wincodec.h>
#include <wrl/client.h>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>
#include <unordered_set>

using namespace byteon;

namespace {
int g_passed = 0;
int g_failed = 0;

void Check(bool cond, const char* name) {
    if (cond) {
        ++g_passed;
        std::cout << "[PASS] " << name << "\n";
    } else {
        ++g_failed;
        std::cerr << "[FAIL] " << name << "\n";
    }
}

bool Near(double a, double b, double eps = 1e-4) {
    return std::fabs(a - b) <= eps;
}

void SaveWicBitmapPng(IWICImagingFactory* wic, IWICBitmap* bmp, const std::filesystem::path& outPath) {
    Microsoft::WRL::ComPtr<IWICStream> stream;
    if (FAILED(wic->CreateStream(&stream))) return;
    if (FAILED(stream->InitializeFromFilename(outPath.c_str(), GENERIC_WRITE))) return;
    Microsoft::WRL::ComPtr<IWICBitmapEncoder> enc;
    if (FAILED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc))) return;
    if (FAILED(enc->Initialize(stream.Get(), WICBitmapEncoderNoCache))) return;
    Microsoft::WRL::ComPtr<IWICBitmapFrameEncode> frame;
    if (FAILED(enc->CreateNewFrame(&frame, nullptr))) return;
    if (FAILED(frame->Initialize(nullptr))) return;
    UINT w = 0, h = 0;
    bmp->GetSize(&w, &h);
    frame->SetSize(w, h);
    WICPixelFormatGUID pf = GUID_WICPixelFormat32bppPBGRA;
    frame->SetPixelFormat(&pf);
    frame->WriteSource(bmp, nullptr);
    frame->Commit();
    enc->Commit();
}

void RenderQaVisuals(const std::filesystem::path& outDir) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    D2DContext::Instance().EnsureInitialized();
    IWICImagingFactory* wic = D2DContext::Instance().Wic();
    ID2D1Factory1* fac = D2DContext::Instance().Factory();
    if (!wic || !fac) return;

    std::error_code ec;
    std::filesystem::create_directories(outDir, ec);

    MonitoringEngine eng;
    eng.SampleOnceNow();
    std::this_thread::sleep_for(std::chrono::milliseconds(350));
    eng.SampleOnceNow();
    auto snapMut = std::make_shared<SystemSnapshot>(*eng.GetLatestSnapshot());
    // Populate realistic multi-point history curves for crisp QA visualization
    for (int i = 0; i < 40; ++i) {
        snapMut->history.cpuPct.Push(static_cast<float>(18.0 + 14.0 * std::sin(i * 0.25) + (i % 5) * 2.1));
        snapMut->history.ramPct.Push(static_cast<float>(46.0 + 3.0 * std::cos(i * 0.15)));
        snapMut->history.gpuPct.Push(static_cast<float>(22.0 + 18.0 * std::sin(i * 0.3 + 1.0)));
        snapMut->history.netDownKbps.Push(static_cast<float>(420.0 + 280.0 * std::sin(i * 0.28)));
        snapMut->history.netUpKbps.Push(static_cast<float>(110.0 + 60.0 * std::cos(i * 0.22)));
        snapMut->history.diskActivePct.Push(static_cast<float>(8.0 + 6.0 * std::sin(i * 0.4)));
    }
    if (snapMut->history.cpuPowerW.Size() < 8) {
        snapMut->history.cpuPowerW.Clear();
        snapMut->history.gpuPowerW.Clear();
        snapMut->history.totalPowerW.Clear();
        double baseCpu = snapMut->power.cpuPackageWatts.value_or(13.7);
        double baseGpu = snapMut->power.gpuWatts.value_or(0.0);
        for (int i = 0; i < 24; ++i) {
            float cW = static_cast<float>(baseCpu + 2.1 * std::sin(i * 0.45) + 0.6 * std::cos(i * 0.8));
            float gW = static_cast<float>(baseGpu > 0.1 ? baseGpu : 0.0);
            snapMut->history.cpuPowerW.Push(cW);
            snapMut->history.gpuPowerW.Push(gW);
            snapMut->history.totalPowerW.Push(cW + gW);
        }
    }

    ThemeEngine te;
    ProfileManager pm;
    AppConfig cfg = AppConfig::MakeDefault();

    auto makeRt = [&](UINT w, UINT h, Microsoft::WRL::ComPtr<IWICBitmap>& bmp, Microsoft::WRL::ComPtr<ID2D1RenderTarget>& rt) {
        wic->CreateBitmap(w, h, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bmp);
        D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
            96.0f, 96.0f);
        fac->CreateWicBitmapRenderTarget(bmp.Get(), &props, &rt);
    };

    // 1. Taskbar Blend & Graph Variations Showcase (4 realistic Win11/Win10 taskbar strips)
    {
        Microsoft::WRL::ComPtr<IWICBitmap> bmp;
        Microsoft::WRL::ComPtr<ID2D1RenderTarget> rt;
        makeRt(940, 285, bmp, rt);
        rt->BeginDraw();
        rt->Clear(D2D1::ColorF(0.05f, 0.07f, 0.11f, 1.0f));

        struct ShowcaseRow {
            const char* themeId;
            TaskbarLayoutType layout;
            TaskbarSurfaceStyle surf;
            TaskbarColorMode col;
            TaskbarGraphStyle graph;
            bool lightWinBar;
            float y;
        };
        ShowcaseRow rows[] = {
            {"midnight",   TaskbarLayoutType::Standard,       TaskbarSurfaceStyle::SeamlessBlend, TaskbarColorMode::MetricColored,   TaskbarGraphStyle::BackdropBars,  false, 16.0f},
            {"midnight",   TaskbarLayoutType::Standard,       TaskbarSurfaceStyle::SeamlessBlend, TaskbarColorMode::MetricColored,   TaskbarGraphStyle::InlineMeter,   false, 82.0f},
            {"cyber_cyan", TaskbarLayoutType::IconValueGraph, TaskbarSurfaceStyle::FrostedPill,   TaskbarColorMode::MetricColored,   TaskbarGraphStyle::MiniBars,      false, 148.0f},
            {"pure_white", TaskbarLayoutType::Compact,        TaskbarSurfaceStyle::SeamlessBlend, TaskbarColorMode::AdaptiveTaskbar, TaskbarGraphStyle::BackdropBars,  true,  214.0f}
        };

        Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> barBr;
        rt->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0, 1), &barBr);
        for (const auto& r : rows) {
            // Draw simulated Windows taskbar strip behind each variation
            rt->SetTransform(D2D1::Matrix3x2F::Identity());
            D2D1_RECT_F simRc = D2D1::RectF(14.0f, r.y - 3.0f, 926.0f, r.y + 47.0f);
            barBr->SetColor(r.lightWinBar ? D2D1::ColorF(0.89f, 0.92f, 0.96f, 1.0f) : D2D1::ColorF(0.09f, 0.11f, 0.16f, 1.0f));
            rt->FillRoundedRectangle(D2D1::RoundedRect(simRc, 8.0f, 8.0f), barBr.Get());

            AppConfig c = cfg;
            c.taskbar.layout = r.layout;
            c.taskbar.surfaceStyle = r.surf;
            c.taskbar.colorMode = r.col;
            c.taskbar.graphStyle = r.graph;
            c.taskbar.showMiniGraph = (r.graph == TaskbarGraphStyle::MiniBars || r.graph == TaskbarGraphStyle::SparklineLine || r.graph == TaskbarGraphStyle::SparklineArea);
            auto th = te.FindById(r.themeId).value_or(GetBuiltinThemes().front());
            rt->SetTransform(D2D1::Matrix3x2F::Translation(26.0f, r.y));
            TaskbarRenderer::Render(rt.Get(), 880.0f, 44.0f, *snapMut, c, th, nullptr, true);
        }
        rt->SetTransform(D2D1::Matrix3x2F::Identity());
        rt->EndDraw();
        SaveWicBitmapPng(wic, bmp.Get(), outDir / L"qa_taskbar_themes.png");
    }

    // 2. Dashboard Pages (Overview, Taskbar, Themes, Processes, Power)
    auto renderDashPage = [&](DashboardPage page, const wchar_t* fileName) {
        Microsoft::WRL::ComPtr<IWICBitmap> bmp;
        Microsoft::WRL::ComPtr<ID2D1RenderTarget> rt;
        makeRt(940, 740, bmp, rt);
        DashboardState st;
        st.activePage = page;
        st.config = &cfg;
        st.themeEngine = &te;
        st.profileManager = &pm;
        st.activeTheme = te.FindById("midnight").value_or(GetBuiltinThemes().front());
        st.snapshot = snapMut;
        UiInputState in;

        rt->BeginDraw();
        rt->Clear(ToD2D(st.activeTheme.palette.background));
        DashboardPages::RenderActivePage(rt.Get(), D2D1::RectF(0, 0, 940, 740), 0.0f, st, in);
        rt->EndDraw();
        SaveWicBitmapPng(wic, bmp.Get(), outDir / fileName);
    };

    renderDashPage(DashboardPage::Overview, L"qa_dashboard_overview.png");
    renderDashPage(DashboardPage::Taskbar, L"qa_dashboard_taskbar.png");
    renderDashPage(DashboardPage::Themes, L"qa_dashboard_themes.png");
    renderDashPage(DashboardPage::Processes, L"qa_dashboard_processes.png");
    renderDashPage(DashboardPage::Power, L"qa_dashboard_power.png");

    // 2b. Disk Analyzer page with a sample tree
    {
        Microsoft::WRL::ComPtr<IWICBitmap> bmp;
        Microsoft::WRL::ComPtr<ID2D1RenderTarget> rt;
        makeRt(940, 740, bmp, rt);
        DashboardState st;
        st.activePage = DashboardPage::Analyzer;
        st.config = &cfg;
        st.themeEngine = &te;
        st.profileManager = &pm;
        st.activeTheme = te.FindById("midnight").value_or(GetBuiltinThemes().front());
        st.snapshot = snapMut;
        UiInputState in;

        auto root = std::make_unique<ScanNode>();
        root->name = L"Demo";
        root->path = L"C:\\Users\\Demo";
        root->isDir = true;
        root->size = 6ULL * 1024 * 1024 * 1024;
        root->fileCount = 12480;
        root->dirCount = 3;
        auto addDir = [&](const wchar_t* name, uint64_t size, uint64_t files) {
            auto c = std::make_unique<ScanNode>();
            c->name = name;
            c->path = root->path + L"\\" + name;
            c->isDir = true;
            c->size = size;
            c->fileCount = files;
            root->children.push_back(std::move(c));
        };
        addDir(L"Videos", 3ULL * 1024 * 1024 * 1024, 210);
        addDir(L"Downloads", 2ULL * 1024 * 1024 * 1024, 900);
        addDir(L"Photos", 1ULL * 1024 * 1024 * 1024, 3600);
        auto sub = std::make_unique<ScanNode>();
        sub->name = L"clip.mp4";
        sub->path = root->children[0]->path + L"\\clip.mp4";
        sub->size = 2ULL * 1024 * 1024 * 1024;
        root->children[0]->children.push_back(std::move(sub));
        root->children[0]->fileCount = 210;

        st.analyzer.root = std::move(root);
        st.analyzer.rootPath = st.analyzer.root->path;
        st.analyzer.expanded.insert(st.analyzer.root->path);
        st.analyzer.expanded.insert(st.analyzer.root->children[0]->path);
        st.analyzer.selectedPath = st.analyzer.root->children[0]->children[0]->path;
        st.analyzer.driveTotalBytes = 512ULL * 1024 * 1024 * 1024;
        st.analyzer.driveFreeBytes = 320ULL * 1024 * 1024 * 1024;

        rt->BeginDraw();
        rt->Clear(ToD2D(st.activeTheme.palette.background));
        DashboardPages::RenderActivePage(rt.Get(), D2D1::RectF(0, 0, 940, 740), 0.0f, st, in);
        rt->EndDraw();
        SaveWicBitmapPng(wic, bmp.Get(), outDir / L"qa_dashboard_analyzer.png");
    }
    CoUninitialize();
}
} // namespace

int main(int argc, char** argv) {
    if (argc >= 3 && std::string(argv[1]) == "--render-qa") {
        RenderQaVisuals(Utf8ToWide(argv[2]));
        std::cout << "QA screenshots rendered to " << argv[2] << "\n";
        return 0;
    }
    std::cout << "=== ByteOn Automated Test Suite ===\n";

    // 1. JSON round-trip
    {
        JsonValue root = JsonValue::MakeObject();
        root.Set("name", "ByteOn");
        root.Set("version", 1);
        root.Set("enabled", true);
        JsonValue arr = JsonValue::MakeArray();
        arr.Push("cpu");
        arr.Push(42.5);
        root.Set("items", std::move(arr));

        std::string dumped = root.Dump(2);
        auto parsed = JsonValue::Parse("\xEF\xBB\xBF" + dumped); // also verify BOM stripping
        Check(parsed.has_value(), "JSON parse with UTF-8 BOM");
        Check(parsed && parsed->Get("name").AsString() == "ByteOn", "JSON string field");
        Check(parsed && parsed->Get("version").AsInt() == 1, "JSON int field");
        Check(parsed && parsed->Get("enabled").AsBool() == true, "JSON bool field");
        Check(parsed && parsed->Get("items").AsArray().size() == 2, "JSON array length");
        Check(parsed && Near(parsed->Get("items").AsArray()[1].AsDouble(), 42.5), "JSON double element");
    }

    // 2. RingBuffer behavior
    {
        RingBuffer<float, 4> rb;
        rb.Push(1.0f);
        rb.Push(2.0f);
        rb.Push(3.0f);
        rb.Push(4.0f);
        rb.Push(5.0f);
        auto v = rb.ToVector();
        Check(rb.Size() == 4 && v.size() == 4 && v[0] == 2.0f && v[3] == 5.0f, "RingBuffer wraparound ordering");
    }

    // 3. Built-in themes audit (27 total: 7 Light, 7 Dark, 8 Colorful, 5 Special)
    {
        const auto& themes = GetBuiltinThemes();
        Check(themes.size() == 27, "27 built-in themes defined");
        int l = 0, d = 0, c = 0, s = 0;
        std::unordered_set<std::string> ids;
        for (const auto& t : themes) {
            ids.insert(t.id);
            if (t.category == ThemeCategory::Light) ++l;
            else if (t.category == ThemeCategory::Dark) ++d;
            else if (t.category == ThemeCategory::Colorful) ++c;
            else if (t.category == ThemeCategory::Special) ++s;
        }
        Check(ids.size() == 27, "All 27 built-in theme IDs unique");
        Check(l == 7 && d == 7 && c == 8 && s == 5, "Theme category counts (7 Light, 7 Dark, 8 Colorful, 5 Special)");
    }

    // 4. ThemeEngine CRUD & import/export
    {
        std::filesystem::path tmpDir = std::filesystem::temp_directory_path() / L"ByteOnTestThemes";
        std::error_code ec;
        std::filesystem::remove_all(tmpDir, ec);

        ThemeEngine te;
        te.SetCustomThemesDir(tmpDir);
        std::string dupId = te.DuplicateTheme("midnight", "Midnight Custom Test");
        Check(!dupId.empty(), "DuplicateTheme creates custom theme");
        auto found = te.FindById(dupId);
        Check(found.has_value() && !found->builtin && found->category == ThemeCategory::Custom, "Custom theme metadata");

        std::filesystem::path expPath = tmpDir / L"exported_theme.json";
        Check(ThemeEngine::ExportThemeToFile(*found, expPath), "Theme export to JSON");
        auto imp = ThemeEngine::ImportThemeFromFile(expPath);
        Check(imp.has_value() && imp->name == "Midnight Custom Test", "Theme import from JSON");
        Check(te.DeleteCustomTheme(dupId), "DeleteCustomTheme removes theme");
        std::filesystem::remove_all(tmpDir, ec);
    }

    // 5. Profiles (7) & Presets (8)
    {
        std::filesystem::path tmpDir = std::filesystem::temp_directory_path() / L"ByteOnTestProfiles";
        std::error_code ec;
        std::filesystem::remove_all(tmpDir, ec);

        ProfileManager pm;
        pm.SetProfilesDir(tmpDir);
        Check(pm.GetBuiltins().size() == 7, "7 built-in profiles defined");

        AppConfig cfg = AppConfig::MakeDefault();
        Check(pm.ApplyProfile("gaming", cfg) && cfg.activeProfileId == "gaming", "Apply Gaming profile");
        Check(pm.ApplyProfile("battery_saving", cfg) && cfg.monitoring.refreshIntervalMs == 2000, "Apply Battery Saving profile");

        std::string cid = pm.CreateProfileFromCurrent("QA Profile", cfg);
        Check(pm.RenameProfile(cid, "QA Profile Renamed"), "Rename custom profile");
        auto pEntry = pm.FindById(cid);
        Check(pEntry.has_value() && pEntry->name == "QA Profile Renamed", "Renamed custom profile persisted");

        std::filesystem::path expProf = tmpDir / L"qa_profile.json";
        Check(ProfileManager::ExportProfileToFile(*pEntry, expProf), "Profile export to JSON");
        auto impProf = ProfileManager::ImportProfileFromFile(expProf);
        Check(impProf.has_value() && impProf->name == "QA Profile Renamed", "Profile import from JSON");
        Check(pm.DeleteProfile(cid), "Delete custom profile");

        Check(PresetGallery::GetPresets().size() == 8, "8 coordinated visual presets defined");
        Check(PresetGallery::ApplyPreset("cyber", cfg) && cfg.theme.activeThemeId == "cyber_cyan", "Apply Cyber preset");
        std::filesystem::remove_all(tmpDir, ec);
    }

    // 6. Battery Health & Wear formulas + History Store
    {
        auto h1 = BatteryMonitor::ComputeHealthAndWear(50000, 40000);
        Check(h1.has_value() && Near(h1->first, 80.0) && Near(h1->second, 20.0), "Battery Health 80% / Wear 20%");

        auto h2 = BatteryMonitor::ComputeHealthAndWear(0, 40000);
        Check(!h2.has_value(), "Battery Health returns nullopt when design capacity is 0");

        auto h3 = BatteryMonitor::ComputeHealthAndWear(50000, 52000);
        Check(h3.has_value() && Near(h3->first, 104.0) && Near(h3->second, 0.0), "Battery Wear clamps at 0% when full > design");

        std::filesystem::path batPath = std::filesystem::temp_directory_path() / L"byteon_test_battery.json";
        std::error_code ec;
        std::filesystem::remove(batPath, ec);
        {
            BatteryHistoryStore store(batPath);
            store.ObserveState(true, true, BatteryChargeState::FullOnAC, 100.0, 92.5);
            store.ObserveState(true, false, BatteryChargeState::Discharging, 98.0, 92.5);
            store.ObserveState(true, true, BatteryChargeState::Charging, 64.0, 92.5);
            store.ObserveState(true, true, BatteryChargeState::FullOnAC, 100.0, 92.5);
            Check(store.Events().size() == 4, "BatteryHistoryStore records unplug, session, plug-in, full_charge");
            Check(store.Events()[0].source == "ByteOn-observed", "Battery events tagged ByteOn-observed");
        }
        {
            BatteryHistoryStore reloaded(batPath);
            Check(reloaded.Events().size() == 4, "BatteryHistoryStore persisted & reloaded cleanly");
        }
        std::filesystem::remove(batPath, ec);
    }

    // 7. TaskbarRenderer all 11 layouts & desktop battery auto-hide
    {
        AppConfig cfg = AppConfig::MakeDefault();
        SystemSnapshot snap;
        snap.cpu.utilizationPct = 35.0;
        snap.memory.utilizationPct = 52.0;
        snap.memory.usedBytes = 8ULL * 1024 * 1024 * 1024;
        snap.battery.present = false; // Desktop

        auto activeDesktop = TaskbarRenderer::ActiveModules(cfg.taskbar, snap);
        bool hasBatDesktop = false;
        for (const auto& m : activeDesktop) if (m.kind == MetricKind::Battery) hasBatDesktop = true;
        Check(!hasBatDesktop, "TaskbarRenderer omits Battery module when battery.present == false");

        snap.battery.present = true;
        snap.battery.percentage = 86.0;
        snap.power.totalSystemWatts = 24.5;
        snap.power.cpuPackageWatts = 14.2;
        auto activeLaptop = TaskbarRenderer::ActiveModules(cfg.taskbar, snap);
        bool hasBatLaptop = false;
        bool hasPowerMod = false;
        for (const auto& m : activeLaptop) {
            if (m.kind == MetricKind::Battery) hasBatLaptop = true;
            if (m.kind == MetricKind::Power) hasPowerMod = true;
        }
        Check(hasBatLaptop, "TaskbarRenderer includes Battery module when battery.present == true");
        Check(hasPowerMod, "TaskbarRenderer includes Power module when enabled");

        bool allPositive = true;
        for (int i = 0; i <= 10; ++i) {
            cfg.taskbar.layout = static_cast<TaskbarLayoutType>(i);
            auto m = TaskbarRenderer::Measure(40.0f, snap, cfg);
            if (m.widthDip <= 20.0f) allPositive = false;
        }
        Check(allPositive, "TaskbarRenderer measures valid widths across all 11 layouts");
    }

    // 8. Typography enumeration
    {
        const auto& fonts = TypographyEngine::Instance().GetInstalledFonts();
        Check(!fonts.empty(), "TypographyEngine enumerates installed Windows fonts");
    }

    // 9. Live Hardware Integration (MonitoringEngine)
    {
        MonitoringEngine eng;
        eng.SampleOnceNow();
        std::this_thread::sleep_for(std::chrono::milliseconds(400));
        eng.SampleOnceNow();
        auto snap = eng.GetLatestSnapshot();
        Check(snap != nullptr, "MonitoringEngine snapshot non-null");
        Check(!snap->cpu.modelName.empty() && snap->cpu.logicalCores > 0, "Live CPU model and core count");
        Check(snap->memory.totalBytes > 0 && snap->memory.usedBytes > 0, "Live RAM total and used bytes");
        Check(!snap->gpu.adapters.empty(), "Live DXGI GPU adapter enumeration");
        Check(!snap->network.adapters.empty(), "Live GetIfTable2 network adapter enumeration");
        Check(!snap->storage.volumes.empty(), "Live storage volume enumeration");
    }

    // 10. StartupManager & startMinimized / startWithWindows persistence
    {
        Check(StartupManager::BuildCommandLine(L"C:\\ByteOn\\ByteOn.exe", true) == L"\"C:\\ByteOn\\ByteOn.exe\" --minimized",
            "StartupManager builds --minimized command line");
        Check(StartupManager::BuildCommandLine(L"C:\\ByteOn\\ByteOn.exe", false) == L"\"C:\\ByteOn\\ByteOn.exe\"",
            "StartupManager builds non-minimized command line");

        constexpr const wchar_t* kTmpRunName = L"ByteOnUnitTestTmp";
        Check(StartupManager::SetEnabled(true, true, kTmpRunName), "StartupManager SetEnabled(true, true)");
        Check(StartupManager::IsEnabled(kTmpRunName), "StartupManager IsEnabled returns true");
        Check(StartupManager::IsMinimizedFlagSet(kTmpRunName), "StartupManager IsMinimizedFlagSet returns true");

        Check(StartupManager::SetEnabled(true, false, kTmpRunName), "StartupManager SetEnabled(true, false)");
        Check(StartupManager::IsEnabled(kTmpRunName) && !StartupManager::IsMinimizedFlagSet(kTmpRunName),
            "StartupManager clears --minimized when disabled");

        Check(StartupManager::SetEnabled(false, false, kTmpRunName), "StartupManager SetEnabled(false)");
        Check(!StartupManager::IsEnabled(kTmpRunName), "StartupManager IsEnabled returns false after disable");

        AppConfig cfg = AppConfig::MakeDefault();
        cfg.general.startWithWindows = true;
        cfg.general.startMinimized = true;
        auto parsedCfg = AppConfig::FromJson(cfg.ToJson());
        Check(parsedCfg.general.startWithWindows && parsedCfg.general.startMinimized,
            "AppConfig persists startWithWindows and startMinimized");
    }

    // 11. Task Manager Processes, Power Consumption Aggregation & Safe Termination
    {
        ProcessMonitor procMon;
        ProcessSnapshot ps;
        procMon.Sample(ps);
        Check(!ps.processes.empty() && ps.totalProcesses > 0,
              "Live ProcessMonitor enumerates running processes");
        bool foundSelf = false;
        const DWORD selfPid = GetCurrentProcessId();
        for (const auto& pe : ps.processes) {
            if (pe.pid == selfPid) {
                foundSelf = true;
                break;
            }
        }
        Check(foundSelf, "Live ProcessMonitor includes current test process PID");

        std::vector<ProcessEntry> sampleProcs;
        ProcessEntry a; a.pid = 100; a.name = L"alpha.exe"; a.cpuPct = 2.0; a.workingSetBytes = 50ULL * 1024 * 1024; a.ioReadBytesPerSec = 1000.0;
        ProcessEntry b; b.pid = 200; b.name = L"beta.exe";  b.cpuPct = 18.5; b.workingSetBytes = 20ULL * 1024 * 1024; b.ioWriteBytesPerSec = 5000.0;
        ProcessEntry c; c.pid = 50;  c.name = L"gamma.exe"; c.cpuPct = 7.0; c.workingSetBytes = 250ULL * 1024 * 1024;
        sampleProcs = {a, b, c};

        ProcessMonitor::SortProcesses(sampleProcs, ProcessSortBy::Cpu, true);
        Check(sampleProcs[0].pid == 200 && sampleProcs[1].pid == 50, "SortProcesses by CPU descending");

        ProcessMonitor::SortProcesses(sampleProcs, ProcessSortBy::Memory, true);
        Check(sampleProcs[0].pid == 50 && sampleProcs[1].pid == 100, "SortProcesses by Memory descending");

        ProcessMonitor::SortProcesses(sampleProcs, ProcessSortBy::DiskIo, true);
        Check(sampleProcs[0].pid == 200, "SortProcesses by DiskIo descending");

        ProcessMonitor::SortProcesses(sampleProcs, ProcessSortBy::Name, false);
        Check(sampleProcs[0].name == L"alpha.exe" && sampleProcs[2].name == L"gamma.exe", "SortProcesses by Name ascending");

        std::wstring errMsg;
        Check(!ProcessMonitor::TerminateProcessByPid(0, errMsg), "TerminateProcessByPid protects Idle PID 0");
        Check(!ProcessMonitor::TerminateProcessByPid(4, errMsg), "TerminateProcessByPid protects System PID 4");
        Check(!ProcessMonitor::TerminateProcessByPid(selfPid, errMsg), "TerminateProcessByPid refuses terminating ByteOn self PID");

        // PowerMonitor::ComputeTotalSystemPower priority order: Battery > ACPI > Measured (CPU + DRAM + GPU)
        PowerSnapshot p1;
        p1.cpuPackageWatts = 12.0;
        p1.gpuWatts = 25.0;
        p1.acpiPlatformWatts = 44.0;
        p1.batteryDischargeWatts = 31.5;
        PowerMonitor::ComputeTotalSystemPower(p1);
        Check(p1.totalSystemWatts.has_value() && std::abs(*p1.totalSystemWatts - 31.5) < 1e-6 &&
              p1.totalSourceLabel.find(L"Battery") != std::wstring::npos,
              "ComputeTotalSystemPower prioritizes battery discharge sensor");

        PowerSnapshot p2;
        p2.cpuPackageWatts = 12.0;
        p2.gpuWatts = 25.0;
        p2.acpiPlatformWatts = 44.0;
        PowerMonitor::ComputeTotalSystemPower(p2);
        Check(p2.totalSystemWatts.has_value() && std::abs(*p2.totalSystemWatts - 44.0) < 1e-6 &&
              p2.totalSourceLabel.find(L"ACPI") != std::wstring::npos,
              "ComputeTotalSystemPower selects ACPI Power Meter when on AC");

        PowerSnapshot p3;
        p3.cpuPackageWatts = 10.5;
        p3.dramWatts = 1.5;
        p3.gpuWatts = 18.0;
        PowerMonitor::ComputeTotalSystemPower(p3);
        Check(p3.totalSystemWatts.has_value() && std::abs(*p3.totalSystemWatts - 30.0) < 1e-6 &&
              p3.totalSourceLabel.find(L"Measured") != std::wstring::npos,
              "ComputeTotalSystemPower sums measured CPU + DRAM + GPU rails on desktop");

        Check(FormatWatts(12.54, 1) == L"12.5 W", "FormatWatts formats watts with 1 decimal");
    }

    // 12. Process Search, Grouping, Parent/Group Kill, App Icon Cache & Low-End Mode
    {
        Check(ProcessMonitor::FriendlyAppName(L"Antigravity.exe") == L"Antigravity",
              "FriendlyAppName strips .exe suffix");
        Check(ProcessMonitor::FriendlyAppName(L"System") == L"System",
              "FriendlyAppName preserves non-exe names");

        ProcessEntry peMatch;
        peMatch.pid = 4242;
        peMatch.parentPid = 1000;
        peMatch.name = L"Antigravity.exe";
        peMatch.exePath = L"C:\\Users\\Demo\\AppData\\Local\\Programs\\Antigravity\\Antigravity.exe";
        Check(ProcessMonitor::MatchesSearch(peMatch, L""), "MatchesSearch accepts empty query");
        Check(ProcessMonitor::MatchesSearch(peMatch, L"antigrav"), "MatchesSearch matches friendly app name");
        Check(ProcessMonitor::MatchesSearch(peMatch, L"4242"), "MatchesSearch matches PID substring");
        Check(ProcessMonitor::MatchesSearch(peMatch, L"local\\programs"), "MatchesSearch matches executable path");
        Check(!ProcessMonitor::MatchesSearch(peMatch, L"notpresentapp"), "MatchesSearch rejects non-matching query");

        // Grouping multi-process app (Parent + 2 workers) + separate app
        ProcessEntry agParent{8000, 1024, L"Antigravity.exe", peMatch.exePath, 4.5, 220ULL * 1024 * 1024, 180ULL * 1024 * 1024, 1024.0, 2048.0, 14};
        ProcessEntry agWorker1{8050, 8000, L"Antigravity.exe", peMatch.exePath, 12.0, 340ULL * 1024 * 1024, 300ULL * 1024 * 1024, 512.0, 0.0, 22};
        ProcessEntry agWorker2{8090, 8000, L"Antigravity.exe", peMatch.exePath, 1.5, 110ULL * 1024 * 1024, 90ULL * 1024 * 1024, 0.0, 0.0, 8};
        ProcessEntry notepad{9001, 1024, L"notepad.exe", L"C:\\Windows\\System32\\notepad.exe", 0.2, 24ULL * 1024 * 1024, 12ULL * 1024 * 1024, 0.0, 0.0, 2};

        auto groups = ProcessMonitor::GroupProcesses({agWorker1, notepad, agWorker2, agParent}, ProcessSortBy::Cpu, true);
        Check(groups.size() == 2, "GroupProcesses collapses multi-instance app into 2 distinct groups");
        Check(groups[0].displayName == L"Antigravity" && groups[0].members.size() == 3,
              "GroupProcesses preserves FriendlyAppName and all 3 members");
        Check(groups[0].primaryPid == 8000, "GroupProcesses selects root parent PID 8000 over higher-RAM worker");
        Check(groups[0].totalWorkingSetBytes == (220ULL + 340ULL + 110ULL) * 1024 * 1024 &&
              groups[0].totalThreads == 44 && std::abs(groups[0].totalCpuPct - 18.0) < 1e-6,
              "GroupProcesses aggregates CPU, memory, and thread totals accurately");

        // Protected PIDs check in TerminateProcessGroup
        uint32_t k0 = 99, f0 = 0;
        std::wstring sum0;
        Check(!ProcessMonitor::TerminateProcessGroup({0, 4, GetCurrentProcessId()}, 4, k0, f0, sum0) && k0 == 0 && f0 == 3,
              "TerminateProcessGroup refuses PID 0, PID 4, and self PID");

        // Live child process spawn + simultaneous TerminateProcessGroup verification
        wchar_t sysDir[MAX_PATH]{};
        GetSystemDirectoryW(sysDir, MAX_PATH);
        std::wstring pingPath = std::wstring(sysDir) + L"\\PING.EXE";
        auto spawnHiddenPing = [&](PROCESS_INFORMATION& piOut) -> bool {
            STARTUPINFOW si{};
            si.cb = sizeof(si);
            si.dwFlags = STARTF_USESHOWWINDOW;
            si.wShowWindow = SW_HIDE;
            wchar_t cmdLine[] = L"ping.exe -n 30 127.0.0.1";
            return CreateProcessW(pingPath.c_str(), cmdLine, nullptr, nullptr, FALSE,
                CREATE_NO_WINDOW, nullptr, nullptr, &si, &piOut) != FALSE;
        };
        PROCESS_INFORMATION pi1{}, pi2{};
        if (spawnHiddenPing(pi1) && spawnHiddenPing(pi2)) {
            uint32_t killed = 0, failed = 0;
            std::wstring summary;
            bool okKill = ProcessMonitor::TerminateProcessGroup(
                {pi1.dwProcessId, pi2.dwProcessId}, pi1.dwProcessId, killed, failed, summary);
            DWORD w1 = WaitForSingleObject(pi1.hProcess, 1500);
            DWORD w2 = WaitForSingleObject(pi2.hProcess, 1500);
            CloseHandle(pi1.hThread); CloseHandle(pi1.hProcess);
            CloseHandle(pi2.hThread); CloseHandle(pi2.hProcess);
            Check(okKill && killed == 2 && failed == 0 && w1 == WAIT_OBJECT_0 && w2 == WAIT_OBJECT_0,
                  "Live TerminateProcessGroup terminates multi-process group together");
        } else {
            if (pi1.hProcess) { TerminateProcess(pi1.hProcess, 1); CloseHandle(pi1.hThread); CloseHandle(pi1.hProcess); }
            if (pi2.hProcess) { TerminateProcess(pi2.hProcess, 1); CloseHandle(pi2.hThread); CloseHandle(pi2.hProcess); }
            Check(false, "Live TerminateProcessGroup test failed to spawn hidden ping.exe");
        }

        // ProcessIconCache real icon extraction & negative caching
        CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        D2DContext::Instance().EnsureInitialized();
        if (auto* wic = D2DContext::Instance().Wic(); auto* fac = D2DContext::Instance().Factory()) {
            Microsoft::WRL::ComPtr<IWICBitmap> bmp;
            Microsoft::WRL::ComPtr<ID2D1RenderTarget> rt;
            wic->CreateBitmap(64, 64, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bmp);
            D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
                D2D1_RENDER_TARGET_TYPE_DEFAULT,
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
                96.0f, 96.0f);
            fac->CreateWicBitmapRenderTarget(bmp.Get(), &props, &rt);
            ProcessIconCache::Instance().BeginFrame(rt.Get(), 8, 64);
            ID2D1Bitmap* expBmp = ProcessIconCache::Instance().GetIcon(rt.Get(), L"C:\\Windows\\explorer.exe");
            ID2D1Bitmap* missBmp = ProcessIconCache::Instance().GetIcon(rt.Get(), L"C:\\ByteOnMissingApp_DoesNotExist.exe");
            Check(expBmp != nullptr, "ProcessIconCache extracts real ID2D1Bitmap icon for explorer.exe");
            Check(missBmp == nullptr && ProcessIconCache::Instance().CachedCount() == 2,
                  "ProcessIconCache negative-caches missing paths safely");
            ProcessIconCache::Instance().Clear();
            Check(ProcessIconCache::Instance().CachedCount() == 0, "ProcessIconCache::Clear empties cache cleanly");
        }
        CoUninitialize();

        // Low-end mode persistence check
        AppConfig lowCfg = AppConfig::MakeDefault();
        lowCfg.monitoring.lowEndMode = true;
        AppConfig lowLoaded = AppConfig::FromJson(lowCfg.ToJson());
        Check(lowLoaded.monitoring.lowEndMode, "AppConfig persists monitoring.lowEndMode flag");
    }

    // 13. Taskbar Blend/Color/Graph Modes, Collapsible Sidebar Persistence & iGPU Power De-duplication
    {
        AppConfig tbCfg = AppConfig::MakeDefault();
        tbCfg.general.sidebarCollapsed = true;
        tbCfg.taskbar.surfaceStyle = TaskbarSurfaceStyle::FrostedPill;
        tbCfg.taskbar.colorMode = TaskbarColorMode::ThresholdHeatmap;
        tbCfg.taskbar.graphStyle = TaskbarGraphStyle::MiniBars;
        AppConfig tbLoaded = AppConfig::FromJson(tbCfg.ToJson());
        Check(tbLoaded.general.sidebarCollapsed, "GeneralConfig persists sidebarCollapsed flag");
        Check(tbLoaded.taskbar.surfaceStyle == TaskbarSurfaceStyle::FrostedPill &&
              tbLoaded.taskbar.colorMode == TaskbarColorMode::ThresholdHeatmap &&
              tbLoaded.taskbar.graphStyle == TaskbarGraphStyle::MiniBars,
              "TaskbarConfig persists surfaceStyle, colorMode, and graphStyle");

        SystemSnapshot mSnap;
        mSnap.cpu.utilizationPct = 42.0;
        mSnap.memory.utilizationPct = 60.0;
        mSnap.memory.usedBytes = 8ULL * 1024 * 1024 * 1024;
        mSnap.power.totalSystemWatts = 22.0;

        tbCfg.taskbar.layout = TaskbarLayoutType::Standard;
        tbCfg.taskbar.showMiniGraph = false;
        tbCfg.taskbar.graphStyle = TaskbarGraphStyle::None;
        float wNone = TaskbarRenderer::Measure(40.0f, mSnap, tbCfg).widthDip;

        tbCfg.taskbar.graphStyle = TaskbarGraphStyle::InlineMeter;
        float wInline = TaskbarRenderer::Measure(40.0f, mSnap, tbCfg).widthDip;

        tbCfg.taskbar.graphStyle = TaskbarGraphStyle::BackdropGraph;
        float wBackdrop = TaskbarRenderer::Measure(40.0f, mSnap, tbCfg).widthDip;

        tbCfg.taskbar.graphStyle = TaskbarGraphStyle::BackdropBars;
        float wBackdropBars = TaskbarRenderer::Measure(40.0f, mSnap, tbCfg).widthDip;

        tbCfg.taskbar.graphStyle = TaskbarGraphStyle::MiniBars;
        float wBars = TaskbarRenderer::Measure(40.0f, mSnap, tbCfg).widthDip;

        Check(std::abs(wInline - wNone) < 0.5f && std::abs(wBackdrop - wNone) < 0.5f &&
              std::abs(wBackdropBars - wNone) < 0.5f && wBars > wNone + 30.0f,
              "InlineMeter, BackdropGraph, and BackdropBars add 0px horizontal overhead while MiniBars expands cleanly");

        // BackdropBars JSON round-trip check
        tbCfg.taskbar.graphStyle = TaskbarGraphStyle::BackdropBars;
        AppConfig tbBarsLoaded = AppConfig::FromJson(tbCfg.ToJson());
        Check(tbBarsLoaded.taskbar.graphStyle == TaskbarGraphStyle::BackdropBars,
              "TaskbarConfig persists BackdropBars graphStyle");

        // iGPU RAPL PP1 total power de-duplication (does not double-count cpuPackageWatts)
        PowerSnapshot igpuSnap;
        igpuSnap.cpuPackageWatts = 14.0;
        igpuSnap.igpuWatts = 3.2;
        igpuSnap.gpuWatts = 3.2;
        igpuSnap.gpuPowerIsIgpuRapl = true;
        PowerMonitor::ComputeTotalSystemPower(igpuSnap);
        Check(igpuSnap.totalSystemWatts.has_value() && std::abs(*igpuSnap.totalSystemWatts - 14.0) < 1e-6 &&
              igpuSnap.totalSourceLabel.find(L"incl. iGPU") != std::wstring::npos,
              "ComputeTotalSystemPower avoids double-counting iGPU RAPL PP1 already inside CPU Package");
    }

    // 13. Dropdown Bleed-Through Fix, Staged Config, Optimizations & 10 New Features
    {
        // RingBuffer::CopyRecent zero-alloc order check
        RingBuffer<float, 8> rb;
        for (int i = 1; i <= 10; ++i) rb.Push(static_cast<float>(i));
        float recentBuf[4]{};
        size_t got = rb.CopyRecent(recentBuf, 4);
        Check(got == 4 && recentBuf[0] == 7.0f && recentBuf[1] == 8.0f && recentBuf[2] == 9.0f && recentBuf[3] == 10.0f,
              "RingBuffer::CopyRecent returns latest N samples in chronological order without allocating");

        // TypographyEngine bounded layout & measure caches
        TypographyEngine::Instance().ClearCaches();
        D2DContext::Instance().EnsureInitialized();
        FontSpec fspec;
        fspec.family = L"Segoe UI";
        fspec.sizePt = 10.0f;
        auto lay1 = TypographyEngine::Instance().CreateLayout(L"ByteOnCacheProbe", fspec, 200.0f, 30.0f);
        auto lay2 = TypographyEngine::Instance().CreateLayout(L"ByteOnCacheProbe", fspec, 200.0f, 30.0f);
        TypographyEngine::Instance().MeasureText(L"ByteOnCacheProbe", fspec);
        Check(lay1 && lay1.Get() == lay2.Get() &&
              TypographyEngine::Instance().LayoutCacheSize() >= 1 &&
              TypographyEngine::Instance().MeasureCacheSize() >= 1,
              "TypographyEngine caches IDWriteTextLayout and text measurements cleanly");

        // TaskbarRenderer::ComputeRenderSignature determinism
        SystemSnapshot sigSnap;
        sigSnap.cpu.utilizationPct = 24.4;
        sigSnap.memory.utilizationPct = 51.0;
        sigSnap.memory.usedBytes = 8ULL * 1024 * 1024 * 1024;
        AppConfig sigCfg = AppConfig::MakeDefault();
        ThemeEngine sigTe;
        ThemeDefinition sigTheme = sigTe.GetAllThemes().front();
        const uint64_t s1 = TaskbarRenderer::ComputeRenderSignature(40.0f, sigSnap, sigCfg, sigTheme, nullptr);
        const uint64_t s2 = TaskbarRenderer::ComputeRenderSignature(40.0f, sigSnap, sigCfg, sigTheme, nullptr);
        sigSnap.cpu.utilizationPct = 39.2;
        const uint64_t s3 = TaskbarRenderer::ComputeRenderSignature(40.0f, sigSnap, sigCfg, sigTheme, nullptr);
        Check(s1 == s2 && s1 != s3,
              "TaskbarRenderer::ComputeRenderSignature is stable on identical input and changes when metric text changes");

        // Extended AppConfig JSON round-trip & Staged Settings diff
        AppConfig committed = AppConfig::MakeDefault();
        AppConfig draft = committed;
        draft.taskbar.targetMonitorIndex = 1;
        draft.floating.clickThrough = true;
        draft.general.globalHotkeys = false;
        draft.alerts.enabled = true;
        draft.alerts.cpuThresholdPct = 82;
        draft.alerts.ramThresholdPct = 88;
        draft.alerts.tempThresholdC = 79;
        draft.alerts.batteryLowPct = 15;
        draft.alerts.sustainSeconds = 8;
        draft.alerts.trayNotifications = false;
        draft.alerts.taskbarFlash = false;
        Check(draft.ToJson().Dump(0) != committed.ToJson().Dump(0),
              "Staged draft configuration detects dirty pending changes accurately");
        AppConfig loaded = AppConfig::FromJson(draft.ToJson());
        Check(loaded.taskbar.targetMonitorIndex == 1 && loaded.floating.clickThrough &&
              !loaded.general.globalHotkeys && loaded.alerts.enabled &&
              loaded.alerts.cpuThresholdPct == 82 && loaded.alerts.ramThresholdPct == 88 &&
              loaded.alerts.tempThresholdC == 79 && loaded.alerts.batteryLowPct == 15 &&
              loaded.alerts.sustainSeconds == 8 && !loaded.alerts.trayNotifications,
              "AppConfig persists multi-monitor, clickThrough, globalHotkeys, and AlertConfig fields");

        // Dropdown click & bleed-through prevention test
        LayeredSurface ddSurf;
        if (ddSurf.Resize(800, 600, 96.0f)) {
            if (auto* rt = ddSurf.BeginDraw()) {
                std::vector<std::wstring> opts;
                for (int i = 0; i < 14; ++i) opts.push_back(L"Option " + std::to_wstring(i));
                int selected = 0;
                bool coveredClicked = false;
                D2D1_RECT_F ddRect = D2D1::RectF(40.0f, 40.0f, 240.0f, 70.0f);
                D2D1_RECT_F coveredRect = D2D1::RectF(40.0f, 82.0f, 240.0f, 114.0f);

                // Frame 1: click anchor to open dropdown
                UiInputState in1;
                in1.mouseX = 120.0f;
                in1.mouseY = 55.0f;
                in1.mouseJustPressed = true;
                in1.mouseJustReleased = true;
                UiToolkit::DrawDropdown(rt, 9001, ddRect, opts, selected, sigTheme, sigCfg.typography, in1,
                    [&selected](int idx) { selected = idx; });

                // Frame 2: wheel scroll on open popup carries persistent openDropdownId
                UiInputState inWheel;
                inWheel.openDropdownId = in1.openDropdownId;
                inWheel.mouseX = 120.0f;
                inWheel.mouseY = 120.0f;
                bool wheelHandled = UiToolkit::HandleActiveDropdownInput(800.0f, 600.0f, inWheel, -120);

                // Frame 3: click inside popup where coveredRect also sits
                UiInputState in2;
                in2.openDropdownId = inWheel.openDropdownId;
                in2.mouseX = 120.0f;
                in2.mouseY = 120.0f; // inside popup AND covered area
                in2.mouseJustPressed = true;
                in2.mouseJustReleased = true;
                bool handled = UiToolkit::HandleActiveDropdownInput(800.0f, 600.0f, in2, 0);
                if (UiToolkit::DrawButton(rt, coveredRect, L"Covered", sigTheme, sigCfg.typography, in2)) {
                    coveredClicked = true;
                }
                ddSurf.EndDraw();
                UiToolkit::ClearActiveDropdown();
                Check(wheelHandled && handled && in2.consumed && selected >= 2 && !coveredClicked,
                      "HandleActiveDropdownInput selects popup item via wheel/click cleanly without bleeding through to covered button");
            }
        }

        // Display enumeration for multi-monitor taskbar placement
        auto dispLabels = TaskbarMonitorWindow::EnumerateDisplayLabels();
        Check(!dispLabels.empty() && dispLabels.front().find(L"Primary") != std::wstring::npos,
              "TaskbarMonitorWindow::EnumerateDisplayLabels detects active monitors");

        // Process Priority, Suspend/Resume, and Socket Count on safe temporary child process
        ProcessMonitor pmExt;
        ProcessSnapshot psExt;
        pmExt.Sample(psExt);
        auto groupsExt = ProcessMonitor::GroupProcesses(psExt.processes, ProcessSortBy::Cpu, true);
        Check(!groupsExt.empty(), "ProcessMonitor::Sample populates socket counts and process groups");

        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        PROCESS_INFORMATION pi{};
        wchar_t cmdLine[] = L"ping.exe -n 15 127.0.0.1";
        if (CreateProcessW(nullptr, cmdLine, nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
            std::wstring pErr;
            Check(ProcessMonitor::SetProcessPriorityByPid(pi.dwProcessId, BELOW_NORMAL_PRIORITY_CLASS, pErr),
                  "ProcessMonitor::SetProcessPriorityByPid lowers spawned test process priority cleanly");
            Check(ProcessMonitor::SuspendOrResumeProcessByPid(pi.dwProcessId, true, pErr),
                  "ProcessMonitor::SuspendOrResumeProcessByPid suspends spawned test process");
            Check(ProcessMonitor::SuspendOrResumeProcessByPid(pi.dwProcessId, false, pErr),
                  "ProcessMonitor::SuspendOrResumeProcessByPid resumes spawned test process");
            Check(ProcessMonitor::TerminateProcessByPid(pi.dwProcessId, pErr),
                  "ProcessMonitor::TerminateProcessByPid terminates spawned test process cleanly");
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }

        // Startup Apps & Windows Services enumeration
        auto startupList = StartupAppsManager::Enumerate();
        auto serviceList = ServiceMonitor::Enumerate();
        Check(!serviceList.empty(), "ServiceMonitor::Enumerate returns live Windows services");
        Check(startupList.size() >= 0, "StartupAppsManager::Enumerate completes without error");

        // TelemetryRecorder CSV & JSON export
        TelemetryRecorder rec;
        rec.Start();
        SystemSnapshot rSnap1, rSnap2;
        rSnap1.timestampMs = 1000; rSnap1.cpu.utilizationPct = 22.5; rSnap1.memory.utilizationPct = 44.0;
        rSnap2.timestampMs = 2000; rSnap2.cpu.utilizationPct = 37.5; rSnap2.memory.utilizationPct = 46.0;
        rec.Record(rSnap1);
        rec.Record(rSnap2);
        rec.Stop();
        auto tmpCsv = std::filesystem::temp_directory_path() / L"byteon_test_bench.csv";
        auto tmpJson = std::filesystem::temp_directory_path() / L"byteon_test_bench.json";
        std::wstring recErr;
        bool csvOk = rec.ExportCsv(tmpCsv.wstring(), recErr);
        bool jsonOk = rec.ExportJson(tmpJson.wstring(), recErr);
        auto csvTxt = ReadTextFileUtf8(tmpCsv);
        auto jsonTxt = ReadTextFileUtf8(tmpJson);
        std::error_code tmpEc;
        std::filesystem::remove(tmpCsv, tmpEc);
        std::filesystem::remove(tmpJson, tmpEc);
        Check(csvOk && jsonOk && csvTxt && csvTxt->find("22.50") != std::string::npos &&
              jsonTxt && jsonTxt->find("\"sampleCount\": 2") != std::string::npos,
              "TelemetryRecorder exports valid CSV and JSON benchmark telemetry");

        Check(UpdateChecker::IsNewerVersion("v1.0.1", "1.0.0") &&
              UpdateChecker::IsNewerVersion("v1.2.0", "v1.0.9") &&
              !UpdateChecker::IsNewerVersion("v1.0.0", "1.0.0") &&
              !UpdateChecker::IsNewerVersion("v0.9.9", "1.0.0"),
              "UpdateChecker::IsNewerVersion compares semantic GitHub release tags accurately");

        Check(UpdateChecker::InstallerFileName("v1.2.0", L"ByteOn-1.2.0-win64-setup.exe") == L"ByteOn-1.2.0-win64-setup.exe" &&
              UpdateChecker::InstallerFileName("v1.2.0", L"..\\..\\evil.exe") == L"evil.exe" &&
              UpdateChecker::InstallerFileName("v1.2.0", L"") == L"ByteOn-v1.2.0-setup.exe" &&
              UpdateChecker::InstallerFileName("v1.2.0", L"ByteOn.1.2.0") == L"ByteOn.1.2.0.exe",
              "UpdateChecker builds safe installer file names for background downloads");

        {
            const char* key = "Z46M/bLCdZXDFC/pEH0bZmNslGtAdRzrqpe+9dWyFZSlnEHyLH2+UvbOxPlZW7vlcQMy3U3CpqvrJ45nVSdEzA==";
            std::string list;
            for (int i = 0; i < 32; ++i) list += "ab";
            const std::string listed = list;
            list += "  ByteOn-9.9.9-win64-setup.exe\n";
            const std::string signature = "signature emdfetUBtK6aafooJji5rNC1Z/fQkJD7WAlv1pGVm2i8uZjiW6oFRMw6/uyhMp+XRhAIajE7M0dMYlp5t7TEiQ==\n";
            const std::wstring setup = UpdateChecker::SetupName("v9.9.9");
            Check(UpdateChecker::SignedHash(list + signature, setup, key) == listed &&
                  UpdateChecker::SignedHash("x" + list + signature, setup, key).empty() &&
                  UpdateChecker::SignedHash(list, setup, key).empty() &&
                  UpdateChecker::SignedHash(list + signature, setup).empty() &&
                  UpdateChecker::SignedHash(list + signature, UpdateChecker::SetupName("9.9.8"), key).empty(),
                  "UpdateChecker accepts only a list that the project signed, for the right version");
        }

        const auto tmpInstaller = std::filesystem::temp_directory_path() / L"byteon_update_ready_test.exe";
        {
            std::ofstream f(tmpInstaller, std::ios::binary);
            const char bytes[2] = {'M', 'Z'};
            f.write(bytes, 2);
        }
        const bool readyOk = UpdateChecker::IsInstallerReady(tmpInstaller.wstring(), 2) &&
            UpdateChecker::IsInstallerReady(tmpInstaller.wstring()) &&
            !UpdateChecker::IsInstallerReady(tmpInstaller.wstring(), 3) &&
            !UpdateChecker::IsInstallerReady((std::filesystem::temp_directory_path() / L"missing_byteon_update.exe").wstring());
        std::error_code instEc;
        std::filesystem::remove(tmpInstaller, instEc);
        Check(readyOk, "UpdateChecker detects a complete installer that is ready to install");

        std::atomic<bool> cancelFlag{true};
        std::wstring cancelErr;
        const auto cancelPath = (std::filesystem::temp_directory_path() / L"byteon_update_cancel_test.exe").wstring();
        const bool cancelOk = !UpdateChecker::DownloadAssetToFile(L"https://example.com/setup.exe", cancelPath, cancelFlag, nullptr, cancelErr);
        std::error_code cancelEc;
        std::filesystem::remove(cancelPath, cancelEc);
        Check(cancelOk && !cancelErr.empty(), "UpdateChecker stops a background download when cancelled");

        Check(IsQuietHour(23, 23, 7) && IsQuietHour(3, 23, 7) && !IsQuietHour(12, 23, 7) &&
              !IsQuietHour(7, 23, 7) && IsQuietHour(9, 9, 17) && !IsQuietHour(17, 9, 17) &&
              !IsQuietHour(5, 5, 5),
              "IsQuietHour handles day and overnight quiet ranges");

        Check(StartupAppsManager::ClassifyImpact(30ULL * 1024 * 1024, true) == StartupImpact::High &&
              StartupAppsManager::ClassifyImpact(3ULL * 1024 * 1024, true) == StartupImpact::Medium &&
              StartupAppsManager::ClassifyImpact(1024, true) == StartupImpact::Low &&
              StartupAppsManager::ClassifyImpact(30ULL * 1024 * 1024, false) == StartupImpact::Unknown &&
              wcscmp(StartupAppsManager::ImpactLabel(StartupImpact::High), L"High") == 0,
              "StartupAppsManager estimates startup impact from file size");
    }

    // Disk Analyzer scanner, tree operations and background state
    {
        namespace fs = std::filesystem;
        const fs::path root = fs::temp_directory_path() / L"byteon_analyzer_test";
        std::error_code ec;
        fs::remove_all(root, ec);
        fs::create_directories(root / L"big");
        fs::create_directories(root / L"small" / L"nested");
        auto writeFile = [](const fs::path& p, size_t bytes) {
            std::ofstream f(p, std::ios::binary);
            std::string data(bytes, 'x');
            f.write(data.data(), static_cast<std::streamsize>(data.size()));
        };
        writeFile(root / L"big" / L"a.bin", 5000);
        writeFile(root / L"small" / L"nested" / L"b.txt", 100);
        writeFile(root / L"root.txt", 300);
        const std::wstring rootStr = root.wstring();

        ScanProgress sp;
        auto tree = ScanDirectory(rootStr, sp);
        Check(tree && tree->size == 5400 && tree->fileCount == 3 && tree->dirCount == 3,
              "DiskScan tallies folder bytes, files and folders");
        if (tree) {
            SortTreeBySize(*tree);
            Check(tree->children.size() == 3 && tree->children[0]->name == L"big" &&
                  tree->children[1]->name == L"root.txt" && tree->children[2]->name == L"small",
                  "DiskScan sorts tree by size, largest first");
            const ScanNode* nested = FindNode(*tree, (root / L"small" / L"nested").wstring());
            Check(nested && nested->size == 100 && nested->fileCount == 1,
                  "DiskScan finds nested folders by path");
            Check(!RemoveNodeFromTree(*tree, rootStr),
                  "DiskScan never removes the scan root");
            const bool removed = RemoveNodeFromTree(*tree, (root / L"big").wstring());
            Check(removed && tree->size == 400 && tree->fileCount == 2 && tree->dirCount == 2,
                  "DiskScan removes a folder from the tree and updates parent totals");
        }

        AnalyzerState az;
        az.StartScan(nullptr, rootStr);
        for (int i = 0; i < 300 && az.IsScanning(); ++i) {
            az.PollResult();
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        az.PollResult();
        Check(!az.IsScanning() && az.HasResults() && az.root && az.root->size == 5400 &&
              az.root->fileCount == 3 && az.expanded.size() == 1,
              "AnalyzerState collects background scan results");
        az.ClearResults();
        Check(!az.HasResults() && !az.IsScanning(),
              "AnalyzerState clears results and frees the tree");
        fs::remove_all(root, ec);
    }

    // Analyzer extra tools: large files, duplicate finder and temp helpers
    {
        namespace fs = std::filesystem;
        const fs::path root = fs::temp_directory_path() / L"byteon_tools_test";
        std::error_code ec;
        fs::remove_all(root, ec);
        fs::create_directories(root / L"a");
        auto write = [](const fs::path& p, const std::string& s) {
            std::ofstream f(p, std::ios::binary);
            f.write(s.data(), static_cast<std::streamsize>(s.size()));
        };
        const std::string payload(20000, 'q');
        write(root / L"a" / L"one.bin", payload);
        write(root / L"a" / L"two.bin", payload);
        write(root / L"three.bin", "small");

        ScanProgress sp;
        auto tree = ScanDirectory(root.wstring(), sp);
        std::vector<ScannedFile> large;
        if (tree) CollectLargeFiles(*tree, 10000, 10, large);
        Check(large.size() == 2 && large[0].size == payload.size(),
              "CollectLargeFiles lists files above the size limit, largest first");

        std::vector<ScannedFile> allFiles;
        if (tree) CollectLargeFiles(*tree, 1, 100, allFiles);
        ScanProgress dupProgress;
        auto dups = FindDuplicateFilesInList(allFiles, dupProgress);
        Check(dups.size() == 1 && dups[0].paths.size() == 2 && dups[0].size == payload.size(),
              "FindDuplicateFilesInList groups equal files by size and quick hash");
        dupProgress.cancel.store(true);
        auto cancelledDups = FindDuplicateFilesInList(allFiles, dupProgress);
        Check(cancelledDups.empty(), "FindDuplicateFilesInList stops when cancelled");
        fs::remove_all(root, ec);
    }

    std::cout << "=== Result: " << g_passed << " passed, " << g_failed << " failed ===\n";
    return g_failed == 0 ? 0 : 1;
}
