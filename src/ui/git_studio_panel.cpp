#include "ui/git_studio_panel.hpp"
#include "core/notifications.hpp"
#include "ui/ui_utils.hpp"

#include <algorithm>
#include <utility>

namespace hela::ui {

namespace {
void invokeCallback(Rid /*btn*/, void* userData) {
    auto* fn = static_cast<std::function<void()>*>(userData);
    if (fn && *fn) {
        (*fn)();
    }
}

std::string clippedOutput(const std::string& text, size_t limit = 240) {
    std::string out = text;
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' ')) {
        out.pop_back();
    }
    if (out.size() > limit) {
        out.resize(limit);
        out += "...";
    }
    return out;
}
} // namespace

GitStudioPanel::GitStudioPanel(git::GitService& git,
                               std::function<void(const std::filesystem::path&)> onOpenFile,
                               std::function<void()> onRepoChanged)
    : m_git(git)
    , m_onOpenFile(std::move(onOpenFile))
    , m_onRepoChanged(std::move(onRepoChanged)) {
    m_root = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(m_root, 6.0f);
    Rwidget_set_clipping(m_root, R_TRUE);

    // Branch & remote toolbar (wrapping rows keep buttons visible at narrow widths)
    m_branchLabel = makeWrappedLabel("git: (no repo)");
    Rwidget_add_child(m_root, m_branchLabel);

    Rid topBar = Rwidget_create(R_WIDGET_WRAP_BOX);
    Rpanel_set_spacing(topBar, 4.0f);
    Rwidget_add_child(m_root, topBar);

    Rid refreshBtn = Rbutton_create("Refresh");
    Rbutton_set_clicked_callback(refreshBtn, [](Rid, void* ud) {
        static_cast<GitStudioPanel*>(ud)->refresh();
    }, this);
    Rwidget_add_child(topBar, refreshBtn);

    Rid remoteRow = Rwidget_create(R_WIDGET_WRAP_BOX);
    Rpanel_set_spacing(remoteRow, 4.0f);
    Rwidget_add_child(m_root, remoteRow);

    Rid fetchBtn = Rbutton_create("Fetch");
    Rbutton_set_clicked_callback(fetchBtn, [](Rid, void* ud) {
        static_cast<GitStudioPanel*>(ud)->runRemoteCommand("Fetch", "fetch --all --prune", "Fetched remotes");
    }, this);
    Rwidget_add_child(remoteRow, fetchBtn);

    Rid pullBtn = Rbutton_create("Pull");
    Rbutton_set_clicked_callback(pullBtn, [](Rid, void* ud) {
        static_cast<GitStudioPanel*>(ud)->runRemoteCommand("Pull", "pull", "Pulled latest");
    }, this);
    Rwidget_add_child(remoteRow, pullBtn);

    Rid pushBtn = Rbutton_create("Push");
    Rbutton_set_clicked_callback(pushBtn, [](Rid, void* ud) {
        static_cast<GitStudioPanel*>(ud)->runRemoteCommand("Push", "push", "Pushed to remote");
    }, this);
    Rwidget_add_child(remoteRow, pushBtn);

    // Commit composer
    m_commitInput = Rwidget_create(R_WIDGET_TEXT_INPUT);
    Rtext_input_set_placeholder(m_commitInput, "Commit message...");
    Rwidget_add_child(m_root, m_commitInput);

    Rid commitRow = Rwidget_create(R_WIDGET_WRAP_BOX);
    Rpanel_set_spacing(commitRow, 4.0f);
    Rwidget_add_child(m_root, commitRow);

    Rid stageAllBtn = Rbutton_create("Stage All");
    Rbutton_set_clicked_callback(stageAllBtn, [](Rid, void* ud) {
        auto* self = static_cast<GitStudioPanel*>(ud);
        if (!self->m_git.stageAll(self->m_workspaceDir)) {
            self->reportGitError("Stage All", "could not stage the working tree");
            return;
        }
        Rlabel_set_text(self->m_feedbackLabel, "Staged all changes");
        self->refresh();
        if (self->m_onRepoChanged) self->m_onRepoChanged();
    }, this);
    Rwidget_add_child(commitRow, stageAllBtn);

    Rid commitBtn = Rbutton_create("Commit");
    Rbutton_set_clicked_callback(commitBtn, [](Rid, void* ud) {
        auto* self = static_cast<GitStudioPanel*>(ud);
        const char* msg = Rtext_input_get_text(self->m_commitInput);
        std::string err;
        if (self->m_git.commit(self->m_workspaceDir, msg ? msg : "", &err)) {
            Rtext_input_set_text(self->m_commitInput, "");
            Rlabel_set_text(self->m_feedbackLabel, "Committed!");
            self->refresh();
            if (self->m_onRepoChanged) self->m_onRepoChanged();
        } else {
            self->reportGitError("Commit", err.empty() ? "commit failed" : err);
        }
    }, this);
    Rwidget_add_child(commitRow, commitBtn);

    m_feedbackLabel = makeWrappedLabel("");
    Rwidget_add_child(m_root, m_feedbackLabel);

    // Scrollable Changes + Visual Commit Graph + GitHub Actions
    Rid mainScroll = Rwidget_create(R_WIDGET_SCROLL_BOX);
    Rslot_set_fill(mainScroll, 1.0f);
    configureHiddenScroll(mainScroll);
    Rwidget_add_child(m_root, mainScroll);

    Rid contentBox = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(contentBox, 8.0f);
    Rwidget_set_clipping(contentBox, R_TRUE);
    Rwidget_add_child(mainScroll, contentBox);

    Rwidget_add_child(contentBox, makeWrappedLabel("Changes & Staging"));
    m_changesBox = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(m_changesBox, 3.0f);
    Rwidget_add_child(contentBox, m_changesBox);

    Rwidget_add_child(contentBox, makeWrappedLabel("Visual Commit Graph"));
    m_graphWidget = Rwidget_create(R_WIDGET_CUSTOM);
    Rcustom_set_paint_callback(m_graphWidget, &GitStudioPanel::onGraphPaint, this);
    Rcustom_set_measure_callback(m_graphWidget, &GitStudioPanel::onGraphMeasure, this);
    Rwidget_add_child(contentBox, m_graphWidget);

    Rwidget_add_child(contentBox, makeWrappedLabel("GitHub Actions (gh run list)"));
    m_runsBox = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(m_runsBox, 3.0f);
    Rwidget_add_child(contentBox, m_runsBox);
}

