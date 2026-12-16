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
    Rpanel_set_spacing(m_root, 8.0f);
    Rwidget_set_clipping(m_root, R_TRUE);

    m_branchLabel = makeMarkdownLabel("**git:** `(no repository)`");
    Rwidget_add_child(m_root, m_branchLabel);

    Rid topBar = Rwidget_create(R_WIDGET_WRAP_BOX);
    Rpanel_set_spacing(topBar, 4.0f);
    Rwidget_add_child(m_root, topBar);

    Rid refreshBtn = makeIconButton("refresh", "Refresh");
    Rbutton_set_clicked_callback(refreshBtn, [](Rid, void* ud) {
        static_cast<GitStudioPanel*>(ud)->refresh();
    }, this);
    Rwidget_add_child(topBar, refreshBtn);

    Rid fetchBtn = makeIconButton("download", "Fetch");
    Rbutton_set_clicked_callback(fetchBtn, [](Rid, void* ud) {
        static_cast<GitStudioPanel*>(ud)->runRemoteCommand("Fetch", "fetch --all --prune", "Fetched remotes");
    }, this);
    Rwidget_add_child(topBar, fetchBtn);

    Rid pullBtn = makeIconButton("arrow-down", "Pull");
    Rbutton_set_clicked_callback(pullBtn, [](Rid, void* ud) {
        static_cast<GitStudioPanel*>(ud)->runRemoteCommand("Pull", "pull", "Pulled latest");
    }, this);
    Rwidget_add_child(topBar, pullBtn);

    Rid pushBtn = makeIconButton("upload", "Push");
    Rbutton_set_clicked_callback(pushBtn, [](Rid, void* ud) {
        static_cast<GitStudioPanel*>(ud)->runRemoteCommand("Push", "push", "Pushed to remote");
    }, this);
    Rwidget_add_child(topBar, pushBtn);

    m_commitInput = Rwidget_create(R_WIDGET_TEXT_INPUT);
    Rtext_input_set_placeholder(m_commitInput, "Commit message...");
    Rwidget_add_child(m_root, m_commitInput);

    Rid commitRow = Rwidget_create(R_WIDGET_WRAP_BOX);
    Rpanel_set_spacing(commitRow, 4.0f);
    Rwidget_add_child(m_root, commitRow);

    Rid stageAllBtn = makeIconButton("check", "Stage All");
    Rbutton_set_clicked_callback(stageAllBtn, [](Rid, void* ud) {
        auto* self = static_cast<GitStudioPanel*>(ud);
        if (!self->m_git.stageAll(self->m_workspaceDir)) {
            self->reportGitError("Stage All", "could not stage the working tree");
            return;
        }
        Rlabel_set_text(self->m_feedbackLabel, "Staged all changes");
        Rlabel_set_color(self->m_feedbackLabel, palette::kSuccess.r, palette::kSuccess.g, palette::kSuccess.b, 1.0f);
        self->refresh();
        if (self->m_onRepoChanged) self->m_onRepoChanged();
    }, this);
    Rwidget_add_child(commitRow, stageAllBtn);

    Rid commitBtn = makeIconButton("save", "Commit");
    Rbutton_set_style(commitBtn, R_BUTTON_PRIMARY);
    Rbutton_set_clicked_callback(commitBtn, [](Rid, void* ud) {
        auto* self = static_cast<GitStudioPanel*>(ud);
        const char* msg = Rtext_input_get_text(self->m_commitInput);
        std::string err;
        if (self->m_git.commit(self->m_workspaceDir, msg ? msg : "", &err)) {
            Rtext_input_set_text(self->m_commitInput, "");
            Rlabel_set_text(self->m_feedbackLabel, "Committed!");
            Rlabel_set_color(self->m_feedbackLabel, palette::kSuccess.r, palette::kSuccess.g, palette::kSuccess.b, 1.0f);
            self->refresh();
            if (self->m_onRepoChanged) self->m_onRepoChanged();
        } else {
            self->reportGitError("Commit", err.empty() ? "commit failed" : err);
        }
    }, this);
    Rwidget_add_child(commitRow, commitBtn);

    m_feedbackLabel = makeWrappedLabel("");
    Rwidget_add_child(m_root, m_feedbackLabel);

    Rid mainScroll = Rwidget_create(R_WIDGET_SCROLL_BOX);
    Rslot_set_fill(mainScroll, 1.0f);
    configureHiddenScroll(mainScroll);
    Rwidget_add_child(m_root, mainScroll);

    Rid contentBox = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(contentBox, 8.0f);
    Rwidget_set_clipping(contentBox, R_TRUE);
    Rwidget_add_child(mainScroll, contentBox);

    Rwidget_add_child(contentBox, makeSectionHeader("file", "Changes & Staging"));
    m_changesBox = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(m_changesBox, 4.0f);
    Rwidget_add_child(contentBox, m_changesBox);

    Rwidget_add_child(contentBox, makeSectionHeader("share", "Visual Commit Graph"));
    m_graphWidget = Rwidget_create(R_WIDGET_CUSTOM);
    Rcustom_set_paint_callback(m_graphWidget, &GitStudioPanel::onGraphPaint, this);
    Rcustom_set_measure_callback(m_graphWidget, &GitStudioPanel::onGraphMeasure, this);
    Rwidget_add_child(contentBox, m_graphWidget);

    Rwidget_add_child(contentBox, makeSectionHeader("play", "GitHub Actions"));
    m_runsBox = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(m_runsBox, 4.0f);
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
    Rlabel_set_color(m_feedbackLabel, palette::kSuccess.r, palette::kSuccess.g, palette::kSuccess.b, 1.0f);
    refresh();
}

