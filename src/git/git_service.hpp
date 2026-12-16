#pragma once

#include <filesystem>
#include <optional>
#include <string>

namespace hela::git {

/// Lightweight libgit2 wrapper for repository discovery and branch/status queries.
class GitService {
public:
    GitService();
    ~GitService();

    GitService(const GitService&) = delete;
    GitService& operator=(const GitService&) = delete;

    /// Returns the current branch (or short HEAD oid) if `path` is inside a Git repo.
    std::optional<std::string> currentBranch(const std::filesystem::path& path) const;
};

} // namespace hela::git
