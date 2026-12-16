#pragma once

#include <nlohmann/json.hpp>

#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace hela::ai {

/// Minimal ACP stdio client. Call lifecycle methods from a worker thread. Callbacks may
/// run on that caller thread for immediate errors, or on the reader thread for ACP events;
/// keep them short and marshal UI work to the UI thread. Do not stop/destroy from a callback.
class AntigravityAcpClient {
public:
    using Json = nlohmann::json;

    enum class PermissionDecision {
        AllowOnce,
        AllowAlways,
        DenyOnce,
        DenyAlways,
    };

    struct Callbacks {
        std::function<void(const std::string& sessionId)> onReady;
        std::function<void(const std::string& text)> onText;
        std::function<void(const std::string& thought)> onThought;
        std::function<void(const Json& update)> onUpdate;
        /// The caller must explicitly call replyPermission() to approve or deny.
        std::function<void(const Json& requestId, const Json& params)> onPermissionRequest;
        std::function<void(const std::string& error)> onError;
        std::function<void(const std::string& stopReason)> onPromptComplete;
    };

    AntigravityAcpClient();
    ~AntigravityAcpClient();

    AntigravityAcpClient(const AntigravityAcpClient&) = delete;
    AntigravityAcpClient& operator=(const AntigravityAcpClient&) = delete;

    /// Starts the already-installed adapter with argv-style arguments, then asynchronously
    /// sends ACP initialize and session/new (using workspaceCwd as the session cwd).
    bool start(const std::string& executable, const std::vector<std::string>& arguments,
               const std::filesystem::path& workspaceCwd, Callbacks callbacks = {});

    /// Starts an asynchronous session/prompt request after onReady has been called.
    bool prompt(const std::string& text);

    /// Replies only when the matching option was offered by the adapter. Permissions are
    /// never approved automatically; the application must choose an explicit decision.
    bool replyPermission(const Json& requestId, PermissionDecision decision);

    /// Closes stdin, terminates the child if needed, and joins the reader thread.
    void stop();
    bool isRunning() const noexcept;
    std::string sessionId() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace hela::ai
