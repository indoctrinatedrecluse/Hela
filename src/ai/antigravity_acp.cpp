#include "ai/antigravity_acp.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <cwctype>
#include <map>
#include <mutex>
#include <thread>
#include <utility>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace hela::ai {
namespace {

constexpr std::size_t kMaxMessageBytes = 4U * 1024U * 1024U;
constexpr std::size_t kMaxPendingPermissions = 128U;

std::string idKey(const nlohmann::json& id) {
    return id.dump();
}

std::string pathToUtf8(const std::filesystem::path& path) {
    const auto utf8 = path.u8string();
    return std::string(reinterpret_cast<const char*>(utf8.data()), utf8.size());
}

#ifdef _WIN32
bool utf8ToWide(const std::string& source, std::wstring& result) {
    if (source.empty()) {
        result.clear();
        return true;
    }
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, source.data(),
                                         static_cast<int>(source.size()), nullptr, 0);
    if (size <= 0) {
        return false;
    }
    result.resize(static_cast<std::size_t>(size));
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, source.data(),
                               static_cast<int>(source.size()), result.data(), size) == size;
}

std::wstring quoteArgument(const std::wstring& value) {
    std::wstring quoted = L"\"";
    std::size_t slashes = 0;
    for (wchar_t ch : value) {
        if (ch == L'\\') {
            ++slashes;
        } else if (ch == L'"') {
            quoted.append(slashes * 2U + 1U, L'\\');
            quoted.push_back(L'"');
            slashes = 0;
        } else {
            quoted.append(slashes, L'\\');
            slashes = 0;
            quoted.push_back(ch);
        }
    }
    quoted.append(slashes * 2U, L'\\');
    quoted.push_back(L'"');
    return quoted;
}
#endif

} // namespace

struct AntigravityAcpClient::Impl {
    struct PendingPermission {
        Json requestId;
        std::map<std::string, std::string> optionIdsByKind;
    };

    std::atomic<bool> running{false};
    std::atomic<bool> stopping{false};
    mutable std::mutex stateMutex;
    std::mutex writeMutex;
    std::string readBuffer;
    std::string currentSessionId;
    std::map<std::string, std::function<void(const Json&)>> pendingRequests;
    std::map<std::string, PendingPermission> pendingPermissions;
    Callbacks callbacks;
    std::int64_t nextRequestId = 1;
    bool promptInFlight = false;
    bool started = false;
    std::thread reader;

#ifdef _WIN32
    HANDLE stdinWrite = INVALID_HANDLE_VALUE;
    HANDLE stdoutRead = INVALID_HANDLE_VALUE;
    HANDLE process = INVALID_HANDLE_VALUE;
#endif

    void reportError(const std::string& message) {
        std::function<void(const std::string&)> callback;
        {
            std::lock_guard<std::mutex> lock(stateMutex);
            callback = callbacks.onError;
        }
        if (callback) {
            try {
                callback(message);
            } catch (...) {
            }
        }
    }

    template <typename Callback, typename... Args>
    void invoke(const Callback& callback, Args&&... args) {
        if (callback) {
            try {
                callback(std::forward<Args>(args)...);
            } catch (...) {
                reportError("An ACP client callback threw an exception.");
            }
        }
    }

    bool writeJson(const Json& message) {
        std::string line;
        try {
            line = message.dump();
        } catch (const Json::exception& e) {
            reportError(std::string("Could not serialize ACP JSON-RPC message: ") + e.what());
            return false;
        }
        if (line.size() > kMaxMessageBytes) {
            reportError("ACP JSON-RPC message exceeds the 4 MiB limit.");
            return false;
        }
        line.push_back('\n');
#ifdef _WIN32
        bool writeFailed = false;
        {
            std::lock_guard<std::mutex> lock(writeMutex);
            if (!running.load() || stdinWrite == INVALID_HANDLE_VALUE) {
                return false;
            }
            std::size_t offset = 0;
            while (offset < line.size()) {
                const DWORD remaining = static_cast<DWORD>(
                    std::min<std::size_t>(line.size() - offset, 0x7fffffffU));
                DWORD written = 0;
                if (!WriteFile(stdinWrite, line.data() + offset, remaining, &written, nullptr) ||
                    written == 0) {
                    writeFailed = true;
                    break;
                }
                offset += written;
            }
        }
        if (writeFailed) {
            reportError("Failed writing an ACP JSON-RPC message to adapter stdin.");
            return false;
        }
        return true;
#else
        reportError("The Antigravity ACP process transport is supported on Windows only.");
        return false;
#endif
    }

