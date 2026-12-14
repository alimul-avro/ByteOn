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

} // namespace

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
    const std::string& currentVersion) {
    ReleaseUpdateInfo info;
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
    info.latestTag = parsed->Get("tag_name").AsString();
    info.releaseUrl = Utf8ToWide(parsed->Get("html_url").AsString());
    info.available = IsNewerVersion(info.latestTag, currentVersion);

    if (parsed->Has("assets") && parsed->Get("assets").IsArray()) {
        for (const auto& asset : parsed->Get("assets").AsArray()) {
            const std::string name = asset.Get("name").AsString();
            const std::string url = asset.Get("browser_download_url").AsString();
            if (name.find("setup.exe") != std::string::npos ||
                (info.assetUrl.empty() && name.size() > 4 && name.substr(name.size() - 4) == ".exe")) {
                info.assetName = Utf8ToWide(name);
                info.assetUrl = Utf8ToWide(url);
            }
        }
    }
    return info;
}

bool UpdateChecker::DownloadAssetToTemp(
    const std::wstring& url,
    const std::wstring& fileName,
    std::wstring& localPathOut,
    std::wstring& errOut) {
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

    std::error_code ec;
    auto dir = std::filesystem::temp_directory_path() / L"ByteOnUpdate";
    std::filesystem::create_directories(dir, ec);
    auto outPath = dir / fileName;
    HANDLE hf = CreateFileW(outPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hf == INVALID_HANDLE_VALUE) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        errOut = L"Cannot create temporary installer file.";
        return false;
    }

    DWORD avail = 0;
    while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
        std::vector<BYTE> buf(avail);
        DWORD readBytes = 0;
        if (WinHttpReadData(hRequest, buf.data(), avail, &readBytes) && readBytes > 0) {
            DWORD written = 0;
            WriteFile(hf, buf.data(), readBytes, &written, nullptr);
        } else {
            break;
        }
    }

    CloseHandle(hf);
    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    localPathOut = outPath.wstring();
    return true;
}

} // namespace byteon
