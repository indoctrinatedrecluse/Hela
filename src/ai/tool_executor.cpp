#include "ai/tool_executor.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#else
#include <cstdio>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace hela::ai {

namespace {

constexpr size_t kMaxToolFileBytes = 1024 * 1024;
constexpr size_t kMaxToolOutputBytes = 64 * 1024;

std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char ch) {
        return static_cast<char>(std::tolower(ch));
    });
    return text;
}

bool safePath(const std::filesystem::path& root, const std::string& relative,
              std::filesystem::path& result, std::string& error) {
    if (relative.empty()) {
        error = "A non-empty workspace-relative path is required.";
        return false;
    }
    const std::filesystem::path requested(relative);
    if (requested.is_absolute() || requested.has_root_name()) {
        error = "Absolute paths are not allowed; use a path relative to the workspace.";
        return false;
    }
    for (const auto& component : requested) {
        if (component == "..") {
            error = "Paths may not escape the workspace.";
            return false;
        }
    }
    std::error_code ec;
    const auto canonicalRoot = std::filesystem::weakly_canonical(root, ec);
    if (ec) {
        error = "Could not resolve the workspace root: " + ec.message();
        return false;
    }
    result = std::filesystem::weakly_canonical(canonicalRoot / requested, ec);
    if (ec) {
        error = "Could not resolve the requested workspace path: " + ec.message();
        return false;
    }
    auto rootIt = canonicalRoot.begin();
    auto pathIt = result.begin();
    for (; rootIt != canonicalRoot.end(); ++rootIt, ++pathIt) {
        if (pathIt == result.end()) {
            error = "The requested path is outside the workspace.";
            return false;
        }
#ifdef _WIN32
        if (lower(rootIt->string()) != lower(pathIt->string())) {
#else
        if (*rootIt != *pathIt) {
#endif
            error = "The requested path is outside the workspace.";
            return false;
        }
    }
    return true;
}

bool skippedDirectory(const std::filesystem::path& path) {
    const std::string name = lower(path.filename().string());
    return name == ".git" || name == "build" || name == "third_party" ||
           name == "node_modules" || name == ".hela";
}

std::string readLimited(const std::filesystem::path& path, std::string& error) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (!ec && size > kMaxToolFileBytes) {
        error = "The file exceeds the 1 MiB read limit.";
        return {};
    }
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        error = "Could not open the requested file.";
        return {};
    }
    std::string contents((std::istreambuf_iterator<char>(input)),
                         std::istreambuf_iterator<char>());
    if (contents.size() > kMaxToolFileBytes) {
        error = "The file exceeds the 1 MiB read limit.";
        return {};
    }
    return contents;
}

