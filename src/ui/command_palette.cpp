#include "ui/command_palette.hpp"
#include "search/fuzzy_matcher.hpp"

#include <algorithm>
#include <utility>

namespace hela::ui {

namespace {

void onPaletteRowClicked(Rid /*button*/, void* userData) {
    auto* fn = static_cast<std::function<void()>*>(userData);
    if (fn && *fn) {
        (*fn)();
    }
}

} // namespace

CommandPalette::CommandPalette(Rid window)
    : m_window(window) {}

void CommandPalette::open(std::vector<PaletteEntry> entries) {
    if (m_open) {
        return;
    }

    m_entries = std::move(entries);
    m_open = true;

    Rid border = Rwidget_create(R_WIDGET_BORDER);
    Rborder_set_background(border, 0.08f, 0.10f, 0.14f, 0.98f);
    Rborder_set_outline(border, 1.0f, 0.30f, 0.60f, 0.78f, 0.70f);
    Rborder_set_corner_radius(border, 8.0f, 8.0f, 8.0f, 8.0f);
    Rborder_set_padding(border, 16.0f, 16.0f, 16.0f, 16.0f);
    Rwidget_set_size(border, 620.0f, 440.0f);

    Rid vbox = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(vbox, 10.0f);
    Rwidget_add_child(border, vbox);

    Rid headerRow = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(headerRow, 8.0f);
    Rwidget_add_child(vbox, headerRow);

    Rid title = Rlabel_create("Gjallarhorn Command Palette");
    Rslot_set_fill(title, 1.0f);
    Rwidget_add_child(headerRow, title);

    Rid closeBtn = Rbutton_create("Esc");
    Rbutton_set_clicked_callback(closeBtn, &CommandPalette::onCloseClicked, this);
    Rwidget_add_child(headerRow, closeBtn);

    m_input = Rwidget_create(R_WIDGET_TEXT_INPUT);
    Rtext_input_set_placeholder(m_input, "Type a command or file path...");
    Rtext_input_set_changed_callback(m_input, &CommandPalette::onQueryChanged, this);
    Rtext_input_set_committed_callback(m_input, &CommandPalette::onQueryCommitted, this);
    Rwidget_add_child(vbox, m_input);

    Rid scroll = Rwidget_create(R_WIDGET_SCROLL_BOX);
    Rslot_set_fill(scroll, 1.0f);
    Rwidget_add_child(vbox, scroll);

    m_resultsBox = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(m_resultsBox, 4.0f);
    Rwidget_add_child(scroll, m_resultsBox);

    m_dialogRoot = border;
    rebuildResults("");

    Rdialog_open(m_window, m_dialogRoot, &CommandPalette::onDialogClosed, this);
    Rwidget_focus(m_input);
}

void CommandPalette::rebuildResults(const std::string& query) {
    if (m_resultsBox == R_INVALID_ID) {
        return;
    }

    Rwidget_clear_children(m_resultsBox);
    m_filteredIndices.clear();
    m_rowActions.clear();

    struct Scored {
        size_t index;
        int score;
    };
    std::vector<Scored> matches;
    matches.reserve(m_entries.size());

    for (size_t i = 0; i < m_entries.size(); ++i) {
        const std::string target = m_entries[i].category + " " + m_entries[i].label + " " + m_entries[i].detail;
        if (auto score = search::fuzzyScore(query, target)) {
            matches.push_back({i, *score});
        }
    }

    std::sort(matches.begin(), matches.end(), [](const Scored& a, const Scored& b) {
        return a.score > b.score;
    });

    const size_t maxShown = std::min<size_t>(matches.size(), 25);
    m_rowActions.reserve(maxShown);

    for (size_t k = 0; k < maxShown; ++k) {
        const size_t idx = matches[k].index;
        m_filteredIndices.push_back(idx);

        const auto& entry = m_entries[idx];
        std::string text = "[" + entry.category + "] " + entry.label;
        if (!entry.detail.empty()) {
            text += "  —  " + entry.detail;
        }

        Rid btn = Rbutton_create(text.c_str());
        m_rowActions.push_back([this, idx]() {
            auto action = m_entries[idx].action;
            close();
            if (action) {
                action();
            }
        });
        Rbutton_set_clicked_callback(btn, &onPaletteRowClicked, &m_rowActions.back());
        Rwidget_add_child(m_resultsBox, btn);
    }

    if (maxShown == 0) {
        Rwidget_add_child(m_resultsBox, Rlabel_create("No matching commands or files in Helheim."));
    }
}

void CommandPalette::close() {
    if (m_open && m_dialogRoot != R_INVALID_ID) {
        Rdialog_close(m_dialogRoot, 0);
    }
}

void CommandPalette::onQueryChanged(Rid /*input*/, const char* text, void* userData) {
    if (auto* self = static_cast<CommandPalette*>(userData)) {
        self->rebuildResults(text ? text : "");
    }
}

void CommandPalette::onQueryCommitted(Rid /*input*/, const char* /*text*/, void* userData) {
    auto* self = static_cast<CommandPalette*>(userData);
    if (!self || self->m_filteredIndices.empty()) {
        return;
    }
    const size_t topIdx = self->m_filteredIndices.front();
    auto action = self->m_entries[topIdx].action;
    self->close();
    if (action) {
        action();
    }
}

void CommandPalette::onCloseClicked(Rid /*button*/, void* userData) {
    if (auto* self = static_cast<CommandPalette*>(userData)) {
        self->close();
    }
}

void CommandPalette::onDialogClosed(Rid /*dialog*/, int /*result*/, void* userData) {
    if (auto* self = static_cast<CommandPalette*>(userData)) {
        self->m_open = false;
        self->m_dialogRoot = R_INVALID_ID;
        self->m_input = R_INVALID_ID;
        self->m_resultsBox = R_INVALID_ID;
        self->m_rowActions.clear();
    }
}

} // namespace hela::ui
