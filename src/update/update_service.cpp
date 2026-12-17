#include "update/update_service.hpp"

#include "core/logger.hpp"
#include "core/version.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#include <shellapi.h>
#endif

namespace hela::update {

namespace {

using nlohmann::json;

std::string trimVersion(std::string version) {
    if (!version.empty() && (version[0] == 'v' || version[0] == 'V')) {
        version.erase(version.begin());
    }
    const size_t cut = version.find_first_of("-+");
    if (cut != std::string::npos) {
        version.resize(cut);
    }
    return version;
}

std::vector<int> versionComponents(const std::string& version) {
    std::vector<int> parts;
    std::string token;
    for (const char c : version) {
        if (c == '.') {
            parts.push_back(token.empty() ? 0 : std::atoi(token.c_str()));
            token.clear();
        } else if (c >= '0' && c <= '9') {
            token += c;
        }
    }
    parts.push_back(token.empty() ? 0 : std::atoi(token.c_str()));
    return parts;
}

bool endsWith(const std::string& value, const std::string& suffix) {
    return value.size() >= suffix.size() &&
           value.compare(value.size() - suffix.size(), suffix.size(), suffix) == 0;
}

#ifdef _WIN32

std::wstring toWide(const std::string& input) {
    if (input.empty()) {
        return {};
    }
    const int size = MultiByteToWideChar(CP_UTF8, 0, input.data(),
                                         static_cast<int>(input.size()), nullptr, 0);
    if (size <= 0) {
        return {};
    }
    std::wstring result(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, input.data(), static_cast<int>(input.size()),
                        result.data(), size);
    return result;
}

std::string fromWide(const std::wstring& input) {
    if (input.empty()) {
        return {};
    }
    const int size = WideCharToMultiByte(CP_UTF8, 0, input.data(),
                                         static_cast<int>(input.size()), nullptr, 0,
                                         nullptr, nullptr);
    if (size <= 0) {
        return {};
    }
    std::string result(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, input.data(), static_cast<int>(input.size()),
                        result.data(), size, nullptr, nullptr);
    return result;
}

struct WinHttpGuard {
    HINTERNET session = nullptr;
    HINTERNET connection = nullptr;
    HINTERNET request = nullptr;
    ~WinHttpGuard() {
        if (request) WinHttpCloseHandle(request);
        if (connection) WinHttpCloseHandle(connection);
        if (session) WinHttpCloseHandle(session);
    }
};

bool openRequest(WinHttpGuard& guard, const std::wstring& url, std::wstring& target,
                 bool& secure, std::string& error) {
    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof(parts);
    parts.dwSchemeLength = static_cast<DWORD>(-1);
    parts.dwHostNameLength = static_cast<DWORD>(-1);
    parts.dwUrlPathLength = static_cast<DWORD>(-1);
    parts.dwExtraInfoLength = static_cast<DWORD>(-1);
    std::wstring host;
    std::wstring path;
    std::wstring extra;
    if (!WinHttpCrackUrl(url.c_str(), static_cast<DWORD>(url.size()), 0, &parts)) {
        error = "The update URL could not be parsed.";
        return false;
    }
    secure = parts.nScheme == INTERNET_SCHEME_HTTPS;
    host.assign(parts.lpszHostName, parts.dwHostNameLength);
    path.assign(parts.lpszUrlPath, parts.dwUrlPathLength);
    extra.assign(parts.lpszExtraInfo, parts.dwExtraInfoLength);
    target = path + extra;

    const std::wstring agent = toWide(std::string("Hela/") + appVersion());
    guard.session = WinHttpOpen(agent.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!guard.session) {
        error = "Could not initialize the Windows HTTP client.";
        return false;
    }
    WinHttpSetTimeouts(guard.session, 15000, 15000, 60000, 60000);
    guard.connection = WinHttpConnect(guard.session, host.c_str(), parts.nPort, 0);
    if (!guard.connection) {
        error = "Could not connect to the update server.";
        return false;
    }
    guard.request = WinHttpOpenRequest(guard.connection, L"GET", target.c_str(), nullptr,
                                       WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                       secure ? WINHTTP_FLAG_SECURE : 0);
    if (!guard.request) {
        error = "Could not create the update HTTP request.";
        return false;
    }
    return true;
}

bool httpGetText(const std::string& url, const std::string& headers, std::string& body,
                 std::string& error) {
    WinHttpGuard guard;
    std::wstring target;
    bool secure = false;
    if (!openRequest(guard, toWide(url), target, secure, error)) {
        return false;
    }
    const std::wstring wideHeaders = toWide(headers);
    const BOOL sent = WinHttpSendRequest(
        guard.request,
        wideHeaders.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : wideHeaders.c_str(),
        wideHeaders.empty() ? 0 : static_cast<DWORD>(wideHeaders.size()),
        WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
    if (!sent || !WinHttpReceiveResponse(guard.request, nullptr)) {
        error = "The update request failed (Windows error " + std::to_string(GetLastError()) + ").";
        return false;
    }
    DWORD status = 0;
    DWORD statusSize = sizeof(status);
    WinHttpQueryHeaders(guard.request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize,
                        WINHTTP_NO_HEADER_INDEX);
    if (status != 200) {
        error = "The update server returned HTTP " + std::to_string(status) + ".";
        return false;
    }
    char buffer[8192];
    DWORD bytesRead = 0;
    constexpr size_t kMaxBytes = 8 * 1024 * 1024;
    while (WinHttpReadData(guard.request, buffer, sizeof(buffer), &bytesRead) && bytesRead > 0) {
        if (body.size() + bytesRead > kMaxBytes) {
            error = "The update response exceeded the safety limit.";
            return false;
        }
        body.append(buffer, bytesRead);
    }
    return true;
}

bool httpDownload(const std::string& url, const std::filesystem::path& dest,
                  const std::function<void(float)>& onProgress, std::string& error) {
    WinHttpGuard guard;
    std::wstring target;
    bool secure = false;
    if (!openRequest(guard, toWide(url), target, secure, error)) {
        return false;
    }
    const BOOL sent = WinHttpSendRequest(guard.request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                                         WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
    if (!sent || !WinHttpReceiveResponse(guard.request, nullptr)) {
        error = "The download request failed (Windows error " + std::to_string(GetLastError()) + ").";
        return false;
    }
    DWORD status = 0;
    DWORD statusSize = sizeof(status);
    WinHttpQueryHeaders(guard.request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize,
                        WINHTTP_NO_HEADER_INDEX);
    if (status != 200) {
        error = "The download server returned HTTP " + std::to_string(status) + ".";
        return false;
    }
    uint64_t total = 0;
    DWORD contentLength = 0;
    DWORD lenSize = sizeof(contentLength);
    if (WinHttpQueryHeaders(guard.request,
                            WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &contentLength, &lenSize,
                            WINHTTP_NO_HEADER_INDEX)) {
        total = contentLength;
    }

    std::error_code ec;
    std::filesystem::create_directories(dest.parent_path(), ec);
    std::ofstream out(dest, std::ios::binary | std::ios::trunc);
    if (!out) {
        error = "Could not open the download destination for writing.";
        return false;
    }
    char buffer[65536];
    DWORD bytesRead = 0;
    uint64_t received = 0;
    constexpr uint64_t kMaxBytes = 512ull * 1024 * 1024;
    while (WinHttpReadData(guard.request, buffer, sizeof(buffer), &bytesRead) && bytesRead > 0) {
        received += bytesRead;
        if (received > kMaxBytes) {
            error = "The download exceeded the 512 MiB safety limit.";
            out.close();
            std::filesystem::remove(dest, ec);
            return false;
        }
        out.write(buffer, bytesRead);
        if (onProgress && total > 0) {
            onProgress(static_cast<float>(static_cast<double>(received) /
                                          static_cast<double>(total)));
        }
    }
    out.flush();
    out.close();
    if (!out) {
        error = "Writing the downloaded installer failed.";
        std::filesystem::remove(dest, ec);
        return false;
    }
    if (onProgress) {
        onProgress(1.0f);
    }
    return true;
}

std::string readInstallLocation(HKEY root) {
    const std::string subKey =
        "Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\" +
        std::string(installerAppId()) + "_is1";
    HKEY key = nullptr;
    if (RegOpenKeyExA(root, subKey.c_str(), 0, KEY_READ | KEY_WOW64_64KEY, &key) !=
        ERROR_SUCCESS) {
        return {};
    }
    char buffer[2048];
    DWORD size = sizeof(buffer);
    DWORD type = 0;
    std::string result;
    if (RegQueryValueExA(key, "InstallLocation", nullptr, &type,
                         reinterpret_cast<LPBYTE>(buffer), &size) == ERROR_SUCCESS &&
        (type == REG_SZ || type == REG_EXPAND_SZ) && size > 0) {
        result.assign(buffer, strnlen(buffer, size));
    }
    RegCloseKey(key);
    return result;
}

#endif // _WIN32

} // namespace

UpdateService::UpdateService() = default;

UpdateService::~UpdateService() {
    joinWorker();
}

void UpdateService::joinWorker() {
    if (m_worker.joinable()) {
        m_worker.join();
    }
}

void UpdateService::publish(const UpdateSnapshot& snapshot) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_snapshot = snapshot;
}

UpdateSnapshot UpdateService::snapshot() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_snapshot;
}

bool UpdateService::isNewerVersion(const std::string& candidate, const std::string& current) {
    const std::vector<int> lhs = versionComponents(trimVersion(candidate));
    const std::vector<int> rhs = versionComponents(trimVersion(current));
    const size_t n = std::max(lhs.size(), rhs.size());
    for (size_t i = 0; i < n; ++i) {
        const int a = i < lhs.size() ? lhs[i] : 0;
        const int b = i < rhs.size() ? rhs[i] : 0;
        if (a != b) {
            return a > b;
        }
    }
    return false;
}

std::string UpdateService::detectInstallDir() {
#ifdef _WIN32
    std::string dir = readInstallLocation(HKEY_CURRENT_USER);
    if (dir.empty()) {
        dir = readInstallLocation(HKEY_LOCAL_MACHINE);
    }
    while (!dir.empty() && (dir.back() == '\\' || dir.back() == '/')) {
        dir.pop_back();
    }
    return dir;
#else
    return {};
#endif
}

void UpdateService::checkForUpdate() {
    if (m_busy.exchange(true)) {
        return;
    }
    joinWorker();
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_snapshot = UpdateSnapshot{};
        m_snapshot.state = UpdateState::Checking;
        m_snapshot.message = "Consulting the release feed...";
    }
    m_worker = std::thread([this]() { runCheck(); });
}

