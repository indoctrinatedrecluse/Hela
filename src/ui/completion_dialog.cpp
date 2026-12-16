#include "ui/completion_dialog.hpp"
#include "search/fuzzy_matcher.hpp"
#include "ui/ui_utils.hpp"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace hela::ui {

namespace {

void onRowClicked(Rid /*button*/, void* userData) {
    auto* fn = static_cast<std::function<void()>*>(userData);
    if (fn && *fn) {
        (*fn)();
    }
}

Rgb sourceColor(const std::string& source, bool isSnippet) {
    if (isSnippet) {
        return palette::kGold;
    }
    if (source == "LSP") {
        return palette::kFrost;
    }
    return palette::kViolet;
}

} // namespace

CompletionDialog::CompletionDialog(Rid window)
    : m_window(window) {}

void CompletionDialog::open(std::vector<CompletionEntry> entries, std::string languageLabel,
                            std::string lspNote, uint64_t requestId, AcceptCallback onAccept) {
    if (m_open || m_window == R_INVALID_ID) {
        return;
    }
    m_entries = std::move(entries);
    m_languageLabel = std::move(languageLabel);
    m_lspNote = std::move(lspNote);
    m_requestId = requestId;
    m_onAccept = std::move(onAccept);
    m_open = true;

    Rid border = Rwidget_create(R_WIDGET_BORDER);
    Rborder_set_background(border, palette::kPanel.r, palette::kPanel.g, palette::kPanel.b, 0.99f);
    Rborder_set_outline(border, 1.0f, palette::kViolet.r, palette::kViolet.g, palette::kViolet.b, 0.7f);
    Rborder_set_corner_radius(border, 14.0f, 14.0f, 14.0f, 14.0f);
    Rborder_set_padding(border, 16.0f, 16.0f, 16.0f, 16.0f);
    Rborder_set_shadow(border, 26.0f, 0.0f, 10.0f);
    Rwidget_set_size(border, 680.0f, 460.0f);
    Rwidget_set_clipping(border, R_TRUE);
    m_root = border;

    Rid vbox = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(vbox, 9.0f);
    Rwidget_add_child(border, vbox);

    Rid header = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(header, 8.0f);
    Rwidget_add_child(vbox, header);

    Rid brand = makePill("MIMIR", palette::kViolet, 10.0f, 0.2f);
    Rslot_set_valign(brand, R_VALIGN_CENTER);
    Rwidget_add_child(header, brand);

    Rid title = makeStyledLabel("Snippets & Completions", "title");
    Rlabel_set_text_size(title, 18.0f);
    Rslot_set_fill(title, 1.0f);
    Rslot_set_valign(title, R_VALIGN_CENTER);
    Rwidget_add_child(header, title);

    if (!m_languageLabel.empty()) {
        Rid langPill = makePill(m_languageLabel.c_str(), palette::kFrost, 10.0f);
        Rslot_set_valign(langPill, R_VALIGN_CENTER);
        Rwidget_add_child(header, langPill);
    }

    Rid closeBtn = makeIconButton("close", "Esc");
    Rbutton_set_style(closeBtn, R_BUTTON_FLAT);
    Rbutton_set_clicked_callback(closeBtn, &CompletionDialog::onCloseClicked, this);
    Rwidget_add_child(header, closeBtn);

    m_input = Rwidget_create(R_WIDGET_TEXT_INPUT);
    Rtext_input_set_placeholder(m_input, "Filter snippets or completions...");
    Rtext_input_set_changed_callback(m_input, &CompletionDialog::onQueryChanged, this);
    Rtext_input_set_committed_callback(m_input, &CompletionDialog::onQueryCommitted, this);
    Rwidget_add_child(vbox, m_input);

    m_status = makeMarkdownLabel("");
    Rwidget_add_child(vbox, m_status);

    Rid scroll = Rwidget_create(R_WIDGET_SCROLL_BOX);
    Rslot_set_fill(scroll, 1.0f);
    configureHiddenScroll(scroll);
    Rwidget_add_child(vbox, scroll);

    m_results = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(m_results, 4.0f);
    Rwidget_set_clipping(m_results, R_TRUE);
    Rwidget_add_child(scroll, m_results);

    Rid footer = makeStyledLabel(
        "Enter inserts the best match  \xc2\xb7  Ctrl+Space opens Mimir  \xc2\xb7  Tab expands a snippet prefix",
        "dim");
    Rwidget_add_child(vbox, footer);

    rebuildResults("");
    Rdialog_open(m_window, m_root, &CompletionDialog::onDialogClosed, this);
    Rwidget_focus(m_input);
}

void CompletionDialog::close() {
    if (m_open && m_root != R_INVALID_ID) {
        Rdialog_close(m_root, 0);
    }
}

void CompletionDialog::onCloseClicked(Rid /*button*/, void* userData) {
    if (auto* self = static_cast<CompletionDialog*>(userData)) {
        self->close();
    }
}

void CompletionDialog::onDialogClosed(Rid /*dialog*/, int /*result*/, void* userData) {
    if (auto* self = static_cast<CompletionDialog*>(userData)) {
        self->m_open = false;
        self->m_root = R_INVALID_ID;
        self->m_input = R_INVALID_ID;
        self->m_status = R_INVALID_ID;
        self->m_results = R_INVALID_ID;
        self->m_entries.clear();
        self->m_filtered.clear();
        self->m_rowActions.clear();
        self->m_onAccept = nullptr;
        self->m_requestId = 0;
    }
}

