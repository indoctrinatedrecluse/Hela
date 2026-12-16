#include "git/git_service.hpp"

#include <git2.h>

namespace hela::git {

GitService::GitService() {
    git_libgit2_init();
}

GitService::~GitService() {
    git_libgit2_shutdown();
}

std::optional<std::string> GitService::currentBranch(const std::filesystem::path& path) const {
    git_buf root = GIT_BUF_INIT;
    if (git_repository_discover(&root, path.string().c_str(), 0, nullptr) != 0) {
        git_buf_dispose(&root);
        return std::nullopt;
    }

    git_repository* repo = nullptr;
    if (git_repository_open(&repo, root.ptr) != 0) {
        git_buf_dispose(&root);
        return std::nullopt;
    }
    git_buf_dispose(&root);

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

} // namespace hela::git