void UpdateService::downloadUpdate() {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_snapshot.info.url.empty()) {
            return;
        }
    }
    if (m_busy.exchange(true)) {
        return;
    }
    joinWorker();
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_snapshot.state = UpdateState::Downloading;
        m_snapshot.progress = 0.0f;
        m_snapshot.message = "Downloading the installer...";
    }
    m_worker = std::thread([this]() { runDownload(); });
}

void UpdateService::runCheck() {
    UpdateSnapshot result;
#ifdef _WIN32
    const std::string url =
        "https://api.github.com/repos/" + std::string(updateFeedRepo()) + "/releases/latest";
    const std::string headers =
        "User-Agent: Hela/" + std::string(appVersion()) + "\r\n" +
        "Accept: application/vnd.github+json\r\n" +
        "X-GitHub-Api-Version: 2022-11-28\r\n";
    std::string body;
    std::string error;
    if (!httpGetText(url, headers, body, error)) {
        result.state = UpdateState::Error;
        result.message = error;
        logger()->warn("Update check failed: {}", error);
        publish(result);
        m_busy = false;
        return;
    }

    try {
        const json release = json::parse(body);
        UpdateInfo info;
        info.version = release.value("tag_name", std::string());
        std::string notes = release.value("body", std::string());
        if (notes.size() > 1600) {
            notes.resize(1600);
            notes += "\n...";
        }
        info.notes = notes;

        std::string setupUrl;
        std::string setupName;
        uint64_t setupSize = 0;
        std::string zipUrl;
        std::string zipName;
        uint64_t zipSize = 0;
        if (release.contains("assets") && release["assets"].is_array()) {
            for (const auto& asset : release["assets"]) {
                const std::string name = asset.value("name", std::string());
                const std::string assetUrl = asset.value("browser_download_url", std::string());
                const uint64_t size = asset.value("size", static_cast<uint64_t>(0));
                if (assetUrl.empty()) {
                    continue;
                }
                if (endsWith(name, "-setup.exe") && setupUrl.empty()) {
                    setupUrl = assetUrl;
                    setupName = name;
                    setupSize = size;
                } else if (endsWith(name, "-windows-x64.zip") && zipUrl.empty()) {
                    zipUrl = assetUrl;
                    zipName = name;
                    zipSize = size;
                }
            }
        }
        // Prefer the themed installer so updates can target the existing folder.
        if (!setupUrl.empty()) {
            info.url = setupUrl;
            info.assetName = setupName;
            info.sizeBytes = setupSize;
        } else if (!zipUrl.empty()) {
            info.url = zipUrl;
            info.assetName = zipName;
            info.sizeBytes = zipSize;
        }
        info.available = !info.url.empty() &&
                         isNewerVersion(info.version, appVersion());

        result.info = info;
        if (info.url.empty()) {
            result.state = UpdateState::Error;
            result.message = "The latest release ships no downloadable Windows asset.";
        } else if (info.available) {
            result.state = UpdateState::Available;
            result.message = "Hela " + info.version + " is ready to summon.";
        } else {
            result.state = UpdateState::UpToDate;
            result.message = "You are on the newest release (" +
                             std::string(appVersion()) + ").";
        }
    } catch (const std::exception& err) {
        result.state = UpdateState::Error;
        result.message = std::string("Could not read the release feed: ") + err.what();
    }
#else
    result.state = UpdateState::Error;
    result.message = "Auto-update is currently supported on Windows only.";
#endif
    publish(result);
    m_busy = false;
}

