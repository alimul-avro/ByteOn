#include "DashboardPages.h"
#include "../analyzer/DiskScan.h"
#include "../core/WinUtils.h"
#include "../graphics/D2DContext.h"
#include "../graphics/VectorIcons.h"

#include <shobjidl.h>
#include <wrl/client.h>
#include <algorithm>
#include <cstdio>
#include <iterator>
#include <string>
#include <vector>

namespace byteon {

namespace {

constexpr float kRowH = 30.0f;
constexpr size_t kMaxVisibleRows = 800;

struct VisibleRow {
    const ScanNode* node = nullptr;
    int depth = 0;
    uint64_t parentSize = 0;
    bool isRoot = false;
};

void CollectVisible(const ScanNode& node, int depth, uint64_t parentSize, bool isRoot,
    const std::unordered_set<std::wstring>& expanded, std::vector<VisibleRow>& out, bool& truncated) {
    if (out.size() >= kMaxVisibleRows) {
        truncated = true;
        return;
    }
    out.push_back({&node, depth, parentSize, isRoot});
    if (!node.isDir || !node.children.empty()) {
        bool open = false;
        for (const auto& p : expanded) {
            if (SamePath(p, node.path)) { open = true; break; }
        }
        if (open) {
            for (const auto& child : node.children) {
                CollectVisible(*child, depth + 1, node.size, false, expanded, out, truncated);
                if (truncated) return;
            }
        }
    }
}

std::wstring PickFolderDialog(HWND owner) {
    Microsoft::WRL::ComPtr<IFileOpenDialog> dlg;
    HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
        IID_IFileOpenDialog, reinterpret_cast<void**>(dlg.GetAddressOf()));
    if (FAILED(hr) || !dlg) return {};
    DWORD opts = 0;
    if (SUCCEEDED(dlg->GetOptions(&opts))) {
        dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    }
    if (FAILED(dlg->Show(owner))) return {};
    Microsoft::WRL::ComPtr<IShellItem> item;
    if (FAILED(dlg->GetResult(&item)) || !item) return {};
    PWSTR path = nullptr;
    if (FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) || !path) return {};
    std::wstring result(path);
    CoTaskMemFree(path);
    return result;
}

struct DrivePick {
    std::wstring root;
    std::wstring label;
};

std::vector<DrivePick> EnumerateFixedDrives() {
    std::vector<DrivePick> drives;
    wchar_t buf[512]{};
    const DWORD len = GetLogicalDriveStringsW(static_cast<DWORD>(std::size(buf) - 1), buf);
    for (const wchar_t* p = buf; len > 0 && *p; p += wcslen(p) + 1) {
        if (GetDriveTypeW(p) != DRIVE_FIXED) continue;
        ULARGE_INTEGER freeAvail{}, total{}, totalFree{};
        DrivePick dp;
        dp.root = p;
        if (GetDiskFreeSpaceExW(p, &freeAvail, &total, &totalFree)) {
            dp.label = std::wstring(p, 2) + L": " + FormatBytes(totalFree.QuadPart, 0) + L" free";
        } else {
            dp.label = std::wstring(p, 2) + L":";
        }
        drives.push_back(std::move(dp));
    }
    return drives;
}

} // namespace

