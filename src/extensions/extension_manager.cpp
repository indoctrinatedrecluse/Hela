#ifdef _MSC_VER
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#endif

#include "extensions/extension_manager.hpp"
#include "core/logger.hpp"
#include "core/notifications.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>

namespace hela::ext {

namespace {

namespace fs = std::filesystem;

std::string lowercase(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

std::string normalizeExtensionSuffix(std::string ext) {
    ext = lowercase(std::move(ext));
    if (!ext.empty() && ext.front() != '.') {
        ext.insert(ext.begin(), '.');
    }
    return ext;
}

std::string normalizeFilename(std::string name) {
    // Strip any directory part and lowercase.
    const size_t slash = name.find_last_of("/\\");
    if (slash != std::string::npos) {
        name = name.substr(slash + 1);
    }
    return lowercase(std::move(name));
}

LanguageRule makeLanguage(const std::string& languageId, const std::string& displayName,
                          std::vector<std::string> extensions, std::vector<std::string> filenames,
                          const std::string& grammar, const std::string& lspLanguageId,
                          std::vector<std::string> compilers, std::vector<std::string> tools) {
    LanguageRule rule;
    rule.languageId = languageId;
    rule.displayName = displayName;
    rule.aliases = {displayName};
    for (auto& ext : extensions) {
        rule.extensions.push_back(normalizeExtensionSuffix(std::move(ext)));
    }
    for (auto& filename : filenames) {
        rule.filenames.push_back(normalizeFilename(std::move(filename)));
    }
    rule.grammar = grammar;
    rule.lspLanguageId = lspLanguageId;
    rule.compilers = std::move(compilers);
    rule.tools = std::move(tools);
    return rule;
}

ExtensionManifest makeBuiltin(const std::string& id, const std::string& name,
                              const std::string& description, int priority,
                              std::vector<LanguageRule> languages) {
    ExtensionManifest manifest;
    manifest.id = id;
    manifest.name = name;
    manifest.version = "1.0.0";
    manifest.description = description;
    manifest.author = "Hela";
    manifest.builtin = true;
    manifest.enabled = true;
    manifest.priority = priority;
    manifest.languages = std::move(languages);
    return manifest;
}

std::vector<ExtensionManifest> builtinManifests() {
    constexpr int kBuiltinPriority = 10;
    std::vector<ExtensionManifest> list;
    list.push_back(makeBuiltin(
        "hela.cpp", "C/C++ Language Support",
        "Tree-sitter C++ parsing, clangd LSP and MSVC/Clang/GCC toolchain detection.",
        kBuiltinPriority,
        {makeLanguage("cpp", "C/C++",
                      {".c", ".h", ".cpp", ".cc", ".cxx", ".hpp", ".hh", ".hxx", ".inl", ".ipp", ".tpp"},
                      {}, "cpp", "cpp", {"cl", "clang", "gcc"}, {"clangd"})}));
    list.push_back(makeBuiltin(
        "hela.python", "Python Language Support",
        "Python file recognition, LSP configuration and interpreter detection.",
        kBuiltinPriority,
        {makeLanguage("python", "Python", {".py", ".pyw", ".pyi"}, {}, "", "python", {"python"},
                      {"pylsp"})}));
    list.push_back(makeBuiltin(
        "hela.rust", "Rust Language Support",
        "Rust file recognition, rust-analyzer LSP configuration and rustc detection.",
        kBuiltinPriority,
        {makeLanguage("rust", "Rust", {".rs"}, {}, "", "rust", {"rustc"}, {"rust-analyzer"})}));
    list.push_back(makeBuiltin(
        "hela.go", "Go Language Support",
        "Go file recognition, gopls LSP configuration and Go toolchain detection.",
        kBuiltinPriority,
        {makeLanguage("go", "Go", {".go"}, {}, "", "go", {"go"}, {"gopls"})}));
    list.push_back(makeBuiltin(
        "hela.csharp", "C# Language Support",
        "C# file recognition, C# LSP configuration and dotnet SDK detection.",
        kBuiltinPriority,
        {makeLanguage("csharp", "C#", {".cs"}, {}, "", "csharp", {"dotnet"}, {"omnisharp"})}));
    list.push_back(makeBuiltin(
        "hela.java", "Java Language Support",
        "Java file recognition, jdtls configuration and JDK javac detection.",
        kBuiltinPriority,
        {makeLanguage("java", "Java", {".java"}, {}, "", "java", {"javac"}, {"jdtls"})}));
    list.push_back(makeBuiltin(
        "hela.javascript", "JavaScript / TypeScript Language Support",
        "JavaScript and TypeScript file recognition, LSP configuration and Node.js detection.",
        kBuiltinPriority,
        {makeLanguage("javascript", "JavaScript / TypeScript",
                      {".js", ".mjs", ".cjs", ".jsx", ".ts", ".tsx"}, {}, "", "typescript",
                      {"node"}, {"typescript-language-server"})}));
    list.push_back(makeBuiltin(
        "hela.zig", "Zig Language Support",
        "Zig file recognition, zls configuration and zig compiler detection.",
        kBuiltinPriority,
        {makeLanguage("zig", "Zig", {".zig"}, {}, "", "zig", {"zig"}, {"zls"})}));
    return list;
}

std::string jsonString(const nlohmann::json& obj, const char* const* keys, size_t keyCount,
                       const std::string& fallback = {}) {
    if (!obj.is_object()) {
        return fallback;
    }
    for (size_t i = 0; i < keyCount; ++i) {
        auto it = obj.find(keys[i]);
        if (it != obj.end() && it->is_string()) {
            return it->get<std::string>();
        }
    }
    return fallback;
}

std::vector<std::string> jsonStringArray(const nlohmann::json& obj, const char* const* keys,
                                         size_t keyCount) {
    std::vector<std::string> out;
    if (!obj.is_object()) {
        return out;
    }
    for (size_t i = 0; i < keyCount; ++i) {
        auto it = obj.find(keys[i]);
        if (it == obj.end() || !it->is_array()) {
            continue;
        }
        for (const auto& item : *it) {
            if (item.is_string()) {
                out.push_back(item.get<std::string>());
            }
        }
        if (!out.empty()) {
            break;
        }
    }
    return out;
}

struct LoadOutcome {
    std::vector<ExtensionManifest> manifests;
    std::vector<ConflictRecord> extensionConflicts;
    std::vector<std::string> warnings;
    size_t externalCount = 0;
};

bool parseManifestFile(const fs::path& path, ExtensionManifest& manifest, std::string& error) {
    std::ifstream in(path, std::ios::in | std::ios::binary);
    if (!in) {
        error = "could not open manifest";
        return false;
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();

    nlohmann::json doc;
    try {
        doc = nlohmann::json::parse(buffer.str());
    } catch (const nlohmann::json::parse_error& err) {
        error = std::string("invalid JSON: ") + err.what();
        return false;
    }
    if (!doc.is_object()) {
        error = "manifest root must be a JSON object";
        return false;
    }

    static const char* const kIdKeys[] = {"id"};
    static const char* const kNameKeys[] = {"name", "displayName", "display_name"};
    static const char* const kVersionKeys[] = {"version"};
    static const char* const kDescriptionKeys[] = {"description"};
    static const char* const kAuthorKeys[] = {"author", "publisher"};

    manifest = ExtensionManifest{};
    manifest.id = jsonString(doc, kIdKeys, 1);
    if (manifest.id.empty()) {
        error = "missing required string field 'id'";
        return false;
    }
    manifest.name = jsonString(doc, kNameKeys, 3, manifest.id);
    manifest.version = jsonString(doc, kVersionKeys, 1, "0.0.0");
    manifest.description = jsonString(doc, kDescriptionKeys, 1);
    manifest.author = jsonString(doc, kAuthorKeys, 2, "unknown");
    manifest.directory = path.parent_path();
    manifest.builtin = false;
    manifest.priority = 0;
    if (auto it = doc.find("priority"); it != doc.end() && it->is_number_integer()) {
        manifest.priority = it->get<int>();
    }
    manifest.enabled = true;
    if (auto it = doc.find("enabled"); it != doc.end() && it->is_boolean()) {
        manifest.enabled = it->get<bool>();
    }

    const auto langIt = doc.find("languages");
    if (langIt != doc.end() && langIt->is_array()) {
        for (const auto& entry : *langIt) {
            if (!entry.is_object()) {
                continue;
            }
            static const char* const kLangIdKeys[] = {"id"};
            static const char* const kDisplayKeys[] = {"displayName", "display_name", "name"};
            static const char* const kAliasesKeys[] = {"aliases"};
            static const char* const kExtKeys[] = {"extensions", "suffixes"};
            static const char* const kFileKeys[] = {"filenames", "files"};
            static const char* const kGrammarKeys[] = {"grammar"};
            static const char* const kLspKeys[] = {"lspLanguageId", "lsp_language_id", "lsp"};
            static const char* const kCompilerKeys[] = {"compilers"};
            static const char* const kToolKeys[] = {"tools", "requiredTools", "required_tools"};

            LanguageRule rule;
            rule.languageId = lowercase(jsonString(entry, kLangIdKeys, 1));
            if (rule.languageId.empty()) {
                continue;
            }
            rule.displayName = jsonString(entry, kDisplayKeys, 3, rule.languageId);
            rule.aliases = jsonStringArray(entry, kAliasesKeys, 1);
            if (rule.aliases.empty()) {
                rule.aliases.push_back(rule.displayName);
            }
            for (auto ext : jsonStringArray(entry, kExtKeys, 2)) {
                const std::string normalized = normalizeExtensionSuffix(std::move(ext));
                if (normalized.size() > 1) {
                    rule.extensions.push_back(normalized);
                }
            }
            for (auto name : jsonStringArray(entry, kFileKeys, 2)) {
                const std::string normalized = normalizeFilename(std::move(name));
                if (!normalized.empty()) {
                    rule.filenames.push_back(normalized);
                }
            }
            rule.grammar = jsonString(entry, kGrammarKeys, 1);
            rule.lspLanguageId = jsonString(entry, kLspKeys, 3, rule.languageId);
            rule.compilers = jsonStringArray(entry, kCompilerKeys, 1);
            rule.tools = jsonStringArray(entry, kToolKeys, 3);
            if (rule.extensions.empty() && rule.filenames.empty()) {
                continue;
            }
            manifest.languages.push_back(std::move(rule));
        }
    }
    return true;
}

int compareVersions(const std::string& a, const std::string& b) {
    auto parts = [](const std::string& text) {
        std::vector<int> out;
        std::string current;
        for (char c : text) {
            if (std::isdigit(static_cast<unsigned char>(c))) {
                current.push_back(c);
            } else if (!current.empty()) {
                out.push_back(std::atoi(current.c_str()));
                current.clear();
            }
        }
        if (!current.empty()) {
            out.push_back(std::atoi(current.c_str()));
        }
        return out;
    };
    const auto pa = parts(a);
    const auto pb = parts(b);
    for (size_t i = 0; i < std::max(pa.size(), pb.size()); ++i) {
        const int va = i < pa.size() ? pa[i] : 0;
        const int vb = i < pb.size() ? pb[i] : 0;
        if (va != vb) {
            return va < vb ? -1 : 1;
        }
    }
    return 0;
}

LoadOutcome scanManifests(const HelaConfig& config, const fs::path& workspace,
                          const std::unordered_map<std::string, bool>& overrides) {
    LoadOutcome outcome;
    std::vector<ExtensionManifest> loaded = builtinManifests();

    std::vector<fs::path> roots;
    if (!workspace.empty() && !config.extensionsDirectory.empty()) {
        roots.push_back(workspace / config.extensionsDirectory);
    }
    if (!workspace.empty()) {
        roots.push_back(workspace / ".hela" / "extensions");
    }
    std::error_code ec;
    std::vector<fs::path> uniqueRoots;
    for (const auto& root : roots) {
        const fs::path canonical = fs::weakly_canonical(root, ec);
        const fs::path key = ec ? root.lexically_normal() : canonical;
        if (std::find(uniqueRoots.begin(), uniqueRoots.end(), key) == uniqueRoots.end()) {
            uniqueRoots.push_back(key);
        }
    }

    for (const auto& root : uniqueRoots) {
        ec.clear();
        if (!fs::is_directory(root, ec)) {
            continue;
        }
        std::vector<fs::path> entries;
        for (fs::directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
             !ec && it != end; it.increment(ec)) {
            entries.push_back(it->path());
        }
        std::sort(entries.begin(), entries.end());

        for (const auto& entry : entries) {
            fs::path manifestPath;
            ec.clear();
            if (fs::is_directory(entry, ec)) {
                manifestPath = entry / "extension.json";
            } else if (fs::is_regular_file(entry, ec) &&
                       lowercase(entry.extension().string()) == ".json") {
                manifestPath = entry;
            } else {
                continue;
            }
            ec.clear();
            if (!fs::is_regular_file(manifestPath, ec)) {
                if (manifestPath.has_parent_path() &&
                    fs::is_directory(manifestPath.parent_path(), ec) &&
                    !manifestPath.has_extension()) {
                    continue;
                }
                if (fs::is_directory(entry, ec)) {
                    continue;
                }
            }

            ExtensionManifest parsed;
            std::string error;
            if (!parseManifestFile(manifestPath, parsed, error)) {
                outcome.warnings.push_back("Extension manifest " + manifestPath.string() + ": " +
                                           error);
                continue;
            }

            bool replaced = false;
            for (auto& existing : loaded) {
                if (existing.id != parsed.id) {
                    continue;
                }
                const bool challengerWins =
                    parsed.priority > existing.priority ||
                    (parsed.priority == existing.priority &&
                     compareVersions(parsed.version, existing.version) > 0);
                ConflictRecord record;
                record.scope = "extension";
                record.subject = parsed.id;
                const auto describe = [](const ExtensionManifest& m) {
                    return m.id + "@" + m.version + (m.builtin ? " (built-in)" : " (" + m.directory.string() + ")");
                };
                if (challengerWins) {
                    record.winner = describe(parsed);
                    record.loser = describe(existing);
                    record.resolution = record.winner + " replaces " + record.loser +
                                        " (priority " + std::to_string(parsed.priority) + ", version " +
                                        parsed.version + ")";
                    existing = parsed;
                } else {
                    record.winner = describe(existing);
                    record.loser = describe(parsed);
                    record.resolution = record.winner + " kept over " + record.loser +
                                        " (duplicate extension id)";
                }
                outcome.extensionConflicts.push_back(std::move(record));
                replaced = true;
                break;
            }
            if (!replaced) {
                loaded.push_back(std::move(parsed));
                ++outcome.externalCount;
            }
        }
    }

    for (auto& manifest : loaded) {
        if (auto it = overrides.find(manifest.id); it != overrides.end()) {
            manifest.enabled = it->second;
        }
    }
    outcome.manifests = std::move(loaded);
    return outcome;
}

} // namespace

struct ExtensionManager::Snapshot {
    std::vector<ExtensionManifest> manifests;
    std::vector<ExtensionStatus> extensions;
    std::vector<LanguageRule> languages;
    std::unordered_map<std::string, LanguageRule> byPattern;
    std::vector<ConflictRecord> conflicts;
    std::vector<CompilerInfo> compilers;
    std::vector<std::string> warnings;
    std::string summary;
};

namespace {

LanguageRule ruleFromClaim(const RuleClaim& claim, const ExtensionManifest& manifest) {
    LanguageRule rule;
    rule.extensionId = claim.ownerId;
    rule.languageId = claim.languageId;
    rule.displayName = claim.displayName.empty() ? claim.languageId : claim.displayName;
    rule.grammar = claim.grammar;
    rule.lspLanguageId = claim.lspLanguageId.empty() ? claim.languageId : claim.lspLanguageId;
    rule.compilers = claim.compilers;
    rule.tools = claim.tools;
    rule.priority = claim.priority;
    for (const auto& declared : manifest.languages) {
        if (declared.languageId != claim.languageId) {
            continue;
        }
        rule.aliases = declared.aliases;
        rule.extensions = declared.extensions;
        rule.filenames = declared.filenames;
        break;
    }
    return rule;
}

std::string joinStrings(const std::vector<std::string>& items, const std::string& separator) {
    std::string out;
    for (size_t i = 0; i < items.size(); ++i) {
        if (i > 0) {
            out += separator;
        }
        out += items[i];
    }
    return out;
}

std::string describeCompiler(const CompilerInfo& info) {
    std::string text = info.name;
    if (!info.version.empty()) {
        text += " " + info.version;
    }
    if (!info.executable.empty()) {
        text += " (" + info.executable + ")";
    }
    return text;
}

} // namespace

ExtensionManager::ExtensionManager() = default;

ExtensionManager::~ExtensionManager() {
    shutdown();
}

std::shared_ptr<const ExtensionManager::Snapshot> ExtensionManager::snapshot() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_snapshot;
}

void ExtensionManager::init(const HelaConfig& config, const std::filesystem::path& workspaceRoot) {
    bool wasInitialized = false;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_config = config;
        m_workspace = workspaceRoot;
        wasInitialized = m_initialized.load(std::memory_order_acquire);
    }
    m_initialized.store(true, std::memory_order_release);
    m_shuttingDown.store(false, std::memory_order_release);

