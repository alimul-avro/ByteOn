#include "AnalyzerState.h"
#include "../core/WinUtils.h"

#include <algorithm>
#include <cwctype>
#include <iterator>

namespace byteon {

namespace {
std::wstring DriveRootOf(const std::wstring& path) {
    if (path.size() >= 2 && path[1] == L':') {
        return path.substr(0, 2) + L"\\";
    }
    wchar_t vol[MAX_PATH]{};
    if (!path.empty() && GetVolumePathNameW(path.c_str(), vol, MAX_PATH)) {
        return std::wstring(vol);
    }
    return path;
}
} // namespace

AnalyzerState::~AnalyzerState() {
    CancelScan();
}

void AnalyzerState::QueryDriveSpace(const std::wstring& path) {
    driveTotalBytes = 0;
    driveFreeBytes = 0;
    const std::wstring rootDir = DriveRootOf(path);
    ULARGE_INTEGER freeAvail{}, total{}, totalFree{};
    if (GetDiskFreeSpaceExW(rootDir.c_str(), &freeAvail, &total, &totalFree)) {
        driveTotalBytes = total.QuadPart;
        driveFreeBytes = totalFree.QuadPart;
    }
}

void AnalyzerState::JoinWorker() {
    if (worker_.joinable()) {
        worker_.join();
    }
}

void AnalyzerState::JoinTool() {
    if (toolWorker_.joinable()) {
        toolWorker_.join();
    }
}

void AnalyzerState::CancelTool() {
    if (toolProgress_) {
        toolProgress_->cancel.store(true);
    }
    JoinTool();
    toolProgress_.reset();
    if (toolRunning_.exchange(false)) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            pendingDuplicates_.clear();
            pendingTemp_.clear();
            pendingToolKind_ = AnalyzerToolKind::None;
            toolPendingReady_ = false;
        }
        activeTool_ = AnalyzerToolKind::None;
        toolMessage = L"Tool cancelled.";
    }
}

void AnalyzerState::StartLargeFiles(HWND hwnd, uint64_t minBytes) {
    hwnd_ = hwnd;
    CancelTool();
    duplicates.clear();
    tempLeftovers.clear();
    if (!root) {
        largeFiles.clear();
        activeTool_ = AnalyzerToolKind::None;
        toolMessage = L"Run a folder scan first, then list large files.";
        return;
    }
    CollectLargeFiles(*root, minBytes, 200, largeFiles);
    activeTool_ = AnalyzerToolKind::LargeFiles;
    const std::wstring threshold = FormatBytes(minBytes, 0);
    if (largeFiles.empty()) {
        toolMessage = L"No files at or above " + threshold + L" in this scan.";
    } else {
        toolMessage = std::to_wstring(largeFiles.size()) + L" files at or above " + threshold + L" (largest first).";
    }
}

void AnalyzerState::StartDuplicates(HWND hwnd) {
    hwnd_ = hwnd;
    CancelTool();
    largeFiles.clear();
    tempLeftovers.clear();
    if (!root) {
        duplicates.clear();
        activeTool_ = AnalyzerToolKind::None;
        toolMessage = L"Run a folder scan first, then find duplicates.";
        return;
    }
    std::vector<ScannedFile> files;
    CollectLargeFiles(*root, 1, 250000, files);
    duplicates.clear();
    activeTool_ = AnalyzerToolKind::Duplicates;
    toolMessage = L"Comparing file sizes and quick hashes...";
    toolProgress_ = std::make_shared<ScanProgress>();
    auto progress = toolProgress_;
    toolRunning_.store(true);
    toolWorker_ = std::thread([this, hwnd, files = std::move(files), progress]() {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        auto result = FindDuplicateFilesInList(files, *progress);
        const bool cancelled = progress->cancel.load();
        std::wstring msg;
        if (cancelled) {
            msg = L"Duplicate search cancelled.";
        } else if (result.empty()) {
            msg = L"No duplicate files found in this scan.";
        } else {
            uint64_t wasted = 0;
            for (const auto& g : result) {
                if (g.paths.size() > 1) wasted += g.size * (g.paths.size() - 1);
            }
            msg = std::to_wstring(result.size()) + L" duplicate groups found. " +
                FormatBytes(wasted, 1) + L" can be freed.";
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            pendingDuplicates_ = std::move(result);
            pendingToolKind_ = AnalyzerToolKind::Duplicates;
            pendingToolMessage_ = msg;
            toolPendingReady_ = true;
        }
        if (hwnd && IsWindow(hwnd)) {
            PostMessageW(hwnd, WM_BYTEON_ANALYZER, 0, 0);
        }
    });
}

