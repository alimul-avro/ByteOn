#include "UpdateChecker.h"
#include "Json.h"
#include "WinUtils.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <vector>

namespace byteon {

namespace {

std::array<int, 3> ParseSemVer(const std::string& raw) {
    std::string s = raw;
    if (!s.empty() && (s[0] == 'v' || s[0] == 'V')) s.erase(s.begin());
    std::array<int, 3> parts{0, 0, 0};
    size_t idx = 0;
    int cur = 0;
    bool hasDigit = false;
    for (char c : s) {
        if (c >= '0' && c <= '9') {
            cur = cur * 10 + (c - '0');
            hasDigit = true;
        } else if (c == '.' && idx < 2) {
            parts[idx++] = hasDigit ? cur : 0;
            cur = 0;
            hasDigit = false;
        } else {
            break;
        }
    }
    if (idx < 3 && hasDigit) parts[idx] = cur;
    return parts;
}

std::wstring SanitizeFileName(const std::wstring& raw) {
    std::wstring name = raw;
    const size_t slash = name.find_last_of(L"/\\");
    if (slash != std::wstring::npos) name = name.substr(slash + 1);
    std::wstring out;
    for (wchar_t c : name) {
        const bool ok = (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') ||
            (c >= L'0' && c <= L'9') || c == L'.' || c == L'-' || c == L'_';
        out.push_back(ok ? c : L'_');
    }
    return out;
}

bool WinHttpGetString(const std::wstring& host, const std::wstring& path, std::string& bodyOut, std::wstring& errOut) {
    HINTERNET hSession = WinHttpOpen(L"ByteOn-Updater/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) {
        errOut = L"WinHttpOpen failed.";
        return false;
    }

    WinHttpSetTimeouts(hSession, 5000, 6000, 6000, 10000);
    HINTERNET hConnect = WinHttpConnect(hSession, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        errOut = L"Unable to connect to GitHub.";
        return false;
    }

    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", path.c_str(),
        nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        errOut = L"WinHttpOpenRequest failed.";
        return false;
    }

    const wchar_t* headers = L"Accept: application/vnd.github+json\r\n";
    BOOL ok = WinHttpSendRequest(hRequest, headers, static_cast<DWORD>(-1),
        WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
    if (ok) ok = WinHttpReceiveResponse(hRequest, nullptr);

    DWORD statusCode = 0;
    DWORD statusLen = sizeof(statusCode);
    if (ok) {
        WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusLen, WINHTTP_NO_HEADER_INDEX);
    }

    if (!ok || statusCode < 200 || statusCode >= 300) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        errOut = L"GitHub API returned HTTP " + std::to_wstring(statusCode);
        return false;
    }

    bodyOut.clear();
    DWORD avail = 0;
    while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
        std::vector<char> buf(avail);
        DWORD readBytes = 0;
        if (WinHttpReadData(hRequest, buf.data(), avail, &readBytes) && readBytes > 0) {
            bodyOut.append(buf.data(), readBytes);
        } else {
            break;
        }
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return !bodyOut.empty();
}

void FillReleaseInfo(const JsonValue& rel, ReleaseUpdateInfo& info, const std::string& currentVersion) {
    info.latestTag = rel.Get("tag_name").AsString();
    info.releaseUrl = Utf8ToWide(rel.Get("html_url").AsString());
    info.available = UpdateChecker::IsNewerVersion(info.latestTag, currentVersion);
    info.assetUrl.clear();
    info.assetName.clear();
    info.assetSize = 0;
    if (rel.Has("assets") && rel.Get("assets").IsArray()) {
        for (const auto& asset : rel.Get("assets").AsArray()) {
            const std::string name = asset.Get("name").AsString();
            const std::string url = asset.Get("browser_download_url").AsString();
            if (name.find("setup.exe") != std::string::npos ||
                (info.assetUrl.empty() && name.size() > 4 && name.substr(name.size() - 4) == ".exe")) {
                info.assetName = Utf8ToWide(name);
                info.assetUrl = Utf8ToWide(url);
                const auto& sizeVal = asset.Get("size");
                info.assetSize = sizeVal.IsNumber() ? sizeVal.AsUInt64(0) : 0;
            }
        }
    }
}

} // namespace