std::vector<std::string> lines(const std::string& text) {
    std::vector<std::string> result;
    std::istringstream input(text);
    std::string line;
    while (std::getline(input, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        result.push_back(line);
    }
    return result;
}

std::string fileDiff(const std::string& path, const std::string& before,
                     const std::string& after) {
    const auto oldLines = lines(before);
    const auto newLines = lines(after);
    std::ostringstream diff;
    diff << "--- a/" << path << "\n+++ b/" << path << "\n@@ -1," << oldLines.size()
         << " +1," << newLines.size() << " @@\n";
    for (const auto& line : oldLines) {
        diff << '-' << line << '\n';
    }
    for (const auto& line : newLines) {
        diff << '+' << line << '\n';
    }
    return diff.str();
}

bool runCommand(const std::string& command, const std::filesystem::path& cwd,
                std::string& output, std::string& error) {
#ifdef _WIN32
    SECURITY_ATTRIBUTES security{};
    security.nLength = sizeof(security);
    security.bInheritHandle = TRUE;
    HANDLE readPipe = INVALID_HANDLE_VALUE;
    HANDLE writePipe = INVALID_HANDLE_VALUE;
    if (!CreatePipe(&readPipe, &writePipe, &security, 0) ||
        !SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0)) {
        error = "Could not create command output pipes.";
        return false;
    }
    STARTUPINFOA startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    startup.hStdOutput = writePipe;
    startup.hStdError = writePipe;
    PROCESS_INFORMATION process{};
    std::string commandLine = "cmd.exe /d /s /c \"" + command + "\"";
    const std::string workingDirectory = cwd.string();
    const BOOL created = CreateProcessA(
        nullptr, commandLine.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW,
        nullptr, workingDirectory.c_str(), &startup, &process);
    CloseHandle(writePipe);
    if (!created) {
        CloseHandle(readPipe);
        error = "Could not start the approved command (Windows error " +
                std::to_string(GetLastError()) + ").";
        return false;
    }
    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits,
                                    sizeof(limits))) {
            AssignProcessToJobObject(job, process.hProcess);
        }
    }
    char buffer[4096];
    bool truncated = false;
    bool timedOut = false;
    const auto started = std::chrono::steady_clock::now();
    for (;;) {
        DWORD available = 0;
        if (PeekNamedPipe(readPipe, nullptr, 0, nullptr, &available, nullptr) && available > 0) {
            DWORD readBytes = 0;
            const DWORD requestSize = std::min<DWORD>(available, sizeof(buffer));
            if (ReadFile(readPipe, buffer, requestSize, &readBytes, nullptr) && readBytes > 0) {
                const size_t remaining = output.size() < kMaxToolOutputBytes
                                             ? kMaxToolOutputBytes - output.size() : 0;
                output.append(buffer, std::min<size_t>(readBytes, remaining));
                truncated = truncated || readBytes > remaining;
            }
        }
        const DWORD wait = WaitForSingleObject(process.hProcess, 50);
        if (wait == WAIT_OBJECT_0) {
            break;
        }
        if (wait != WAIT_TIMEOUT) {
            error = "Could not wait for the command process.";
            break;
        }
        if (std::chrono::steady_clock::now() - started > std::chrono::seconds(30)) {
            timedOut = true;
            if (job) {
                TerminateJobObject(job, 124);
            } else {
                TerminateProcess(process.hProcess, 124);
            }
            WaitForSingleObject(process.hProcess, 2000);
            error = "Command timed out after 30 seconds.";
            break;
        }
    }
    DWORD readBytes = 0;
    while (PeekNamedPipe(readPipe, nullptr, 0, nullptr, &readBytes, nullptr) &&
           readBytes > 0) {
        const DWORD requestSize = std::min<DWORD>(readBytes, sizeof(buffer));
        if (!ReadFile(readPipe, buffer, requestSize, &readBytes, nullptr) || readBytes == 0) {
            break;
        }
        const size_t remaining = output.size() < kMaxToolOutputBytes
                                     ? kMaxToolOutputBytes - output.size() : 0;
        output.append(buffer, std::min<size_t>(readBytes, remaining));
        truncated = truncated || readBytes > remaining;
    }
    DWORD exitCode = 1;
    GetExitCodeProcess(process.hProcess, &exitCode);
    if (truncated) {
        output += "\n[output truncated]";
    }
    CloseHandle(readPipe);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    if (job) {
        CloseHandle(job);
    }
    if (!error.empty()) {
        return false;
    }
    if (timedOut) {
        return false;
    }
    if (exitCode != 0) {
        error = "Command exited with code " + std::to_string(exitCode) + ".";
        return false;
    }
    return true;
#else
    const std::string quotedCwd = "'" + cwd.string() + "'";
    const std::string commandLine = "cd " + quotedCwd + " && " + command + " 2>&1";
    FILE* pipe = popen(commandLine.c_str(), "r");
    if (!pipe) {
        error = "Could not start the approved command.";
        return false;
    }
    char buffer[4096];
    while (fgets(buffer, sizeof(buffer), pipe)) {
        output.append(buffer);
        if (output.size() > kMaxToolOutputBytes) {
            output.resize(kMaxToolOutputBytes);
            output += "\n[output truncated]";
            break;
        }
    }
    const int status = pclose(pipe);
    if (status == -1 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        error = "Command returned a non-zero exit status.";
        return false;
    }
    return true;
#endif
}

std::string percentEncode(const std::string& value) {
    static constexpr char hex[] = "0123456789ABCDEF";
    std::string encoded;
    for (const unsigned char ch : value) {
        if (std::isalnum(ch) || ch == '-' || ch == '_' || ch == '.' || ch == '~') {
            encoded.push_back(static_cast<char>(ch));
        } else {
            encoded.push_back('%');
            encoded.push_back(hex[ch >> 4]);
            encoded.push_back(hex[ch & 0x0f]);
        }
    }
    return encoded;
}

#ifdef _WIN32
std::wstring wide(const std::string& text) {
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
    if (size <= 1) return {};
    std::wstring result(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, result.data(), size);
    result.resize(static_cast<size_t>(size - 1));
    return result;
}

