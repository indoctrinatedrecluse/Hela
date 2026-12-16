#include "lsp/lsp_client.hpp"
#include "core/logger.hpp"
#include "lsp/json_rpc.hpp"

#include <algorithm>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace hela::lsp {

struct LspClient::Impl {
#ifdef _WIN32
    HANDLE hStdinWrite = INVALID_HANDLE_VALUE;
    HANDLE hStdoutRead = INVALID_HANDLE_VALUE;
    HANDLE hProcess = INVALID_HANDLE_VALUE;
    HANDLE hThread = INVALID_HANDLE_VALUE;
#else
    int stdinFd = -1;
    int stdoutFd = -1;
    pid_t pid = -1;
#endif
};

LspClient::LspClient()
    : m_impl(new Impl()) {}

LspClient::~LspClient() {
    stop();
    delete m_impl;
    m_impl = nullptr;
}

std::string LspClient::pathToUri(const std::filesystem::path& path) {
    std::string generic = path.generic_string();
#ifdef _WIN32
    if (!generic.empty() && generic[0] != '/') {
        generic = "/" + generic;
    }
#endif
    return "file://" + generic;
}

bool LspClient::start(const std::string& command, const std::filesystem::path& workspaceRoot) {
    return start(command, std::vector<std::string>{}, workspaceRoot);
}

