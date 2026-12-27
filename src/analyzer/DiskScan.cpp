#include "DiskScan.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <cwchar>
#include <iterator>
#include <map>
#include <string.h>
#include <utility>

namespace byteon {

namespace {

uint64_t FileSizeOf(const WIN32_FIND_DATAW& fd) {
    return (static_cast<uint64_t>(fd.nFileSizeHigh) << 32) | static_cast<uint64_t>(fd.nFileSizeLow);
}

std::unique_ptr<ScanNode> ScanDirectoryImpl(const std::wstring& dirPath, ScanProgress& progress) {
    if (progress.cancel.load(std::memory_order_relaxed)) return nullptr;

    auto node = std::make_unique<ScanNode>();
    node->isDir = true;
    // Keep the path stable: strip a trailing backslash except for drive roots like "C:\".
    if (dirPath.size() > 3 && (dirPath.back() == L'\\' || dirPath.back() == L'/')) {
        node->path = dirPath.substr(0, dirPath.size() - 1);
    } else {
        node->path = dirPath;
    }
    const size_t slash = node->path.find_last_of(L"\\/");
    if (slash == std::wstring::npos) {
        node->name = node->path;
    } else if (slash + 1 >= node->path.size()) {
        node->name = node->path; // drive root
    } else {
        node->name = node->path.substr(slash + 1);
    }

    const std::wstring pattern = JoinPath(node->path, L"*");
    WIN32_FIND_DATAW fd{};
    HANDLE hFind = FindFirstFileExW(pattern.c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch,
        nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (hFind == INVALID_HANDLE_VALUE) {
        return node; // empty or not readable
    }

    do {
        if (progress.cancel.load(std::memory_order_relaxed)) break;
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;

        const bool isDir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        const bool isReparse = (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;

        if (isDir && !isReparse) {
            auto child = ScanDirectoryImpl(JoinPath(node->path, fd.cFileName), progress);
            if (!child) break;
            node->size += child->size;
            node->fileCount += child->fileCount;
            node->dirCount += 1 + child->dirCount;
            node->children.push_back(std::move(child));
        } else {
            auto child = std::make_unique<ScanNode>();
            child->name = fd.cFileName;
            child->path = JoinPath(node->path, fd.cFileName);
            child->isDir = isDir;
            const uint64_t fileSize = isDir ? 0 : FileSizeOf(fd);
            child->size = fileSize;
            if (!isDir) {
                node->size += fileSize;
                node->fileCount += 1;
                progress.files.fetch_add(1, std::memory_order_relaxed);
                progress.bytes.fetch_add(fileSize, std::memory_order_relaxed);
            }
            node->children.push_back(std::move(child));
        }
    } while (FindNextFileW(hFind, &fd));

    FindClose(hFind);

    if (progress.cancel.load(std::memory_order_relaxed)) return nullptr;
    return node;
}

bool RemoveRec(ScanNode& cur, const std::wstring& target,
    uint64_t& outBytes, uint64_t& outFiles, uint64_t& outDirs) {
    for (auto it = cur.children.begin(); it != cur.children.end(); ++it) {
        if (SamePath((*it)->path, target)) {
            outBytes = (*it)->size;
            outFiles = (*it)->fileCount;
            outDirs = (*it)->dirCount + ((*it)->isDir ? 1 : 0);
            cur.children.erase(it);
            cur.size = (cur.size >= outBytes) ? cur.size - outBytes : 0;
            cur.fileCount = (cur.fileCount >= outFiles) ? cur.fileCount - outFiles : 0;
            cur.dirCount = (cur.dirCount >= outDirs) ? cur.dirCount - outDirs : 0;
            return true;
        }
        if (RemoveRec(**it, target, outBytes, outFiles, outDirs)) {
            cur.size = (cur.size >= outBytes) ? cur.size - outBytes : 0;
            cur.fileCount = (cur.fileCount >= outFiles) ? cur.fileCount - outFiles : 0;
            cur.dirCount = (cur.dirCount >= outDirs) ? cur.dirCount - outDirs : 0;
            return true;
        }
    }
    return false;
}

} // namespace

std::wstring JoinPath(const std::wstring& dir, const std::wstring& name) {
    if (dir.empty()) return name;
    if (dir.back() == L'\\' || dir.back() == L'/') return dir + name;
    return dir + L"\\" + name;
}

bool SamePath(const std::wstring& a, const std::wstring& b) {
    return _wcsicmp(a.c_str(), b.c_str()) == 0;
}

bool PathIsUnder(const std::wstring& path, const std::wstring& parent) {
    if (path.size() <= parent.size()) return false;
    if (_wcsnicmp(path.c_str(), parent.c_str(), parent.size()) != 0) return false;
    const wchar_t next = path[parent.size()];
    return next == L'\\' || next == L'/';
}

std::unique_ptr<ScanNode> ScanDirectory(
    const std::wstring& rootPath,
    ScanProgress& progress,
    const std::function<void()>& onProgress) {
    if (rootPath.empty()) return nullptr;
    std::wstring path = rootPath;
    if (path.size() > 3 && (path.back() == L'\\' || path.back() == L'/')) {
        path.pop_back();
    }
    auto result = ScanDirectoryImpl(path, progress);
    if (result && onProgress) onProgress();
    return result;
}

void SortTreeBySize(ScanNode& node) {
    std::sort(node.children.begin(), node.children.end(),
        [](const std::unique_ptr<ScanNode>& a, const std::unique_ptr<ScanNode>& b) {
            if (a->size != b->size) return a->size > b->size;
            return _wcsicmp(a->name.c_str(), b->name.c_str()) < 0;
        });
    for (auto& child : node.children) {
        SortTreeBySize(*child);
    }
}

ScanNode* FindNode(ScanNode& root, const std::wstring& path) {
    if (SamePath(root.path, path)) return &root;
    for (auto& child : root.children) {
        if (ScanNode* found = FindNode(*child, path)) return found;
    }
    return nullptr;
}

const ScanNode* FindNode(const ScanNode& root, const std::wstring& path) {
    if (SamePath(root.path, path)) return &root;
    for (const auto& child : root.children) {
        if (const ScanNode* found = FindNode(*child, path)) return found;
    }
    return nullptr;
}

bool RemoveNodeFromTree(ScanNode& root, const std::wstring& path) {
    if (SamePath(root.path, path)) return false; // never remove the root
    uint64_t b = 0, f = 0, d = 0;
    return RemoveRec(root, path, b, f, d);
}

bool MoveToRecycleBin(const std::wstring& path, std::wstring& error) {
    if (path.empty()) {
        error = L"Nothing to delete.";
        return false;
    }
    // pFrom must be a double-null-terminated list.
    std::wstring from = path;
    from.push_back(L'\0');
    from.push_back(L'\0');

    SHFILEOPSTRUCTW op{};
    op.hwnd = nullptr;
    op.wFunc = FO_DELETE;
    op.pFrom = from.c_str();
    op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT;
    const int rc = SHFileOperationW(&op);
    if (rc != 0 || op.fAnyOperationsAborted) {
        error = L"Windows could not move this item to the Recycle Bin. It may be in use or protected.";
        return false;
    }
    return true;
}

void CollectLargeFiles(const ScanNode& root, uint64_t minBytes, size_t maxCount, std::vector<ScannedFile>& out) {
    out.clear();
    struct Walker {
        static void Walk(const ScanNode& node, uint64_t minB, std::vector<ScannedFile>& list) {
            for (const auto& child : node.children) {
                if (child->isDir) {
                    Walk(*child, minB, list);
                } else if (child->size >= minB) {
                    list.push_back({child->path, child->name, child->size, 0});
                }
            }
        }
    };
    std::vector<ScannedFile> files;
    Walker::Walk(root, minBytes, files);
    std::sort(files.begin(), files.end(), [](const ScannedFile& a, const ScannedFile& b) {
        if (a.size != b.size) return a.size > b.size;
        return _wcsicmp(a.path.c_str(), b.path.c_str()) < 0;
    });
    if (files.size() > maxCount) files.resize(maxCount);
    for (auto& f : files) {
        WIN32_FILE_ATTRIBUTE_DATA fad{};
        if (GetFileAttributesExW(f.path.c_str(), GetFileExInfoStandard, &fad)) {
            f.modifiedTime = (static_cast<uint64_t>(fad.ftLastWriteTime.dwHighDateTime) << 32) |
                static_cast<uint64_t>(fad.ftLastWriteTime.dwLowDateTime);
        }
    }
    out = std::move(files);
}

namespace {
uint64_t QuickHashFile(const std::wstring& path, uint64_t fileSize, const std::atomic<bool>& cancel) {
    HANDLE hf = CreateFileW(path.c_str(), GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (hf == INVALID_HANDLE_VALUE) return 0;
    uint64_t hash = 1469598103934665603ULL;
    auto mix = [&hash](const BYTE* data, DWORD len) {
        for (DWORD i = 0; i < len; ++i) {
            hash ^= data[i];
            hash *= 1099511628211ULL;
        }
    };
    std::vector<BYTE> buf(65536);
    auto readChunk = [&](uint64_t offset) -> bool {
        LARGE_INTEGER li{};
        li.QuadPart = static_cast<LONGLONG>(offset);
        if (!SetFilePointerEx(hf, li, nullptr, FILE_BEGIN)) return false;
        DWORD got = 0;
        if (!ReadFile(hf, buf.data(), static_cast<DWORD>(buf.size()), &got, nullptr) || got == 0) return false;
        mix(buf.data(), got);
        return true;
    };
    const bool cancelled = cancel.load();
    if (!cancelled) readChunk(0);
    if (!cancelled && fileSize > 131072ULL) readChunk(fileSize - 65536ULL);
    CloseHandle(hf);
    hash ^= fileSize + 0x9e3779b97f4a7c15ULL + (hash << 6) + (hash >> 2);
    return hash;
}

uint64_t FolderSizeLimited(const std::wstring& dir, int depth, size_t& budget) {
    if (depth > 5 || budget == 0) return 0;
    uint64_t total = 0;
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW(JoinPath(dir, L"*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        if (budget == 0) break;
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
        --budget;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            total += FolderSizeLimited(JoinPath(dir, fd.cFileName), depth + 1, budget);
        } else {
            total += FileSizeOf(fd);
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return total;
}
} // namespace

std::vector<DuplicateGroup> FindDuplicateFilesInList(const std::vector<ScannedFile>& files, ScanProgress& progress) {
    std::map<uint64_t, std::vector<const ScannedFile*>> bySize;
    for (const auto& f : files) {
        if (f.size == 0) continue;
        bySize[f.size].push_back(&f);
    }
    std::map<std::pair<uint64_t, uint64_t>, std::vector<std::wstring>> byHash;
    for (const auto& kv : bySize) {
        if (kv.second.size() < 2) continue;
        for (const auto* f : kv.second) {
            if (progress.cancel.load(std::memory_order_relaxed)) return {};
            const uint64_t h = QuickHashFile(f->path, f->size, progress.cancel);
            if (h == 0) continue;
            byHash[{f->size, h}].push_back(f->path);
        }
    }
    std::vector<DuplicateGroup> groups;
    for (auto& kv : byHash) {
        if (kv.second.size() < 2) continue;
        DuplicateGroup g;
        g.size = kv.first.first;
        g.paths = std::move(kv.second);
        groups.push_back(std::move(g));
    }
    std::sort(groups.begin(), groups.end(), [](const DuplicateGroup& a, const DuplicateGroup& b) {
        const uint64_t wa = a.size * (a.paths.size() > 0 ? a.paths.size() - 1 : 1);
        const uint64_t wb = b.size * (b.paths.size() > 0 ? b.paths.size() - 1 : 1);
        return wa > wb;
    });
    return groups;
}

std::vector<DuplicateGroup> FindDuplicateFiles(const ScanNode& root, ScanProgress& progress) {
    std::vector<ScannedFile> files;
    CollectLargeFiles(root, 1, 250000, files);
    return FindDuplicateFilesInList(files, progress);
}

std::vector<TempLeftover> ScanTempLeftovers(int olderThanDays, size_t maxItems) {
    std::vector<TempLeftover> items;
    wchar_t tempBuf[MAX_PATH + 2]{};
    const DWORD len = GetTempPathW(MAX_PATH, tempBuf);
    if (len == 0 || len > MAX_PATH) return items;
    std::wstring tempDir(tempBuf);
    if (tempDir.size() > 3 && (tempDir.back() == L'\\' || tempDir.back() == L'/')) tempDir.pop_back();

    const uint64_t ageTicks = static_cast<uint64_t>(std::max(1, olderThanDays)) * 86400ULL * 10000000ULL;
    FILETIME nowFt{};
    GetSystemTimeAsFileTime(&nowFt);
    const uint64_t now = (static_cast<uint64_t>(nowFt.dwHighDateTime) << 32) | nowFt.dwLowDateTime;
    size_t budget = 4000;

    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW(JoinPath(tempDir, L"*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return items;
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
        const uint64_t modified = (static_cast<uint64_t>(fd.ftLastWriteTime.dwHighDateTime) << 32) |
            static_cast<uint64_t>(fd.ftLastWriteTime.dwLowDateTime);
        if (modified == 0 || now <= modified || (now - modified) < ageTicks) continue;
        TempLeftover item;
        item.name = fd.cFileName;
        item.path = JoinPath(tempDir, fd.cFileName);
        item.isDir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        item.size = item.isDir ? FolderSizeLimited(item.path, 0, budget) : FileSizeOf(fd);
        items.push_back(std::move(item));
    } while (FindNextFileW(h, &fd) && items.size() < 4000);
    FindClose(h);

    std::sort(items.begin(), items.end(), [](const TempLeftover& a, const TempLeftover& b) {
        if (a.size != b.size) return a.size > b.size;
        return _wcsicmp(a.name.c_str(), b.name.c_str()) < 0;
    });
    if (items.size() > maxItems) items.resize(maxItems);
    return items;
}

uint64_t DeleteTempLeftovers(const std::vector<TempLeftover>& items, uint32_t& removedOut) {
    removedOut = 0;
    uint64_t freed = 0;
    for (const auto& item : items) {
        std::wstring err;
        if (MoveToRecycleBin(item.path, err)) {
            ++removedOut;
            freed += item.size;
        }
    }
    return freed;
}

bool RevealInExplorer(const std::wstring& path) {
    if (path.empty()) return false;
    // Drive roots (C:\) open directly.
    if (path.size() <= 3) {
        const HINSTANCE r = ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return reinterpret_cast<INT_PTR>(r) > 32;
    }
    const std::wstring args = L"/select,\"" + path + L"\"";
    const HINSTANCE r = ShellExecuteW(nullptr, L"open", L"explorer.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
    return reinterpret_cast<INT_PTR>(r) > 32;
}

} // namespace byteon
