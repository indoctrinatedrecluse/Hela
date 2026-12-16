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

struct GitFileChange {
    std::string path;
    bool staged = false;
    bool unstaged = false;
    bool untracked = false;
    bool deleted = false;
};

struct GitCommitInfo {
    std::string oid;
    std::string shortOid;
    std::vector<std::string> parentOids;
    std::string summary;
    std::string author;
    int64_t timestamp = 0;
};

struct WorkflowRunInfo {
    uint64_t id = 0;
    std::string workflowName;
    std::string title;
    std::string branch;
    std::string status;
    std::string conclusion;
    std::string url;
};

struct BlameInfo {
    std::string author;
    std::string commitShort;
};

/// libgit2 + git/gh CLI service for repository discovery, branch, status,
/// staging, commits, commit graph revwalk, blame, line diffs, and GitHub Actions runs.
class GitService {
public:
    GitService();
    ~GitService();

    GitService(const GitService&) = delete;
    GitService& operator=(const GitService&) = delete;

    std::optional<std::string> currentBranch(const std::filesystem::path& path) const;
    std::optional<GitStatusSummary> status(const std::filesystem::path& path) const;
    std::vector<GitFileChange> changedFiles(const std::filesystem::path& path) const;

    bool stageFile(const std::filesystem::path& repoPath, const std::string& relPath) const;
    bool unstageFile(const std::filesystem::path& repoPath, const std::string& relPath) const;
    bool stageAll(const std::filesystem::path& repoPath) const;
    bool commit(const std::filesystem::path& repoPath, const std::string& message, std::string* outError = nullptr) const;

    std::vector<GitCommitInfo> recentCommits(const std::filesystem::path& repoPath, size_t maxCount = 24) const;

    bool runGitCommand(const std::filesystem::path& repoPath, const std::string& args, std::string* outOutput = nullptr) const;
    std::vector<WorkflowRunInfo> fetchWorkflowRuns(const std::filesystem::path& repoPath, size_t limit = 8) const;

    std::optional<BlameInfo> blameLine(const std::filesystem::path& repoPath,
                                       const std::filesystem::path& filePath,
                                       int line1Based) const;
    std::vector<LineDiff> lineDiff(const std::filesystem::path& repoPath,
                                   const std::filesystem::path& filePath) const;
};

} // namespace hela::git