std::string webSearch(const std::string& query, std::string& error) {
    const std::wstring url = wide("https://html.duckduckgo.com/html/?q=" + percentEncode(query));
    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof(parts);
    parts.dwSchemeLength = static_cast<DWORD>(-1);
    parts.dwHostNameLength = static_cast<DWORD>(-1);
    parts.dwUrlPathLength = static_cast<DWORD>(-1);
    parts.dwExtraInfoLength = static_cast<DWORD>(-1);
    if (url.empty() || !WinHttpCrackUrl(url.c_str(), static_cast<DWORD>(url.size()), 0, &parts)) {
        error = "Could not build the web-search request.";
        return {};
    }
    const std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
    const std::wstring path(parts.lpszUrlPath, parts.dwUrlPathLength);
    const std::wstring extra(parts.lpszExtraInfo, parts.dwExtraInfoLength);
    HINTERNET session = WinHttpOpen(L"Hela/0.2.1", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    HINTERNET connection = session ? WinHttpConnect(session, host.c_str(), parts.nPort, 0) : nullptr;
    HINTERNET request = connection ? WinHttpOpenRequest(
        connection, L"GET", (path + extra).c_str(), nullptr, WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : nullptr;
    std::string html;
    if (!request || !WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                                        WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request, nullptr)) {
        error = "Web search could not connect.";
    } else {
        char buffer[8192];
        DWORD count = 0;
        while (WinHttpReadData(request, buffer, sizeof(buffer), &count) && count > 0 &&
               html.size() < 1024 * 1024) {
            html.append(buffer, std::min<size_t>(count, 1024 * 1024 - html.size()));
        }
    }
    if (request) WinHttpCloseHandle(request);
    if (connection) WinHttpCloseHandle(connection);
    if (session) WinHttpCloseHandle(session);
    if (!error.empty()) return {};

    std::ostringstream results;
    size_t position = 0;
    unsigned count = 0;
    while (count < 8 && (position = html.find("class=\"result__a\"", position)) != std::string::npos) {
        const size_t start = html.find('>', position);
        const size_t end = start == std::string::npos ? start : html.find("</a>", start);
        if (start == std::string::npos || end == std::string::npos) break;
        std::string title = html.substr(start + 1, end - start - 1);
        for (size_t tag = title.find('<'); tag != std::string::npos; tag = title.find('<')) {
            const size_t close = title.find('>', tag);
            if (close == std::string::npos) break;
            title.erase(tag, close - tag + 1);
        }
        const size_t hrefStart = html.find("href=\"", position);
        const size_t hrefEnd = hrefStart == std::string::npos ? hrefStart : html.find('"', hrefStart + 6);
        const std::string href = hrefStart == std::string::npos || hrefEnd == std::string::npos
                                     ? std::string() : html.substr(hrefStart + 6, hrefEnd - hrefStart - 6);
        results << "- " << title << (href.empty() ? "" : " — " + href) << '\n';
        position = end + 4;
        ++count;
    }
    return count == 0 ? "No results were returned." : results.str();
}
#else
std::string webSearch(const std::string&, std::string& error) {
    error = "Web search is currently supported on Windows only.";
    return {};
}
#endif

} // namespace