    if (!config.extensionsEnabled) {
        auto empty = std::make_shared<Snapshot>();
        empty->summary = "Extension system disabled (hela.toml [extensions] enabled = false)";
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_snapshot = empty;
        }
        m_generation.fetch_add(1, std::memory_order_release);
        m_uiDirty.store(true, std::memory_order_release);
        return;
    }

    rebuildSnapshot(true, !config.compilerScanEnabled && !wasInitialized);
    if (config.compilerScanEnabled) {
        requestCompilerScan(true);
    }
}

void ExtensionManager::shutdown() {
    m_shuttingDown.store(true, std::memory_order_release);
    if (m_scanThread.joinable()) {
        m_scanThread.join();
    }
    m_scanRunning.store(false, std::memory_order_release);
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_snapshot.reset();
        m_toolCache.clear();
    }
    m_initialized.store(false, std::memory_order_release);
}

void ExtensionManager::requestReload() {
    m_reloadRequested.store(true, std::memory_order_release);
}

void ExtensionManager::requestCompilerScan(bool probeVersions) {
    if (m_shuttingDown.load(std::memory_order_acquire)) {
        return;
    }
    bool expected = false;
    if (!m_scanRunning.compare_exchange_strong(expected, true)) {
        m_rescanRequested.store(true, std::memory_order_release);
        return;
    }
    if (m_scanThread.joinable()) {
        m_scanThread.join();
    }
    m_scanThread = std::thread([this, probeVersions]() { scanWorker(probeVersions); });
}

