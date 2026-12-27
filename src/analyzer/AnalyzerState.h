#pragma once

#include "DiskScan.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_set>

namespace byteon {

// Message posted to the Dashboard window when a scan makes progress or finishes.
constexpr UINT WM_BYTEON_ANALYZER = WM_APP + 11;

// UI state for the Disk Analyzer page. The scan runs only while the user asks for it,
// on one background thread; results stay in memory until ClearResults() is called.
class AnalyzerState {
public:
    AnalyzerState() = default;
    ~AnalyzerState();
    AnalyzerState(const AnalyzerState&) = delete;
    AnalyzerState& operator=(const AnalyzerState&) = delete;

    void StartScan(HWND hwnd, const std::wstring& path);
    void CancelScan();
    void ClearResults();
    void PollResult();

    bool IsScanning() const { return scanning_; }
    bool HasResults() const { return root != nullptr; }

    std::unique_ptr<ScanNode> root;
    std::wstring rootPath;
    std::unordered_set<std::wstring> expanded;
    std::wstring selectedPath;
    std::wstring statusMessage;
    uint64_t driveTotalBytes = 0;
    uint64_t driveFreeBytes = 0;

    // Live progress counters (valid while scanning).
    ScanProgress* Progress() const { return progress_.get(); }

private:
    void JoinWorker();
    void QueryDriveSpace(const std::wstring& path);

    std::thread worker_;
    std::shared_ptr<ScanProgress> progress_;
    std::mutex mutex_;
    std::unique_ptr<ScanNode> pending_;
    bool pendingReady_ = false;
    bool pendingCancelled_ = false;
    bool scanning_ = false;
    HWND hwnd_ = nullptr;
};

} // namespace byteon
