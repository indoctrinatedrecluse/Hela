#include "extensions/conflict_resolver.hpp"

#include <algorithm>
#include <map>

namespace hela::ext {

bool ConflictResolver::outranks(const RuleClaim& a, const RuleClaim& b) {
    if (a.priority != b.priority) {
        return a.priority > b.priority;
    }
    if (a.specificity != b.specificity) {
        return a.specificity > b.specificity;
    }
    return a.ownerId < b.ownerId;
}

std::string ConflictResolver::explain(const RuleClaim& winner, const RuleClaim& loser) {
    std::string reason;
    if (winner.priority != loser.priority) {
        reason = "higher priority (" + std::to_string(winner.priority) + " > " +
                 std::to_string(loser.priority) + ")";
    } else if (winner.specificity != loser.specificity) {
        reason = "more specific rule (" + std::to_string(winner.specificity) + " > " +
                 std::to_string(loser.specificity) + ")";
    } else {
        reason = "deterministic ordering by extension id ('" + winner.ownerId + "' < '" +
                 loser.ownerId + "')";
    }
    return winner.ownerId + " wins over " + loser.ownerId + " — " + reason;
}

ResolutionResult ConflictResolver::resolve(std::vector<RuleClaim> claims) {
    ResolutionResult result;
    const std::vector<RuleClaim> original = claims;

    std::map<std::string, std::vector<RuleClaim>> byPattern;
    for (auto& claim : claims) {
        if (claim.pattern.empty() || claim.ownerId.empty()) {
            continue;
        }
        byPattern[claim.pattern].push_back(std::move(claim));
    }

    for (auto& [pattern, group] : byPattern) {
        std::stable_sort(group.begin(), group.end(), [](const RuleClaim& a, const RuleClaim& b) {
            return outranks(a, b);
        });
        const RuleClaim& winner = group.front();
        result.patterns.push_back(ResolvedRule{pattern, winner});
        for (size_t i = 1; i < group.size(); ++i) {
            const RuleClaim& loser = group[i];
            ConflictRecord record;
            record.scope = "pattern";
            record.subject = pattern;
            record.winner = winner.ownerId;
            record.loser = loser.ownerId;
            record.resolution = explain(winner, loser);
            result.conflicts.push_back(std::move(record));
        }
    }

    // Language-level conflicts: the same language id configured with different
    // grammar / LSP / compiler contracts by different extensions. Every claim is
    // considered, even one whose pattern lost, so inconsistent language
    // definitions are always reported.
    std::map<std::string, std::vector<RuleClaim>> byLanguage;
    for (const auto& claim : original) {
        if (!claim.languageId.empty() && !claim.ownerId.empty()) {
            byLanguage[claim.languageId].push_back(claim);
        }
    }
    for (auto& [languageId, group] : byLanguage) {
        std::stable_sort(group.begin(), group.end(), [](const RuleClaim& a, const RuleClaim& b) {
            return outranks(a, b);
        });
        // One definition per extension: several patterns of the same owner
        // describe the same language contract.
        std::vector<RuleClaim> unique;
        for (const auto& claim : group) {
            bool seen = false;
            for (const auto& existing : unique) {
                if (existing.ownerId == claim.ownerId) {
                    seen = true;
                    break;
                }
            }
            if (!seen) {
                unique.push_back(claim);
            }
        }
        const RuleClaim& winner = unique.front();
        result.languages.push_back(winner);
        for (size_t i = 1; i < unique.size(); ++i) {
            const RuleClaim& other = unique[i];
            const bool sameConfig = other.grammar == winner.grammar &&
                                    other.lspLanguageId == winner.lspLanguageId &&
                                    other.compilers == winner.compilers &&
                                    other.lspServers == winner.lspServers;
            if (sameConfig) {
                continue; // cooperating extensions share one language definition
            }
            ConflictRecord record;
            record.scope = "language";
            record.subject = languageId;
            record.winner = winner.ownerId;
            record.loser = other.ownerId;
            record.resolution = "language '" + languageId + "': " + explain(winner, other) +
                                " (grammar '" + winner.grammar + "' vs '" + other.grammar + "')";
            result.conflicts.push_back(std::move(record));
        }
    }

    return result;
}

} // namespace hela::ext