void GitStudioPanel::reportGitError(const std::string& action, const std::string& detail) {
    const std::string trimmed = clippedOutput(detail);
    const std::string message = action + " failed: " + (trimmed.empty() ? "unknown error" : trimmed);
    Rlabel_set_text(m_feedbackLabel, message.c_str());
    Rlabel_set_color(m_feedbackLabel, palette::kDanger.r, palette::kDanger.g, palette::kDanger.b, 1.0f);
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
        const std::string text = "**Branch**  `" + mdEscape(*branch) + "`";
        Rlabel_set_text(m_branchLabel, text.c_str());
    } else {
        Rlabel_set_text(m_branchLabel, "**No Git repository**  `git init` to begin tracking this workspace");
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
        Rid card = makeCard(10.0f);
        Rid row = Rwidget_create(R_WIDGET_HBOX);
        Rpanel_set_spacing(row, 8.0f);
        Rid icon = makeIcon("check-circle", 15.0f);
        Rslot_set_valign(icon, R_VALIGN_CENTER);
        Rwidget_add_child(row, icon);
        Rwidget_add_child(row, makeStyledLabel("Working tree clean", "muted"));
        Rwidget_add_child(card, row);
        Rwidget_add_child(m_changesBox, card);
        return;
    }

    const size_t limit = std::min<size_t>(m_changes.size(), 30);
    m_rowCallbacks.reserve(m_rowCallbacks.size() + limit * 2 + m_runs.size());

    for (size_t i = 0; i < limit; ++i) {
        const auto& ch = m_changes[i];
        const char* tag = ch.staged ? "STAGED" : (ch.untracked ? "NEW" : "MODIFIED");
        const Rgb tagColor = ch.staged ? palette::kSuccess
                                       : (ch.untracked ? palette::kFrost : palette::kGold);

        Rid card = makeCard(6.0f, palette::kPanel, palette::kBorder, 8.0f, 0.85f);
        Rid row = Rwidget_create(R_WIDGET_HBOX);
        Rpanel_set_spacing(row, 6.0f);
        Rwidget_add_child(card, row);
        Rwidget_add_child(m_changesBox, card);

        Rid pill = makePill(tag, tagColor, 10.0f);
        Rslot_set_valign(pill, R_VALIGN_CENTER);
        Rwidget_add_child(row, pill);

        Rid fileBtn = Rbutton_create(ch.path.c_str());
        Rbutton_set_style(fileBtn, R_BUTTON_FLAT);
        Rslot_set_fill(fileBtn, 1.0f);
        m_rowCallbacks.push_back([this, rel = ch.path]() {
            if (m_onOpenFile) {
                m_onOpenFile(m_workspaceDir / rel);
            }
        });
        Rbutton_set_clicked_callback(fileBtn, &invokeCallback, &m_rowCallbacks.back());
        Rwidget_add_child(row, fileBtn);

        Rid toggleBtn = Rbutton_create(ch.staged ? "-" : "+");
        Rwidget_set_tooltip(toggleBtn, ch.staged ? "Unstage file" : "Stage file");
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
        Rwidget_add_child(m_runsBox, makeStyledLabel("No GitHub Actions runs (or gh CLI offline)", "dim"));
        return;
    }

    for (const auto& run : m_runs) {
        const bool ok = run.conclusion == "success";
        const bool fail = run.conclusion == "failure";
        const Rgb color = ok ? palette::kSuccess : (fail ? palette::kDanger : palette::kWarning);
        const char* tag = ok ? "PASS" : (fail ? "FAIL" : "PENDING");

        Rid card = makeCard(6.0f, palette::kPanel, color, 8.0f, 0.35f);
        Rid row = Rwidget_create(R_WIDGET_HBOX);
        Rpanel_set_spacing(row, 6.0f);
        Rwidget_add_child(card, row);
        Rwidget_add_child(m_runsBox, card);

        Rid pill = makePill(tag, color, 10.0f);
        Rslot_set_valign(pill, R_VALIGN_CENTER);
        Rwidget_add_child(row, pill);

        const std::string label = run.workflowName + ": " + run.title + " (" + run.branch + ")";
        Rid btn = Rbutton_create(label.c_str());
        Rbutton_set_style(btn, R_BUTTON_FLAT);
        Rslot_set_fill(btn, 1.0f);
        m_rowCallbacks.push_back([url = run.url]() {
            if (!url.empty()) {
                Ropen_url(url.c_str());
            }
        });
        Rbutton_set_clicked_callback(btn, &invokeCallback, &m_rowCallbacks.back());
        Rwidget_add_child(row, btn);
    }
}

