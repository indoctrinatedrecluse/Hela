#ifdef _MSC_VER
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#endif

#include "extensions/compiler_detector.hpp"
#include "core/logger.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cstdio>
#include <sys/wait.h>
#endif

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <regex>
#include <thread>

namespace hela::ext {

namespace {

namespace fs = std::filesystem;

struct CompilerSpec {
    std::string id;
    std::string name;
    std::string language;
    std::vector<std::string> languages;
    std::vector<std::string> executables;
    std::vector<std::string> versionArgs;
    std::vector<std::string> fallbackGlobs;
};

const std::vector<CompilerSpec>& catalog() {
    static const std::vector<CompilerSpec> specs = {
        {"cl", "MSVC cl.exe", "cpp", {"cpp", "c"}, {"cl"},
         {}, // `cl` prints its banner with the version when called without arguments
         {"%ProgramFiles%/Microsoft Visual Studio/2022/*/VC/Tools/MSVC/*/bin/Hostx64/x64/cl.exe",
          "%ProgramFiles%/Microsoft Visual Studio/2019/*/VC/Tools/MSVC/*/bin/Hostx64/x64/cl.exe",
          "%ProgramFiles%/Microsoft Visual Studio/2017/*/VC/Tools/MSVC/*/bin/Hostx64/x64/cl.exe",
          "%ProgramFiles(x86)%/Microsoft Visual Studio/2022/*/VC/Tools/MSVC/*/bin/Hostx64/x64/cl.exe",
          "%ProgramFiles(x86)%/Microsoft Visual Studio/2019/*/VC/Tools/MSVC/*/bin/Hostx64/x64/cl.exe",
          "%ProgramFiles(x86)%/Microsoft Visual Studio/2017/*/VC/Tools/MSVC/*/bin/Hostx64/x64/cl.exe"}},
        {"clang", "Clang (clang++)", "cpp", {"cpp", "c"},
         {"clang++", "clang++-19", "clang++-18", "clang++-17", "clang++-16", "clang++-15", "clang"},
         {"--version"},
         {"%ProgramFiles%/LLVM/bin/clang++.exe", "%ProgramFiles(x86)%/LLVM/bin/clang++.exe",
          "%ProgramFiles%/LLVM/bin/clang.exe", "%ProgramFiles(x86)%/LLVM/bin/clang.exe",
          "%SystemDrive%/msys64/ucrt64/bin/clang++.exe", "%SystemDrive%/msys64/mingw64/bin/clang++.exe",
          "%SystemDrive%/msys64/clang64/bin/clang++.exe"}},
        {"gcc", "GCC (g++)", "cpp", {"cpp", "c"}, {"g++", "c++", "gcc"},
         {"--version"},
         {"%SystemDrive%/msys64/ucrt64/bin/g++.exe", "%SystemDrive%/msys64/mingw64/bin/g++.exe",
          "%SystemDrive%/msys64/mingw32/bin/g++.exe", "C:/MinGW/bin/g++.exe",
          "%ProgramFiles%/CodeBlocks/MinGW/bin/g++.exe"}},
        {"zig", "Zig", "zig", {"zig", "c", "cpp"}, {"zig"}, {"version"},
         {"C:/zig/zig.exe", "%LOCALAPPDATA%/Microsoft/WinGet/Packages/zig*/zig.exe"}},
        {"rustc", "Rust (rustc)", "rust", {"rust"}, {"rustc"}, {"--version"},
         {"%USERPROFILE%/.cargo/bin/rustc.exe"}},
        {"go", "Go", "go", {"go"}, {"go"}, {"version"},
         {"%ProgramFiles%/Go/bin/go.exe", "%ProgramFiles(x86)%/Go/bin/go.exe"}},
        {"dotnet", "dotnet SDK (C#/F#/VB)", "csharp", {"csharp"}, {"dotnet"}, {"--version"},
         {"%ProgramFiles%/dotnet/dotnet.exe", "%ProgramFiles(x86)%/dotnet/dotnet.exe"}},
        {"javac", "JDK javac", "java", {"java"}, {"javac"}, {"-version"},
         {"%JAVA_HOME%/bin/javac.exe", "%ProgramFiles%/Java/*/bin/javac.exe",
          "%ProgramFiles%/Eclipse Adoptium/*/bin/javac.exe",
          "%ProgramFiles%/Microsoft/*/bin/javac.exe"}},
        {"python", "Python", "python", {"python"}, {"python3", "python", "py"}, {"--version"},
         {"%LOCALAPPDATA%/Programs/Python/Python*/python.exe"}},
        {"node", "Node.js", "javascript", {"javascript", "typescript"}, {"node"}, {"--version"},
         {"%ProgramFiles%/nodejs/node.exe"}},
    };
    return specs;
}

std::string lowercase(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

std::string expandEnvironment(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size();) {
        if (text[i] == '%') {
            const size_t close = text.find('%', i + 1);
            if (close != std::string::npos && close > i + 1) {
                const std::string name = text.substr(i + 1, close - i - 1);
                const char* value = std::getenv(name.c_str());
                if (value) {
                    out += value;
                } else {
                    out += text.substr(i, close - i + 1);
                }
                i = close + 1;
                continue;
            }
        }
        out.push_back(text[i]);
        ++i;
    }
    return out;
}

bool wildcardMatch(const std::string& pattern, const std::string& text, bool caseInsensitive) {
    const auto equal = [caseInsensitive](char a, char b) {
        if (!caseInsensitive) {
            return a == b;
        }
        return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
    };
    size_t p = 0, t = 0, star = std::string::npos, mark = 0;
    while (t < text.size()) {
        if (p < pattern.size() && (pattern[p] == '?' || equal(pattern[p], text[t]))) {
            ++p;
            ++t;
        } else if (p < pattern.size() && pattern[p] == '*') {
            star = p++;
            mark = t;
        } else if (star != std::string::npos) {
            p = star + 1;
            t = ++mark;
        } else {
            return false;
        }
    }
    while (p < pattern.size() && pattern[p] == '*') {
        ++p;
    }
    return p == pattern.size();
}

/// Expands a path template that may contain environment variables and `*`
/// wildcards in any component. Files are returned sorted descending so
/// versioned directories yield the newest entry first.
std::vector<std::string> expandGlob(const std::string& rawTemplate, size_t limit = 64) {
    std::vector<std::string> matches;
    const std::string expanded = expandEnvironment(rawTemplate);
    if (expanded.empty()) {
        return matches;
    }

    fs::path templatePath(expanded);
    std::vector<fs::path> current;
    fs::path base;
    auto it = templatePath.begin();
    if (it != templatePath.end()) {
        if (it->has_root_name()) {
            base /= *it;
            ++it;
        }
        if (it != templatePath.end() && it->has_root_directory()) {
            base /= *it;
            ++it;
        }
        if (base.empty()) {
            base = fs::current_path();
        }
    }
    current.push_back(base);

    for (; it != templatePath.end(); ++it) {
        const std::string component = it->string();
        if (component.empty() || component == ".") {
            continue;
        }
        const bool wildcard = component.find('*') != std::string::npos ||
                              component.find('?') != std::string::npos;
        std::vector<fs::path> next;
        for (const auto& dir : current) {
            std::error_code ec;
            if (!wildcard) {
                fs::path candidate = dir / component;
                if (fs::exists(candidate, ec)) {
                    next.push_back(std::move(candidate));
                }
                continue;
            }
            if (!fs::is_directory(dir, ec)) {
                continue;
            }
            for (fs::directory_iterator dirIt(dir, fs::directory_options::skip_permission_denied, ec), end;
                 !ec && dirIt != end; dirIt.increment(ec)) {
                const std::string name = dirIt->path().filename().string();
                if (wildcardMatch(component, name, true)) {
                    next.push_back(dirIt->path());
                }
            }
        }
        std::sort(next.begin(), next.end(), [](const fs::path& a, const fs::path& b) {
            return a.filename().string() > b.filename().string();
        });
        current = std::move(next);
        if (current.empty() || current.size() > limit) {
            break;
        }
    }

    for (const auto& candidate : current) {
        std::error_code ec;
        if (fs::is_regular_file(candidate, ec)) {
            matches.push_back(candidate.string());
            if (matches.size() >= limit) {
                break;
            }
        }
    }
    std::sort(matches.begin(), matches.end(), std::greater<std::string>());
    return matches;
}

struct ProcessResult {
    bool started = false;
    int exitCode = -1;
    std::string output;
};

ProcessResult runProcess(const std::string& exe, const std::vector<std::string>& args, int timeoutMs);

std::string extractVersion(const std::string& output) {
    static const std::regex versionPattern(R"((\d+)\.(\d+)(?:\.(\d+))?)");
    std::smatch match;
    if (std::regex_search(output, match, versionPattern)) {
        return match.str(0);
    }
    return {};
}

std::string versionFromMsvcPath(const std::string& path) {
    const std::string normalized = fs::path(path).generic_string();
    const size_t marker = normalized.find("/MSVC/");
    if (marker == std::string::npos) {
        return {};
    }
    const size_t begin = marker + 6;
    const size_t end = normalized.find('/', begin);
    if (end == std::string::npos || end <= begin) {
        return {};
    }
    return normalized.substr(begin, end - begin);
}

std::string locateVisualStudioCl() {
#ifdef _WIN32
    const std::string vswhere = expandEnvironment(
        "%ProgramFiles(x86)%/Microsoft Visual Studio/Installer/vswhere.exe");
    std::error_code ec;
    if (fs::is_regular_file(vswhere, ec)) {
        const ProcessResult sel = runProcess(
            vswhere,
            {"-latest", "-products", "*", "-requires", "Microsoft.VisualStudio.Component.VC.Tools.x86.x64",
             "-property", "installationPath"},
            2500);
        std::string installPath;
        size_t begin = 0;
        while (begin < sel.output.size() && installPath.empty()) {
            size_t end = sel.output.find_first_of("\r\n", begin);
            if (end == std::string::npos) {
                end = sel.output.size();
            }
            std::string entry = sel.output.substr(begin, end - begin);
            while (!entry.empty() && (entry.front() == ' ' || entry.front() == '\t')) {
                entry.erase(entry.begin());
            }
            while (!entry.empty() && (entry.back() == ' ' || entry.back() == '\t')) {
                entry.pop_back();
            }
            if (!entry.empty()) {
                installPath = entry;
            }
            begin = end + 1;
        }
        if (!installPath.empty()) {
            const auto candidates = expandGlob(installPath + "/VC/Tools/MSVC/*/bin/Hostx64/x64/cl.exe");
            if (!candidates.empty()) {
                return candidates.front();
            }
        }
    }
#endif
    return {};
}

#ifdef _WIN32
ProcessResult runProcess(const std::string& exe, const std::vector<std::string>& args, int timeoutMs) {
    ProcessResult result;
    std::string commandLine = "\"" + exe + "\"";
    for (const auto& arg : args) {
        commandLine += " \"" + arg + "\"";
    }

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE readPipe = INVALID_HANDLE_VALUE;
    HANDLE writePipe = INVALID_HANDLE_VALUE;
    if (!CreatePipe(&readPipe, &writePipe, &sa, 0)) {
        return result;
    }
    SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);
    HANDLE nul = CreateFileA("NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                             OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);

    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdInput = nul != INVALID_HANDLE_VALUE ? nul : GetStdHandle(STD_INPUT_HANDLE);
    si.hStdOutput = writePipe;
    si.hStdError = writePipe;

    PROCESS_INFORMATION pi{};
    std::vector<char> mutableCmd(commandLine.begin(), commandLine.end());
    mutableCmd.push_back('\0');
    const BOOL ok = CreateProcessA(nullptr, mutableCmd.data(), nullptr, nullptr, TRUE,
                                   CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
    CloseHandle(writePipe);
    if (nul != INVALID_HANDLE_VALUE) {
        CloseHandle(nul);
    }
    if (!ok) {
        CloseHandle(readPipe);
        return result;
    }
    result.started = true;

    const auto start = std::chrono::steady_clock::now();
    std::array<char, 4096> buffer{};
    bool timedOut = false;
    for (;;) {
        DWORD available = 0;
        if (PeekNamedPipe(readPipe, nullptr, 0, nullptr, &available, nullptr) && available > 0) {
            DWORD read = 0;
            const DWORD want = std::min<DWORD>(available, static_cast<DWORD>(buffer.size()));
            if (ReadFile(readPipe, buffer.data(), want, &read, nullptr) && read > 0) {
                result.output.append(buffer.data(), read);
                continue;
            }
        }
        if (WaitForSingleObject(pi.hProcess, 10) == WAIT_OBJECT_0) {
            for (;;) {
                DWORD avail = 0;
                if (!PeekNamedPipe(readPipe, nullptr, 0, nullptr, &avail, nullptr) || avail == 0) {
                    break;
                }
                DWORD read = 0;
                const DWORD want = std::min<DWORD>(avail, static_cast<DWORD>(buffer.size()));
                if (!ReadFile(readPipe, buffer.data(), want, &read, nullptr) || read == 0) {
                    break;
                }
                result.output.append(buffer.data(), read);
            }
            break;
        }
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                                 std::chrono::steady_clock::now() - start)
                                 .count();
        if (elapsed > timeoutMs) {
            timedOut = true;
            TerminateProcess(pi.hProcess, 1);
            break;
        }
    }

    if (timedOut) {
        WaitForSingleObject(pi.hProcess, 500);
    }
    DWORD exitCode = 1;
    if (GetExitCodeProcess(pi.hProcess, &exitCode)) {
        result.exitCode = static_cast<int>(exitCode);
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CloseHandle(readPipe);
    return result;
}
#else
ProcessResult runProcess(const std::string& exe, const std::vector<std::string>& args, int /*timeoutMs*/) {
    ProcessResult result;
    std::string command = "\"" + exe + "\"";
    for (const auto& arg : args) {
        command += " \"" + arg + "\"";
    }
    command += " 2>&1";
    FILE* pipe = popen(command.c_str(), "r");
    if (!pipe) {
        return result;
    }
    result.started = true;
    std::array<char, 4096> buffer{};
    while (std::fgets(buffer.data(), static_cast<int>(buffer.size()), pipe)) {
        result.output += buffer.data();
    }
    const int status = pclose(pipe);
    result.exitCode = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    return result;
}
#endif

} // namespace

CompilerDetector::CompilerDetector() = default;

std::string CompilerDetector::findOnPath(const std::string& name) {
    if (name.empty()) {
        return {};
    }
    std::error_code ec;
    fs::path given(name);
    if (given.has_parent_path()) {
        if (fs::is_regular_file(given, ec)) {
            return fs::weakly_canonical(given, ec).string();
        }
        return {};
    }

    const char* pathEnv = std::getenv("PATH");
    if (!pathEnv || !*pathEnv) {
        return {};
    }

#ifdef _WIN32
    const char separator = ';';
    const std::string lower = lowercase(name);
    const bool hasExtension = lower.size() > 4 && lower.substr(lower.size() - 4) == ".exe";
#else
    const char separator = ':';
    const bool hasExtension = true;
#endif

    std::vector<std::string> suffixes;
    suffixes.emplace_back();
    if (!hasExtension) {
#ifdef _WIN32
        suffixes.push_back(".exe");
#endif
    }

    const std::string rawPath(pathEnv);
    size_t begin = 0;
    while (begin <= rawPath.size()) {
        size_t end = rawPath.find(separator, begin);
        if (end == std::string::npos) {
            end = rawPath.size();
        }
        std::string dir = rawPath.substr(begin, end - begin);
        while (dir.size() >= 2 && dir.front() == '"' && dir.back() == '"') {
            dir = dir.substr(1, dir.size() - 2);
        }
        if (!dir.empty()) {
            for (const auto& suffix : suffixes) {
                const fs::path candidate = fs::path(dir) / (name + suffix);
                if (fs::is_regular_file(candidate, ec)) {
                    return fs::weakly_canonical(candidate, ec).string();
                }
            }
        }
        if (end == rawPath.size()) {
            break;
        }
        begin = end + 1;
    }
    return {};
}

void CompilerDetector::refresh(bool probeVersions) {
    std::vector<CompilerInfo> detected;
    detected.reserve(catalog().size());

    for (const auto& spec : catalog()) {
        CompilerInfo info;
        info.id = spec.id;
        info.name = spec.name;
        info.language = spec.language;
        info.languages = spec.languages;
        info.source = "not found";

        std::string executable;
        std::string source;
        if (spec.id == "cl") {
            executable = locateVisualStudioCl();
            if (!executable.empty()) {
                source = "Visual Studio";
            }
        }
        if (executable.empty()) {
            for (const auto& name : spec.executables) {
                executable = findOnPath(name);
                if (!executable.empty()) {
                    source = "PATH";
                    break;
                }
            }
        }
        if (executable.empty()) {
            for (const auto& pattern : spec.fallbackGlobs) {
                const auto matches = expandGlob(pattern);
                if (!matches.empty()) {
                    executable = matches.front();
                    source = "install locations";
                    break;
                }
            }
        }

        if (!executable.empty()) {
            info.available = true;
            info.executable = executable;
            info.source = source;
            if (probeVersions) {
                const ProcessResult probe = runProcess(executable, spec.versionArgs, 3000);
                if (probe.started) {
                    info.version = extractVersion(probe.output);
                }
                if (info.version.empty() && spec.id == "cl") {
                    info.version = versionFromMsvcPath(executable);
                }
            }
        }
        detected.push_back(std::move(info));
    }

    const uint64_t available = static_cast<uint64_t>(
        std::count_if(detected.begin(), detected.end(), [](const CompilerInfo& c) { return c.available; }));
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_results = std::move(detected);
    }
    m_generation.fetch_add(1, std::memory_order_release);
    logger()->info("CompilerDetector: scan complete, {}/{} toolchains available", available,
                   catalog().size());
}

std::vector<CompilerInfo> CompilerDetector::results() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_results;
}

std::optional<CompilerInfo> CompilerDetector::find(const std::string& id) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    for (const auto& info : m_results) {
        if (info.id == id) {
            return info;
        }
    }
    return std::nullopt;
}

std::optional<CompilerInfo> CompilerDetector::findForLanguage(const std::string& language) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    for (const auto& info : m_results) {
        if (!info.available) {
            continue;
        }
        if (info.language == language ||
            std::find(info.languages.begin(), info.languages.end(), language) != info.languages.end()) {
            return info;
        }
    }
    return std::nullopt;
}

std::string CompilerDetector::executableFor(const std::string& id) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    for (const auto& info : m_results) {
        if (info.id == id) {
            return info.executable;
        }
    }
    return {};
}

size_t CompilerDetector::availableCount() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return static_cast<size_t>(
        std::count_if(m_results.begin(), m_results.end(), [](const CompilerInfo& c) { return c.available; }));
}

std::string CompilerDetector::locateExecutable(const std::string& name) {
    return findOnPath(name);
}

} // namespace hela::ext



