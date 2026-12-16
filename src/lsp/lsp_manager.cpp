#include "lsp/lsp_manager.hpp"

#include <algorithm>
#include <cctype>

namespace hela::lsp {

namespace {

std::string genericKey(const std::filesystem::path& path) {
    return path.lexically_normal().generic_string();
}

std::string jsonStringOr(const nlohmann::json& obj, const char* key) {
    if (!obj.is_object()) {
        return {};
    }
    const auto it = obj.find(key);
    return (it != obj.end() && it->is_string()) ? it->get<std::string>() : std::string();
}

std::string documentationText(const nlohmann::json& item) {
    if (!item.contains("documentation")) {
        return {};
    }
    const auto& doc = item["documentation"];
    if (doc.is_string()) {
        return doc.get<std::string>();
    }
    if (doc.is_object()) {
        return jsonStringOr(doc, "value");
    }
    return {};
}

bool looksLikeSnippet(const std::string& text) {
    if (text.find("${") != std::string::npos) {
        return true;
    }
    for (size_t i = 0; i + 1 < text.size(); ++i) {
        if (text[i] == '$' && std::isdigit(static_cast<unsigned char>(text[i + 1])) != 0) {
            return true;
        }
    }
    return false;
}

void parseTextEdit(const nlohmann::json& item, CompletionItem& out) {
    if (!item.contains("textEdit") || !item["textEdit"].is_object()) {
        return;
    }
    const auto& edit = item["textEdit"];
    if (edit.contains("newText") && edit["newText"].is_string()) {
        out.insertText = edit["newText"].get<std::string>();
    }
    if (edit.contains("range") && edit["range"].is_object()) {
        const auto& range = edit["range"];
        if (range.contains("start") && range["start"].is_object()) {
            out.startLine = range["start"].value("line", -1);
            out.startCharacter = range["start"].value("character", -1);
        }
        if (range.contains("end") && range["end"].is_object()) {
            out.endLine = range["end"].value("line", -1);
            out.endCharacter = range["end"].value("character", -1);
        }
    }
}

} // namespace

LspManager::LspManager() = default;

LspManager::~LspManager() {
    shutdown();
}

void LspManager::setDiagnosticsCallback(DiagnosticsCallback callback) {
    m_diagnosticsCallback = std::move(callback);
}

void LspManager::setCompletionCallback(CompletionCallback callback) {
    m_completionCallback = std::move(callback);
}

void LspManager::setServerEventCallback(ServerEventCallback callback) {
    m_serverEventCallback = std::move(callback);
}

std::vector<CompletionItem> LspManager::parseCompletionResponse(const nlohmann::json& response) {
    std::vector<CompletionItem> items;
    if (!response.is_object()) {
        return items;
    }
    nlohmann::json result = response;
    if (response.contains("result")) {
        result = response["result"];
    }
    if (result.is_null() || result.is_boolean()) {
        return items;
    }
    const nlohmann::json* array = nullptr;
    if (result.is_array()) {
        array = &result;
    } else if (result.is_object() && result.contains("items") && result["items"].is_array()) {
        array = &result["items"];
    }
    if (!array) {
        return items;
    }
    std::unordered_set<std::string> seen;
    for (const auto& entry : *array) {
        if (!entry.is_object()) {
            continue;
        }
        CompletionItem item;
        item.label = jsonStringOr(entry, "label");
        if (item.label.empty()) {
            continue;
        }
        item.detail = jsonStringOr(entry, "detail");
        item.documentation = documentationText(entry);
        item.insertText = jsonStringOr(entry, "insertText");
        item.kind = entry.value("kind", 0);
        if (item.insertText.empty()) {
            item.insertText = jsonStringOr(entry, "filterText");
        }
        parseTextEdit(entry, item);
        if (item.insertText.empty()) {
            item.insertText = item.label;
        }
        item.isSnippet = entry.value("insertTextFormat", 1) == 2 || looksLikeSnippet(item.insertText);
        const std::string dedupe = item.label + "\x1f" + item.insertText;
        if (!seen.insert(dedupe).second) {
            continue;
        }
        items.push_back(std::move(item));
        if (items.size() >= 200) {
            break;
        }
    }
    return items;
}

size_t LspManager::byteOffsetForPosition(std::string_view text, int line, int character) {
    if (line <= 0 && character <= 0) {
        return 0;
    }
    size_t offset = 0;
    int currentLine = 0;
    while (currentLine < line && offset < text.size()) {
        if (text[offset] == '\n') {
            ++currentLine;
        }
        ++offset;
    }
    if (character <= 0) {
        return offset;
    }
    int units = 0;
    while (offset < text.size() && units < character && text[offset] != '\n') {
        const unsigned char lead = static_cast<unsigned char>(text[offset]);
        size_t length = 1;
        uint32_t codepoint = lead;
        if ((lead & 0xE0) == 0xC0) {
            length = 2;
            codepoint = lead & 0x1F;
        } else if ((lead & 0xF0) == 0xE0) {
            length = 3;
            codepoint = lead & 0x0F;
        } else if ((lead & 0xF8) == 0xF0) {
            length = 4;
            codepoint = lead & 0x07;
        }
        for (size_t i = 1; i < length && offset + i < text.size(); ++i) {
            codepoint = (codepoint << 6) | (static_cast<unsigned char>(text[offset + i]) & 0x3F);
        }
        offset += std::min(length, text.size() - offset);
        units += codepoint > 0xFFFF ? 2 : 1;
    }
    return offset;
}

void LspManager::openDocument(const std::filesystem::path& path, const std::string& languageId,
                              const std::string& lspLanguageId, const std::string& text,
                              const std::vector<ServerCandidate>& candidates,
                              const std::filesystem::path& workspaceRoot) {
    const std::string key = genericKey(path);
    const std::string uri = LspClient::pathToUri(path);

    auto existingDoc = m_docs.find(key);
    if (existingDoc != m_docs.end()) {
        if (existingDoc->second.languageId == languageId) {
            const auto runningServer = m_servers.find(languageId);
            if (runningServer != m_servers.end() && runningServer->second.client &&
                runningServer->second.client->isRunning()) {
                updateDocument(path, text);
                return;
            }
        }
        closeDocument(path);
    }

    Server* server = nullptr;
    auto serverIt = m_servers.find(languageId);
    if (serverIt != m_servers.end()) {
        if (!serverIt->second.client || !serverIt->second.client->isRunning()) {
            {
                std::lock_guard<std::mutex> lock(m_dataMutex);
                ServerSummary summary = m_status[languageId];
                summary.running = false;
                summary.note = "language server stopped";
                m_status[languageId] = summary;
            }
            m_servers.erase(serverIt);
            serverIt = m_servers.end();
        }
    }
    if (serverIt != m_servers.end()) {
        server = &serverIt->second;
    } else {
        std::string tried;
        std::string failedDetail;
        for (const auto& candidate : candidates) {
            if (candidate.executable.empty()) {
                if (!tried.empty()) {
                    tried += ", ";
                }
                tried += candidate.name.empty() ? candidate.id : candidate.name;
                continue;
            }
            auto client = std::make_unique<LspClient>();
            client->setDiagnosticsCallback(
                [this, languageId](const std::string& diagUri, const std::vector<Diagnostic>& diags) {
                    std::string pathKey;
                    {
                        std::lock_guard<std::mutex> lock(m_dataMutex);
                        const auto found = m_uriToPath.find(diagUri);
                        if (found != m_uriToPath.end()) {
                            pathKey = found->second;
                        }
                    }
                    if (pathKey.empty()) {
                        return;
                    }
                    {
                        std::lock_guard<std::mutex> lock(m_dataMutex);
                        m_diagnostics[pathKey] = diags;
                    }
                    std::lock_guard<std::mutex> lock(m_queueMutex);
                    m_diagQueue.push_back(
                        PendingDiagnostics{std::filesystem::path(pathKey), languageId, diags});
                });
            if (client->start(candidate.executable, candidate.args, workspaceRoot)) {
                Server created;
                created.languageId = languageId;
                created.serverId = candidate.id;
                created.serverName = candidate.name.empty() ? candidate.id : candidate.name;
                created.executable = candidate.executable;
                created.client = std::move(client);
                auto inserted = m_servers.emplace(languageId, std::move(created));
                server = &inserted.first->second;
                {
                    std::lock_guard<std::mutex> lock(m_dataMutex);
                    ServerSummary summary;
                    summary.languageId = languageId;
                    summary.serverId = server->serverId;
                    summary.serverName = server->serverName;
                    summary.executable = server->executable;
                    summary.running = true;
                    m_status[languageId] = summary;
                    m_notifiedFailure.erase(languageId);
                }
                std::lock_guard<std::mutex> lock(m_queueMutex);
                m_serverQueue.push_back(
                    PendingServerEvent{languageId, server->serverName, true, false,
                                       server->serverName + " started (" + server->executable + ")"});
                break;
            }
            failedDetail = "could not start " + candidate.executable;
            if (!tried.empty()) {
                tried += ", ";
            }
            tried += candidate.name.empty() ? candidate.id : candidate.name;
        }
        if (!server) {
            std::string note;
            if (candidates.empty()) {
                note = "no language server configured";
            } else if (failedDetail.empty()) {
                note = "language server not found (tried " + tried + ")";
            } else {
                note = failedDetail + " (tried " + tried + ")";
            }
            bool notify = false;
            {
                std::lock_guard<std::mutex> lock(m_dataMutex);
                ServerSummary summary;
                summary.languageId = languageId;
                summary.running = false;
                summary.note = note;
                const auto previous = m_status.find(languageId);
                if (previous != m_status.end()) {
                    summary.serverId = previous->second.serverId;
                    summary.serverName = previous->second.serverName;
                    summary.executable = previous->second.executable;
                }
                m_status[languageId] = summary;
                const std::string signature = note + "|" + tried;
                if (m_notifiedFailure[languageId] != signature) {
                    m_notifiedFailure[languageId] = signature;
                    notify = true;
                }
            }
            if (notify) {
                std::lock_guard<std::mutex> lock(m_queueMutex);
                m_serverQueue.push_back(PendingServerEvent{languageId, "LSP", false, true, note});
            }
        }
    }

    DocInfo doc;
    doc.uri = uri;
    doc.languageId = languageId;
    doc.lspLanguageId = lspLanguageId.empty() ? languageId : lspLanguageId;
    doc.version = 1;
    m_docs[key] = doc;
    {
        std::lock_guard<std::mutex> lock(m_dataMutex);
        m_uriToPath[uri] = key;
        m_uriLanguage[uri] = languageId;
    }
    if (server && server->client && server->client->isRunning()) {
        if (server->openedUris.find(uri) == server->openedUris.end()) {
            server->client->didOpen(uri, doc.lspLanguageId, text);
            server->openedUris.insert(uri);
            m_docs[key].opened = true;
        } else {
            m_docs[key].version = 2;
            m_docs[key].opened = true;
            server->client->didChange(uri, 2, text);
        }
    }
}

void LspManager::updateDocument(const std::filesystem::path& path, const std::string& text) {
    const std::string key = genericKey(path);
    const auto docIt = m_docs.find(key);
    if (docIt == m_docs.end()) {
        return;
    }
    DocInfo& doc = docIt->second;
    const auto serverIt = m_servers.find(doc.languageId);
    if (serverIt == m_servers.end() || !serverIt->second.client ||
        !serverIt->second.client->isRunning()) {
        return;
    }
    ++doc.version;
    doc.opened = true;
    serverIt->second.client->didChange(doc.uri, doc.version, text);
}

void LspManager::closeDocument(const std::filesystem::path& path) {
    const std::string key = genericKey(path);
    const auto docIt = m_docs.find(key);
    if (docIt == m_docs.end()) {
        return;
    }
    const DocInfo doc = docIt->second;
    const auto serverIt = m_servers.find(doc.languageId);
    if (serverIt != m_servers.end() && serverIt->second.client && doc.opened) {
        serverIt->second.client->didClose(doc.uri);
        serverIt->second.openedUris.erase(doc.uri);
    }
    {
        std::lock_guard<std::mutex> lock(m_dataMutex);
        m_uriToPath.erase(doc.uri);
        m_uriLanguage.erase(doc.uri);
        m_diagnostics.erase(key);
    }
    m_docs.erase(docIt);
}

void LspManager::poll() {
    std::vector<PendingDiagnostics> diagnostics;
    std::vector<PendingCompletion> completions;
    std::vector<PendingServerEvent> serverEvents;
    {
        std::lock_guard<std::mutex> lock(m_queueMutex);
        diagnostics.swap(m_diagQueue);
        completions.swap(m_completionQueue);
        serverEvents.swap(m_serverQueue);
    }
    if (m_diagnosticsCallback) {
        for (const auto& event : diagnostics) {
            m_diagnosticsCallback(event.path, event.diagnostics, event.languageId);
        }
    }
    if (m_completionCallback) {
        for (auto& event : completions) {
            m_completionCallback(event.requestId, event.languageId, std::move(event.items));
        }
    }
    if (m_serverEventCallback) {
        for (const auto& event : serverEvents) {
            m_serverEventCallback(event.languageId, event.serverName, event.running, event.missing,
                                  event.detail);
        }
    }
}

uint64_t LspManager::requestCompletion(const std::filesystem::path& path, int line, int character) {
    const std::string key = genericKey(path);
    const auto docIt = m_docs.find(key);
    if (docIt == m_docs.end()) {
        return 0;
    }
    const auto serverIt = m_servers.find(docIt->second.languageId);
    if (serverIt == m_servers.end() || !serverIt->second.client ||
        !serverIt->second.client->isRunning()) {
        return 0;
    }
    const uint64_t requestId = ++m_nextRequest;
    const std::string languageId = docIt->second.languageId;
    serverIt->second.client->completion(
        docIt->second.uri, line, character,
        [this, requestId, languageId](const nlohmann::json& response) {
            auto items = parseCompletionResponse(response);
            std::lock_guard<std::mutex> lock(m_queueMutex);
            m_completionQueue.push_back(PendingCompletion{requestId, languageId, std::move(items)});
        });
    return requestId;
}

std::vector<Diagnostic> LspManager::diagnosticsForPath(const std::filesystem::path& path) const {
    std::lock_guard<std::mutex> lock(m_dataMutex);
    const auto it = m_diagnostics.find(genericKey(path));
    return it != m_diagnostics.end() ? it->second : std::vector<Diagnostic>{};
}

bool LspManager::runningForLanguage(const std::string& languageId) const {
    const auto it = m_servers.find(languageId);
    return it != m_servers.end() && it->second.client && it->second.client->isRunning();
}

std::string LspManager::serverNameForLanguage(const std::string& languageId) const {
    const auto it = m_servers.find(languageId);
    if (it != m_servers.end() && it->second.client && it->second.client->isRunning()) {
        return it->second.serverName;
    }
    return {};
}

std::string LspManager::noteForLanguage(const std::string& languageId) const {
    std::lock_guard<std::mutex> lock(m_dataMutex);
    const auto it = m_status.find(languageId);
    return it != m_status.end() ? it->second.note : std::string();
}

ServerSummary LspManager::summaryForLanguage(const std::string& languageId) const {
    std::lock_guard<std::mutex> lock(m_dataMutex);
    const auto it = m_status.find(languageId);
    if (it != m_status.end()) {
        return it->second;
    }
    ServerSummary summary;
    summary.languageId = languageId;
    return summary;
}

std::vector<ServerSummary> LspManager::summaries() const {
    std::lock_guard<std::mutex> lock(m_dataMutex);
    std::vector<ServerSummary> out;
    out.reserve(m_status.size());
    for (const auto& [languageId, summary] : m_status) {
        (void)languageId;
        out.push_back(summary);
    }
    return out;
}

void LspManager::shutdown() {
    for (auto& [languageId, server] : m_servers) {
        (void)languageId;
        if (server.client) {
            server.client->stop();
        }
    }
    m_servers.clear();
    m_docs.clear();
    {
        std::lock_guard<std::mutex> lock(m_dataMutex);
        m_uriToPath.clear();
        m_uriLanguage.clear();
        m_diagnostics.clear();
        m_status.clear();
        m_notifiedFailure.clear();
    }
    {
        std::lock_guard<std::mutex> lock(m_queueMutex);
        m_diagQueue.clear();
        m_completionQueue.clear();
        m_serverQueue.clear();
    }
}

} // namespace hela::lsp