ToolResult ToolExecutor::execute(const std::string& name, const nlohmann::json& arguments,
                                 const std::filesystem::path& workspace) {
    ToolResult result;
    const auto argument = [&arguments](const char* key) {
        return arguments.contains(key) && arguments[key].is_string()
                   ? arguments[key].get<std::string>() : std::string();
    };

    if (name == "list_files") {
        const std::string relative = argument("path");
        std::filesystem::path directory = workspace;
        if (!relative.empty() &&
            !safePath(workspace, relative, directory, result.output)) {
            result.success = false;
            return result;
        }
        std::error_code ec;
        if (!std::filesystem::is_directory(directory, ec)) {
            result.output = "The requested path is not a directory inside the workspace.";
            result.success = false;
            return result;
        }
        unsigned count = 0;
        std::ostringstream listing;
        for (std::filesystem::recursive_directory_iterator it(
                 directory, std::filesystem::directory_options::skip_permission_denied, ec), end;
             it != end && count < 500; it.increment(ec)) {
            if (ec) {
                ec.clear();
                continue;
            }
            if (it->is_directory(ec) && skippedDirectory(it->path())) {
                it.disable_recursion_pending();
                continue;
            }
            listing << std::filesystem::relative(it->path(), workspace, ec).generic_string()
                    << (it->is_directory(ec) ? "/" : "") << '\n';
            ++count;
        }
        result.output = listing.str().empty() ? "No files found." : listing.str();
        result.summary = "Listed workspace files";
        return result;
    }

    if (name == "read_file") {
        std::filesystem::path path;
        if (!safePath(workspace, argument("path"), path, result.output)) {
            result.success = false;
            return result;
        }
        result.output = readLimited(path, result.output);
        result.success = result.output.find("Could not open") != 0 &&
                         result.output.find("The file exceeds") != 0;
        result.summary = "Read " + argument("path");
        return result;
    }

    if (name == "search_workspace") {
        const std::string query = argument("query");
        if (query.empty()) {
            result.output = "Search query may not be empty.";
            result.success = false;
            return result;
        }
        std::filesystem::path root = workspace;
        const std::string relative = argument("path");
        if (!relative.empty() && !safePath(workspace, relative, root, result.output)) {
            result.success = false;
            return result;
        }
        std::error_code ec;
        unsigned files = 0;
        unsigned matches = 0;
        std::ostringstream found;
        for (std::filesystem::recursive_directory_iterator it(
                 root, std::filesystem::directory_options::skip_permission_denied, ec), end;
             it != end && files < 500 && matches < 100; it.increment(ec)) {
            if (ec) {
                ec.clear();
                continue;
            }
            if (it->is_directory(ec) && skippedDirectory(it->path())) {
                it.disable_recursion_pending();
                continue;
            }
            if (!it->is_regular_file(ec)) continue;
            ++files;
            std::string readError;
            const std::string content = readLimited(it->path(), readError);
            if (!readError.empty()) continue;
            std::istringstream input(content);
            std::string line;
            size_t lineNumber = 0;
            while (matches < 100 && std::getline(input, line)) {
                ++lineNumber;
                if (line.find(query) != std::string::npos) {
                    found << std::filesystem::relative(it->path(), workspace, ec).generic_string()
                          << ':' << lineNumber << ": " << line.substr(0, 300) << '\n';
                    ++matches;
                }
            }
        }
        result.output = matches == 0 ? "No matches found." : found.str();
        result.summary = "Searched workspace for " + query;
        return result;
    }

    if (name == "write_file") {
        const std::string relative = argument("path");
        const std::string content = argument("content");
        if (content.size() > kMaxToolFileBytes) {
            result.output = "Writes are limited to 1 MiB per file.";
            result.success = false;
            return result;
        }
        std::filesystem::path path;
        if (!safePath(workspace, relative, path, result.output)) {
            result.success = false;
            return result;
        }
        std::string before;
        std::error_code ec;
        if (std::filesystem::exists(path, ec)) {
            before = readLimited(path, result.output);
            if (!result.output.empty()) {
                result.success = false;
                return result;
            }
        }
        std::filesystem::create_directories(path.parent_path(), ec);
        if (ec) {
            result.output = "Could not create the file's parent directory: " + ec.message();
            result.success = false;
            return result;
        }
        {
            std::ofstream output(path, std::ios::binary | std::ios::trunc);
            if (!output) {
                result.output = "Could not write the requested file.";
                result.success = false;
                return result;
            }
            output.write(content.data(), static_cast<std::streamsize>(content.size()));
            if (!output) {
                result.output = "Could not finish writing the requested file.";
                result.success = false;
                return result;
            }
        }
        result.wroteFile = true;
        result.change = {path, before, content,
                         fileDiff(std::filesystem::relative(path, workspace, ec).generic_string(),
                                  before, content)};
        result.output = "Wrote " + relative + " (" + std::to_string(content.size()) + " bytes).";
        result.summary = "Wrote " + relative;
        return result;
    }

    if (name == "run_command") {
        const std::string command = argument("command");
        if (command.empty()) {
            result.output = "The command may not be empty.";
            result.success = false;
            return result;
        }
        std::string commandError;
        result.success = runCommand(command, workspace, result.output, commandError);
        result.summary = "Command: " + command;
        result.output += commandError.empty() ? "" : "\n" + commandError;
        return result;
    }

    if (name == "web_search") {
        const std::string query = argument("query");
        if (query.empty()) {
            result.output = "Search query may not be empty.";
            result.success = false;
            return result;
        }
        std::string searchError;
        result.output = webSearch(query, searchError);
        result.success = searchError.empty();
        if (!searchError.empty()) {
            result.output = searchError;
        }
        result.summary = "Web search: " + query;
        return result;
    }

    result.output = "Unknown tool: " + name;
    result.success = false;
    return result;
}

std::string ToolExecutor::combinedDiff(const std::vector<WriteChange>& changes) {
    std::string diff;
    for (const auto& change : changes) {
        diff += change.diff;
        if (!diff.empty() && diff.back() != '\n') {
            diff.push_back('\n');
        }
    }
    return diff;
}

std::vector<std::string> ToolExecutor::commandLine(const std::string& command) {
    return {"cmd.exe", "/d", "/s", "/c", command};
}

} // namespace hela::ai
