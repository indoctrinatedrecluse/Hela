#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>

namespace hela::update {

/// Lifecycle of a single check/download/install cycle, polled by the UI each frame.
enum class UpdateState {
    Idle,
    Checking,
    UpToDate,
    Available,
    Downloading,
    Ready,
    Error,
};

/// Metadata for the newest release discovered on the GitHub feed.
struct UpdateInfo {
    bool available = false;
    std::string version;    // release tag, e.g. "v0.2.0"
    std::string url;        // browser_download_url of the preferred asset
    std::string assetName;  // e.g. "hela-0.2.0-setup.exe"
    std::string notes;      // release body (truncated for display)
    uint64_t sizeBytes = 0;
};

/// Immutable view of the service state handed to the UI thread.
struct UpdateSnapshot {
    UpdateState state = UpdateState::Idle;
    UpdateInfo info;
    std::string message;      // human-readable status or error detail
    float progress = 0.0f;    // 0..1 while downloading
    std::string downloadPath; // local installer path once Ready
};

/// Built-in auto-updater: checks the GitHub Releases feed over WinHTTP, downloads
/// the themed installer in-app, then launches it in silent update mode against the
/// discerned existing install folder. All network work runs on a background thread;
/// the UI polls snapshot() from the frame loop.
class UpdateService {
public:
    UpdateService();
    ~UpdateService();

    UpdateService(const UpdateService&) = delete;
    UpdateService& operator=(const UpdateService&) = delete;

    /// Kick off an asynchronous release check.
    void checkForUpdate();

    /// Asynchronously download the asset discovered by the last successful check.
    void downloadUpdate();

    /// Launch the downloaded installer in update mode. Returns false if not Ready.
    bool launchInstaller();

    /// Thread-safe copy of the current state for the UI.
    UpdateSnapshot snapshot() const;

    /// True when `candidate` is a strictly newer semantic version than `current`.
    /// Leading 'v' and trailing pre-release/build metadata are tolerated.
    static bool isNewerVersion(const std::string& candidate, const std::string& current);

    /// Best-effort discovery of the existing install directory via the Uninstall
    /// registry key written by the installer (HKCU first, then HKLM).
    static std::string detectInstallDir();

private:
    void runCheck();
    void runDownload();
    void joinWorker();
    void publish(const UpdateSnapshot& snapshot);

    mutable std::mutex m_mutex;
    UpdateSnapshot m_snapshot;
    std::thread m_worker;
    std::atomic<bool> m_busy{false};
};

} // namespace hela::update