void GitStudioPanel::onGraphPaint(Rid /*widget*/, RPainter* painter, float width, float height, void* userData) {
    if (auto* self = static_cast<GitStudioPanel*>(userData)) {
        self->paintGraph(painter, width, height);
    }
}

void GitStudioPanel::onGraphMeasure(Rid /*widget*/, float* width, float* height, void* userData) {
    auto* self = static_cast<GitStudioPanel*>(userData);
    if (width) {
        *width = 240.0f;
    }
    if (height) {
        const size_t n = self ? std::max<size_t>(self->m_commits.size(), 1) : 1;
        *height = static_cast<float>(n) * 26.0f + 20.0f;
    }
}

void GitStudioPanel::paintGraph(RPainter* painter, float width, float height) {
    if (!painter || width <= 0.0f || height <= 0.0f) {
        return;
    }

    // Rounded graph surface with a subtle top sheen
    Rdraw_rect(painter, 0.0f, 0.0f, width, height, 8.0f,
               palette::kObsidian.r, palette::kObsidian.g, palette::kObsidian.b, 0.92f);
    Rdraw_rect_outline(painter, 0.0f, 0.0f, width, height, 8.0f, 1.0f,
                       palette::kBorder.r, palette::kBorder.g, palette::kBorder.b, 0.9f);
    Rdraw_rect(painter, 1.0f, 1.0f, width - 2.0f, 0.52f, 8.0f,
               palette::kBorderBright.r, palette::kBorderBright.g, palette::kBorderBright.b, 0.18f);
    Rdraw_push_clip_rect(painter, 0.0f, 0.0f, width, height);

    if (m_commits.empty()) {
        Rid font = Rfont_get_monospace();
        Rdraw_text(painter, font, 12.0f, 12.0f, 10.0f, "No commits yet", palette::kTextDim.r,
                   palette::kTextDim.g, palette::kTextDim.b, 0.95f);
        Rdraw_pop_clip_rect(painter);
        return;
    }

    Rid font = Rfont_get_monospace();
    const float rowH = 26.0f;
    const float laneX = 16.0f;

    for (size_t i = 0; i < m_commits.size(); ++i) {
        const float cy = 22.0f + static_cast<float>(i) * rowH;
        const bool isMerge = m_commits[i].parentOids.size() > 1;
        const float nodeX = laneX + (isMerge ? 11.0f : 0.0f);

        if (i + 1 < m_commits.size()) {
            const float nextY = cy + rowH;
            Rdraw_line(painter, nodeX, cy, laneX, nextY, 2.0f,
                       palette::kFrost.r, palette::kFrost.g, palette::kFrost.b, 0.72f);
            if (isMerge) {
                Rdraw_line(painter, laneX, cy, nodeX, cy, 1.5f,
                           palette::kGold.r, palette::kGold.g, palette::kGold.b, 0.75f);
            }
        }

        if (i == 0) {
            Rdraw_shadow(painter, nodeX - 6.0f, cy - 6.0f, 12.0f, 12.0f, 6.0f, 8.0f,
                         palette::kGold.r, palette::kGold.g, palette::kGold.b, 0.45f);
            Rdraw_circle(painter, nodeX, cy, 5.0f, palette::kGoldBright.r, palette::kGoldBright.g,
                         palette::kGoldBright.b, 1.0f);
        } else if (isMerge) {
            Rdraw_circle(painter, nodeX, cy, 4.5f, palette::kViolet.r, palette::kViolet.g,
                         palette::kViolet.b, 0.95f);
        } else {
            Rdraw_circle(painter, nodeX, cy, 4.0f, palette::kFrost.r, palette::kFrost.g,
                         palette::kFrost.b, 0.92f);
        }

        const std::string& oid = m_commits[i].shortOid;
        Rdraw_text(painter, font, 11.5f, 34.0f, cy - 7.0f, oid.c_str(),
                   palette::kGold.r, palette::kGold.g, palette::kGold.b, 0.95f);
        const float oidWidth = static_cast<float>(oid.size()) * 7.0f + 8.0f;
        Rdraw_text(painter, font, 12.0f, 34.0f + oidWidth, cy - 7.0f, m_commits[i].summary.c_str(),
                   palette::kText.r, palette::kText.g, palette::kText.b, 0.95f);
    }

    Rdraw_pop_clip_rect(painter);
}

} // namespace hela::ui