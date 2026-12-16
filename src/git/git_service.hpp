#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace hela::git {

enum class DiffMark {
    Added,
    Modified,
    Deleted
};

struct LineDiff {
    int line = 0; // 1-based
    DiffMark mark = DiffMark::Modified;
};

struct GitStatusSummary {
    int modified = 0;
    int added = 0;
    int deleted = 0;
    int untracked = 0;
};

struct BlameInfo {
    std::string author;
    std::string commitShort;
};

/// libgit2 service for repository discovery, branch, status, blame, and line diffs.
class GitService {
public:
    GitService();
    ~GitService();

    GitService(const GitService&) = delete;
    GitService& operator=(const GitService&) = delete;

    std::optional<std::string> currentBranch(const std::filesystem::path& path) const;
    std::optional<GitStatusSummary> status(const std::filesystem::path& path) const;
    std::optional<BlameInfo> blameLine(const std::filesystem::path& repoPath,
                                       const std::filesystem::path& filePath,
                                       int line1Based) const;
    std::vector<LineDiff> lineDiff(const std::filesystem::path& repoPath,
                                   const std::filesystem::path& filePath) const;
};

} // namespace hela::git
