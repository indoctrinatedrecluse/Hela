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
        return {0.98f, 0.48f, 0.44f};
    case 2:
        return {0.98f, 0.80f, 0.42f};
    case 3:
        return {0.66f, 0.84f, 0.98f};
    default:
        return {0.72f, 0.76f, 0.82f};
    }
}

} // namespace

ProblemsPanel::ProblemsPanel() {
    m_root = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(m_root, 6.0f);
    Rwidget_set_clipping(m_root, R_TRUE);

    Rid header = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(header, 6.0f);
    Rwidget_add_child(m_root, header);

    Rid title = makeWrappedLabel("Problems");
    Rslot_set_fill(title, 1.0f);
    Rwidget_add_child(header, title);

    Rid refreshBtn = Rbutton_create("Refresh");
    Rbutton_set_clicked_callback(refreshBtn, &ProblemsPanel::onRefreshClicked, this);
    Rwidget_add_child(header, refreshBtn);

    m_summaryLabel = makeWrappedLabel("No active file");
    Rwidget_add_child(m_root, m_summaryLabel);

    m_scroll = Rwidget_create(R_WIDGET_SCROLL_BOX);
    Rslot_set_fill(m_scroll, 1.0f);
    configureHiddenScroll(m_scroll);
    Rwidget_add_child(m_root, m_scroll);

    m_content = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(m_content, 4.0f);
    Rwidget_set_clipping(m_content, R_TRUE);
    Rwidget_add_child(m_scroll, m_content);
}

void ProblemsPanel::onRefreshClicked(Rid /*button*/, void* userData) {
    auto* self = static_cast<ProblemsPanel*>(userData);
    self->m_lastKey.clear(); // next periodic refresh rebuilds the list
}

void ProblemsPanel::refresh(const lsp::LspClient& lsp, const std::filesystem::path& activePath,
                            bool lspRunning, const std::string& lspNote) {
    std::vector<ProblemItem> items;
    std::string key = activePath.generic_string() + "|" + (lspRunning ? "1" : "0") + "|" + lspNote;
    if (lspRunning && !activePath.empty()) {
        const auto diagnostics = lsp.diagnosticsForUri(lsp::LspClient::pathToUri(activePath));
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
            if (a.line != b.line) {
                return a.line < b.line;
            }
            if (a.character != b.character) {
                return a.character < b.character;
            }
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
        Rwidget_add_child(m_content, makeWrappedLabel("Open a file to see its diagnostics."));
        return;
    }

    const std::string filename = activePath.filename().string();
    if (!lspRunning) {
        const std::string note = lspNote.empty() ? "language server is not running"
                                                 : lspNote;
        const std::string summary = "Language server unavailable — " + note;
        Rlabel_set_text(m_summaryLabel, summary.c_str());
        Rwidget_add_child(m_content, makeWrappedLabel(
            "Code diagnostics require a running language server (e.g. clangd for C/C++). "
            "Install one and restart Hela; compiler detection runs automatically."));
        return;
    }

    size_t errors = 0;
    size_t warnings = 0;
    for (const auto& item : items) {
        if (item.severity == 1) {
            ++errors;
        } else if (item.severity == 2) {
            ++warnings;
        }
    }

    std::string summary = filename;
    if (items.empty()) {
        summary += " — no problems";
    } else {
        summary += " — " + std::to_string(items.size()) + " problems";
        if (errors > 0) {
            summary += " · " + std::to_string(errors) + " errors";
        }
        if (warnings > 0) {
            summary += " · " + std::to_string(warnings) + " warnings";
        }
    }
    Rlabel_set_text(m_summaryLabel, summary.c_str());

    if (items.empty()) {
        Rwidget_add_child(m_content, makeWrappedLabel("No problems reported for the active file."));
        return;
    }

    for (const auto& item : items) {
        std::string text = std::to_string(item.line + 1) + ":" + std::to_string(item.character + 1) +
                           "  [" + severityTag(item.severity) + "]  " + item.message;
        Rid label = makeWrappedLabel(text.c_str());
        const SeverityColor color = problemColor(item.severity);
        Rlabel_set_color(label, color.r, color.g, color.b, 1.0f);
        Rwidget_add_child(m_content, label);
    }
}

} // namespace hela::ui