std::filesystem::path UpdateChecker::UpdateDownloadDir() {
    return GetAppDataDir() / L"updates";
}

std::wstring UpdateChecker::InstallerFileName(const std::string& tag, const std::wstring& assetName) {
    std::wstring name = SanitizeFileName(assetName);
    if (name.empty() || name == L"." || name == L"..") {
        std::wstring cleanTag = SanitizeFileName(Utf8ToWide(tag));
        name = L"ByteOn-" + (cleanTag.empty() ? std::wstring(L"update") : cleanTag) + L"-setup.exe";
    } else if (name.size() < 4 || _wcsicmp(name.c_str() + name.size() - 4, L".exe") != 0) {
        name += L".exe";
    }
    return name;
}

bool UpdateChecker::IsInstallerReady(const std::wstring& path, uint64_t expectedSize) {
    if (path.empty()) return false;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) return false;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec || size == 0) return false;
    if (expectedSize > 0 && size != expectedSize) return false;
    return true;
}

bool UpdateChecker::IsNewerVersion(const std::string& latestTag, const std::string& currentVer) {
    auto l = ParseSemVer(latestTag);
    auto c = ParseSemVer(currentVer);
    for (size_t i = 0; i < 3; ++i) {
        if (l[i] > c[i]) return true;
        if (l[i] < c[i]) return false;
    }
    return false;
}

ReleaseUpdateInfo UpdateChecker::CheckLatestGitHubRelease(
    const std::string& owner,
    const std::string& repo,
    const std::string& currentVersion,
    bool includePrerelease) {
    ReleaseUpdateInfo info;
    if (includePrerelease) {
        std::string jsonBody;
        const std::wstring listPath = Utf8ToWide("/repos/" + owner + "/" + repo + "/releases?per_page=10");
        if (!WinHttpGetString(L"api.github.com", listPath, jsonBody, info.error)) {
            return info;
        }
        auto parsedList = JsonValue::Parse(jsonBody);
        if (!parsedList || !parsedList->IsArray()) {
            info.error = L"Invalid JSON from GitHub Releases API.";
            return info;
        }
        for (const auto& rel : parsedList->AsArray()) {
            if (!rel.IsObject() || rel.Get("draft").AsBool(false)) continue;
            FillReleaseInfo(rel, info, currentVersion);
            info.success = true;
            return info;
        }
        info.error = L"No GitHub release found.";
        return info;
    }

    std::wstring path = Utf8ToWide("/repos/" + owner + "/" + repo + "/releases/latest");
    std::string jsonBody;
    if (!WinHttpGetString(L"api.github.com", path, jsonBody, info.error)) {
        return info;
    }

    auto parsed = JsonValue::Parse(jsonBody);
    if (!parsed || !parsed->IsObject()) {
        info.error = L"Invalid JSON from GitHub Releases API.";
        return info;
    }

    info.success = true;
    FillReleaseInfo(*parsed, info, currentVersion);
    return info;
}