void CompletionDialog::onQueryChanged(Rid /*input*/, const char* text, void* userData) {
    if (auto* self = static_cast<CompletionDialog*>(userData)) {
        self->rebuildResults(text ? text : "");
    }
}

void CompletionDialog::onQueryCommitted(Rid /*input*/, const char* /*text*/, void* userData) {
    auto* self = static_cast<CompletionDialog*>(userData);
    if (!self || self->m_filtered.empty()) {
        return;
    }
    self->accept(self->m_filtered.front());
}

void CompletionDialog::mergeLspEntries(uint64_t requestId, std::vector<CompletionEntry> entries,
                                       std::string lspNote) {
    if (!m_open || requestId == 0 || requestId != m_requestId) {
        return;
    }
    m_lspNote = std::move(lspNote);
    m_entries.insert(m_entries.end(), entries.begin(), entries.end());
    std::string query;
    if (m_input != R_INVALID_ID) {
        if (const char* text = Rtext_input_get_text(m_input)) {
            query = text;
        }
    }
    rebuildResults(query);
}

void CompletionDialog::updateStatus() {
    if (m_status == R_INVALID_ID) {
        return;
    }
    size_t snippets = 0;
    size_t lsp = 0;
    for (const auto& entry : m_entries) {
        if (entry.isSnippet) {
            ++snippets;
        } else {
            ++lsp;
        }
    }
    std::string text = "**" + std::to_string(snippets) + "** snippets";
    text += "  \xe2\x80\xa2  **" + std::to_string(lsp) + "** LSP completions";
    if (!m_filtered.empty()) {
        text += "  \xe2\x80\xa2  showing **" + std::to_string(m_filtered.size()) + "**";
    }
    if (!m_lspNote.empty()) {
        text += "  \n" + m_lspNote;
    }
    Rlabel_set_text(m_status, text.c_str());
}

void CompletionDialog::rebuildResults(const std::string& query) {
    if (m_results == R_INVALID_ID) {
        return;
    }
    Rwidget_clear_children(m_results);
    m_filtered.clear();
    m_rowActions.clear();

    std::vector<Scored> matches;
    matches.reserve(m_entries.size());
    for (size_t i = 0; i < m_entries.size(); ++i) {
        const auto& entry = m_entries[i];
        const std::string target = entry.label + " " + entry.detail + " " + entry.source + " " +
                                   entry.languageId;
        if (auto score = search::fuzzyScore(query, target)) {
            const int bonus = entry.isSnippet ? 4 : 0;
            matches.push_back({i, *score + bonus});
        }
    }
    std::sort(matches.begin(), matches.end(), [](const Scored& a, const Scored& b) {
        if (a.score != b.score) {
            return a.score > b.score;
        }
        return a.index < b.index;
    });

    const size_t maxShown = std::min<size_t>(matches.size(), 30);
    m_rowActions.reserve(maxShown);

    for (size_t k = 0; k < maxShown; ++k) {
        const size_t idx = matches[k].index;
        m_filtered.push_back(idx);
        const auto& entry = m_entries[idx];

        Rid btn = Rwidget_create(R_WIDGET_BUTTON);
        Rid row = Rwidget_create(R_WIDGET_HBOX);
        Rpanel_set_spacing(row, 8.0f);
        Rwidget_add_child(btn, row);

        const std::string badge = entry.isSnippet
                                      ? (entry.source.empty() ? std::string("SNIPPET") : entry.source)
                                      : (entry.source.empty() ? std::string("LSP") : entry.source);
        Rid pill = makePill(badge.c_str(), sourceColor(entry.source, entry.isSnippet), 10.0f);
        Rslot_set_valign(pill, R_VALIGN_CENTER);
        Rwidget_add_child(row, pill);

        const std::string labelText = entry.isSnippet && entry.label != entry.detail
                                          ? entry.label + "  " + entry.detail
                                          : entry.label;
        Rid label = makeStyledLabel(labelText.c_str(), "accent");
        Rslot_set_fill(label, 1.0f);
        Rslot_set_valign(label, R_VALIGN_CENTER);
        Rwidget_add_child(row, label);

        if (!entry.isSnippet && !entry.detail.empty()) {
            Rid detail = makeStyledLabel(entry.detail.c_str(), "muted");
            Rslot_set_valign(detail, R_VALIGN_CENTER);
            Rwidget_add_child(row, detail);
        }

        m_rowActions.push_back([this, idx]() { accept(idx); });
        Rbutton_set_clicked_callback(btn, &onRowClicked, &m_rowActions.back());
        Rwidget_add_child(m_results, btn);
    }

    if (maxShown == 0) {
        Rwidget_add_child(m_results, makeMarkdownLabel(
            "No matching snippets or completions.\n\nTry a shorter fragment or check that a language server is installed for this language."));
    }
    updateStatus();
}

void CompletionDialog::accept(size_t entryIndex) {
    if (entryIndex >= m_entries.size()) {
        return;
    }
    CompletionEntry entry = m_entries[entryIndex];
    auto callback = m_onAccept;
    close();
    if (callback) {
        callback(entry);
    }
}

} // namespace hela::ui