void AnalyzerState::StartTempCleanup(HWND hwnd) {
    hwnd_ = hwnd;
    CancelTool();
    largeFiles.clear();
    duplicates.clear();
    activeTool_ = AnalyzerToolKind::TempCleanup;
    toolMessage = L"Scanning the Windows Temp folder...";
    toolProgress_ = std::make_shared<ScanProgress>();
    auto progress = toolProgress_;
    toolRunning_.store(true);
    toolWorker_ = std::thread([this, hwnd, progress]() {
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
        auto items = ScanTempLeftovers(7, 200);
        const bool cancelled = progress->cancel.load();
        std::wstring msg;
        if (cancelled) {
            msg = L"Temp scan cancelled.";
        } else if (items.empty()) {
            msg = L"No Temp items older than 7 days.";
        } else {
            uint64_t total = 0;
            for (const auto& it : items) total += it.size;
            msg = std::to_wstring(items.size()) + L" Temp items older than 7 days (" +
                FormatBytes(total, 1) + L"). Delete moves them to the Recycle Bin.";
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            pendingTemp_ = std::move(items);
            pendingToolKind_ = AnalyzerToolKind::TempCleanup;
            pendingToolMessage_ = msg;
            toolPendingReady_ = true;
        }
        if (hwnd && IsWindow(hwnd)) {
            PostMessageW(hwnd, WM_BYTEON_ANALYZER, 0, 0);
        }
    });
}

void AnalyzerState::StartScan(HWND hwnd, const std::wstring& path) {
    if (path.empty()) return;
    CancelScan();
    CancelTool();
    largeFiles.clear();
    duplicates.clear();
    tempLeftovers.clear();
    toolMessage.clear();
    activeTool = AnalyzerToolKind::None;
    activeTool_ = AnalyzerToolKind::None;

    std::wstring scanPath = path;
    if (scanPath.size() > 3 && (scanPath.back() == L'\\' || scanPath.back() == L'/')) {
        scanPath.pop_back();
    }

    root.reset();
    expanded.clear();
    selectedPath.clear();
    rootPath = scanPath;
    statusMessage.clear();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        pending_.reset();
        pendingReady_ = false;
        pendingCancelled_ = false;
    }
    QueryDriveSpace(scanPath);

    hwnd_ = hwnd;
    progress_ = std::make_shared<ScanProgress>();
    scanning_ = true;

    auto progress = progress_;
    worker_ = std::thread([this, hwnd, scanPath, progress]() {
        ULONGLONG lastPost = 0;
        auto onProgress = [hwnd, &lastPost]() {
            if (!hwnd || !IsWindow(hwnd)) return;
            const ULONGLONG now = GetTickCount64();
            if (now - lastPost >= 120) {
                lastPost = now;
                PostMessageW(hwnd, WM_BYTEON_ANALYZER, 0, 0);
            }
        };

        auto result = ScanDirectory(scanPath, *progress, onProgress);
        const bool cancelled = progress->cancel.load();
        if (result) {
            SortTreeBySize(*result);
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            pending_ = std::move(result);
            pendingCancelled_ = cancelled;
            pendingReady_ = true;
        }
        if (hwnd && IsWindow(hwnd)) {
            PostMessageW(hwnd, WM_BYTEON_ANALYZER, 0, 0);
        }
    });
}

void AnalyzerState::CancelScan() {
    if (progress_) {
        progress_->cancel.store(true);
    }
    JoinWorker();
    CancelTool();
    if (scanning_) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            pending_.reset();
            pendingReady_ = false;
        }
        scanning_ = false;
        statusMessage = L"Scan cancelled.";
    }
    progress_.reset();
}

void AnalyzerState::ClearResults() {
    CancelScan();
    CancelTool();
    root.reset();
    expanded.clear();
    selectedPath.clear();
    rootPath.clear();
    statusMessage.clear();
    driveTotalBytes = 0;
    driveFreeBytes = 0;
    largeFiles.clear();
    duplicates.clear();
    tempLeftovers.clear();
    toolMessage.clear();
    activeTool = AnalyzerToolKind::None;
    activeTool_ = AnalyzerToolKind::None;
}

void AnalyzerState::PollResult() {
    {
        std::unique_ptr<ScanNode> finished;
        bool cancelled = false;
        bool ready = false;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (pendingReady_) {
                finished = std::move(pending_);
                cancelled = pendingCancelled_;
                pendingReady_ = false;
                ready = true;
            }
        }
        if (ready) {
            JoinWorker();
            scanning_ = false;
            progress_.reset();
            if (cancelled) {
                statusMessage = L"Scan cancelled.";
            } else if (finished) {
                root = std::move(finished);
                expanded.clear();
                expanded.insert(root->path);
                selectedPath = root->path;
                statusMessage.clear();
            } else {
                statusMessage = L"Could not read this folder.";
            }
        }
    }

    std::vector<DuplicateGroup> dup;
    std::vector<TempLeftover> tmp;
    AnalyzerToolKind toolKind = AnalyzerToolKind::None;
    std::wstring toolMsg;
    bool toolReady = false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (toolPendingReady_) {
            dup = std::move(pendingDuplicates_);
            tmp = std::move(pendingTemp_);
            toolKind = pendingToolKind_;
            toolMsg = pendingToolMessage_;
            toolPendingReady_ = false;
            toolReady = true;
        }
    }
    if (toolReady) {
        JoinTool();
        toolRunning_.store(false);
        toolProgress_.reset();
        if (toolKind == AnalyzerToolKind::Duplicates) {
            duplicates = std::move(dup);
            tempLeftovers.clear();
        } else if (toolKind == AnalyzerToolKind::TempCleanup) {
            tempLeftovers = std::move(tmp);
            duplicates.clear();
        }
        activeTool_ = toolKind;
        activeTool = toolKind;
        toolMessage = toolMsg;
    }
}

} // namespace byteon
