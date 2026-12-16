#include "git/git_service.hpp"

#include <git2.h>

#include <cstring>

namespace hela::git {

namespace {

git_repository* openRepoForPath(const std::filesystem::path& path) {
    git_buf root = GIT_BUF_INIT;
    if (git_repository_discover(&root, path.string().c_str(), 0, nullptr) != 0) {
        git_buf_dispose(&root);
        return nullptr;
    }
    git_repository* repo = nullptr;
    if (git_repository_open(&repo, root.ptr) != 0) {
        git_buf_dispose(&root);
        return nullptr;
    }
    git_buf_dispose(&root);
    return repo;
}

} // namespace

GitService::GitService() {
    git_libgit2_init();
}

GitService::~GitService() {
    git_libgit2_shutdown();
}

std::optional<std::string> GitService::currentBranch(const std::filesystem::path& path) const {
    git_repository* repo = openRepoForPath(path);
    if (!repo) {
        return std::nullopt;
    }

    std::optional<std::string> result;
    git_reference* head = nullptr;
    if (git_repository_head(&head, repo) == 0) {
        if (const char* shorthand = git_reference_shorthand(head)) {
            result = std::string(shorthand);
        }
        git_reference_free(head);
    }

    git_repository_free(repo);
    return result;
}

std::optional<GitStatusSummary> GitService::status(const std::filesystem::path& path) const {
    git_repository* repo = openRepoForPath(path);
    if (!repo) {
        return std::nullopt;
    }

    git_status_options opts = GIT_STATUS_OPTIONS_INIT;
    opts.show = GIT_STATUS_SHOW_INDEX_AND_WORKDIR;
    opts.flags = GIT_STATUS_OPT_INCLUDE_UNTRACKED | GIT_STATUS_OPT_RECURSE_UNTRACKED_DIRS;

    git_status_list* list = nullptr;
    if (git_status_list_new(&list, repo, &opts) != 0) {
        git_repository_free(repo);
        return std::nullopt;
    }

    GitStatusSummary summary;
    const size_t count = git_status_list_entrycount(list);
    for (size_t i = 0; i < count; ++i) {
        const git_status_entry* entry = git_status_byindex(list, i);
        if (!entry) {
            continue;
        }
        const unsigned int s = entry->status;
        if (s & GIT_STATUS_WT_NEW) {
            ++summary.untracked;
        }
        if (s & (GIT_STATUS_INDEX_NEW)) {
            ++summary.added;
        }
        if (s & (GIT_STATUS_INDEX_MODIFIED | GIT_STATUS_WT_MODIFIED)) {
            ++summary.modified;
        }
        if (s & (GIT_STATUS_INDEX_DELETED | GIT_STATUS_WT_DELETED)) {
            ++summary.deleted;
        }
    }

    git_status_list_free(list);
    git_repository_free(repo);
    return summary;
}

std::optional<BlameInfo> GitService::blameLine(const std::filesystem::path& repoPath,
                                               const std::filesystem::path& filePath,
                                               int line1Based) const {
    if (line1Based <= 0) {
        return std::nullopt;
    }
    git_repository* repo = openRepoForPath(repoPath);
    if (!repo) {
        return std::nullopt;
    }

    const char* workdir = git_repository_workdir(repo);
    if (!workdir) {
        git_repository_free(repo);
        return std::nullopt;
    }

    std::error_code ec;
    const auto canonWorkdir = std::filesystem::weakly_canonical(workdir, ec);
    const auto canonFile = std::filesystem::weakly_canonical(filePath, ec);
    const std::string rel = std::filesystem::relative(canonFile, canonWorkdir, ec).generic_string();
    if (ec || rel.empty() || rel.starts_with("..")) {
        git_repository_free(repo);
        return std::nullopt;
    }

    git_blame* blame = nullptr;
    git_blame_options opts = GIT_BLAME_OPTIONS_INIT;
    if (git_blame_file(&blame, repo, rel.c_str(), &opts) != 0) {
        git_repository_free(repo);
        return std::nullopt;
    }

    std::optional<BlameInfo> info;
    if (const git_blame_hunk* hunk = git_blame_get_hunk_byline(blame, static_cast<uint32_t>(line1Based))) {
        BlameInfo bi;
        if (hunk->final_signature && hunk->final_signature->name) {
            bi.author = hunk->final_signature->name;
        }
        char oidBuf[8]{};
        git_oid_tostr(oidBuf, sizeof(oidBuf), &hunk->final_commit_id);
        bi.commitShort = oidBuf;
        info = std::move(bi);
    }

    git_blame_free(blame);
    git_repository_free(repo);
    return info;
}

std::vector<LineDiff> GitService::lineDiff(const std::filesystem::path& repoPath,
                                           const std::filesystem::path& filePath) const {
    std::vector<LineDiff> diffs;
    git_repository* repo = openRepoForPath(repoPath);
    if (!repo) {
        return diffs;
    }

    const char* workdir = git_repository_workdir(repo);
    if (!workdir) {
        git_repository_free(repo);
        return diffs;
    }

    std::error_code ec;
    const std::string rel = std::filesystem::relative(filePath, workdir, ec).generic_string();
    if (ec || rel.empty()) {
        git_repository_free(repo);
        return diffs;
    }

    git_diff_options opts = GIT_DIFF_OPTIONS_INIT;
    char* pathStr = const_cast<char*>(rel.c_str());
    opts.pathspec.strings = &pathStr;
    opts.pathspec.count = 1;

    git_diff* diff = nullptr;
    if (git_diff_index_to_workdir(&diff, repo, nullptr, &opts) != 0) {
        git_repository_free(repo);
        return diffs;
    }

    auto onLine = [](const git_diff_delta*, const git_diff_hunk*, const git_diff_line* line, void* payload) -> int {
        auto* out = static_cast<std::vector<LineDiff>*>(payload);
        if (!line || !out) {
            return 0;
        }
        if (line->origin == GIT_DIFF_LINE_ADDITION && line->new_lineno > 0) {
            out->push_back({line->new_lineno, DiffMark::Added});
        } else if (line->origin == GIT_DIFF_LINE_DELETION && line->old_lineno > 0) {
            out->push_back({line->old_lineno, DiffMark::Deleted});
        }
        return 0;
    };

    git_diff_foreach(diff, nullptr, nullptr, nullptr, onLine, &diffs);
    git_diff_free(diff);
    git_repository_free(repo);
    return diffs;
}

} // namespace hela::git