void ExtensionManager::waitForCompilerScan() {
    if (!m_scanRunning.load(std::memory_order_acquire)) {
        requestCompilerScan(true);
    }
    if (m_scanThread.joinable()) {
        m_scanThread.join();
    }
    m_scanRunning.store(false, std::memory_order_release);
    drainUi();
}

void ExtensionManager::scanWorker(bool probeVersions) {
    for (;;) {
        m_rescanRequested.store(false, std::memory_order_release);
        m_detector.refresh(probeVersions);
        if (m_rescanRequested.exchange(false, std::memory_order_acq_rel)) {
            continue;
        }
        m_scanRunning.store(false, std::memory_order_release);
        if (m_rescanRequested.load(std::memory_order_acquire)) {
            bool expected = false;
            if (m_scanRunning.compare_exchange_strong(expected, true)) {
                continue;
            }
        }
        break;
    }
}

void ExtensionManager::drainUi() {
    if (!m_initialized.load(std::memory_order_acquire) ||
        m_shuttingDown.load(std::memory_order_acquire)) {
        return;
    }
    const bool reload = m_reloadRequested.exchange(false, std::memory_order_acq_rel);
    const bool compilersChanged =
        m_detector.generation() != m_appliedDetectorGeneration.load(std::memory_order_acquire);
    if (!reload && !compilersChanged) {
        return;
    }
    rebuildSnapshot(reload, compilersChanged);
}

