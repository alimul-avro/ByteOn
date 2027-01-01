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
    std::wstring sumsUrl;
    std::string notes;
    std::wstring error;
};

// What the updater remembers. Kept apart from config.json, so that an imported or restored
// configuration never turns internet access on.
struct UpdateState {
    int internet = -1; // -1 = not asked yet, 0 = off, 1 = on
    bool automatic = true;
    int64_t checked = 0; // Seconds since 1970
    std::string ready;   // A downloaded version that waits
    std::string tried;   // A version that was already installed by itself once
    std::string notes;

    static std::filesystem::path File();
    void Load(bool automaticBefore);
    void Save() const;
};

class UpdateChecker {
public:
    static bool IsNewerVersion(const std::string& latestTag, const std::string& currentVer);

    static ReleaseUpdateInfo CheckLatestGitHubRelease(
        const std::string& currentVersion,
        bool includePrerelease = false);

    static std::filesystem::path UpdateDownloadDir();
    static std::wstring SetupName(const std::string& version);
    static bool ReadUrl(const std::wstring& url, std::string& bodyOut, std::wstring& errOut);

    // The hash of `fileName` from a SHA256SUMS.txt whose last line is a valid signature, or ""
    // when the signature is not the project's own or the file is not in the list.
    static std::string SignedHash(const std::string& sums, const std::wstring& fileName, const char* publicKey = nullptr);
    static std::string FileHash(const std::filesystem::path& path);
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