    bool sendRequest(const std::string& method, const Json& params,
                     std::function<void(const Json&)> callback) {
        std::int64_t id;
        {
            std::lock_guard<std::mutex> lock(stateMutex);
            id = nextRequestId++;
            pendingRequests.emplace(std::to_string(id), std::move(callback));
        }
        if (!writeJson({{"jsonrpc", "2.0"}, {"id", id}, {"method", method}, {"params", params}})) {
            std::lock_guard<std::mutex> lock(stateMutex);
            pendingRequests.erase(std::to_string(id));
            return false;
        }
        return true;
    }

    void sendErrorResponse(const Json& id, int code, const std::string& message) {
        (void)writeJson({{"jsonrpc", "2.0"},
                         {"id", id},
                         {"error", {{"code", code}, {"message", message}}}});
    }

    void processMessage(const Json& message) {
        if (!message.is_object() || message.value("jsonrpc", "") != "2.0") {
            reportError("Ignoring malformed ACP JSON-RPC message.");
            return;
        }

        if (message.contains("method")) {
            const std::string method = message.value("method", "");
            const Json params = message.value("params", Json::object());
            if (!message.contains("id")) {
                if (method == "session/update") {
                    handleUpdate(params);
                }
                return;
            }
            handleServerRequest(message["id"], method, params);
            return;
        }

        if (!message.contains("id")) {
            reportError("Ignoring ACP response without an id.");
            return;
        }
        std::function<void(const Json&)> callback;
        {
            std::lock_guard<std::mutex> lock(stateMutex);
            auto it = pendingRequests.find(idKey(message["id"]));
            if (it != pendingRequests.end()) {
                callback = std::move(it->second);
                pendingRequests.erase(it);
            }
        }
        if (callback) {
            invoke(callback, message);
        }
    }

    void handleUpdate(const Json& params) {
        const Json update = params.value("update", Json::object());
        const std::string updateKind = update.value("sessionUpdate", "");
        const Json content = update.value("content", Json::object());
        const std::string text = content.value("text", "");
        Callbacks current;
        {
            std::lock_guard<std::mutex> lock(stateMutex);
            current = callbacks;
        }
        if (updateKind == "agent_thought_chunk" && !text.empty()) {
            invoke(current.onThought, text);
        } else if (updateKind == "agent_message_chunk" && !text.empty()) {
            invoke(current.onText, text);
        } else {
            invoke(current.onUpdate, update);
        }
    }

    void handleServerRequest(const Json& id, const std::string& method, const Json& params) {
        if (method != "session/request_permission") {
            sendErrorResponse(id, -32601, "Method not supported by this ACP client.");
            return;
        }

        PendingPermission pending;
        pending.requestId = id;
        const Json options = params.value("options", Json::array());
        if (options.is_array()) {
            for (const auto& option : options) {
                if (!option.is_object()) {
                    continue;
                }
                const std::string optionId = option.value("optionId", "");
                const std::string kind = option.value("kind", "");
                if (!optionId.empty() && !kind.empty()) {
                    pending.optionIdsByKind[kind] = optionId;
                }
            }
        }

        std::function<void(const Json&, const Json&)> callback;
        bool capacityAvailable = false;
        {
            std::lock_guard<std::mutex> lock(stateMutex);
            callback = callbacks.onPermissionRequest;
            capacityAvailable = pendingPermissions.size() < kMaxPendingPermissions;
            if (capacityAvailable && callback) {
                pendingPermissions[idKey(id)] = std::move(pending);
            }
        }
        if (!callback) {
            sendErrorResponse(id, -32600, "Permission callback is not configured; no permission was granted.");
            return;
        }
        if (!capacityAvailable) {
            sendErrorResponse(id, -32000, "Too many unanswered permission requests.");
            return;
        }
        invoke(callback, id, params);
    }

    void failPendingRequests(const std::string& error) {
        std::map<std::string, std::function<void(const Json&)>> pending;
        {
            std::lock_guard<std::mutex> lock(stateMutex);
            pending.swap(pendingRequests);
        }
        for (auto& entry : pending) {
            invoke(entry.second,
                   Json{{"error", {{"code", -32000}, {"message", error}}}});
        }
    }

    void handleResponseLine(const std::string& line) {
        try {
            processMessage(Json::parse(line));
        } catch (const Json::exception& e) {
            reportError(std::string("Invalid ACP JSON-RPC line: ") + e.what());
        }
    }