bool ExtensionManager::consumeUiDirty() {
    return m_uiDirty.exchange(false, std::memory_order_acq_rel);
}

bool ExtensionManager::compilersScanned() const {
    const uint64_t detected = m_detector.generation();
    return detected > 0 &&
           detected == m_appliedDetectorGeneration.load(std::memory_order_acquire);
}

void ExtensionManager::rebuildSnapshot(bool reloadManifests, bool notifySummary) {
    auto previous = snapshot();
    HelaConfig config;
    std::filesystem::path workspace;
    std::unordered_map<std::string, bool> overrides;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        config = m_config;
        workspace = m_workspace;
        overrides = m_enabledOverrides;
    }

    auto snap = std::make_shared<Snapshot>();
    LoadOutcome outcome;
    if (reloadManifests || !previous) {
        outcome = scanManifests(config, workspace, overrides);
        snap->manifests = outcome.manifests;
        snap->warnings = outcome.warnings;
        snap->conflicts = outcome.extensionConflicts;
    } else {
        snap->manifests = previous->manifests;
        snap->warnings = previous->warnings;
        for (const auto& record : previous->conflicts) {
            if (record.scope == "extension") {
                snap->conflicts.push_back(record);
            }
        }
    }

    std::unordered_map<std::string, const ExtensionManifest*> byId;
    for (const auto& manifest : snap->manifests) {
        byId[manifest.id] = &manifest;
    }

    std::vector<RuleClaim> claims;
    for (const auto& manifest : snap->manifests) {
        if (!manifest.enabled) {
            continue;
        }
        for (const auto& rule : manifest.languages) {
            RuleClaim base;
            base.ownerId = manifest.id;
            base.languageId = rule.languageId;
            base.displayName = rule.displayName;
            base.grammar = rule.grammar;
            base.lspLanguageId = rule.lspLanguageId.empty() ? rule.languageId : rule.lspLanguageId;
            base.compilers = rule.compilers;
            base.tools = rule.tools;
            base.priority = manifest.priority;
            for (const auto& ext : rule.extensions) {
                RuleClaim claim = base;
                claim.pattern = lowercase(ext);
                claim.specificity = static_cast<int>(claim.pattern.size());
                claims.push_back(std::move(claim));
            }
            for (const auto& filename : rule.filenames) {
                RuleClaim claim = base;
                claim.pattern = normalizeFilename(filename);
                claim.specificity = 1000 + static_cast<int>(claim.pattern.size());
                claims.push_back(std::move(claim));
            }
        }
    }

    const ResolutionResult resolution = ConflictResolver::resolve(std::move(claims));
    for (const auto& record : resolution.conflicts) {
        snap->conflicts.push_back(record);
    }

    snap->compilers = m_detector.results();
    const bool scannedCompilers = m_detector.generation() > 0;

    const auto compilerFor = [&snap](const std::string& id) -> const CompilerInfo* {
        for (const auto& info : snap->compilers) {
            if (info.id == id && info.available) {
                return &info;
            }
        }
        return nullptr;
    };

    for (const auto& claim : resolution.languages) {
        auto manifestIt = byId.find(claim.ownerId);
        LanguageRule rule = manifestIt != byId.end() ? ruleFromClaim(claim, *manifestIt->second)
                                                     : ruleFromClaim(claim, ExtensionManifest{});
        rule.compilerAvailable = rule.compilers.empty();
        for (const auto& id : rule.compilers) {
            if (compilerFor(id)) {
                rule.compilerAvailable = true;
                break;
            }
        }
        if (!scannedCompilers && !rule.compilers.empty()) {
            rule.status = "awaiting compiler scan";
        } else {
            rule.status = rule.compilerAvailable
                              ? "active"
                              : "missing compiler: " + joinStrings(rule.compilers, ", ");
        }
        snap->languages.push_back(rule);
    }

    for (const auto& entry : resolution.patterns) {
        auto manifestIt = byId.find(entry.claim.ownerId);
        LanguageRule rule = manifestIt != byId.end() ? ruleFromClaim(entry.claim, *manifestIt->second)
                                                     : ruleFromClaim(entry.claim, ExtensionManifest{});
        for (const auto& language : snap->languages) {
            if (language.languageId == rule.languageId) {
                rule.compilerAvailable = language.compilerAvailable;
                rule.status = language.status;
                rule.aliases = language.aliases;
                break;
            }
        }
        snap->byPattern[entry.pattern] = std::move(rule);
    }

    size_t activeCount = 0;
    for (const auto& manifest : snap->manifests) {
        ExtensionStatus status;
        status.manifest = manifest;

        std::vector<std::string> declaredCompilers;
        std::vector<std::string> declaredTools;
        for (const auto& rule : manifest.languages) {
            for (const auto& id : rule.compilers) {
                if (std::find(declaredCompilers.begin(), declaredCompilers.end(), id) ==
                    declaredCompilers.end()) {
                    declaredCompilers.push_back(id);
                }
            }
            for (const auto& tool : rule.tools) {
                if (std::find(declaredTools.begin(), declaredTools.end(), tool) == declaredTools.end()) {
                    declaredTools.push_back(tool);
                }
            }
        }
        for (const auto& id : declaredCompilers) {
            if (const CompilerInfo* info = compilerFor(id)) {
                status.availableCompilers.push_back(describeCompiler(*info));
            }
        }
        if (!declaredCompilers.empty() && status.availableCompilers.empty()) {
            status.missingCompilers = declaredCompilers;
        }
        for (const auto& tool : declaredTools) {
            if (locateTool(tool).empty()) {
                status.missingTools.push_back(tool);
            }
        }
        status.active = manifest.enabled && status.missingCompilers.empty();
        if (status.active) {
            ++activeCount;
        }
        if (!manifest.enabled) {
            status.status = "disabled";
        } else if (!scannedCompilers && !declaredCompilers.empty()) {
            status.status = "active (scanning compilers...)";
        } else if (!status.missingCompilers.empty()) {
            status.status = "missing compiler: " + joinStrings(status.missingCompilers, ", ");
        } else if (!status.missingTools.empty()) {
            status.status = "active (tools not found: " + joinStrings(status.missingTools, ", ") + ")";
        } else {
            status.status = "active";
        }
        snap->extensions.push_back(std::move(status));
    }

    size_t availableCompilers = 0;
    for (const auto& info : snap->compilers) {
        if (info.available) {
            ++availableCompilers;
        }
    }
    snap->summary = std::to_string(snap->extensions.size()) + " extensions (" +
                    std::to_string(activeCount) + " active) · " +
                    std::to_string(snap->languages.size()) + " languages · " +
                    std::to_string(snap->conflicts.size()) + " conflicts · " +
                    (scannedCompilers
                         ? std::to_string(availableCompilers) + "/" +
                               std::to_string(snap->compilers.size()) + " compilers detected"
                         : std::string("compiler scan in progress"));

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_snapshot = snap;
    }
    m_appliedDetectorGeneration.store(m_detector.generation(), std::memory_order_release);
    m_generation.fetch_add(1, std::memory_order_release);
    m_uiDirty.store(true, std::memory_order_release);

    // Notify only about problems that were not already reported by the previous snapshot.
    const auto isNewWarning = [&previous](const std::string& warning) {
        return !previous || std::find(previous->warnings.begin(), previous->warnings.end(), warning) ==
                                previous->warnings.end();
    };
    if (reloadManifests || !previous) {
        for (const auto& warning : outcome.warnings) {
            if (isNewWarning(warning)) {
                notifications().post(NotificationSeverity::Warning, "Extensions", warning);
            }
        }
    }
    for (const auto& record : snap->conflicts) {
        bool existed = false;
        if (previous) {
            for (const auto& old : previous->conflicts) {
                if (old.scope == record.scope && old.subject == record.subject &&
                    old.winner == record.winner && old.loser == record.loser) {
                    existed = true;
                    break;
                }
            }
        }
        if (!existed) {
            notifications().post(NotificationSeverity::Warning, "Extensions",
                                 "Conflict on '" + record.subject + "' (" + record.scope + ")",
                                 record.resolution);
        }
    }
    if (notifySummary || !previous) {
        notifications().post(NotificationSeverity::Info, "Extensions", snap->summary);
    }
    logger()->info("Extensions: {}", snap->summary);
}

