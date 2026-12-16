#pragma once

#include "git/git_service.hpp"

#include <Raven.h>

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace hela::ui {

/// Visual Git & GitHub Studio panel (branch/remotes, staging, commit composer,
/// visual commit graph, and GitHub Actions workflow runs).
class GitStudioPanel {
public:
    GitStudioPanel(git::GitService& git,
                   std::function<void(const std::filesystem::path&)> onOpenFile,
                   std::function<void()> onRepoChanged);

    Rid widget() const { return m_root; }
    void setWorkspace(const std::filesystem::path& dir);
    void refresh();

private:
    static void onGraphPaint(Rid widget, RPainter* painter, float width, float height, void* userData);
    static void onGraphMeasure(Rid widget, float* width, float* height, void* userData);

    void paintGraph(RPainter* painter, float width, float height);
    void rebuildChangesList();
    void rebuildWorkflowRuns();
    void runRemoteCommand(const std::string& label, const std::string& args,
                          const std::string& successText);
    void reportGitError(const std::string& action, const std::string& detail);

    git::GitService& m_git;
    std::function<void(const std::filesystem::path&)> m_onOpenFile;
    std::function<void()> m_onRepoChanged;

    std::filesystem::path m_workspaceDir;
    Rid m_root = R_INVALID_ID;
    Rid m_branchLabel = R_INVALID_ID;
    Rid m_feedbackLabel = R_INVALID_ID;
    Rid m_commitInput = R_INVALID_ID;
    Rid m_changesBox = R_INVALID_ID;
    Rid m_graphWidget = R_INVALID_ID;
    Rid m_runsBox = R_INVALID_ID;

    std::vector<git::GitFileChange> m_changes;
    std::vector<git::GitCommitInfo> m_commits;
    std::vector<git::WorkflowRunInfo> m_runs;
    std::vector<std::function<void()>> m_rowCallbacks;
};

} // namespace hela::ui
