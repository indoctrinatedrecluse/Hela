#pragma once

#include "lsp/lsp_client.hpp"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace hela::lsp {

/// One candidate language server to launch for a language (ordered by preference).
struct ServerCandidate {
    std::string id;
    std::string name;
    std::string executable;
    std::vector<std::string> args;
};

struct CompletionItem {
    std::string label;
    std::string detail;
    std::string documentation;
    std::string insertText;
    int kind = 0;
    bool isSnippet = false;
    int startLine = -1;
    int startCharacter = -1;
    int endLine = -1;
    int endCharacter = -1;
    std::string source = "LSP";
};

struct ServerSummary {
    std::string languageId;
    std::string serverId;
    std::string serverName;
    std::string executable;
    bool running = false;
    std::string note;
};

/// Multi-language LSP orchestrator: starts the best available server per language,
/// synchronises documents, stores diagnostics and brokers completion requests.
/// Client callbacks arrive on I/O threads; they are queued and delivered on the
/// UI thread through poll().
class LspManager {
public:
    using DiagnosticsCallback = std::function<void(const std::filesystem::path&,
                                                   const std::vector<Diagnostic>&,
                                                   const std::string& languageId)>;
    using CompletionCallback = std::function<void(uint64_t requestId, const std::string& languageId,
                                                  std::vector<CompletionItem>)>;
    using ServerEventCallback = std::function<void(const std::string& languageId,
                                                   const std::string& serverName, bool running,
                                                   bool missing, const std::string& detail)>;

    LspManager();
    ~LspManager();

    LspManager(const LspManager&) = delete;
    LspManager& operator=(const LspManager&) = delete;

    void setDiagnosticsCallback(DiagnosticsCallback callback);
    void setCompletionCallback(CompletionCallback callback);
    void setServerEventCallback(ServerEventCallback callback);

    /// Opens/updates a document and ensures the best language server is running.
    void openDocument(const std::filesystem::path& path, const std::string& languageId,
                      const std::string& lspLanguageId, const std::string& text,
                      const std::vector<ServerCandidate>& candidates,
                      const std::filesystem::path& workspaceRoot);
    /// Sends a full-text didChange for an already opened document.
    void updateDocument(const std::filesystem::path& path, const std::string& text);
    void closeDocument(const std::filesystem::path& path);

    /// Delivers queued diagnostics/completions/server events on the calling (UI) thread.
    void poll();

    /// Requests completion items. Returns the request id, or 0 when no server is running.
    uint64_t requestCompletion(const std::filesystem::path& path, int line, int character);

    std::vector<Diagnostic> diagnosticsForPath(const std::filesystem::path& path) const;
    bool runningForLanguage(const std::string& languageId) const;
    std::string serverNameForLanguage(const std::string& languageId) const;
    std::string noteForLanguage(const std::string& languageId) const;
    ServerSummary summaryForLanguage(const std::string& languageId) const;
    std::vector<ServerSummary> summaries() const;

    void shutdown();

    /// Parses an LSP `textDocument/completion` response into editor items.
    static std::vector<CompletionItem> parseCompletionResponse(const nlohmann::json& response);
    /// Converts a 0-based LSP (UTF-16) line/character position to a UTF-8 byte offset.
    static size_t byteOffsetForPosition(std::string_view text, int line, int character);

private:
    struct Server {
        std::string languageId;
        std::string serverId;
        std::string serverName;
        std::string executable;
        std::unique_ptr<LspClient> client;
        std::unordered_set<std::string> openedUris;
    };
    struct DocInfo {
        std::string uri;
        std::string languageId;
        std::string lspLanguageId;
        int version = 1;
        bool opened = false;
    };
    struct PendingDiagnostics {
        std::filesystem::path path;
        std::string languageId;
        std::vector<Diagnostic> diagnostics;
    };
    struct PendingCompletion {
        uint64_t requestId = 0;
        std::string languageId;
        std::vector<CompletionItem> items;
    };
    struct PendingServerEvent {
        std::string languageId;
        std::string serverName;
        bool running = false;
        bool missing = false;
        std::string detail;
    };

    std::unordered_map<std::string, Server> m_servers; // keyed by language id
    std::unordered_map<std::string, DocInfo> m_docs;   // keyed by generic path string

    mutable std::mutex m_dataMutex;
    std::unordered_map<std::string, std::string> m_uriToPath;
    std::unordered_map<std::string, std::string> m_uriLanguage;
    std::unordered_map<std::string, std::vector<Diagnostic>> m_diagnostics; // keyed by generic path
    std::unordered_map<std::string, ServerSummary> m_status;               // keyed by language id
    std::unordered_map<std::string, std::string> m_notifiedFailure;

    mutable std::mutex m_queueMutex;
    std::vector<PendingDiagnostics> m_diagQueue;
    std::vector<PendingCompletion> m_completionQueue;
    std::vector<PendingServerEvent> m_serverQueue;

    DiagnosticsCallback m_diagnosticsCallback;
    CompletionCallback m_completionCallback;
    ServerEventCallback m_serverEventCallback;

    uint64_t m_nextRequest = 0;
};

} // namespace hela::lsp