bool LspClient::start(const std::string& program, const std::vector<std::string>& args,
                      const std::filesystem::path& workspaceRoot) {
    if (m_running.load() || program.empty()) {
        return false;
    }
    const std::string& command = program;

#ifdef _WIN32
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE hStdinRead = INVALID_HANDLE_VALUE;
    HANDLE hStdoutWrite = INVALID_HANDLE_VALUE;
    if (!CreatePipe(&hStdinRead, &m_impl->hStdinWrite, &sa, 0) ||
        !CreatePipe(&m_impl->hStdoutRead, &hStdoutWrite, &sa, 0)) {
        return false;
    }
    SetHandleInformation(m_impl->hStdinWrite, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(m_impl->hStdoutRead, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = hStdinRead;
    si.hStdOutput = hStdoutWrite;
    si.hStdError = hStdoutWrite;

    PROCESS_INFORMATION pi{};
    std::string argPart;
    for (const auto& arg : args) {
        argPart += " \"" + arg + "\"";
    }
    std::string lowerProgram = program;
    std::transform(lowerProgram.begin(), lowerProgram.end(), lowerProgram.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const bool isBatch = lowerProgram.size() >= 4 &&
                         (lowerProgram.substr(lowerProgram.size() - 4) == ".cmd" ||
                          lowerProgram.substr(lowerProgram.size() - 4) == ".bat");
    std::string cmdCopy;
    if (isBatch) {
        cmdCopy = "cmd.exe /d /s /c \"\"" + program + "\"" + argPart + "\"";
    } else {
        cmdCopy = "\"" + program + "\"" + argPart;
    }
    const std::string cwd = workspaceRoot.string();
    BOOL ok = CreateProcessA(
        nullptr, cmdCopy.data(), nullptr, nullptr, TRUE,
        CREATE_NO_WINDOW, nullptr, cwd.empty() ? nullptr : cwd.c_str(),
        &si, &pi);

    CloseHandle(hStdinRead);
    CloseHandle(hStdoutWrite);

    if (!ok) {
        CloseHandle(m_impl->hStdinWrite);
        CloseHandle(m_impl->hStdoutRead);
        m_impl->hStdinWrite = INVALID_HANDLE_VALUE;
        m_impl->hStdoutRead = INVALID_HANDLE_VALUE;
        logger()->debug("LSP server '{}' not started (err={})", command, GetLastError());
        return false;
    }

    m_impl->hProcess = pi.hProcess;
    m_impl->hThread = pi.hThread;
    m_running.store(true);
    m_transport.start();

    m_readThread = std::thread([this]() {
        char buf[4096];
        DWORD readBytes = 0;
        while (m_running.load()) {
            if (!ReadFile(m_impl->hStdoutRead, buf, sizeof(buf), &readBytes, nullptr) || readBytes == 0) {
                break;
            }
            feedIncomingBytes(std::string(buf, readBytes));
        }
        m_running.store(false);
    });
#else
    int inPipe[2]{-1, -1};
    int outPipe[2]{-1, -1};
    if (pipe(inPipe) != 0 || pipe(outPipe) != 0) {
        return false;
    }
    std::vector<std::string> argStorage;
    argStorage.push_back(program);
    for (const auto& arg : args) {
        argStorage.push_back(arg);
    }
    std::vector<char*> argv;
    argv.reserve(argStorage.size() + 1);
    for (auto& item : argStorage) {
        argv.push_back(item.data());
    }
    argv.push_back(nullptr);
    pid_t pid = fork();
    if (pid < 0) {
        return false;
    }
    if (pid == 0) {
        dup2(inPipe[0], STDIN_FILENO);
        dup2(outPipe[1], STDOUT_FILENO);
        dup2(outPipe[1], STDERR_FILENO);
        close(inPipe[0]);
        close(inPipe[1]);
        close(outPipe[0]);
        close(outPipe[1]);
        execvp(program.c_str(), argv.data());
        _exit(127);
    }
    close(inPipe[0]);
    close(outPipe[1]);
    m_impl->stdinFd = inPipe[1];
    m_impl->stdoutFd = outPipe[0];
    m_impl->pid = pid;
    m_running.store(true);
    m_transport.start();

    m_readThread = std::thread([this]() {
        char buf[4096];
        while (m_running.load()) {
            ssize_t n = read(m_impl->stdoutFd, buf, sizeof(buf));
            if (n <= 0) {
                break;
            }
            feedIncomingBytes(std::string(buf, static_cast<size_t>(n)));
        }
        m_running.store(false);
    });
#endif

    nlohmann::json initParams = {
        {"processId", nullptr},
        {"rootUri", pathToUri(workspaceRoot)},
        {"rootPath", workspaceRoot.string()},
        {"clientInfo", {{"name", "Hela"}, {"version", "1.0"}}},
        {"capabilities", {
            {"workspace", {{"workspaceFolders", true}, {"configuration", false}}},
            {"textDocument", {
                {"synchronization", {{"dynamicRegistration", false}, {"willSave", false}, {"didSave", true}}},
                {"publishDiagnostics", {{"relatedInformation", true}}},
                {"completion", {
                    {"dynamicRegistration", false},
                    {"completionItem", {{"snippetSupport", true}, {"documentationFormat", {"markdown", "plaintext"}}}},
                    {"completionItemKind", {{"valueSet", {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25}}}}
                }},
                {"hover", {{"contentFormat", {"markdown", "plaintext"}}}}
            }}
        }}
    };
    sendRequest("initialize", initParams, [this](const nlohmann::json&) {
        sendNotification("initialized", nlohmann::json::object());
    });
    return true;
}

void LspClient::stop() {
    if (m_running.load()) {
        sendNotification("exit", nlohmann::json::object());
    }
    m_running.store(false);
    m_transport.stop();

#ifdef _WIN32
    if (m_impl->hStdinWrite != INVALID_HANDLE_VALUE) {
        CloseHandle(m_impl->hStdinWrite);
        m_impl->hStdinWrite = INVALID_HANDLE_VALUE;
    }
    if (m_impl->hStdoutRead != INVALID_HANDLE_VALUE) {
        CloseHandle(m_impl->hStdoutRead);
        m_impl->hStdoutRead = INVALID_HANDLE_VALUE;
    }
    if (m_readThread.joinable()) {
        m_readThread.join();
    }
    if (m_impl->hProcess != INVALID_HANDLE_VALUE) {
        TerminateProcess(m_impl->hProcess, 0);
        CloseHandle(m_impl->hProcess);
        m_impl->hProcess = INVALID_HANDLE_VALUE;
    }
    if (m_impl->hThread != INVALID_HANDLE_VALUE) {
        CloseHandle(m_impl->hThread);
        m_impl->hThread = INVALID_HANDLE_VALUE;
    }
#else
    if (m_impl->stdinFd >= 0) {
        close(m_impl->stdinFd);
        m_impl->stdinFd = -1;
    }
    if (m_impl->stdoutFd >= 0) {
        close(m_impl->stdoutFd);
        m_impl->stdoutFd = -1;
    }
    if (m_readThread.joinable()) {
        m_readThread.join();
    }
    if (m_impl->pid > 0) {
        kill(m_impl->pid, SIGTERM);
        waitpid(m_impl->pid, nullptr, 0);
        m_impl->pid = -1;
    }
#endif
}

void LspClient::writeRaw(const std::string& framed) {
    if (!m_running.load() || framed.empty()) {
        return;
    }
    m_transport.post([this, framed]() {
#ifdef _WIN32
        if (m_impl->hStdinWrite != INVALID_HANDLE_VALUE) {
            DWORD written = 0;
            WriteFile(m_impl->hStdinWrite, framed.data(), static_cast<DWORD>(framed.size()), &written, nullptr);
        }
#else
        if (m_impl->stdinFd >= 0) {
            (void)write(m_impl->stdinFd, framed.data(), framed.size());
        }
#endif
    });
}

int LspClient::sendRequest(const std::string& method, const nlohmann::json& params, ResponseCallback cb) {
    const int id = m_nextId.fetch_add(1);
    if (cb) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_pending[id] = std::move(cb);
    }

    const nlohmann::json payload = {
        {"jsonrpc", "2.0"},
        {"id", id},
        {"method", method},
        {"params", params}
    };
    writeRaw(frameMessage(payload));
    return id;
}

void LspClient::sendNotification(const std::string& method, const nlohmann::json& params) {
    const nlohmann::json payload = {
        {"jsonrpc", "2.0"},
        {"method", method},
        {"params", params}
    };
    writeRaw(frameMessage(payload));
}

void LspClient::didOpen(const std::string& uri, const std::string& languageId, const std::string& text) {
    sendNotification("textDocument/didOpen", {
        {"textDocument", {
            {"uri", uri},
            {"languageId", languageId},
            {"version", 1},
            {"text", text}
        }}
    });
}

void LspClient::didChange(const std::string& uri, int version, const std::string& text) {
    sendNotification("textDocument/didChange", {
        {"textDocument", {{"uri", uri}, {"version", version}}},
        {"contentChanges", nlohmann::json::array({{{"text", text}}})}
    });
}

void LspClient::didClose(const std::string& uri) {
    sendNotification("textDocument/didClose", {
        {"textDocument", {{"uri", uri}}}
    });
}

int LspClient::completion(const std::string& uri, int line, int character, ResponseCallback cb) {
    return sendRequest("textDocument/completion", {
        {"textDocument", {{"uri", uri}}},
        {"position", {{"line", line}, {"character", character}}},
        {"context", {{"triggerKind", 1}}}
    }, std::move(cb));
}

int LspClient::hover(const std::string& uri, int line, int character, ResponseCallback cb) {
    return sendRequest("textDocument/hover", {
        {"textDocument", {{"uri", uri}}},
        {"position", {{"line", line}, {"character", character}}}
    }, std::move(cb));
}

void LspClient::setDiagnosticsCallback(DiagnosticsCallback callback) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_diagnosticsCallback = std::move(callback);
}

void LspClient::feedIncomingBytes(const std::string& chunk) {
    std::vector<nlohmann::json> ready;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_readBuffer += chunk;
        while (auto msg = tryPopMessage(m_readBuffer)) {
            ready.push_back(std::move(*msg));
        }
    }
    for (const auto& msg : ready) {
        handleMessage(msg);
    }
}

