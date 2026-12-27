#include "AnalyzerState.h"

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

void AnalyzerState::StartScan(HWND hwnd, const std::wstring& path) {
    if (path.empty()) return;
    CancelScan();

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
    root.reset();
    expanded.clear();
    selectedPath.clear();
    rootPath.clear();
    statusMessage.clear();
    driveTotalBytes = 0;
    driveFreeBytes = 0;
}

void AnalyzerState::PollResult() {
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
    if (!ready) return;

    JoinWorker();
    scanning_ = false;
    progress_.reset();
    if (cancelled) {
        statusMessage = L"Scan cancelled.";
        return;
    }
    if (finished) {
        root = std::move(finished);
        expanded.clear();
        expanded.insert(root->path);
        selectedPath = root->path;
        statusMessage.clear();
    } else {
        statusMessage = L"Could not read this folder.";
    }
}

} // namespace byteon