void UpdateService::runDownload() {
    UpdateSnapshot result;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        result = m_snapshot;
    }
#ifdef _WIN32
    std::error_code ec;
    const std::filesystem::path tempDir = std::filesystem::temp_directory_path(ec);
    const std::string file = "hela-" + trimVersion(result.info.version) + "-setup.exe";
    const std::filesystem::path dest = (ec ? std::filesystem::path(".") : tempDir) / file;

    std::string error;
    const bool ok = httpDownload(
        result.info.url, dest,
        [this](float progress) {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_snapshot.progress = progress;
        },
        error);
    if (!ok) {
        result.state = UpdateState::Error;
        result.message = error;
        logger()->warn("Update download failed: {}", error);
    } else {
        result.state = UpdateState::Ready;
        result.progress = 1.0f;
        result.downloadPath = dest.string();
        result.message = "Installer downloaded. Begin the rite to update in place.";
        logger()->info("Update downloaded to {}", dest.string());
    }
#else
    result.state = UpdateState::Error;
    result.message = "Auto-update is currently supported on Windows only.";
#endif
    publish(result);
    m_busy = false;
}

bool UpdateService::launchInstaller() {
    const UpdateSnapshot snap = snapshot();
    if (snap.state != UpdateState::Ready || snap.downloadPath.empty()) {
        return false;
    }
#ifdef _WIN32
    const std::string installDir = detectInstallDir();
    std::string args = "/SILENT /SUPPRESSMSGBOXES /NORESTART /CLOSEAPPLICATIONS";
    if (!installDir.empty()) {
        args += " /DIR=\"" + installDir + "\"";
    }
    logger()->info("Launching updater: {} {}", snap.downloadPath, args);
    HINSTANCE instance = ShellExecuteW(
        nullptr, L"open", toWide(snap.downloadPath).c_str(), toWide(args).c_str(),
        nullptr, SW_SHOWNORMAL);
    return reinterpret_cast<INT_PTR>(instance) > 32;
#else
    return false;
#endif
}

} // namespace hela::update
