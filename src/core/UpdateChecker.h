#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>

namespace byteon {

struct ReleaseUpdateInfo {
    bool success = false;
    bool available = false;
    std::string latestTag;
    std::wstring releaseUrl;
    std::wstring assetUrl;
    std::wstring assetName;
    uint64_t assetSize = 0;
    std::wstring error;
};

class UpdateChecker {
public:
    static bool IsNewerVersion(const std::string& latestTag, const std::string& currentVer);

    static ReleaseUpdateInfo CheckLatestGitHubRelease(
        const std::string& owner,
        const std::string& repo,
        const std::string& currentVersion,
        bool includePrerelease = false);

    static std::filesystem::path UpdateDownloadDir();
    static std::wstring InstallerFileName(const std::string& tag, const std::wstring& assetName);
    static bool IsInstallerReady(const std::wstring& path, uint64_t expectedSize = 0);

    static bool DownloadAssetToFile(
        const std::wstring& url,
        const std::wstring& localPath,
        const std::atomic<bool>& cancelFlag,
        const std::function<void(uint64_t downloaded, uint64_t total)>& onProgress,
        std::wstring& errOut);
};

} // namespace byteon
