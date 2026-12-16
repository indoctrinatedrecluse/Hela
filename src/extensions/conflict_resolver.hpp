#pragma once

#include <string>
#include <vector>

namespace hela::ext {

/// One extension's claim over a file pattern or a language id.
struct RuleClaim {
    std::string ownerId; // extension id
    std::string languageId;
    std::string pattern; // normalized: ".cpp" (suffix) or "cmakelists.txt" (exact filename)
    std::string displayName;
    std::string grammar;
    std::string lspLanguageId;
    std::vector<std::string> compilers;
    std::vector<std::string> tools;
    std::vector<std::string> lspServers;
    int priority = 0;
    int specificity = 0; // higher = more specific (exact filename > longer suffix)
};

struct ConflictRecord {
    std::string scope;   // "pattern" | "language" | "extension"
    std::string subject; // ".cpp", "cpp", "acme.cpp"
    std::string winner;
    std::string loser;
    std::string resolution; // human-readable explanation
};

struct ResolvedRule {
    std::string pattern;
    RuleClaim claim;
};

struct ResolutionResult {
    std::vector<ResolvedRule> patterns; // winning claim per pattern
    std::vector<RuleClaim> languages;   // winning claim per language id
    std::vector<ConflictRecord> conflicts;
};

/// Deterministic conflict resolver for overlapping language parsing rules.
/// Order of precedence (highest first): priority, specificity, lexicographic
/// owner id. Every overlap is recorded so the editor can surface it.
class ConflictResolver {
public:
    static ResolutionResult resolve(std::vector<RuleClaim> claims);
    static bool outranks(const RuleClaim& a, const RuleClaim& b);
    static std::string explain(const RuleClaim& winner, const RuleClaim& loser);
};

} // namespace hela::ext
