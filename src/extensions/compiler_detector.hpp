#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace hela::ext {

/// One compiler/toolchain discovered on this machine.
struct CompilerInfo {
    std::string id;                    // stable id: "cl", "clang", "gcc", "rustc", "clangd", ...
    std::string name;                  // human-readable: "Clang (clang++)"
    std::string language;              // primary language id: "cpp", "rust", ...
    std::vector<std::string> languages; // every language id this tool serves
    std::string executable;            // absolute path when available
    std::string version;               // parsed version (may be empty when probing failed)
    std::string source;                // "PATH", "Visual Studio", "install locations", "not found"
    std::string kind = "compiler";     // compiler | runtime | sdk | lsp | linter | formatter | build | tool
    std::vector<std::string> args;     // launch arguments (e.g. LSP servers: {"--stdio"})
    bool available = false;
};

/// Scans PATH and the usual install locations for language toolchains and reports
/// the executable paths and versions to the extension manager and its extensions.
/// All public methods are thread-safe.
class CompilerDetector {
public:
    CompilerDetector();

    /// Runs a full scan of the known compiler catalog. When `probeVersions` is
    /// true each located compiler is executed with its version arguments.
    void refresh(bool probeVersions = true);

    /// Snapshot of the last scan.
    std::vector<CompilerInfo> results() const;
    std::optional<CompilerInfo> find(const std::string& id) const;
    std::optional<CompilerInfo> findForLanguage(const std::string& language) const;
    std::string executableFor(const std::string& id) const;
    size_t availableCount() const;

    /// Locates an executable by bare name on PATH (with platform suffixes).
    static std::string findOnPath(const std::string& name);

    /// Locates a tool for extensions (cached; e.g. "clangd", "cargo", "git").
    std::string locateExecutable(const std::string& name);

    uint64_t generation() const { return m_generation.load(std::memory_order_acquire); }

private:
    mutable std::mutex m_mutex;
    std::vector<CompilerInfo> m_results;
    std::atomic<uint64_t> m_generation{0};
};

} // namespace hela::ext