void GitStudioPanel::runRemoteCommand(const std::string& label, const std::string& args,
                                      const std::string& successText) {
    std::string out;
    if (!m_git.runGitCommand(m_workspaceDir, args, &out)) {
        reportGitError(label, out.empty() ? ("git " + args + " failed") : out);
        return;
    }
    Rlabel_set_text(m_feedbackLabel, successText.c_str());
    refresh();
}

void GitStudioPanel::reportGitError(const std::string& action, const std::string& detail) {
    const std::string trimmed = clippedOutput(detail);
    const std::string message = action + " failed: " + (trimmed.empty() ? "unknown error" : trimmed);
    Rlabel_set_text(m_feedbackLabel, message.c_str());
    notifications().post(NotificationSeverity::Error, "Git", action + " failed", trimmed);
}

void GitStudioPanel::setWorkspace(const std::filesystem::path& dir) {
    m_workspaceDir = dir;
    refresh();
}

void GitStudioPanel::refresh() {
    if (m_workspaceDir.empty()) {
        return;
    }

    if (auto branch = m_git.currentBranch(m_workspaceDir)) {
        const std::string text = "Branch: " + *branch;
        Rlabel_set_text(m_branchLabel, text.c_str());
    } else {
        Rlabel_set_text(m_branchLabel, "No Git repository");
    }

    m_changes = m_git.changedFiles(m_workspaceDir);
    m_commits = m_git.recentCommits(m_workspaceDir, 16);
    m_runs = m_git.fetchWorkflowRuns(m_workspaceDir, 6);

    m_rowCallbacks.clear();
    rebuildChangesList();
    rebuildWorkflowRuns();
    Rwidget_invalidate(m_graphWidget);
}

void GitStudioPanel::rebuildChangesList() {
    Rwidget_clear_children(m_changesBox);
    if (m_changes.empty()) {
        Rwidget_add_child(m_changesBox, makeWrappedLabel("Working tree clean"));
        return;
    }

    const size_t limit = std::min<size_t>(m_changes.size(), 30);
    m_rowCallbacks.reserve(m_rowCallbacks.size() + limit * 2 + m_runs.size());

    for (size_t i = 0; i < limit; ++i) {
        const auto& ch = m_changes[i];
        Rid row = Rwidget_create(R_WIDGET_HBOX);
        Rpanel_set_spacing(row, 4.0f);
        Rwidget_add_child(m_changesBox, row);

        std::string badge = ch.staged ? "[S] " : (ch.untracked ? "[?] " : "[M] ");
        Rid fileBtn = Rbutton_create((badge + ch.path).c_str());
        Rslot_set_fill(fileBtn, 1.0f);
        m_rowCallbacks.push_back([this, rel = ch.path]() {
            if (m_onOpenFile) {
                m_onOpenFile(m_workspaceDir / rel);
            }
        });
        Rbutton_set_clicked_callback(fileBtn, &invokeCallback, &m_rowCallbacks.back());
        Rwidget_add_child(row, fileBtn);

        Rid toggleBtn = Rbutton_create(ch.staged ? "-" : "+");
        m_rowCallbacks.push_back([this, rel = ch.path, staged = ch.staged]() {
            const bool ok = staged ? m_git.unstageFile(m_workspaceDir, rel)
                                   : m_git.stageFile(m_workspaceDir, rel);
            if (!ok) {
                reportGitError(staged ? "Unstage" : "Stage", rel);
            }
            refresh();
            if (m_onRepoChanged) m_onRepoChanged();
        });
        Rbutton_set_clicked_callback(toggleBtn, &invokeCallback, &m_rowCallbacks.back());
        Rwidget_add_child(row, toggleBtn);
    }
}