std::optional<LanguageRule> ExtensionManager::languageForFilename(const std::string& filename) const {
    auto snap = snapshot();
    if (!snap || filename.empty()) {
        return std::nullopt;
    }
    const std::string lower = normalizeFilename(filename);

    // Exact file name rules win over suffix rules.
    if (auto it = snap->byPattern.find(lower); it != snap->byPattern.end() &&
                                               !it->first.empty() && it->first.front() != '.') {
        return it->second;
    }

    const LanguageRule* best = nullptr;
    size_t bestLength = 0;
    for (const auto& [pattern, rule] : snap->byPattern) {
        if (pattern.empty() || pattern.front() != '.') {
            continue;
        }
        if (lower.size() >= pattern.size() &&
            lower.compare(lower.size() - pattern.size(), pattern.size(), pattern) == 0 &&
            pattern.size() >= bestLength) {
            best = &rule;
            bestLength = pattern.size();
        }
    }
    if (best) {
        return *best;
    }
    return std::nullopt;
}

std::optional<LanguageRule> ExtensionManager::languageForPath(const std::filesystem::path& path) const {
    return languageForFilename(path.filename().string());
}

std::optional<LanguageRule> ExtensionManager::languageById(const std::string& languageId) const {
    auto snap = snapshot();
    if (!snap) {
        return std::nullopt;
    }
    for (const auto& rule : snap->languages) {
        if (rule.languageId == languageId) {
            return rule;
        }
    }
    return std::nullopt;
}

