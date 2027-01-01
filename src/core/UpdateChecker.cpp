#include "UpdateChecker.h"
#include "Json.h"
#include "WinUtils.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include <winhttp.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <utility>
#include <vector>

namespace byteon {

namespace {

// scripts/update-test.ps1 replaces these two in its test builds.
constexpr char kReleasesApi[] = "https://api.github.com/repos/alimul-avro/ByteOn/releases";
constexpr char kPublicKey[] = "Ugtt1oFlJWZ/U8vLyrVUET4dC5CyaEzMbMRYBycFP1GQEi5tjryYgiPuvRxP8KVL6wFOi/n+rUmdGkyc5E05dg==";

// Hashes with SHA-256 whatever `next` gives, until it gives nothing.
bool Sha256(const std::function<bool(std::vector<UCHAR>&)>& next, std::array<UCHAR, 32>& out) {
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    bool ok = BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0)) &&
        BCRYPT_SUCCESS(BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0));
    std::vector<UCHAR> part;
    while (ok && next(part) && !part.empty()) {
        ok = BCRYPT_SUCCESS(BCryptHashData(hash, part.data(), static_cast<ULONG>(part.size()), 0));
    }
    ok = ok && BCRYPT_SUCCESS(BCryptFinishHash(hash, out.data(), static_cast<ULONG>(out.size()), 0));
    if (hash) BCryptDestroyHash(hash);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}

std::vector<UCHAR> FromBase64(std::string text) {
    while (!text.empty() && (text.back() == '\n' || text.back() == ' ')) text.pop_back();
    std::vector<UCHAR> out;
    int bits = 0, count = 0;
    for (char c : text) {
        if (c == '=') break;
        const int v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26
            : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
        if (v < 0) return {};
        bits = ((bits << 6) | v) & 0xFFFFFF;
        count += 6;
        if (count >= 8) {
            count -= 8;
            out.push_back(static_cast<UCHAR>((bits >> count) & 0xFF));
        }
    }
    return out;
}

// An ECDSA P-256 signature over the SHA-256 of `text`.
bool VerifySignature(const std::string& text, const std::vector<UCHAR>& signature, const std::vector<UCHAR>& key) {
    if (signature.size() != 64 || key.size() != 64) return false;
    std::array<UCHAR, 32> digest{};
    bool first = true;
    if (!Sha256([&](std::vector<UCHAR>& part) {
            part.assign(text.begin(), text.end());
            return std::exchange(first, false);
        }, digest)) return false;
    std::vector<UCHAR> blob(sizeof(BCRYPT_ECCKEY_BLOB));
    auto* head = reinterpret_cast<BCRYPT_ECCKEY_BLOB*>(blob.data());
    head->dwMagic = BCRYPT_ECDSA_PUBLIC_P256_MAGIC;
    head->cbKey = 32;
    blob.insert(blob.end(), key.begin(), key.end());
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_KEY_HANDLE handle = nullptr;
    const bool ok = BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&alg, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0)) &&
        BCRYPT_SUCCESS(BCryptImportKeyPair(alg, nullptr, BCRYPT_ECCPUBLIC_BLOB, &handle, blob.data(), static_cast<ULONG>(blob.size()), 0)) &&
        BCRYPT_SUCCESS(BCryptVerifySignature(handle, nullptr, digest.data(), static_cast<ULONG>(digest.size()),
            const_cast<PUCHAR>(signature.data()), static_cast<ULONG>(signature.size()), 0));
    if (handle) BCryptDestroyKey(handle);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}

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

void FillReleaseInfo(const JsonValue& rel, ReleaseUpdateInfo& info, const std::string& currentVersion) {
    info.latestTag = rel.Get("tag_name").AsString();
    info.releaseUrl = Utf8ToWide(rel.Get("html_url").AsString());
    info.available = UpdateChecker::IsNewerVersion(info.latestTag, currentVersion);
    info.notes = rel.Get("body").AsString("");
    info.sumsUrl.clear();
    info.assetUrl.clear();
    info.assetName.clear();
    info.assetSize = 0;
    if (rel.Has("assets") && rel.Get("assets").IsArray()) {
        for (const auto& asset : rel.Get("assets").AsArray()) {
            const std::string name = asset.Get("name").AsString();
            const std::string url = asset.Get("browser_download_url").AsString();
            if (name == "SHA256SUMS.txt") info.sumsUrl = Utf8ToWide(url);
            if (info.available && Utf8ToWide(name) == UpdateChecker::SetupName(info.latestTag)) {
                info.assetName = Utf8ToWide(name);
                info.assetUrl = Utf8ToWide(url);
                const auto& sizeVal = asset.Get("size");
                info.assetSize = sizeVal.IsNumber() ? sizeVal.AsUInt64(0) : 0;
            }
        }
    }
}

} // namespace

std::filesystem::path UpdateState::File() {
    return UpdateChecker::UpdateDownloadDir() / L"state.json";
}