    void consumeBytes(const char* bytes, std::size_t size) {
        std::size_t offset = 0;
        while (offset < size) {
            const char* newline = static_cast<const char*>(
                std::memchr(bytes + offset, '\n', size - offset));
            const std::size_t chunkSize = newline
                ? static_cast<std::size_t>(newline - (bytes + offset))
                : size - offset;
            if (readBuffer.size() + chunkSize > kMaxMessageBytes) {
                reportError("ACP JSON-RPC input line exceeds the 4 MiB limit.");
                running.store(false);
                failPendingRequests("ACP input line exceeded the 4 MiB limit.");
                return;
            }
            readBuffer.append(bytes + offset, chunkSize);
            offset += chunkSize;
            if (newline) {
                if (!readBuffer.empty() && readBuffer.back() == '\r') {
                    readBuffer.pop_back();
                }
                handleResponseLine(readBuffer);
                readBuffer.clear();
                ++offset;
            }
        }
    }

    void handleUpdateAfterExit() {
        if (running.exchange(false) && !stopping.load()) {
#ifdef _WIN32
            DWORD exitCode = 0;
            if (process != INVALID_HANDLE_VALUE) {
                (void)GetExitCodeProcess(process, &exitCode);
            }
            reportError("ACP adapter exited (exit code " + std::to_string(exitCode) + ").");
#else
            reportError("ACP adapter exited.");
#endif
            failPendingRequests("ACP adapter exited.");
        }
    }

    void beginSession(const std::filesystem::path& cwd) {
        const Json initParams = {
            {"protocolVersion", 1},
            {"clientInfo", {{"name", "Hela"}, {"version", "1.0"}}},
            {"clientCapabilities", Json::object()}
        };
        if (!sendRequest("initialize", initParams, [this, cwd](const Json& response) {
                if (response.contains("error")) {
                    reportError("ACP initialize failed: " +
                                response["error"].value("message", "unknown error"));
                    return;
                }
                if (!response.contains("result")) {
                    reportError("ACP initialize response is missing result.");
                    return;
                }
                const Json sessionParams = {
                    {"cwd", pathToUtf8(cwd)},
                    {"mcpServers", Json::array()}
                };
                (void)sendRequest("session/new", sessionParams, [this](const Json& sessionResponse) {
                    if (sessionResponse.contains("error")) {
                        reportError("ACP session/new failed: " +
                                    sessionResponse["error"].value("message", "unknown error"));
                        return;
                    }
                    const Json result = sessionResponse.value("result", Json::object());
                    const std::string id = result.value("sessionId", "");
                    if (id.empty()) {
                        reportError("ACP session/new response is missing sessionId.");
                        return;
                    }
                    std::function<void(const std::string&)> callback;
                    {
                        std::lock_guard<std::mutex> lock(stateMutex);
                        currentSessionId = id;
                        callback = callbacks.onReady;
                    }
                    invoke(callback, id);
                });
            })) {
            reportError("Could not send ACP initialize request.");
        }
    }
};

AntigravityAcpClient::AntigravityAcpClient()
    : m_impl(std::make_unique<Impl>()) {}

AntigravityAcpClient::~AntigravityAcpClient() {
    stop();
}