bool UpdateChecker::DownloadAssetToFile(
    const std::wstring& url,
    const std::wstring& localPath,
    const std::atomic<bool>& cancelFlag,
    const std::function<void(uint64_t downloaded, uint64_t total)>& onProgress,
    std::wstring& errOut) {
    if (cancelFlag.load()) {
        errOut = L"Update download cancelled.";
        return false;
    }
    if (url.empty() || localPath.empty()) {
        errOut = L"No update installer is available for download.";
        return false;
    }

    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t hostBuf[256]{};
    wchar_t pathBuf[2048]{};
    uc.lpszHostName = hostBuf;
    uc.dwHostNameLength = static_cast<DWORD>(std::size(hostBuf));
    uc.lpszUrlPath = pathBuf;
    uc.dwUrlPathLength = static_cast<DWORD>(std::size(pathBuf));
    if (!WinHttpCrackUrl(url.c_str(), static_cast<DWORD>(url.size()), 0, &uc)) {
        errOut = L"Invalid download URL.";
        return false;
    }

    HINTERNET hSession = WinHttpOpen(L"ByteOn-Updater/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) {
        errOut = L"WinHttpOpen failed.";
        return false;
    }
    WinHttpSetTimeouts(hSession, 5000, 10000, 10000, 60000);

    HINTERNET hConnect = WinHttpConnect(hSession, hostBuf, uc.nPort, 0);
    DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hRequest = hConnect
        ? WinHttpOpenRequest(hConnect, L"GET", pathBuf, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags)
        : nullptr;

    if (!hRequest) {
        if (hConnect) WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        errOut = L"Unable to start download request.";
        return false;
    }

    DWORD redir = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hRequest, WINHTTP_OPTION_REDIRECT_POLICY, &redir, sizeof(redir));

    BOOL ok = WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
    if (ok) ok = WinHttpReceiveResponse(hRequest, nullptr);
    DWORD statusCode = 0;
    DWORD statusLen = sizeof(statusCode);
    if (ok) {
        WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusLen, WINHTTP_NO_HEADER_INDEX);
    }
    if (!ok || statusCode < 200 || statusCode >= 300) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        errOut = L"Download failed with HTTP " + std::to_wstring(statusCode);
        return false;
    }

    uint64_t contentLength = 0;
    {
        DWORD len = 0;
        DWORD lenSize = sizeof(len);
        if (WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
                WINHTTP_HEADER_NAME_BY_INDEX, &len, &lenSize, WINHTTP_NO_HEADER_INDEX) && len > 0) {
            contentLength = len;
        }
    }

    std::error_code ec;
    const std::filesystem::path outPath(localPath);
    std::filesystem::create_directories(outPath.parent_path(), ec);
    std::filesystem::path partPath = outPath;
    partPath += L".part";

    HANDLE hf = CreateFileW(partPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hf == INVALID_HANDLE_VALUE) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        errOut = L"Cannot create the update file.";
        return false;
    }

    if (onProgress) onProgress(0, contentLength);

    uint64_t downloaded = 0;
    bool complete = true;
    while (true) {
        if (cancelFlag.load()) {
            complete = false;
            errOut = L"Update download cancelled.";
            break;
        }
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(hRequest, &avail)) {
            complete = false;
            errOut = L"Network error during update download.";
            break;
        }
        if (avail == 0) break;

        std::vector<BYTE> buf(std::min<DWORD>(avail, 65536));
        DWORD readBytes = 0;
        if (!WinHttpReadData(hRequest, buf.data(), static_cast<DWORD>(buf.size()), &readBytes)) {
            complete = false;
            errOut = L"Network error during update download.";
            break;
        }
        if (readBytes == 0) break;

        DWORD written = 0;
        if (!WriteFile(hf, buf.data(), readBytes, &written, nullptr) || written != readBytes) {
            complete = false;
            errOut = L"Cannot write the update file.";
            break;
        }
        downloaded += readBytes;
        if (onProgress) onProgress(downloaded, contentLength);
    }

    FlushFileBuffers(hf);
    CloseHandle(hf);
    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    if (complete && downloaded == 0) {
        complete = false;
        errOut = L"The update download is empty.";
    }
    if (complete && contentLength > 0 && downloaded != contentLength) {
        complete = false;
        errOut = L"The update download is incomplete.";
    }
    if (complete) {
        if (!MoveFileExW(partPath.c_str(), outPath.c_str(), MOVEFILE_REPLACE_EXISTING)) {
            complete = false;
            errOut = L"Cannot save the update installer.";
        }
    }
    if (!complete) {
        std::error_code rmEc;
        std::filesystem::remove(partPath, rmEc);
    }
    return complete;
}

} // namespace byteon