std::string ExtensionManager::languageIdForPath(const std::filesystem::path& path) const {
    if (auto rule = languageForPath(path)) {
        return rule->languageId;
    }
    return "plaintext";
}

std::string ExtensionManager::languageDisplayName(const std::string& languageId) const {
    if (auto rule = languageById(languageId)) {
        return rule->displayName.empty() ? languageId : rule->displayName;
    }
    return languageId.empty() ? "Plain Text" : languageId;
}

std::vector<LanguageRule> ExtensionManager::languages() const {
    auto snap = snapshot();
    return snap ? snap->languages : std::vector<LanguageRule>{};
}

std::vector<ExtensionStatus> ExtensionManager::extensions() const {
    auto snap = snapshot();
    return snap ? snap->extensions : std::vector<ExtensionStatus>{};
}

std::vector<ConflictRecord> ExtensionManager::conflicts() const {
    auto snap = snapshot();
    return snap ? snap->conflicts : std::vector<ConflictRecord>{};
}

std::vector<CompilerInfo> ExtensionManager::compilers() const {
    return m_detector.results();
}

std::optional<CompilerInfo> ExtensionManager::compilerForLanguage(const std::string& languageId) const {
    if (auto rule = languageById(languageId)) {
        for (const auto& id : rule->compilers) {
            if (auto info = m_detector.find(id); info && info->available) {
                return info;
            }
        }
    }
    return m_detector.findForLanguage(languageId);
}