bool AntigravityAcpClient::start(const std::string& executable,
                                 const std::vector<std::string>& arguments,
                                 const std::filesystem::path& workspaceCwd,
                                 Callbacks callbacks) {
    if (executable.empty() || m_impl->running.load() || m_impl->started) {
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(m_impl->stateMutex);
        m_impl->callbacks = std::move(callbacks);
        m_impl->currentSessionId.clear();
        m_impl->readBuffer.clear();
        m_impl->pendingRequests.clear();
        m_impl->pendingPermissions.clear();
        m_impl->promptInFlight = false;
    }
#ifdef _WIN32
    std::wstring wideExecutable;
    if (!utf8ToWide(executable, wideExecutable)) {
        m_impl->reportError("ACP executable path is not valid UTF-8.");
        return false;
    }

    SECURITY_ATTRIBUTES security{};
    security.nLength = sizeof(security);
    security.bInheritHandle = TRUE;
    HANDLE childStdin = INVALID_HANDLE_VALUE;
    HANDLE parentStdin = INVALID_HANDLE_VALUE;
    HANDLE parentStdout = INVALID_HANDLE_VALUE;
    HANDLE childStdout = INVALID_HANDLE_VALUE;
    if (!CreatePipe(&childStdin, &parentStdin, &security, 0) ||
        !CreatePipe(&parentStdout, &childStdout, &security, 0)) {
        if (childStdin != INVALID_HANDLE_VALUE) CloseHandle(childStdin);
        if (parentStdin != INVALID_HANDLE_VALUE) CloseHandle(parentStdin);
        if (parentStdout != INVALID_HANDLE_VALUE) CloseHandle(parentStdout);
        if (childStdout != INVALID_HANDLE_VALUE) CloseHandle(childStdout);
        m_impl->reportError("Could not create ACP adapter stdio pipes.");
        return false;
    }
    (void)SetHandleInformation(parentStdin, HANDLE_FLAG_INHERIT, 0);
    (void)SetHandleInformation(parentStdout, HANDLE_FLAG_INHERIT, 0);

    HANDLE childStderr = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                     &security, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (childStderr == INVALID_HANDLE_VALUE) {
        CloseHandle(childStdin);
        CloseHandle(parentStdin);
        CloseHandle(parentStdout);
        CloseHandle(childStdout);
        m_impl->reportError("Could not redirect ACP adapter stderr.");
        return false;
    }

    std::wstring argumentPart;
    for (const auto& argument : arguments) {
        std::wstring wideArgument;
        if (!utf8ToWide(argument, wideArgument)) {
            CloseHandle(childStdin);
            CloseHandle(parentStdin);
            CloseHandle(parentStdout);
            CloseHandle(childStdout);
            CloseHandle(childStderr);
            m_impl->reportError("ACP argument is not valid UTF-8.");
            return false;
        }
        argumentPart.push_back(L' ');
        argumentPart += quoteArgument(wideArgument);
    }
    std::wstring executableLower = wideExecutable;
    std::transform(executableLower.begin(), executableLower.end(), executableLower.begin(),
                   [](wchar_t ch) { return static_cast<wchar_t>(std::towlower(ch)); });
    const bool isBatch = executableLower.size() >= 4 &&
                         (executableLower.substr(executableLower.size() - 4) == L".cmd" ||
                          executableLower.substr(executableLower.size() - 4) == L".bat");
    const std::wstring commandLine = isBatch
        ? L"cmd.exe /d /s /c \"\"" + wideExecutable + L"\"" + argumentPart + L"\""
        : quoteArgument(wideExecutable) + argumentPart;
    std::vector<wchar_t> mutableCommand(commandLine.begin(), commandLine.end());
    mutableCommand.push_back(L'\0');

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = childStdin;
    startup.hStdOutput = childStdout;
    startup.hStdError = childStderr;
    PROCESS_INFORMATION processInfo{};
    const std::wstring workingDirectory = workspaceCwd.empty() ? L"" : workspaceCwd.wstring();
    const BOOL created = CreateProcessW(
        isBatch ? nullptr : wideExecutable.c_str(), mutableCommand.data(), nullptr, nullptr, TRUE,
        CREATE_NO_WINDOW, nullptr, workingDirectory.empty() ? nullptr : workingDirectory.c_str(),
        &startup, &processInfo);

    CloseHandle(childStdin);
    CloseHandle(childStdout);
    CloseHandle(childStderr);
    if (!created) {
        CloseHandle(parentStdin);
        CloseHandle(parentStdout);
        m_impl->reportError("Could not start ACP adapter (Windows error " +
                            std::to_string(GetLastError()) + ").");
        return false;
    }

    m_impl->stdinWrite = parentStdin;
    m_impl->stdoutRead = parentStdout;
    m_impl->process = processInfo.hProcess;
    CloseHandle(processInfo.hThread);
    m_impl->started = true;
    m_impl->stopping.store(false);
    m_impl->running.store(true);
    m_impl->reader = std::thread([impl = m_impl.get()] {
        char buffer[8192];
        for (;;) {
            DWORD bytesRead = 0;
            if (!ReadFile(impl->stdoutRead, buffer, sizeof(buffer), &bytesRead, nullptr) ||
                bytesRead == 0) {
                break;
            }
            impl->consumeBytes(buffer, bytesRead);
            if (!impl->running.load()) {
                break;
            }
        }
        impl->handleUpdateAfterExit();
    });
    m_impl->beginSession(workspaceCwd);
    return true;
#else
    (void)arguments;
    (void)workspaceCwd;
    m_impl->reportError("The Antigravity ACP process transport is supported on Windows only.");
    return false;
#endif
}

