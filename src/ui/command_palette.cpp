#include "ui/command_palette.hpp"
#include "search/fuzzy_matcher.hpp"
#include "ui/ui_utils.hpp"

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

Rgb categoryColor(const std::string& category) {
    if (category == "File") return palette::kFrost;
    if (category == "View") return palette::kGold;
    if (category == "Editor") return palette::kViolet;
    if (category == "Extensions") return palette::kSuccess;
    if (category == "Help") return palette::kWarning;
    if (category == "Notes") return palette::kFrostDim;
    if (category == "Lua") return palette::kEmber;
    return palette::kTextMuted;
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
    Rborder_set_background(border, palette::kPanel.r, palette::kPanel.g, palette::kPanel.b, 0.99f);
    Rborder_set_outline(border, 1.0f, palette::kGold.r, palette::kGold.g, palette::kGold.b, 0.65f);
    Rborder_set_corner_radius(border, 12.0f, 12.0f, 12.0f, 12.0f);
    Rborder_set_padding(border, 16.0f, 16.0f, 16.0f, 16.0f);
    Rborder_set_shadow(border, 24.0f, 0.0f, 8.0f);
    Rwidget_set_size(border, 660.0f, 480.0f);
    Rwidget_set_clipping(border, R_TRUE);

    Rid vbox = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(vbox, 10.0f);
    Rwidget_add_child(border, vbox);

    Rid headerRow = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(headerRow, 8.0f);
    Rwidget_add_child(vbox, headerRow);

    Rid icon = makeIcon("search", 18.0f);
    Rslot_set_valign(icon, R_VALIGN_CENTER);
    Rwidget_add_child(headerRow, icon);

    Rid title = makeMarkdownLabel("**Gjallarhorn**  Command Palette");
    Rslot_set_fill(title, 1.0f);
    Rslot_set_valign(title, R_VALIGN_CENTER);
    Rwidget_add_child(headerRow, title);

    Rid closeBtn = makeIconButton("close", "Esc");
    Rbutton_set_style(closeBtn, R_BUTTON_FLAT);
    Rbutton_set_clicked_callback(closeBtn, &CommandPalette::onCloseClicked, this);
    Rwidget_add_child(headerRow, closeBtn);

    m_input = Rwidget_create(R_WIDGET_TEXT_INPUT);
    Rtext_input_set_placeholder(m_input, "Type a command or file path...");
    Rtext_input_set_changed_callback(m_input, &CommandPalette::onQueryChanged, this);
    Rtext_input_set_committed_callback(m_input, &CommandPalette::onQueryCommitted, this);
    Rwidget_add_child(vbox, m_input);

    m_countLabel = makeStyledLabel("", "dim");
    Rwidget_add_child(vbox, m_countLabel);

    Rid scroll = Rwidget_create(R_WIDGET_SCROLL_BOX);
    Rslot_set_fill(scroll, 1.0f);
    configureHiddenScroll(scroll);
    Rwidget_add_child(vbox, scroll);

    m_resultsBox = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(m_resultsBox, 4.0f);
    Rwidget_set_clipping(m_resultsBox, R_TRUE);
    Rwidget_add_child(scroll, m_resultsBox);

    Rid footer = makeStyledLabel("Enter runs the selected entry  \xc2\xb7  Esc closes the palette", "dim");
    Rwidget_add_child(vbox, footer);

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
        const std::string target = m_entries[i].category + " " + m_entries[i].label + " " +
                                   m_entries[i].detail;
        if (auto score = search::fuzzyScore(query, target)) {
            matches.push_back({i, *score});
        }
    }

    std::sort(matches.begin(), matches.end(), [](const Scored& a, const Scored& b) {
        return a.score > b.score;
    });

    const size_t maxShown = std::min<size_t>(matches.size(), 25);
    m_rowActions.reserve(maxShown);

    if (m_countLabel != R_INVALID_ID) {
        const std::string count = std::to_string(maxShown) + " of " +
                                  std::to_string(matches.size()) + " matches";
        Rlabel_set_text(m_countLabel, count.c_str());
    }

    for (size_t k = 0; k < maxShown; ++k) {
        const size_t idx = matches[k].index;
        m_filteredIndices.push_back(idx);
        const auto& entry = m_entries[idx];

        Rid btn = Rwidget_create(R_WIDGET_BUTTON);
        Rid row = Rwidget_create(R_WIDGET_HBOX);
        Rpanel_set_spacing(row, 8.0f);
        Rwidget_add_child(btn, row);

        Rid pill = makePill(entry.category.c_str(), categoryColor(entry.category), 10.0f);
        Rslot_set_valign(pill, R_VALIGN_CENTER);
        Rwidget_add_child(row, pill);

        Rid label = makeStyledLabel(entry.label.c_str(), "accent");
        Rslot_set_fill(label, 1.0f);
        Rslot_set_valign(label, R_VALIGN_CENTER);
        Rwidget_add_child(row, label);

        if (!entry.detail.empty()) {
            Rid detail = makeStyledLabel(entry.detail.c_str(), "muted");
            Rslot_set_valign(detail, R_VALIGN_CENTER);
            Rwidget_add_child(row, detail);
        }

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
        Rwidget_add_child(m_resultsBox, makeMarkdownLabel(
            "No matching commands or files in Helheim.\n\nTry a shorter fragment or a category keyword such as `view` or `extensions`."));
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
        self->m_countLabel = R_INVALID_ID;
        self->m_resultsBox = R_INVALID_ID;
        self->m_rowActions.clear();
    }
}

} // namespace hela::ui