void UpdateState::Load(bool automaticBefore) {
    automatic = automaticBefore;
    const auto text = ReadTextFileUtf8(File());
    const auto v = text ? JsonValue::Parse(*text) : std::nullopt;
    if (!v || !v->IsObject()) return;
    internet = v->Get("internet").AsInt(-1);
    automatic = v->Get("automatic").AsBool(automaticBefore);
    checked = static_cast<int64_t>(v->Get("checked").AsDouble(0.0));
    ready = v->Get("ready").AsString("");
    tried = v->Get("tried").AsString("");
    notes = v->Get("notes").AsString("");
}

void UpdateState::Save() const {
    JsonValue v = JsonValue::MakeObject();
    v.Set("internet", internet);
    v.Set("automatic", automatic);
    v.Set("checked", static_cast<double>(checked));
    v.Set("ready", ready);
    v.Set("tried", tried);
    v.Set("notes", notes);
    std::error_code ec;
    std::filesystem::create_directories(UpdateChecker::UpdateDownloadDir(), ec);
    WriteTextFileUtf8Atomic(File(), v.Dump(2));
}

std::wstring UpdateChecker::SetupName(const std::string& version) {
    const std::string plain = !version.empty() && version[0] == 'v' ? version.substr(1) : version;
    return L"ByteOn-" + SanitizeFileName(Utf8ToWide(plain)) + L"-win64-setup.exe";
}

std::string UpdateChecker::FileHash(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::array<UCHAR, 32> digest{};
    if (!file.is_open() || !Sha256([&](std::vector<UCHAR>& part) {
            part.resize(1 << 16);
            file.read(reinterpret_cast<char*>(part.data()), static_cast<std::streamsize>(part.size()));
            part.resize(static_cast<size_t>(file.gcount()));
            return true;
        }, digest)) return {};
    std::string out;
    for (const UCHAR b : digest) {
        out += "0123456789abcdef"[b >> 4];
        out += "0123456789abcdef"[b & 15];
    }
    return out;
}

std::string UpdateChecker::SignedHash(const std::string& sums, const std::wstring& fileName, const char* publicKey) {
    std::string text;
    for (const char c : sums) if (c != '\r') text += c;
    const std::string mark = "\nsignature ";
    const size_t at = text.rfind(mark);
    if (at == std::string::npos) return {};
    const std::string list = text.substr(0, at + 1);
    if (!VerifySignature(list, FromBase64(text.substr(at + mark.size())), FromBase64(publicKey ? publicKey : kPublicKey))) return {};
    const std::string ending = "  " + WideToUtf8(fileName);
    for (size_t start = 0; start < list.size();) {
        const size_t end = list.find('\n', start);
        const std::string line = list.substr(start, end - start);
        if (line.size() == 64 + ending.size() && line.substr(64) == ending) return line.substr(0, 64);
        start = end + 1;
    }
    return {};
}

bool UpdateChecker::ReadUrl(const std::wstring& url, std::string& bodyOut, std::wstring& errOut) {
    bodyOut.clear();
    errOut = L"The update can't be downloaded now.";
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256]{};
    wchar_t path[4096]{};
    uc.lpszHostName = host;
    uc.dwHostNameLength = static_cast<DWORD>(std::size(host));
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = static_cast<DWORD>(std::size(path));
    if (!WinHttpCrackUrl(url.c_str(), static_cast<DWORD>(url.size()), 0, &uc)) return false;
    HINTERNET session = WinHttpOpen(L"ByteOn-Updater", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (session) WinHttpSetTimeouts(session, 5000, 10000, 10000, 30000);
    HINTERNET connection = session ? WinHttpConnect(session, host, uc.nPort, 0) : nullptr;
    HINTERNET request = connection ? WinHttpOpenRequest(connection, L"GET", path, nullptr, WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES, uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0) : nullptr;
    bool ok = request && WinHttpSendRequest(request, L"Accept: application/json, */*\r\n", static_cast<DWORD>(-1),
        WINHTTP_NO_REQUEST_DATA, 0, 0, 0) && WinHttpReceiveResponse(request, nullptr);
    DWORD status = 0;
    DWORD size = sizeof(status);
    if (ok) {
        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
        ok = status == 200;
        if (!ok) errOut = L"GitHub answered with HTTP " + std::to_wstring(status) + L".";
    }
    while (ok) {
        char part[8192];
        DWORD got = 0;
        ok = WinHttpReadData(request, part, sizeof(part), &got) && bodyOut.size() < 16 * 1024 * 1024;
        if (got == 0) break;
        bodyOut.append(part, got);
    }
    if (request) WinHttpCloseHandle(request);
    if (connection) WinHttpCloseHandle(connection);
    if (session) WinHttpCloseHandle(session);
    return ok && !bodyOut.empty();
}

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
    const std::string& currentVersion,
    bool includePrerelease) {
    ReleaseUpdateInfo info;
    if (includePrerelease) {
        std::string jsonBody;
        if (!ReadUrl(Utf8ToWide(std::string(kReleasesApi) + "?per_page=10"), jsonBody, info.error)) {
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

    std::string jsonBody;
    if (!ReadUrl(Utf8ToWide(std::string(kReleasesApi) + "/latest"), jsonBody, info.error)) {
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