bool AntigravityAcpClient::prompt(const std::string& text) {
    std::string session;
    {
        std::lock_guard<std::mutex> lock(m_impl->stateMutex);
        if (!m_impl->running.load() || m_impl->currentSessionId.empty() ||
            m_impl->promptInFlight) {
            return false;
        }
        m_impl->promptInFlight = true;
        session = m_impl->currentSessionId;
    }
    const bool sent = m_impl->sendRequest(
        "session/prompt",
        {{"sessionId", session}, {"prompt", Json::array({{{"type", "text"}, {"text", text}}})}},
        [impl = m_impl.get()](const Json& response) {
            std::string reason;
            {
                std::lock_guard<std::mutex> lock(impl->stateMutex);
                impl->promptInFlight = false;
            }
            if (response.contains("error")) {
                impl->reportError("ACP session/prompt failed: " +
                                  response["error"].value("message", "unknown error"));
                return;
            }
            const Json result = response.value("result", Json::object());
            reason = result.value("stopReason", "");
            std::function<void(const std::string&)> callback;
            {
                std::lock_guard<std::mutex> lock(impl->stateMutex);
                callback = impl->callbacks.onPromptComplete;
            }
            impl->invoke(callback, reason);
        });
    if (!sent) {
        std::lock_guard<std::mutex> lock(m_impl->stateMutex);
        m_impl->promptInFlight = false;
    }
    return sent;
}

bool AntigravityAcpClient::replyPermission(const Json& requestId,
                                          PermissionDecision decision) {
    std::string kind;
    switch (decision) {
    case PermissionDecision::AllowOnce: kind = "allow_once"; break;
    case PermissionDecision::AllowAlways: kind = "allow_always"; break;
    case PermissionDecision::DenyOnce: kind = "reject_once"; break;
    case PermissionDecision::DenyAlways: kind = "reject_always"; break;
    }

    Impl::PendingPermission pending;
    {
        std::lock_guard<std::mutex> lock(m_impl->stateMutex);
        const auto it = m_impl->pendingPermissions.find(idKey(requestId));
        if (it == m_impl->pendingPermissions.end()) {
            return false;
        }
        const auto option = it->second.optionIdsByKind.find(kind);
        if (option == it->second.optionIdsByKind.end()) {
            return false;
        }
        pending = it->second;
        m_impl->pendingPermissions.erase(it);
    }
    const std::string optionId = pending.optionIdsByKind[kind];
    return m_impl->writeJson({
        {"jsonrpc", "2.0"},
        {"id", pending.requestId},
        {"result", {{"outcome", {{"outcome", "selected"}, {"optionId", optionId}}}}}
    });
}

void AntigravityAcpClient::stop() {
    if (!m_impl || !m_impl->started) {
        return;
    }
    bool cancelPrompt = false;
    std::string session;
    {
        std::lock_guard<std::mutex> lock(m_impl->stateMutex);
        cancelPrompt = m_impl->promptInFlight && !m_impl->currentSessionId.empty();
        session = m_impl->currentSessionId;
    }
    if (cancelPrompt && m_impl->running.load()) {
        (void)m_impl->writeJson({
            {"jsonrpc", "2.0"},
            {"method", "session/cancel"},
            {"params", {{"sessionId", session}}}
        });
    }
    m_impl->stopping.store(true);
    m_impl->running.store(false);
#ifdef _WIN32
    {
        std::lock_guard<std::mutex> lock(m_impl->writeMutex);
        if (m_impl->stdinWrite != INVALID_HANDLE_VALUE) {
            CloseHandle(m_impl->stdinWrite);
            m_impl->stdinWrite = INVALID_HANDLE_VALUE;
        }
    }
    if (m_impl->process != INVALID_HANDLE_VALUE) {
        DWORD wait = WaitForSingleObject(m_impl->process, 0);
        if (wait == WAIT_TIMEOUT) {
            (void)TerminateProcess(m_impl->process, 0);
            (void)WaitForSingleObject(m_impl->process, 2000);
        }
    }
    if (m_impl->reader.joinable()) {
        (void)CancelSynchronousIo(m_impl->reader.native_handle());
        m_impl->reader.join();
    }
    if (m_impl->stdoutRead != INVALID_HANDLE_VALUE) {
        CloseHandle(m_impl->stdoutRead);
        m_impl->stdoutRead = INVALID_HANDLE_VALUE;
    }
    if (m_impl->process != INVALID_HANDLE_VALUE) {
        CloseHandle(m_impl->process);
        m_impl->process = INVALID_HANDLE_VALUE;
    }
#endif
    m_impl->failPendingRequests("ACP client stopped.");
    {
        std::lock_guard<std::mutex> lock(m_impl->stateMutex);
        m_impl->pendingPermissions.clear();
        m_impl->currentSessionId.clear();
        m_impl->promptInFlight = false;
    }
    m_impl->started = false;
}

bool AntigravityAcpClient::isRunning() const noexcept {
    return m_impl && m_impl->running.load();
}

std::string AntigravityAcpClient::sessionId() const {
    std::lock_guard<std::mutex> lock(m_impl->stateMutex);
    return m_impl->currentSessionId;
}

} // namespace hela::ai
