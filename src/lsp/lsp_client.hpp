#pragma once

#include "lsp/lsp_transport.hpp"

#include <nlohmann/json.hpp>

#include <atomic>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace hela::lsp {

struct Diagnostic {
    int line = 0;      // 0-based
    int character = 0; // 0-based
    int severity = 1;  // 1=Error, 2=Warning, 3=Info, 4=Hint
    std::string message;
};

/// Real stdio JSON-RPC Language Server Protocol client managing a child server process,
/// non-blocking reads, request/response correlation, and diagnostics storage.
class LspClient {
public:
    using ResponseCallback = std::function<void(const nlohmann::json&)>;
    using DiagnosticsCallback =
        std::function<void(const std::string& uri, const std::vector<Diagnostic>&)>;

    LspClient();
    ~LspClient();

    LspClient(const LspClient&) = delete;
    LspClient& operator=(const LspClient&) = delete;

    /// Spawn an LSP server binary (e.g. `clangd`) and send `initialize`.
    bool start(const std::string& command, const std::filesystem::path& workspaceRoot);
    /// Spawn an LSP server with explicit arguments (e.g. `typescript-language-server --stdio`).
    bool start(const std::string& program, const std::vector<std::string>& args,
               const std::filesystem::path& workspaceRoot);
    void stop();
    bool isRunning() const { return m_running.load(); }

    int sendRequest(const std::string& method, const nlohmann::json& params, ResponseCallback cb = {});
    void sendNotification(const std::string& method, const nlohmann::json& params);

    void didOpen(const std::string& uri, const std::string& languageId, const std::string& text);
    void didChange(const std::string& uri, int version, const std::string& text);
    void didClose(const std::string& uri);

    /// Requests completion items at a 0-based line/character position.
    int completion(const std::string& uri, int line, int character, ResponseCallback cb = {});
    /// Requests hover information at a 0-based line/character position.
    int hover(const std::string& uri, int line, int character, ResponseCallback cb = {});

    std::vector<Diagnostic> diagnosticsForUri(const std::string& uri) const;
    void setDiagnosticsCallback(DiagnosticsCallback callback);

    /// Feed raw `Content-Length` framed bytes (used by stdout reader and headless tests).
    void feedIncomingBytes(const std::string& chunk);

    static std::string pathToUri(const std::filesystem::path& path);

private:
    void writeRaw(const std::string& framed);
    void handleMessage(const nlohmann::json& msg);

    LspTransport m_transport;
    std::atomic<bool> m_running{false};
    std::atomic<int> m_nextId{1};
    std::thread m_readThread;

    mutable std::mutex m_mutex;
    std::string m_readBuffer;
    std::unordered_map<int, ResponseCallback> m_pending;
    std::unordered_map<std::string, std::vector<Diagnostic>> m_diagnostics;
    DiagnosticsCallback m_diagnosticsCallback;

    struct Impl;
    Impl* m_impl = nullptr;
};

} // namespace hela::lsp
