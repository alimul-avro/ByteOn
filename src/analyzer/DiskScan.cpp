#include "DiskScan.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <cwchar>
#include <iterator>
#include <string.h>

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