void LspClient::handleMessage(const nlohmann::json& msg) {
    if (msg.contains("id") && msg["id"].is_number_integer() && !msg.contains("method")) {
        const int id = msg["id"].get<int>();
        ResponseCallback cb;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (auto it = m_pending.find(id); it != m_pending.end()) {
                cb = std::move(it->second);
                m_pending.erase(it);
            }
        }
        if (cb) {
            cb(msg);
        }
        return;
    }

    if (msg.contains("method") && msg["method"] == "textDocument/publishDiagnostics" &&
        msg.contains("params")) {
        const auto& params = msg["params"];
        const std::string uri = params.value("uri", "");
        std::vector<Diagnostic> diags;
        if (params.contains("diagnostics") && params["diagnostics"].is_array()) {
            for (const auto& d : params["diagnostics"]) {
                Diagnostic out;
                if (d.contains("range") && d["range"].contains("start")) {
                    out.line = d["range"]["start"].value("line", 0);
                    out.character = d["range"]["start"].value("character", 0);
                }
                out.severity = d.value("severity", 1);
                out.message = d.value("message", "");
                diags.push_back(std::move(out));
            }
        }
        DiagnosticsCallback callback;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_diagnostics[uri] = diags;
            callback = m_diagnosticsCallback;
        }
        if (callback) {
            callback(uri, diags);
        }
    }
}

std::vector<Diagnostic> LspClient::diagnosticsForUri(const std::string& uri) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (auto it = m_diagnostics.find(uri); it != m_diagnostics.end()) {
        return it->second;
    }
    return {};
}

} // namespace hela::lsp
