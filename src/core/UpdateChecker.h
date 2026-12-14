#pragma once

#include <string>

namespace byteon {

struct ReleaseUpdateInfo {
    bool success = false;
    bool available = false;
    std::string latestTag;
    std::wstring releaseUrl;
    std::wstring assetUrl;
    std::wstring assetName;
    std::wstring error;
};

class UpdateChecker {
public:
    static bool IsNewerVersion(const std::string& latestTag, const std::string& currentVer);

    static ReleaseUpdateInfo CheckLatestGitHubRelease(
        const std::string& owner,
        const std::string& repo,
        const std::string& currentVersion);

    static bool DownloadAssetToTemp(
        const std::wstring& url,
        const std::wstring& fileName,
        std::wstring& localPathOut,
        std::wstring& errOut);
};

} // namespace byteon