float DashboardPages::RenderAnalyzer(ID2D1RenderTarget* rt, float x, float y, float w, DashboardState& st, UiInputState& in) {
    st.analyzer.PollResult();
    auto& az = st.analyzer;
    const auto& th = st.activeTheme;
    const auto& ds = st.config->typography.ResolveFor(FontTarget::Dashboard);

    UiToolkit::DrawLabel(rt, L"Disk Analyzer", D2D1::RectF(x, y, x + w, y + 26),
        th.palette.foreground, ds, 15.0f, 700);
    UiToolkit::DrawLabel(rt, L"TreeSize-style tree view of folder sizes, storage consumed, Delete and Show in Explorer. Scans run only when you start them.",
        D2D1::RectF(x, y + 26, x + w, y + 46), th.palette.secondaryText, ds, 9.0f, 400);

    float curY = y + 54.0f;

    // ---- SCAN CONTROL CARD ----
    const float scanCardH = 126.0f;
    UiToolkit::DrawCard(rt, D2D1::RectF(x, curY, x + w, curY + scanCardH), th);
    UiToolkit::DrawLabel(rt, L"Scan a folder or drive", D2D1::RectF(x + 16, curY + 8, x + 260, curY + 30),
        th.palette.foreground, ds, 10.5f, 600);

    // Status line on the right of the title.
    std::wstring statusText;
    const bool isScanning = az.IsScanning();
    if (isScanning) {
        statusText = L"Scanning...";
        if (const ScanProgress* pr = az.Progress()) {
            statusText += L"  " + std::to_wstring(pr->files.load()) + L" files, " + FormatBytes(pr->bytes.load(), 1);
        }
    } else if (!az.statusMessage.empty()) {
        statusText = az.statusMessage;
    } else if (az.HasResults()) {
        statusText = L"Scan complete.";
    }
    if (!statusText.empty()) {
        UiToolkit::DrawLabel(rt, statusText, D2D1::RectF(x + 270, curY + 8, x + w - 16, curY + 30),
            isScanning ? th.palette.accent : th.palette.secondaryText, ds, 8.8f, 500,
            DWRITE_TEXT_ALIGNMENT_TRAILING);
    }

    float bx = x + 16.0f;
    if (UiToolkit::DrawButton(rt, D2D1::RectF(bx, curY + 38, bx + 138, curY + 68), L"Analyze Folder...",
            th, st.config->typography, in, true, false, false, 8.8f)) {
        std::wstring picked = PickFolderDialog(st.hwnd);
        if (!picked.empty()) {
            az.StartScan(st.hwnd, picked);
        }
    }
    bx += 146.0f;
    if (UiToolkit::DrawButton(rt, D2D1::RectF(bx, curY + 38, bx + 86, curY + 68), L"Rescan",
            th, st.config->typography, in, false, false, false, 8.8f)) {
        if (!az.rootPath.empty() && !isScanning) {
            az.StartScan(st.hwnd, az.rootPath);
        }
    }
    bx += 94.0f;
    if (isScanning) {
        if (UiToolkit::DrawButton(rt, D2D1::RectF(bx, curY + 38, bx + 96, curY + 68), L"Cancel Scan",
                th, st.config->typography, in, false, false, true, 8.8f)) {
            az.CancelScan();
        }
        bx += 104.0f;
    }
    if (UiToolkit::DrawButton(rt, D2D1::RectF(bx, curY + 38, bx + 104, curY + 68), L"Clear Results",
            th, st.config->typography, in, false, false, false, 8.8f)) {
        az.ClearResults();
    }

    // Quick drive picks.
    float qx = x + 16.0f;
    UiToolkit::DrawLabel(rt, L"Drives:", D2D1::RectF(qx, curY + 82, qx + 44, curY + 110),
        th.palette.secondaryText, ds, 8.8f, 600);
    qx += 46.0f;
    const auto drives = EnumerateFixedDrives();
    const float driveBtnW = 124.0f;
    for (const auto& dp : drives) {
        if (qx + driveBtnW > x + w - 16.0f) break;
        const bool activeDrive = SamePath(az.rootPath, dp.root) || SamePath(az.rootPath, dp.root.substr(0, 2));
        if (UiToolkit::DrawButton(rt, D2D1::RectF(qx, curY + 82, qx + driveBtnW, curY + 110), dp.label,
                th, st.config->typography, in, false, activeDrive, false, 8.0f)) {
            if (!isScanning) az.StartScan(st.hwnd, dp.root);
        }
        qx += driveBtnW + 6.0f;
    }
    curY += scanCardH + 12.0f;

    // ---- EXTRA TOOLS CARD ----
    {
        const float toolsH = 64.0f;
        UiToolkit::DrawCard(rt, D2D1::RectF(x, curY, x + w, curY + toolsH), th);
        UiToolkit::DrawLabel(rt, L"Extra tools (only run when you click)",
            D2D1::RectF(x + 16, curY + 6, x + 320, curY + 24), th.palette.foreground, ds, 9.6f, 600);
        if (!az.toolMessage.empty()) {
            UiToolkit::DrawLabel(rt, az.IsToolRunning() ? (L"Working...  " + az.toolMessage) : az.toolMessage,
                D2D1::RectF(x + 324, curY + 6, x + w - 16, curY + 24),
                az.IsToolRunning() ? th.palette.accent : th.palette.secondaryText, ds, 8.4f, 500,
                DWRITE_TEXT_ALIGNMENT_TRAILING);
        }
        float tbx = x + 16.0f;
        auto toolBtn = [&](const wchar_t* label, float bw) {
            const bool clicked = UiToolkit::DrawButton(rt, D2D1::RectF(tbx, curY + 28, tbx + bw, curY + 58),
                label, th, st.config->typography, in, false, false, false, 8.2f);
            tbx += bw + 8.0f;
            return clicked;
        };
        if (toolBtn(L"Large Files (>100 MB)", 146.0f)) az.StartLargeFiles(st.hwnd, 100ULL * 1024ULL * 1024ULL);
        if (toolBtn(L"Find Duplicates", 116.0f)) az.StartDuplicates(st.hwnd);
        if (toolBtn(L"Temp Cleanup", 104.0f)) az.StartTempCleanup(st.hwnd);
        if (az.IsToolRunning() && toolBtn(L"Cancel Tool", 88.0f)) az.CancelTool();
        curY += toolsH + 12.0f;
    }

    // ---- TOOL RESULTS: LARGE FILES ----
    if (az.activeTool == AnalyzerToolKind::LargeFiles && !az.largeFiles.empty()) {
        const size_t cap = std::min<size_t>(az.largeFiles.size(), 40);
        const float cardH = 40.0f + static_cast<float>(cap) * 30.0f + (az.largeFiles.size() > cap ? 22.0f : 0.0f);
        UiToolkit::DrawCard(rt, D2D1::RectF(x, curY, x + w, curY + cardH), th);
        UiToolkit::DrawLabel(rt, L"Large Files", D2D1::RectF(x + 16, curY + 8, x + 160, curY + 28),
            th.palette.foreground, ds, 10.5f, 600);
        UiToolkit::DrawLabel(rt, L"Path", D2D1::RectF(x + 200, curY + 8, x + w - 300, curY + 28),
            th.palette.secondaryText, ds, 8.4f, 600);
        UiToolkit::DrawLabel(rt, L"Size", D2D1::RectF(x + w - 296, curY + 8, x + w - 222, curY + 28),
            th.palette.secondaryText, ds, 8.4f, 600, DWRITE_TEXT_ALIGNMENT_TRAILING);
        float ry = curY + 34.0f;
        for (size_t i = 0; i < cap; ++i) {
            const auto& f = az.largeFiles[i];
            D2D1_RECT_F row = D2D1::RectF(x + 6, ry, x + w - 6, ry + 28);
            UiToolkit::DrawCard(rt, row, th, (i % 2) == 1);
            UiToolkit::DrawLabel(rt, f.name, D2D1::RectF(x + 16, row.top, x + 196, row.bottom),
                th.palette.foreground, ds, 8.8f, 600);
            UiToolkit::DrawLabel(rt, f.path, D2D1::RectF(x + 200, row.top, x + w - 300, row.bottom),
                th.palette.secondaryText, ds, 8.2f, 400);
            UiToolkit::DrawLabel(rt, FormatBytes(f.size, 1), D2D1::RectF(x + w - 296, row.top, x + w - 222, row.bottom),
                th.palette.foreground, ds, 8.8f, 600, DWRITE_TEXT_ALIGNMENT_TRAILING);
            if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 214, row.top + 3, x + w - 132, row.bottom - 3),
                    L"Explorer", th, st.config->typography, in, false, false, false, 7.6f)) {
                RevealInExplorer(f.path);
            }
            if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 126, row.top + 3, x + w - 42, row.bottom - 3),
                    L"Delete", th, st.config->typography, in, false, false, true, 7.6f)) {
                const std::wstring target = f.path;
                std::wstring err;
                if (MoveToRecycleBin(target, err)) {
                    if (az.root) RemoveNodeFromTree(*az.root, target);
                    az.largeFiles.erase(az.largeFiles.begin() + static_cast<std::ptrdiff_t>(i));
                    az.toolMessage = L"Moved to Recycle Bin: " + target;
                    break;
                }
                az.toolMessage = err;
            }
            ry += 30.0f;
        }
        if (az.largeFiles.size() > cap) {
            UiToolkit::DrawLabel(rt, L"Showing the largest " + std::to_wstring(cap) + L" files.",
                D2D1::RectF(x + 16, ry + 2, x + w - 16, ry + 20), th.palette.secondaryText, ds, 8.4f, 400);
        }
        curY += cardH + 12.0f;
    }

    // ---- TOOL RESULTS: DUPLICATES ----
    if (az.activeTool == AnalyzerToolKind::Duplicates && !az.duplicates.empty()) {
        const size_t maxGroups = std::min<size_t>(az.duplicates.size(), 10);
        float cardH = 40.0f;
        for (size_t gi = 0; gi < maxGroups; ++gi) {
            cardH += 26.0f + static_cast<float>(std::min<size_t>(az.duplicates[gi].paths.size(), 4)) * 28.0f;
        }
        UiToolkit::DrawCard(rt, D2D1::RectF(x, curY, x + w, curY + cardH), th);
        UiToolkit::DrawLabel(rt, L"Duplicate Files (keep the first copy, delete the others)",
            D2D1::RectF(x + 16, curY + 8, x + w - 16, curY + 28), th.palette.foreground, ds, 10.0f, 600);
        float ry = curY + 34.0f;
        bool mutated = false;
        for (size_t gi = 0; gi < maxGroups && !mutated; ++gi) {
            auto& g = az.duplicates[gi];
            const uint64_t waste = g.size * (g.paths.size() > 0 ? g.paths.size() - 1 : 0);
            UiToolkit::DrawLabel(rt, std::to_wstring(g.paths.size()) + L" copies of " + FormatBytes(g.size, 1) +
                L" each  \u2022  " + FormatBytes(waste, 1) + L" can be freed",
                D2D1::RectF(x + 16, ry, x + w - 16, ry + 24), th.palette.accent, ds, 8.8f, 600);
            ry += 26.0f;
            const size_t pcap = std::min<size_t>(g.paths.size(), 4);
            for (size_t pi = 0; pi < pcap; ++pi) {
                const std::wstring pathCopy = g.paths[pi];
                D2D1_RECT_F row = D2D1::RectF(x + 12, ry, x + w - 6, ry + 26);
                UiToolkit::DrawCard(rt, row, th, (pi % 2) == 1);
                UiToolkit::DrawLabel(rt, pathCopy, D2D1::RectF(x + 22, row.top, x + w - 146, row.bottom),
                    th.palette.secondaryText, ds, 8.3f, 400);
                if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 140, row.top + 2, x + w - 78, row.bottom - 2),
                        L"Show", th, st.config->typography, in, false, false, false, 7.4f)) {
                    RevealInExplorer(pathCopy);
                }
                const bool canDelete = pi > 0;
                if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 72, row.top + 2, x + w - 14, row.bottom - 2),
                        canDelete ? L"Delete" : L"Keep", th, st.config->typography, in, false, !canDelete, canDelete, 7.4f)) {
                    if (canDelete) {
                        std::wstring err;
                        if (MoveToRecycleBin(pathCopy, err)) {
                            g.paths.erase(g.paths.begin() + static_cast<std::ptrdiff_t>(pi));
                            if (g.paths.size() < 2) az.duplicates.erase(az.duplicates.begin() + static_cast<std::ptrdiff_t>(gi));
                            az.toolMessage = L"Moved duplicate to Recycle Bin: " + pathCopy;
                            mutated = true;
                            break;
                        }
                        az.toolMessage = err;
                    }
                }
                ry += 28.0f;
            }
        }
        if (az.duplicates.size() > maxGroups) {
            UiToolkit::DrawLabel(rt, L"Showing the first " + std::to_wstring(maxGroups) + L" duplicate groups.",
                D2D1::RectF(x + 16, ry + 2, x + w - 16, ry + 20), th.palette.secondaryText, ds, 8.4f, 400);
        }
        curY += cardH + 12.0f;
    }

    // ---- TOOL RESULTS: TEMP CLEANUP ----
    if (az.activeTool == AnalyzerToolKind::TempCleanup && !az.tempLeftovers.empty()) {
        const size_t cap = std::min<size_t>(az.tempLeftovers.size(), 40);
        const float cardH = 40.0f + static_cast<float>(cap) * 30.0f;
        UiToolkit::DrawCard(rt, D2D1::RectF(x, curY, x + w, curY + cardH), th);
        UiToolkit::DrawLabel(rt, L"Temp Cleanup (items older than 7 days)",
            D2D1::RectF(x + 16, curY + 8, x + 320, curY + 28), th.palette.foreground, ds, 10.0f, 600);
        UiToolkit::DrawLabel(rt, L"Delete moves each item to the Recycle Bin",
            D2D1::RectF(x + 324, curY + 8, x + w - 16, curY + 28), th.palette.secondaryText, ds, 8.4f, 500, DWRITE_TEXT_ALIGNMENT_TRAILING);
        float ry = curY + 34.0f;
        for (size_t i = 0; i < cap; ++i) {
            const auto& t = az.tempLeftovers[i];
            D2D1_RECT_F row = D2D1::RectF(x + 6, ry, x + w - 6, ry + 28);
            UiToolkit::DrawCard(rt, row, th, (i % 2) == 1);
            UiToolkit::DrawLabel(rt, t.name, D2D1::RectF(x + 16, row.top, x + 220, row.bottom),
                th.palette.foreground, ds, 8.8f, 600);
            UiToolkit::DrawLabel(rt, t.path, D2D1::RectF(x + 224, row.top, x + w - 232, row.bottom),
                th.palette.secondaryText, ds, 8.2f, 400);
            UiToolkit::DrawLabel(rt, FormatBytes(t.size, 1), D2D1::RectF(x + w - 228, row.top, x + w - 140, row.bottom),
                th.palette.foreground, ds, 8.8f, 600, DWRITE_TEXT_ALIGNMENT_TRAILING);
            if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 134, row.top + 3, x + w - 80, row.bottom - 3),
                    L"Show", th, st.config->typography, in, false, false, false, 7.4f)) {
                RevealInExplorer(t.path);
            }
            if (UiToolkit::DrawButton(rt, D2D1::RectF(x + w - 74, row.top + 3, x + w - 14, row.bottom - 3),
                    L"Delete", th, st.config->typography, in, false, false, true, 7.4f)) {
                const std::wstring target = t.path;
                std::wstring err;
                if (MoveToRecycleBin(target, err)) {
                    az.tempLeftovers.erase(az.tempLeftovers.begin() + static_cast<std::ptrdiff_t>(i));
                    az.toolMessage = L"Removed temp item: " + target;
                    break;
                }
                az.toolMessage = err;
            }
            ry += 30.0f;
        }
        curY += cardH + 12.0f;
    }

    // ---- LIVE PROGRESS CARD ----
    if (isScanning) {
        UiToolkit::DrawCard(rt, D2D1::RectF(x, curY, x + w, curY + 58.0f), th);
        UiToolkit::DrawLabel(rt, L"Scanning " + az.rootPath,
            D2D1::RectF(x + 16, curY + 6, x + w - 16, curY + 28),
            th.palette.foreground, ds, 9.5f, 600);
        const float pulse = static_cast<float>((GetTickCount64() / 16ULL) % 100ULL) / 100.0f;
        UiToolkit::DrawProgressBar(rt, D2D1::RectF(x + 16, curY + 34, x + w - 16, curY + 42),
            pulse, th.palette.accent, th);
        curY += 70.0f;
    }

    // ---- SUMMARY / STORAGE CONSUMED CARD ----
    if (az.HasResults() && az.root) {
        const ScanNode& root = *az.root;
        UiToolkit::DrawCard(rt, D2D1::RectF(x, curY, x + w, curY + 92.0f), th);
        UiToolkit::DrawLabel(rt, L"Root: " + root.path,
            D2D1::RectF(x + 16, curY + 6, x + w - 16, curY + 28),
            th.palette.foreground, ds, 9.8f, 600);
        std::wstring info = L"Folder size: " + FormatBytes(root.size, 1) +
            L"   •   Files: " + std::to_wstring(root.fileCount) +
            L"   •   Folders: " + std::to_wstring(root.dirCount);
        UiToolkit::DrawLabel(rt, info, D2D1::RectF(x + 16, curY + 28, x + w - 16, curY + 50),
            th.palette.secondaryText, ds, 9.0f, 500);

        if (az.driveTotalBytes > 0) {
            const uint64_t used = (az.driveTotalBytes >= az.driveFreeBytes) ? (az.driveTotalBytes - az.driveFreeBytes) : 0;
            const float usedPct = static_cast<float>(static_cast<double>(used) / static_cast<double>(az.driveTotalBytes));
            std::string drive = WideToUtf8(root.path.substr(0, std::min<size_t>(2, root.path.size())));
            std::wstring storageLine = L"Storage consumed on " + Utf8ToWide(drive) + L": " +
                FormatBytes(used, 1) + L" used of " + FormatBytes(az.driveTotalBytes, 1) +
                L" (" + FormatPercent(usedPct * 100.0, 1) + L")   •   " +
                FormatBytes(az.driveFreeBytes, 1) + L" free";
            UiToolkit::DrawLabel(rt, storageLine, D2D1::RectF(x + 16, curY + 52, x + w - 16, curY + 74),
                th.palette.secondaryText, ds, 9.0f, 500);
            UiToolkit::DrawProgressBar(rt, D2D1::RectF(x + 16, curY + 76, x + w - 16, curY + 84),
                usedPct, th.palette.accent, th);
        }
        curY += 102.0f;
    }

    // ---- TREE VIEW ----
    if (az.HasResults() && az.root) {
        std::vector<VisibleRow> rows;
        rows.reserve(128);
        bool truncated = false;
        CollectVisible(*az.root, 0, az.root->size, true, az.expanded, rows, truncated);

        // Column header.
        {
            D2D1_RECT_F hdr = D2D1::RectF(x, curY, x + w, curY + 30.0f);
            UiToolkit::DrawCard(rt, hdr, th, true);
            const float rowRight = x + w - 4.0f;
            const float delLeft = rowRight - 8.0f - 58.0f;
            const float expLeft = delLeft - 6.0f - 70.0f;
            const float itemsRight = expLeft - 10.0f;
            const float itemsLeft = itemsRight - 60.0f;
            const float pctRight = itemsLeft - 6.0f;
            const float pctLeft = pctRight - 56.0f;
            const float sizeRight = pctLeft - 6.0f;
            const float sizeLeft = sizeRight - 84.0f;
            UiToolkit::DrawLabel(rt, L"Name (largest first)", D2D1::RectF(x + 16, hdr.top, sizeLeft - 8, hdr.bottom),
                th.palette.secondaryText, ds, 8.4f, 600);
            UiToolkit::DrawLabel(rt, L"Size", D2D1::RectF(sizeLeft, hdr.top, sizeRight, hdr.bottom),
                th.palette.secondaryText, ds, 8.4f, 600, DWRITE_TEXT_ALIGNMENT_TRAILING);
            UiToolkit::DrawLabel(rt, L"% parent", D2D1::RectF(pctLeft, hdr.top, pctRight, hdr.bottom),
                th.palette.secondaryText, ds, 8.4f, 600, DWRITE_TEXT_ALIGNMENT_TRAILING);
            UiToolkit::DrawLabel(rt, L"Items", D2D1::RectF(itemsLeft, hdr.top, itemsRight, hdr.bottom),
                th.palette.secondaryText, ds, 8.4f, 600, DWRITE_TEXT_ALIGNMENT_TRAILING);
            UiToolkit::DrawLabel(rt, L"Actions", D2D1::RectF(expLeft, hdr.top, delLeft + 58.0f, hdr.bottom),
                th.palette.secondaryText, ds, 8.4f, 600, DWRITE_TEXT_ALIGNMENT_CENTER);
            curY += 34.0f;
        }

        for (size_t i = 0; i < rows.size(); ++i) {
            const VisibleRow& vr = rows[i];
            const ScanNode& node = *vr.node;
            D2D1_RECT_F rowRc = D2D1::RectF(x + 2.0f, curY, x + w - 2.0f, curY + kRowH);
            const float cy = (rowRc.top + rowRc.bottom) * 0.5f;
            const bool selected = SamePath(az.selectedPath, node.path);
            const bool hovered = !in.consumed && in.mouseX >= rowRc.left && in.mouseX <= rowRc.right &&
                in.mouseY >= rowRc.top && in.mouseY <= rowRc.bottom;
            UiToolkit::DrawCard(rt, rowRc, th, (i % 2) == 1, selected);
            if (hovered && !selected) {
                Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> hovBr;
                rt->CreateSolidColorBrush(ToD2D(th.palette.hover.WithOpacity(0.25f)), &hovBr);
                rt->FillRoundedRectangle(D2D1::RoundedRect(rowRc, std::max(6.0f, th.style.cornerRadius), std::max(6.0f, th.style.cornerRadius)), hovBr.Get());
            }

            const float rowRight = rowRc.right;
            D2D1_RECT_F delRect = D2D1::RectF(rowRight - 8.0f - 58.0f, cy - 11.0f, rowRight - 8.0f, cy + 11.0f);
            D2D1_RECT_F expRect = D2D1::RectF(delRect.left - 6.0f - 70.0f, cy - 11.0f, delRect.left - 6.0f, cy + 11.0f);
            const float itemsRight = expRect.left - 10.0f;
            const float itemsLeft = itemsRight - 60.0f;
            const float pctRight = itemsLeft - 6.0f;
            const float pctLeft = pctRight - 56.0f;
            const float sizeRight = pctLeft - 6.0f;
            const float sizeLeft = sizeRight - 84.0f;

            // Indent, arrow, kind chip, name.
            const int depthClamped = std::min(vr.depth, 12);
            const float nx = rowRc.left + 8.0f + static_cast<float>(depthClamped) * 16.0f;
            D2D1_RECT_F arrowRc = D2D1::RectF(nx, cy - 10.0f, nx + 18.0f, cy + 10.0f);
            bool expandedNow = false;
            for (const auto& p : az.expanded) {
                if (SamePath(p, node.path)) { expandedNow = true; break; }
            }
            if (node.isDir && !node.children.empty()) {
                const bool arrowHover = !in.consumed && in.mouseX >= arrowRc.left && in.mouseX <= arrowRc.right &&
                    in.mouseY >= arrowRc.top && in.mouseY <= arrowRc.bottom;
                UiToolkit::DrawLabel(rt, expandedNow ? L"▾" : L"▸", arrowRc,
                    arrowHover ? th.palette.accent : th.palette.secondaryText, ds, 10.5f, 700,
                    DWRITE_TEXT_ALIGNMENT_CENTER);
            }
            const float chipLeft = nx + 20.0f;
            const float chipW = 34.0f;
            UiToolkit::DrawLabel(rt, node.isDir ? L"DIR" : L"FILE",
                D2D1::RectF(chipLeft, rowRc.top, chipLeft + chipW, rowRc.bottom),
                node.isDir ? th.palette.accent : th.palette.secondaryText, ds, 7.0f, 700);
            const float nameLeft = chipLeft + chipW + 2.0f;
            const float nameRight = sizeLeft - 8.0f;
            if (nameRight > nameLeft + 16.0f) {
                UiToolkit::DrawLabel(rt, node.name.empty() ? node.path : node.name,
                    D2D1::RectF(nameLeft, rowRc.top, nameRight, rowRc.bottom - 4.0f),
                    th.palette.foreground, ds, 9.2f, selected ? 700 : 500);
                const float ratio = vr.isRoot ? 1.0f : (vr.parentSize > 0 ? static_cast<float>(static_cast<double>(node.size) / static_cast<double>(vr.parentSize)) : 0.0f);
                UiToolkit::DrawProgressBar(rt, D2D1::RectF(nameLeft, rowRc.bottom - 5.0f, nameRight, rowRc.bottom - 3.0f),
                    std::clamp(ratio, 0.0f, 1.0f), th.palette.accent, th);
            }

            // Size, percent of parent, item count.
            UiToolkit::DrawLabel(rt, FormatBytes(node.size, 1),
                D2D1::RectF(sizeLeft, rowRc.top, sizeRight, rowRc.bottom),
                th.palette.foreground, ds, 9.0f, 600, DWRITE_TEXT_ALIGNMENT_TRAILING);
            wchar_t pctBuf[32]{};
            const double pct = vr.isRoot ? 100.0 : (vr.parentSize > 0 ? (static_cast<double>(node.size) / static_cast<double>(vr.parentSize)) * 100.0 : 0.0);
            std::swprintf(pctBuf, std::size(pctBuf), L"%.1f%%", pct);
            UiToolkit::DrawLabel(rt, pctBuf, D2D1::RectF(pctLeft, rowRc.top, pctRight, rowRc.bottom),
                th.palette.secondaryText, ds, 8.8f, 500, DWRITE_TEXT_ALIGNMENT_TRAILING);
            UiToolkit::DrawLabel(rt, std::to_wstring(node.fileCount + node.dirCount),
                D2D1::RectF(itemsLeft, rowRc.top, itemsRight, rowRc.bottom),
                th.palette.secondaryText, ds, 8.8f, 500, DWRITE_TEXT_ALIGNMENT_TRAILING);

            // Row actions.
            if (UiToolkit::DrawButton(rt, expRect, L"Explorer", th, st.config->typography, in, false, false, false, 7.8f)) {
                if (!RevealInExplorer(node.path)) {
                    az.statusMessage = L"Could not open Explorer for this item.";
                }
            }
            if (!vr.isRoot) {
                if (UiToolkit::DrawButton(rt, delRect, L"Delete", th, st.config->typography, in, false, false, true, 7.8f)) {
                    const std::wstring msg = L"Move this item to the Recycle Bin?\n\n" + node.path;
                    if (MessageBoxW(st.hwnd, msg.c_str(), L"Delete item", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES) {
                        const std::wstring target = node.path;
                        std::wstring err;
                        if (MoveToRecycleBin(target, err)) {
                            RemoveNodeFromTree(*az.root, target);
                            for (auto it = az.expanded.begin(); it != az.expanded.end();) {
                                if (SamePath(*it, target) || PathIsUnder(*it, target)) {
                                    it = az.expanded.erase(it);
                                } else {
                                    ++it;
                                }
                            }
                            if (SamePath(az.selectedPath, target) || PathIsUnder(az.selectedPath, target)) {
                                az.selectedPath = az.root ? az.root->path : std::wstring();
                            }
                            az.statusMessage = L"Moved to Recycle Bin: " + target;
                            break; // tree changed; draw the new list on the next frame
                        }
                        az.statusMessage = err;
                    }
                }
            }

            // Arrow / row click: expand or collapse and select.
            if (!in.consumed && in.mouseJustReleased) {
                const bool onArrow = node.isDir && in.mouseX >= arrowRc.left && in.mouseX <= arrowRc.right &&
                    in.mouseY >= arrowRc.top && in.mouseY <= arrowRc.bottom;
                const bool onRow = in.mouseX >= rowRc.left && in.mouseX <= rowRc.right &&
                    in.mouseY >= rowRc.top && in.mouseY <= rowRc.bottom;
                if ((onArrow || onRow) && (node.isDir || onRow)) {
                    in.consumed = true;
                    az.selectedPath = node.path;
                    if (node.isDir && !node.children.empty()) {
                        if (expandedNow) {
                            az.expanded.erase(node.path);
                            // Expanded set uses exact paths; also erase a case variant if present.
                            for (auto it = az.expanded.begin(); it != az.expanded.end();) {
                                if (SamePath(*it, node.path)) it = az.expanded.erase(it); else ++it;
                            }
                        } else {
                            az.expanded.insert(node.path);
                        }
                    }
                }
            }

            curY += kRowH + 4.0f;
        }

        if (truncated) {
            UiToolkit::DrawLabel(rt, L"Showing the first 800 rows only. Collapse branches or scan a smaller folder to see more.",
                D2D1::RectF(x + 8, curY + 4, x + w - 8, curY + 28),
                th.palette.secondaryText, ds, 8.8f, 500);
            curY += 34.0f;
        }
    } else if (!isScanning) {
        // Empty state.
        D2D1_RECT_F card = D2D1::RectF(x, curY, x + w, curY + 150.0f);
        UiToolkit::DrawCard(rt, card, th);
        UiToolkit::DrawLabel(rt, L"No scan results yet", D2D1::RectF(x + 16, curY + 14, x + w - 16, curY + 38),
            th.palette.foreground, ds, 11.0f, 600);
        const std::wstring help =
            L"Choose Analyze Folder, or click a drive above.\n"
            L"ByteOn reads the folder on a background thread only while the scan runs. No scan runs in the background.\n"
            L"Click the arrow or a folder name to expand it. Each row shows its size, its share of the parent folder, and a usage bar.\n"
            L"Use Explorer to select the item in File Explorer. Use Delete to move an item to the Recycle Bin.\n"
            L"Click Clear Results to drop the tree from memory.";
        UiToolkit::DrawLabel(rt, help, D2D1::RectF(x + 16, curY + 44, x + w - 16, curY + 140),
            th.palette.secondaryText, ds, 9.0f, 400, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR, true);
        curY += 162.0f;
    }
    return curY;
}

} // namespace byteon
