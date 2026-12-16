#include "ui/problems_panel.hpp"
#include "ui/ui_utils.hpp"

#include <algorithm>
#include <string>
#include <vector>

namespace hela::ui {

namespace {

struct ProblemItem {
    int line = 0;
    int character = 0;
    int severity = 1;
    std::string message;
};

std::string severityTag(int severity) {
    switch (severity) {
    case 1:
        return "ERROR";
    case 2:
        return "WARN";
    case 3:
        return "INFO";
    default:
        return "HINT";
    }
}

SeverityColor problemColor(int severity) {
    switch (severity) {
    case 1:
        return {palette::kDanger.r, palette::kDanger.g, palette::kDanger.b};
    case 2:
        return {palette::kWarning.r, palette::kWarning.g, palette::kWarning.b};
    case 3:
        return {palette::kFrost.r, palette::kFrost.g, palette::kFrost.b};
    default:
        return {0.72f, 0.76f, 0.82f};
    }
}

} // namespace

ProblemsPanel::ProblemsPanel() {
    m_root = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(m_root, 8.0f);
    Rwidget_set_clipping(m_root, R_TRUE);

    Rid header = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(header, 6.0f);
    Rwidget_add_child(m_root, header);

    Rid title = makeSectionHeader("warning", "Problems");
    Rslot_set_fill(title, 1.0f);
    Rwidget_add_child(header, title);

    Rid refreshBtn = makeIconButton("refresh", "Refresh");
    Rbutton_set_clicked_callback(refreshBtn, &ProblemsPanel::onRefreshClicked, this);
    Rwidget_add_child(header, refreshBtn);

    m_summaryLabel = makeMarkdownLabel("No active file");
    Rwidget_add_child(m_root, m_summaryLabel);

    m_scroll = Rwidget_create(R_WIDGET_SCROLL_BOX);
    Rslot_set_fill(m_scroll, 1.0f);
    configureHiddenScroll(m_scroll);
    Rwidget_add_child(m_root, m_scroll);

    m_content = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(m_content, 6.0f);
    Rwidget_set_clipping(m_content, R_TRUE);
    Rwidget_add_child(m_scroll, m_content);
}

void ProblemsPanel::onRefreshClicked(Rid /*button*/, void* userData) {
    auto* self = static_cast<ProblemsPanel*>(userData);
    self->m_lastKey.clear(); // next periodic refresh rebuilds the list
}

void ProblemsPanel::refresh(const std::vector<lsp::Diagnostic>& diagnostics,
                            const std::filesystem::path& activePath, bool lspRunning,
                            const std::string& lspNote, const std::string& serverName) {
    std::vector<ProblemItem> items;
    std::string key = activePath.generic_string() + "|" + (lspRunning ? "1" : "0") + "|" + lspNote +
                      "|" + serverName;
    if (lspRunning && !activePath.empty()) {
        items.reserve(diagnostics.size());
        for (const auto& diag : diagnostics) {
            ProblemItem item;
            item.line = diag.line;
            item.character = diag.character;
            item.severity = diag.severity;
            item.message = diag.message;
            items.push_back(std::move(item));
        }
        std::sort(items.begin(), items.end(), [](const ProblemItem& a, const ProblemItem& b) {
            if (a.line != b.line) return a.line < b.line;
            if (a.character != b.character) return a.character < b.character;
            return a.severity < b.severity;
        });
        key += "|" + std::to_string(items.size());
        for (const auto& item : items) {
            key += ":" + std::to_string(item.line) + "," + std::to_string(item.character) + "," +
                   std::to_string(item.severity) + "," + item.message;
        }
    }
    if (key == m_lastKey) {
        return;
    }
    m_lastKey = key;

    Rwidget_clear_children(m_content);

    if (activePath.empty()) {
        Rlabel_set_text(m_summaryLabel, "No active file");
        Rid card = makeCard(12.0f);
        Rwidget_add_child(card, makeMarkdownLabel("Open a file to see its diagnostics."));
        Rwidget_add_child(m_content, card);
        return;
    }

    const std::string filename = activePath.filename().string();
    if (!lspRunning) {
        const std::string note = lspNote.empty() ? "language server is not running" : lspNote;
        const std::string summary = "**Language server unavailable** \xe2\x80\x94 " + mdEscape(note);
        Rlabel_set_text(m_summaryLabel, summary.c_str());
        Rid card = makeCard(12.0f, palette::kPanelRaised, palette::kWarning, 10.0f, 0.5f);
        Rwidget_add_child(card, makeMarkdownLabel(
            "Code diagnostics require a running language server (for example `clangd` for C/C++).\n\n"
            "Install one, ensure it is on `PATH`, and restart Hela; compiler detection runs automatically."));
        Rwidget_add_child(m_content, card);
        return;
    }

    size_t errors = 0;
    size_t warnings = 0;
    for (const auto& item : items) {
        if (item.severity == 1) ++errors;
        else if (item.severity == 2) ++warnings;
    }

    std::string summary = "**" + mdEscape(filename) + "**";
    if (!serverName.empty()) {
        summary += "  (`" + mdEscape(serverName) + "`)";
    }
    if (items.empty()) {
        summary += "  \xe2\x80\xa2  no problems";
    } else {
        summary += "  \xe2\x80\xa2  **" + std::to_string(items.size()) + "** problems";
        if (errors > 0) summary += "  \xe2\x80\xa2  **" + std::to_string(errors) + "** errors";
        if (warnings > 0) summary += "  \xe2\x80\xa2  **" + std::to_string(warnings) + "** warnings";
    }
    Rlabel_set_text(m_summaryLabel, summary.c_str());

    if (items.empty()) {
        Rid card = makeCard(12.0f);
        Rid row = Rwidget_create(R_WIDGET_HBOX);
        Rpanel_set_spacing(row, 8.0f);
        Rid icon = makeIcon("check-circle", 16.0f);
        Rslot_set_valign(icon, R_VALIGN_TOP);
        Rwidget_add_child(row, icon);
        Rid label = makeMarkdownLabel("No problems reported for the active file.");
        Rslot_set_fill(label, 1.0f);
        Rwidget_add_child(row, label);
        Rwidget_add_child(card, row);
        Rwidget_add_child(m_content, card);
        return;
    }

    for (const auto& item : items) {
        const SeverityColor c = problemColor(item.severity);
        const Rgb color{c.r, c.g, c.b};
        Rid card = makeCard(9.0f, palette::kPanel, color, 8.0f, 0.36f);
        Rid box = Rwidget_create(R_WIDGET_VBOX);
        Rpanel_set_spacing(box, 3.0f);
        Rwidget_add_child(card, box);
        Rwidget_add_child(m_content, card);

        Rid top = Rwidget_create(R_WIDGET_HBOX);
        Rpanel_set_spacing(top, 6.0f);
        Rwidget_add_child(box, top);

        Rid pill = makePill(severityTag(item.severity).c_str(), color);
        Rwidget_add_child(top, pill);

        const std::string loc = "`" + std::to_string(item.line + 1) + ":" +
                                std::to_string(item.character + 1) + "`";
        Rid locLabel = makeMarkdownLabel(loc.c_str());
        Rslot_set_fill(locLabel, 1.0f);
        Rslot_set_valign(locLabel, R_VALIGN_CENTER);
        Rwidget_add_child(top, locLabel);

        Rid message = makeWrappedLabel(item.message.c_str());
        Rlabel_set_color(message, palette::kText.r, palette::kText.g, palette::kText.b, 1.0f);
        Rwidget_add_child(box, message);
    }
}

} // namespace hela::ui