std::string ExtensionManager::resolveToolLocked(const std::string& tool) const {
    if (tool.empty()) {
        return {};
    }
    if (auto it = m_toolCache.find(tool); it != m_toolCache.end()) {
        return it->second;
    }
    const std::string path = CompilerDetector::findOnPath(tool);
    m_toolCache.emplace(tool, path);
    return path;
}

std::string ExtensionManager::locateTool(const std::string& tool) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return resolveToolLocked(tool);
}

std::string ExtensionManager::statusSummary() const {
    auto snap = snapshot();
    return snap ? snap->summary : std::string();
}

bool ExtensionManager::setExtensionEnabled(const std::string& id, bool enabled) {
    auto snap = snapshot();
    if (!snap) {
        return false;
    }
    bool found = false;
    for (const auto& status : snap->extensions) {
        if (status.manifest.id == id) {
            found = true;
            break;
        }
    }
    if (!found) {
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_enabledOverrides[id] = enabled;
    }
    m_reloadRequested.store(true, std::memory_order_release);
    return true;
}

bool ExtensionManager::isExtensionEnabled(const std::string& id) const {
    auto snap = snapshot();
    if (!snap) {
        return false;
    }
    for (const auto& status : snap->extensions) {
        if (status.manifest.id == id) {
            return status.manifest.enabled;
        }
    }
    return false;
}

} // namespace hela::ext




