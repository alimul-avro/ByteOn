#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace byteon {

struct ScanProgress {
    std::atomic<uint64_t> files{0};
    std::atomic<uint64_t> bytes{0};
    std::atomic<bool> cancel{false};
};

struct ScanNode {
    std::wstring name;
    std::wstring path;
    bool isDir = false;
    uint64_t size = 0;      // total bytes inside this node (for a file: its own size)
    uint64_t fileCount = 0; // files inside this node (0 for a file)
    uint64_t dirCount = 0;  // folders inside this node (0 for a file)

    std::vector<std::unique_ptr<ScanNode>> children;
};

// Scans a folder recursively. Reparse points (junctions, symlinks) are listed but not followed.
// Returns nullptr if the scan was cancelled. Calls onProgress at most once per folder.
std::unique_ptr<ScanNode> ScanDirectory(
    const std::wstring& rootPath,
    ScanProgress& progress,
    const std::function<void()>& onProgress = {});

// Sorts every folder's children by size, largest first, then by name.
void SortTreeBySize(ScanNode& node);

// Finds a node by its full path (case-insensitive). Returns nullptr if not found.
ScanNode* FindNode(ScanNode& root, const std::wstring& path);
const ScanNode* FindNode(const ScanNode& root, const std::wstring& path);

// Removes a node (file or folder) from the tree and subtracts its size from its parents.
// The root node itself cannot be removed.
bool RemoveNodeFromTree(ScanNode& root, const std::wstring& path);

// Moves a file or folder to the Recycle Bin. Returns false and sets error on failure.
bool MoveToRecycleBin(const std::wstring& path, std::wstring& error);

// Opens Explorer with the item selected (drive roots are opened directly).
bool RevealInExplorer(const std::wstring& path);

struct ScannedFile {
    std::wstring path;
    std::wstring name;
    uint64_t size = 0;
    uint64_t modifiedTime = 0; // FILETIME ticks
};

struct DuplicateGroup {
    uint64_t size = 0;
    std::vector<std::wstring> paths;
};

struct TempLeftover {
    std::wstring path;
    std::wstring name;
    uint64_t size = 0;
    bool isDir = false;
};

// Collects files at or above minBytes from a scanned tree, largest first.
void CollectLargeFiles(const ScanNode& root, uint64_t minBytes, size_t maxCount, std::vector<ScannedFile>& out);

// Finds duplicate files by size and a quick content hash. Cancels when progress.cancel is set.
std::vector<DuplicateGroup> FindDuplicateFilesInList(const std::vector<ScannedFile>& files, ScanProgress& progress);
std::vector<DuplicateGroup> FindDuplicateFiles(const ScanNode& root, ScanProgress& progress);

// Lists temp folder items older than the given age, largest first.
std::vector<TempLeftover> ScanTempLeftovers(int olderThanDays, size_t maxItems);
// Moves listed temp leftovers to the Recycle Bin. Returns freed bytes.
uint64_t DeleteTempLeftovers(const std::vector<TempLeftover>& items, uint32_t& removedOut);

// Case-insensitive comparison for Windows paths.
bool SamePath(const std::wstring& a, const std::wstring& b);
bool PathIsUnder(const std::wstring& path, const std::wstring& parent);

std::wstring JoinPath(const std::wstring& dir, const std::wstring& name);

} // namespace byteon
