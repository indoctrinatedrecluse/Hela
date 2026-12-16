#pragma once

#include "core/config.hpp"
#include "extensions/compiler_detector.hpp"
#include "extensions/conflict_resolver.hpp"

#include <atomic>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace hela::ext {

/// A language parsing / tooling rule contributed by an extension.
struct LanguageRule {
    std::string extensionId;
    std::string languageId;
    std::string displayName;
    std::vector<std::string> aliases;
    std::vector<std::string> extensions; // lowercase, with leading '.'
    std::vector<std::string> filenames;  // lowercase exact file names
    std::string grammar;                 // tree-sitter grammar id ("cpp"); empty = none
    std::string lspLanguageId;           // languageId sent to LSP servers
    std::vector<std::string> compilers;  // compiler ids (see CompilerDetector catalog)
    std::vector<std::string> tools;      // optional tools looked up on PATH
    int priority = 0;
    std::string status;                  // "active", "disabled", "missing compiler: ..."
    bool compilerAvailable = false;
};

/// A language support extension (built-in or loaded from a workspace manifest).
struct ExtensionManifest {
    std::string id;
    std::string name;
    std::string version;
    std::string description;
    std::string author;
    std::filesystem::path directory;
    bool builtin = false;
    bool enabled = true;
    int priority = 0;
    std::vector<LanguageRule> languages;
};

/// Runtime activation state of an extension.
struct ExtensionStatus {
    ExtensionManifest manifest;
    bool active = false;
    std::vector<std::string> missingCompilers;
    std::vector<std::string> missingTools;
    std::vector<std::string> availableCompilers; // "g++ 13.2.0 (C:\...\g++.exe)"
    std::string status;
};

/// Manages language support extensions, their conflict resolution and the
/// compiler detection engine that feeds them executable paths.
///
/// Threading contract: state mutations happen on the UI thread through
/// `drainUi` (driven by Raven's frame callback) or explicit calls; requests
/// from any thread are queued as atomic flags. The compiler scan runs on a
/// worker thread and its results are applied under a generation guard.
class ExtensionManager {
public:
    ExtensionManager();
    ~ExtensionManager();

    ExtensionManager(const ExtensionManager&) = delete;
    ExtensionManager& operator=(const ExtensionManager&) = delete;

    void init(const HelaConfig& config, const std::filesystem::path& workspaceRoot);
    void shutdown();

    /// Processes queued reload / compiler-scan results. Call on the UI thread.
    void drainUi();

    void requestReload();
    void requestCompilerScan(bool probeVersions = true);
    void waitForCompilerScan();
    bool scanInFlight() const { return m_scanRunning.load(std::memory_order_acquire); }

    // ---- queries (thread-safe) ----
    std::optional<LanguageRule> languageForPath(const std::filesystem::path& path) const;
    std::optional<LanguageRule> languageForFilename(const std::string& filename) const;
    std::optional<LanguageRule> languageById(const std::string& languageId) const;
    std::string languageIdForPath(const std::filesystem::path& path) const;
    std::string languageDisplayName(const std::string& languageId) const;
    std::vector<LanguageRule> languages() const;
    std::vector<ExtensionStatus> extensions() const;
    std::vector<ConflictRecord> conflicts() const;
    std::vector<CompilerInfo> compilers() const;
    std::optional<CompilerInfo> compilerForLanguage(const std::string& languageId) const;
    std::string locateTool(const std::string& tool) const;
    std::string statusSummary() const;

    bool setExtensionEnabled(const std::string& id, bool enabled);
    bool isExtensionEnabled(const std::string& id) const;

    uint64_t generation() const { return m_generation.load(std::memory_order_acquire); }
    bool consumeUiDirty();
    /// True once the first compiler scan completed and was applied to the snapshot.
    bool compilersScanned() const;
    const CompilerDetector& detector() const { return m_detector; }

private:
    struct Snapshot;

    std::shared_ptr<const Snapshot> snapshot() const;
    void rebuildSnapshot(bool reloadManifests, bool notifySummary);
    void scanWorker(bool probeVersions);
    std::string resolveToolLocked(const std::string& tool) const;

    mutable std::mutex m_mutex;
    std::shared_ptr<const Snapshot> m_snapshot;
    std::unordered_map<std::string, bool> m_enabledOverrides;
    mutable std::unordered_map<std::string, std::string> m_toolCache;

    CompilerDetector m_detector;
    HelaConfig m_config;
    std::filesystem::path m_workspace;
    std::thread m_scanThread;
    std::atomic<bool> m_scanRunning{false};
    std::atomic<bool> m_rescanRequested{false};
    std::atomic<bool> m_reloadRequested{false};
    std::atomic<bool> m_shuttingDown{false};
    std::atomic<bool> m_uiDirty{false};
    std::atomic<bool> m_initialized{false};
    std::atomic<uint64_t> m_generation{0};
    std::atomic<uint64_t> m_appliedDetectorGeneration{0};
};

} // namespace hela::ext
