#include "git/git_service.hpp"
#include "core/logger.hpp"

#include <git2.h>
#include <nlohmann/json.hpp>

#include <cstdio>
#include <cstring>
#ifndef _WIN32
#include <sys/wait.h>
#endif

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

std::string runProcessCapture(const std::string& cmd, int* outExitCode = nullptr) {
    std::string output;
    int exitCode = -1;
#ifdef _WIN32
    FILE* pipe = _popen(cmd.c_str(), "r");
#else
    FILE* pipe = popen(cmd.c_str(), "r");
#endif
    if (!pipe) {
        if (outExitCode) {
            *outExitCode = exitCode;
        }
        return output;
    }
    char buf[1024];
    while (std::fgets(buf, sizeof(buf), pipe)) {
        output += buf;
    }
#ifdef _WIN32
    exitCode = _pclose(pipe);
#else
    const int status = pclose(pipe);
    exitCode = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
    if (outExitCode) {
        *outExitCode = exitCode;
    }
    return output;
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
        if (s & GIT_STATUS_INDEX_NEW) {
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

std::vector<GitFileChange> GitService::changedFiles(const std::filesystem::path& path) const {
    std::vector<GitFileChange> files;
    git_repository* repo = openRepoForPath(path);
    if (!repo) {
        return files;
    }

    git_status_options opts = GIT_STATUS_OPTIONS_INIT;
    opts.show = GIT_STATUS_SHOW_INDEX_AND_WORKDIR;
    opts.flags = GIT_STATUS_OPT_INCLUDE_UNTRACKED | GIT_STATUS_OPT_RECURSE_UNTRACKED_DIRS;

    git_status_list* list = nullptr;
    if (git_status_list_new(&list, repo, &opts) != 0) {
        git_repository_free(repo);
        return files;
    }

    const size_t count = git_status_list_entrycount(list);
    files.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        const git_status_entry* entry = git_status_byindex(list, i);
        if (!entry) {
            continue;
        }
        const char* p = entry->head_to_index ? entry->head_to_index->new_file.path
                                             : (entry->index_to_workdir ? entry->index_to_workdir->new_file.path : nullptr);
        if (!p) {
            continue;
        }
        GitFileChange ch;
        ch.path = p;
        const unsigned int s = entry->status;
        ch.staged = (s & (GIT_STATUS_INDEX_NEW | GIT_STATUS_INDEX_MODIFIED | GIT_STATUS_INDEX_DELETED | GIT_STATUS_INDEX_RENAMED)) != 0;
        ch.unstaged = (s & (GIT_STATUS_WT_MODIFIED | GIT_STATUS_WT_DELETED | GIT_STATUS_WT_RENAMED)) != 0;
        ch.untracked = (s & GIT_STATUS_WT_NEW) != 0;
        ch.deleted = (s & (GIT_STATUS_INDEX_DELETED | GIT_STATUS_WT_DELETED)) != 0;
        files.push_back(std::move(ch));
    }

    git_status_list_free(list);
    git_repository_free(repo);
    return files;
}

bool GitService::stageFile(const std::filesystem::path& repoPath, const std::string& relPath) const {
    git_repository* repo = openRepoForPath(repoPath);
    if (!repo) {
        return false;
    }
    git_index* index = nullptr;
    bool ok = false;
    if (git_repository_index(&index, repo) == 0) {
        const std::filesystem::path full = std::filesystem::path(git_repository_workdir(repo)) / relPath;
        int rc = std::filesystem::exists(full)
                     ? git_index_add_bypath(index, relPath.c_str())
                     : git_index_remove_bypath(index, relPath.c_str());
        if (rc == 0 && git_index_write(index) == 0) {
            ok = true;
        }
        git_index_free(index);
    }
    git_repository_free(repo);
    return ok;
}

bool GitService::unstageFile(const std::filesystem::path& repoPath, const std::string& relPath) const {
    git_repository* repo = openRepoForPath(repoPath);
    if (!repo) {
        return false;
    }
    git_object* headObj = nullptr;
    bool ok = false;
    if (git_revparse_single(&headObj, repo, "HEAD") == 0) {
        char* pathPtr = const_cast<char*>(relPath.c_str());
        git_strarray arr{&pathPtr, 1};
        ok = (git_reset_default(repo, headObj, &arr) == 0);
        git_object_free(headObj);
    }
    git_repository_free(repo);
    return ok;
}

bool GitService::stageAll(const std::filesystem::path& repoPath) const {
    git_repository* repo = openRepoForPath(repoPath);
    if (!repo) {
        return false;
    }
    git_index* index = nullptr;
    bool ok = false;
    if (git_repository_index(&index, repo) == 0) {
        char star[] = "*";
        char* starPtr = star;
        git_strarray arr{&starPtr, 1};
        if (git_index_add_all(index, &arr, 0, nullptr, nullptr) == 0 && git_index_write(index) == 0) {
            ok = true;
        }
        git_index_free(index);
    }
    git_repository_free(repo);
    return ok;
}

bool GitService::commit(const std::filesystem::path& repoPath, const std::string& message, std::string* outError) const {
    if (message.empty()) {
        if (outError) {
            *outError = "Commit message cannot be empty";
        }
        return false;
    }
    git_repository* repo = openRepoForPath(repoPath);
    if (!repo) {
        if (outError) {
            *outError = "Repository not found";
        }
        return false;
    }

    git_index* index = nullptr;
    git_oid treeOid{};
    git_tree* tree = nullptr;
    git_signature* sig = nullptr;
    git_object* parentObj = nullptr;
    bool ok = false;

    if (git_repository_index(&index, repo) == 0 &&
        git_index_write_tree(&treeOid, index) == 0 &&
        git_tree_lookup(&tree, repo, &treeOid) == 0 &&
        git_signature_default(&sig, repo) == 0) {
        git_oid commitOid{};
        if (git_revparse_single(&parentObj, repo, "HEAD") == 0) {
            const git_commit* parents[] = {reinterpret_cast<const git_commit*>(parentObj)};
            ok = (git_commit_create(&commitOid, repo, "HEAD", sig, sig, nullptr,
                                    message.c_str(), tree, 1, parents) == 0);
            git_object_free(parentObj);
        } else {
            ok = (git_commit_create(&commitOid, repo, "HEAD", sig, sig, nullptr,
                                    message.c_str(), tree, 0, nullptr) == 0);
        }
    }

    if (!ok && outError) {
        const git_error* err = git_error_last();
        *outError = err ? err->message : "Commit failed";
    }

    if (sig) git_signature_free(sig);
    if (tree) git_tree_free(tree);
    if (index) git_index_free(index);
    git_repository_free(repo);
    return ok;
}

std::vector<GitCommitInfo> GitService::recentCommits(const std::filesystem::path& repoPath, size_t maxCount) const {
    std::vector<GitCommitInfo> commits;
    git_repository* repo = openRepoForPath(repoPath);
    if (!repo) {
        return commits;
    }

    git_revwalk* walk = nullptr;
    if (git_revwalk_new(&walk, repo) != 0) {
        git_repository_free(repo);
        return commits;
    }
    git_revwalk_sorting(walk, GIT_SORT_TOPOLOGICAL | GIT_SORT_TIME);
    git_revwalk_push_head(walk);

    git_oid oid{};
    while (commits.size() < maxCount && git_revwalk_next(&oid, walk) == 0) {
        git_commit* c = nullptr;
        if (git_commit_lookup(&c, repo, &oid) != 0) {
            continue;
        }
        GitCommitInfo info;
        char buf[GIT_OID_HEXSZ + 1]{};
        git_oid_tostr(buf, sizeof(buf), &oid);
        info.oid = buf;
        info.shortOid = info.oid.substr(0, 7);
        if (const char* sum = git_commit_summary(c)) {
            info.summary = sum;
        }
        if (const git_signature* author = git_commit_author(c)) {
            info.author = author->name ? author->name : "";
            info.timestamp = author->when.time;
        }
        const unsigned int pCount = git_commit_parentcount(c);
        for (unsigned int i = 0; i < pCount; ++i) {
            char pBuf[GIT_OID_HEXSZ + 1]{};
            git_oid_tostr(pBuf, sizeof(pBuf), git_commit_parent_id(c, i));
            info.parentOids.emplace_back(pBuf);
        }
        commits.push_back(std::move(info));
        git_commit_free(c);
    }

    git_revwalk_free(walk);
    git_repository_free(repo);
    return commits;
}

bool GitService::runGitCommand(const std::filesystem::path& repoPath, const std::string& args, std::string* outOutput) const {
    const std::string cmd = "git -C \"" + repoPath.string() + "\" " + args + " 2>&1";
    int exitCode = -1;
    const std::string out = runProcessCapture(cmd, &exitCode);
    if (outOutput) {
        *outOutput = out;
    }
    if (exitCode != 0) {
        logger()->debug("git {} failed (exit {}): {}", args, exitCode, out);
    }
    return exitCode == 0;
}

std::vector<WorkflowRunInfo> GitService::fetchWorkflowRuns(const std::filesystem::path& repoPath, size_t limit) const {
    std::vector<WorkflowRunInfo> runs;
    const std::string cmd =
        "cd /d \"" + repoPath.string() + "\" && gh run list --limit " + std::to_string(limit) +
        " --json databaseId,displayTitle,status,conclusion,headBranch,workflowName,url 2>nul";
    const std::string raw = runProcessCapture(cmd);
    if (raw.empty()) {
        return runs;
    }

    try {
        const auto arr = nlohmann::json::parse(raw);
        if (!arr.is_array()) {
            return runs;
        }
        for (const auto& item : arr) {
            WorkflowRunInfo r;
            r.id = item.value("databaseId", uint64_t{0});
            r.title = item.value("displayTitle", "");
            r.status = item.value("status", "");
            r.conclusion = item.value("conclusion", "");
            r.branch = item.value("headBranch", "");
            r.workflowName = item.value("workflowName", "");
            r.url = item.value("url", "");
            runs.push_back(std::move(r));
        }
    } catch (const nlohmann::json::parse_error& err) {
        logger()->debug("gh run list parse skipped: {}", err.what());
    }
    return runs;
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