void GitStudioPanel::rebuildWorkflowRuns() {
    Rwidget_clear_children(m_runsBox);
    if (m_runs.empty()) {
        Rwidget_add_child(m_runsBox, makeWrappedLabel("No GitHub Actions runs (or gh CLI offline)"));
        return;
    }

    for (const auto& run : m_runs) {
        const std::string icon = (run.conclusion == "success") ? "[OK] "
                                 : (run.conclusion == "failure" ? "[FAIL] " : "[..] ");
        const std::string label = icon + run.workflowName + ": " + run.title + " (" + run.branch + ")";
        Rid btn = Rbutton_create(label.c_str());
        m_rowCallbacks.push_back([url = run.url]() {
            if (!url.empty()) {
                Ropen_url(url.c_str());
            }
        });
        Rbutton_set_clicked_callback(btn, &invokeCallback, &m_rowCallbacks.back());
        Rwidget_add_child(m_runsBox, btn);
    }
}

void GitStudioPanel::onGraphPaint(Rid /*widget*/, RPainter* painter, float width, float height, void* userData) {
    if (auto* self = static_cast<GitStudioPanel*>(userData)) {
        self->paintGraph(painter, width, height);
    }
}

void GitStudioPanel::onGraphMeasure(Rid /*widget*/, float* width, float* height, void* userData) {
    auto* self = static_cast<GitStudioPanel*>(userData);
    if (width) *width = 240.0f;
    if (height) {
        const size_t n = self ? std::max<size_t>(self->m_commits.size(), 1) : 1;
        *height = static_cast<float>(n) * 26.0f + 12.0f;
    }
}

void GitStudioPanel::paintGraph(RPainter* painter, float width, float height) {
    if (!painter || width <= 0.0f || height <= 0.0f) {
        return;
    }

    Rdraw_rect(painter, 0.0f, 0.0f, width, height, 4.0f, 0.05f, 0.065f, 0.09f, 0.95f);
    Rdraw_push_clip_rect(painter, 0.0f, 0.0f, width, height);

    Rid font = Rfont_get_monospace();
    const float rowH = 26.0f;
    const float laneX = 16.0f;

    for (size_t i = 0; i < m_commits.size(); ++i) {
        const float cy = 14.0f + static_cast<float>(i) * rowH;
        const bool isMerge = m_commits[i].parentOids.size() > 1;
        const float nodeX = laneX + (isMerge ? 10.0f : 0.0f);

        if (i + 1 < m_commits.size()) {
            const float nextY = cy + rowH;
            Rdraw_line(painter, nodeX, cy, laneX, nextY, 2.0f, 0.30f, 0.70f, 0.90f, 0.75f);
            if (isMerge) {
                Rdraw_line(painter, laneX, cy, nodeX, cy, 1.5f, 0.75f, 0.45f, 0.95f, 0.75f);
            }
        }

        // Commit node
        if (i == 0) {
            Rdraw_circle(painter, nodeX, cy, 5.0f, 0.35f, 0.90f, 1.0f, 1.0f);
        } else if (isMerge) {
            Rdraw_circle(painter, nodeX, cy, 4.5f, 0.80f, 0.45f, 1.0f, 0.95f);
        } else {
            Rdraw_circle(painter, nodeX, cy, 4.0f, 0.45f, 0.78f, 0.95f, 0.90f);
        }

        const std::string line = m_commits[i].shortOid + " " + m_commits[i].summary;
        Rdraw_text(painter, font, 12.0f, 34.0f, cy - 7.0f, line.c_str(), 0.82f, 0.90f, 0.96f, 0.95f);
    }

    Rdraw_pop_clip_rect(painter);
}

} // namespace hela::ui
