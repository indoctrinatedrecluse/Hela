#include "ui/editor_dialogs.hpp"
#include "ui/ui_utils.hpp"

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace hela::ui {

using editor::SearchMatch;
using editor::SearchOptions;

FindReplaceDialog::FindReplaceDialog(ZepRavenBridge& bridge)
    : m_bridge(bridge) {}

void FindReplaceDialog::open(Rid window, bool replaceMode) {
    if (m_open || window == R_INVALID_ID || Rwindow_has_dialog(window)) {
        return;
    }
    m_window = window;
    m_replaceMode = replaceMode;
    m_open = true;
    m_matches.clear();
    m_current = -1;

    Rid border = Rwidget_create(R_WIDGET_BORDER);
    Rborder_set_background(border, palette::kPanel.r, palette::kPanel.g, palette::kPanel.b, 0.985f);
    Rborder_set_outline(border, 1.0f, palette::kGold.r, palette::kGold.g, palette::kGold.b, 0.65f);
    Rborder_set_corner_radius(border, 14.0f, 14.0f, 14.0f, 14.0f);
    Rborder_set_padding(border, 18.0f, 16.0f, 18.0f, 16.0f);
    Rborder_set_shadow(border, 26.0f, 0.0f, 9.0f);
    Rwidget_set_size(border, 700.0f, 306.0f);
    Rwidget_set_clipping(border, R_TRUE);
    m_root = border;

    Rid vbox = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(vbox, 9.0f);
    Rwidget_add_child(border, vbox);

    Rid header = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(header, 8.0f);
    Rwidget_add_child(vbox, header);

    Rid icon = makeIcon("search", 18.0f);
    Rslot_set_valign(icon, R_VALIGN_CENTER);
    Rwidget_add_child(header, icon);

    Rid title = makeStyledLabel("Find & Replace", "title");
    Rlabel_set_text_size(title, 18.0f);
    Rslot_set_fill(title, 1.0f);
    Rslot_set_valign(title, R_VALIGN_CENTER);
    Rwidget_add_child(header, title);

    Rid closeBtn = makeIconButton("close", "Esc");
    Rbutton_set_style(closeBtn, R_BUTTON_FLAT);
    Rbutton_set_clicked_callback(closeBtn, &FindReplaceDialog::onCloseClicked, this);
    Rwidget_add_child(header, closeBtn);

    Rid findRow = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(findRow, 8.0f);
    Rwidget_add_child(vbox, findRow);
    Rid findLabel = makeStyledLabel("Find", "eyebrow");
    Rwidget_set_size(findLabel, 64.0f, -1.0f);
    Rslot_set_valign(findLabel, R_VALIGN_CENTER);
    Rwidget_add_child(findRow, findLabel);
    m_findInput = Rwidget_create(R_WIDGET_TEXT_INPUT);
    Rtext_input_set_placeholder(m_findInput, "Search this buffer...");
    Rtext_input_set_changed_callback(m_findInput, &FindReplaceDialog::onFindChanged, this);
    Rtext_input_set_committed_callback(m_findInput, &FindReplaceDialog::onFindCommitted, this);
    Rslot_set_fill(m_findInput, 1.0f);
    Rwidget_add_child(findRow, m_findInput);

    Rid replaceRow = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(replaceRow, 8.0f);
    Rwidget_add_child(vbox, replaceRow);
    Rid replaceLabel = makeStyledLabel("Replace", "eyebrow");
    Rwidget_set_size(replaceLabel, 64.0f, -1.0f);
    Rslot_set_valign(replaceLabel, R_VALIGN_CENTER);
    Rwidget_add_child(replaceRow, replaceLabel);
    m_replaceInput = Rwidget_create(R_WIDGET_TEXT_INPUT);
    Rtext_input_set_placeholder(m_replaceInput, "Replacement text (supports $1..$9 in regex mode)");
    Rtext_input_set_committed_callback(m_replaceInput, &FindReplaceDialog::onReplaceCommitted, this);
    Rslot_set_fill(m_replaceInput, 1.0f);
    Rwidget_add_child(replaceRow, m_replaceInput);

    Rid optionsRow = Rwidget_create(R_WIDGET_WRAP_BOX);
    Rpanel_set_spacing(optionsRow, 10.0f);
    Rwidget_add_child(vbox, optionsRow);

    m_caseCheck = Rcheckbox_create("Case sensitive");
    Rcheckbox_set_changed_callback(m_caseCheck, &FindReplaceDialog::onOptionChanged, this);
    Rwidget_add_child(optionsRow, m_caseCheck);

    m_wordCheck = Rcheckbox_create("Whole word");
    Rcheckbox_set_changed_callback(m_wordCheck, &FindReplaceDialog::onOptionChanged, this);
    Rwidget_add_child(optionsRow, m_wordCheck);

    m_regexCheck = Rcheckbox_create("Regular expression");
    Rcheckbox_set_changed_callback(m_regexCheck, &FindReplaceDialog::onOptionChanged, this);
    Rwidget_add_child(optionsRow, m_regexCheck);

    m_wrapCheck = Rcheckbox_create("Wrap around");
    Rcheckbox_set_checked(m_wrapCheck, R_TRUE);
    Rcheckbox_set_changed_callback(m_wrapCheck, &FindReplaceDialog::onOptionChanged, this);
    Rwidget_add_child(optionsRow, m_wrapCheck);

    Rid buttonRow = Rwidget_create(R_WIDGET_WRAP_BOX);
    Rpanel_set_spacing(buttonRow, 6.0f);
    Rwidget_add_child(vbox, buttonRow);

    Rid prevBtn = makeIconButton("arrow-up", "Find Previous");
    Rbutton_set_clicked_callback(prevBtn, &FindReplaceDialog::onFindPrevClicked, this);
    Rwidget_add_child(buttonRow, prevBtn);

    Rid nextBtn = makeIconButton("arrow-down", "Find Next");
    Rbutton_set_style(nextBtn, R_BUTTON_PRIMARY);
    Rbutton_set_clicked_callback(nextBtn, &FindReplaceDialog::onFindNextClicked, this);
    Rwidget_add_child(buttonRow, nextBtn);

    Rid replaceBtn = makeIconButton("edit", "Replace");
    Rbutton_set_clicked_callback(replaceBtn, &FindReplaceDialog::onReplaceClicked, this);
    Rwidget_add_child(buttonRow, replaceBtn);

    Rid replaceAllBtn = makeIconButton("check", "Replace All");
    Rbutton_set_clicked_callback(replaceAllBtn, &FindReplaceDialog::onReplaceAllClicked, this);
    Rwidget_add_child(buttonRow, replaceAllBtn);

    m_status = makeMarkdownLabel("Enter a search term to highlight matches.");
    Rwidget_add_child(vbox, m_status);

    Rdialog_open(m_window, m_root, &FindReplaceDialog::onDialogClosed, this);
    Rwidget_focus(m_findInput);
    recompute(true);
}

void FindReplaceDialog::onFindChanged(Rid /*input*/, const char* /*text*/, void* userData) {
    if (auto* self = static_cast<FindReplaceDialog*>(userData)) {
        self->recompute(true);
    }
}

void FindReplaceDialog::onFindCommitted(Rid /*input*/, const char* /*text*/, void* userData) {
    if (auto* self = static_cast<FindReplaceDialog*>(userData)) {
        self->findStep(true);
    }
}

void FindReplaceDialog::onReplaceCommitted(Rid /*input*/, const char* /*text*/, void* userData) {
    if (auto* self = static_cast<FindReplaceDialog*>(userData)) {
        self->replaceCurrent();
    }
}

void FindReplaceDialog::onOptionChanged(Rid /*checkbox*/, int /*checked*/, void* userData) {
    if (auto* self = static_cast<FindReplaceDialog*>(userData)) {
        self->recompute(true);
    }
}

void FindReplaceDialog::onFindNextClicked(Rid /*button*/, void* userData) {
    if (auto* self = static_cast<FindReplaceDialog*>(userData)) {
        self->findStep(true);
    }
}

void FindReplaceDialog::onFindPrevClicked(Rid /*button*/, void* userData) {
    if (auto* self = static_cast<FindReplaceDialog*>(userData)) {
        self->findStep(false);
    }
}

void FindReplaceDialog::onReplaceClicked(Rid /*button*/, void* userData) {
    if (auto* self = static_cast<FindReplaceDialog*>(userData)) {
        self->replaceCurrent();
    }
}

void FindReplaceDialog::onReplaceAllClicked(Rid /*button*/, void* userData) {
    if (auto* self = static_cast<FindReplaceDialog*>(userData)) {
        self->replaceAll();
    }
}

void FindReplaceDialog::onCloseClicked(Rid /*button*/, void* userData) {
    if (auto* self = static_cast<FindReplaceDialog*>(userData)) {
        self->close();
    }
}

void FindReplaceDialog::onDialogClosed(Rid /*dialog*/, int /*result*/, void* userData) {
    if (auto* self = static_cast<FindReplaceDialog*>(userData)) {
        self->m_open = false;
        self->m_window = R_INVALID_ID;
        self->m_root = R_INVALID_ID;
        self->m_findInput = R_INVALID_ID;
        self->m_replaceInput = R_INVALID_ID;
        self->m_caseCheck = R_INVALID_ID;
        self->m_wordCheck = R_INVALID_ID;
        self->m_regexCheck = R_INVALID_ID;
        self->m_wrapCheck = R_INVALID_ID;
        self->m_status = R_INVALID_ID;
        self->m_matches.clear();
        self->m_current = -1;
        self->m_bridge.clearSearchHighlights();
    }
}

SearchOptions FindReplaceDialog::options() const {
    SearchOptions opts;
    if (m_caseCheck != R_INVALID_ID) {
        opts.caseSensitive = Rcheckbox_is_checked(m_caseCheck) != 0;
    }
    if (m_wordCheck != R_INVALID_ID) {
        opts.wholeWord = Rcheckbox_is_checked(m_wordCheck) != 0;
    }
    if (m_regexCheck != R_INVALID_ID) {
        opts.useRegex = Rcheckbox_is_checked(m_regexCheck) != 0;
    }
    if (m_wrapCheck != R_INVALID_ID) {
        opts.wrap = Rcheckbox_is_checked(m_wrapCheck) != 0;
    }
    return opts;
}

std::string FindReplaceDialog::query() const {
    if (m_findInput == R_INVALID_ID) {
        return {};
    }
    const char* text = Rtext_input_get_text(m_findInput);
    return text ? text : "";
}

std::string FindReplaceDialog::replacement() const {
    if (m_replaceInput == R_INVALID_ID) {
        return {};
    }
    const char* text = Rtext_input_get_text(m_replaceInput);
    return text ? text : "";
}

void FindReplaceDialog::recompute(bool resetCurrent) {
    if (!m_open) {
        return;
    }
    const std::string q = query();
    if (q.empty()) {
        m_matches.clear();
        m_current = -1;
        m_regexValid = true;
        m_bridge.clearSearchHighlights();
        updateStatus();
        return;
    }
    const SearchOptions opts = options();
    if (opts.useRegex) {
        std::string error;
        if (!editor::validateRegex(q, &error)) {
            m_regexValid = false;
            m_matches.clear();
            m_current = -1;
            m_bridge.clearSearchHighlights();
            updateStatus();
            return;
        }
    }
    m_regexValid = true;
    const std::string text = m_bridge.activeBufferText();
    m_matches = editor::findMatches(text, q, opts);
    if (resetCurrent) {
        m_current = -1;
    } else if (m_current >= static_cast<int>(m_matches.size())) {
        m_current = m_matches.empty() ? -1 : static_cast<int>(m_matches.size()) - 1;
    }
    std::vector<std::pair<size_t, size_t>> ranges;
    ranges.reserve(m_matches.size());
    for (const auto& match : m_matches) {
        ranges.push_back({match.start, match.length});
    }
    m_bridge.setSearchHighlights(ranges, m_current);
    updateStatus();
}

void FindReplaceDialog::updateStatus() {
    if (m_status == R_INVALID_ID) {
        return;
    }
    std::string text;
    if (!m_regexValid) {
        text = "**Invalid regular expression**  \xe2\x80\x94 check the pattern syntax.";
    } else if (query().empty()) {
        text = "Enter a search term to highlight matches.";
    } else if (m_matches.empty()) {
        text = "No matches for `" + mdEscape(query()) + "`.";
    } else if (m_current >= 0 && m_current < static_cast<int>(m_matches.size())) {
        text = "Match **" + std::to_string(m_current + 1) + "** of **" +
               std::to_string(m_matches.size()) + "**";
    } else {
        text = "**" + std::to_string(m_matches.size()) + "** matches";
    }
    Rlabel_set_text(m_status, text.c_str());
}

void FindReplaceDialog::focusMatch(bool moveCursor) {
    if (!m_open) {
        return;
    }
    std::vector<std::pair<size_t, size_t>> ranges;
    ranges.reserve(m_matches.size());
    for (const auto& match : m_matches) {
        ranges.push_back({match.start, match.length});
    }
    m_bridge.setSearchHighlights(ranges, m_current);
    if (moveCursor && m_current >= 0 && m_current < static_cast<int>(m_matches.size())) {
        const std::string text = m_bridge.activeBufferText();
        int line = 1;
        int column = 1;
        editor::lineColumnForOffset(text, m_matches[m_current].start, &line, &column);
        m_bridge.gotoLine(line, column);
    }
}

void FindReplaceDialog::findStep(bool forward) {
    if (!m_open) {
        return;
    }
    if (!m_regexValid) {
        recompute(true);
        return;
    }
    if (m_matches.empty()) {
        recompute(false);
    }
    if (m_matches.empty()) {
        updateStatus();
        return;
    }
    const SearchOptions opts = options();
    const int count = static_cast<int>(m_matches.size());
    if (m_current < 0 || m_current >= count) {
        const auto cursorOpt = m_bridge.activeCursorByteOffset();
        const size_t cursor = cursorOpt.value_or(0);
        if (forward) {
            m_current = 0;
            for (int i = 0; i < count; ++i) {
                if (m_matches[static_cast<size_t>(i)].start >= cursor) {
                    m_current = i;
                    break;
                }
            }
        } else {
            m_current = count - 1;
            for (int i = count - 1; i >= 0; --i) {
                if (m_matches[static_cast<size_t>(i)].start < cursor) {
                    m_current = i;
                    break;
                }
            }
        }
    } else {
        int next = m_current + (forward ? 1 : -1);
        if (next < 0 || next >= count) {
            if (!opts.wrap) {
                updateStatus();
                return;
            }
            next = (next + count) % count;
        }
        m_current = next;
    }
    focusMatch(true);
    updateStatus();
}

void FindReplaceDialog::replaceCurrent() {
    if (!m_open) {
        return;
    }
    if (!m_regexValid) {
        recompute(true);
        return;
    }
    const std::string q = query();
    if (q.empty()) {
        updateStatus();
        return;
    }
    if (m_matches.empty()) {
        recompute(false);
    }
    if (m_matches.empty()) {
        updateStatus();
        return;
    }
    const SearchOptions opts = options();
    const std::string text = m_bridge.activeBufferText();
    if (m_current < 0 || m_current >= static_cast<int>(m_matches.size())) {
        const size_t cursor = m_bridge.activeCursorByteOffset().value_or(0);
        m_current = 0;
        for (int i = 0; i < static_cast<int>(m_matches.size()); ++i) {
            if (m_matches[static_cast<size_t>(i)].start >= cursor) {
                m_current = i;
                break;
            }
        }
    }
    const auto replacements = editor::replacementStrings(text, q, replacement(), opts);
    if (static_cast<size_t>(m_current) >= replacements.size()) {
        return;
    }
    const SearchMatch match = m_matches[static_cast<size_t>(m_current)];
    std::vector<std::pair<size_t, size_t>> ranges{{match.start, match.length}};
    std::vector<std::string> repl{replacements[static_cast<size_t>(m_current)]};
    m_bridge.replaceRanges(ranges, repl);
    recompute(true);
}

void FindReplaceDialog::replaceAll() {
    if (!m_open) {
        return;
    }
    if (!m_regexValid) {
        recompute(true);
        return;
    }
    const std::string q = query();
    if (q.empty()) {
        updateStatus();
        return;
    }
    const SearchOptions opts = options();
    const std::string text = m_bridge.activeBufferText();
    const auto matches = editor::findMatches(text, q, opts);
    if (matches.empty()) {
        recompute(true);
        return;
    }
    const auto replacements = editor::replacementStrings(text, q, replacement(), opts);
    if (replacements.size() != matches.size()) {
        return;
    }
    std::vector<std::pair<size_t, size_t>> ranges;
    ranges.reserve(matches.size());
    for (const auto& match : matches) {
        ranges.push_back({match.start, match.length});
    }
    const size_t count = matches.size();
    m_bridge.replaceRanges(ranges, replacements);
    recompute(true);
    if (m_status != R_INVALID_ID) {
        std::string message = "**Replaced " + std::to_string(count) + "** occurrence" +
                              (count == 1 ? "" : "s") + ".";
        if (!m_matches.empty()) {
            message += "  \xe2\x80\xa2  **" + std::to_string(m_matches.size()) +
                       "** matches remaining";
        }
        Rlabel_set_text(m_status, message.c_str());
    }
}

void FindReplaceDialog::close() {
    if (m_open && m_root != R_INVALID_ID) {
        Rdialog_close(m_root, 0);
    }
}

GotoLineDialog::GotoLineDialog(ZepRavenBridge& bridge)
    : m_bridge(bridge) {}

void GotoLineDialog::open(Rid window) {
    if (m_open || window == R_INVALID_ID || Rwindow_has_dialog(window)) {
        return;
    }
    m_window = window;
    m_open = true;

    Rid border = Rwidget_create(R_WIDGET_BORDER);
    Rborder_set_background(border, palette::kPanel.r, palette::kPanel.g, palette::kPanel.b, 0.985f);
    Rborder_set_outline(border, 1.0f, palette::kGold.r, palette::kGold.g, palette::kGold.b, 0.65f);
    Rborder_set_corner_radius(border, 14.0f, 14.0f, 14.0f, 14.0f);
    Rborder_set_padding(border, 18.0f, 16.0f, 18.0f, 16.0f);
    Rborder_set_shadow(border, 24.0f, 0.0f, 8.0f);
    Rwidget_set_size(border, 440.0f, 214.0f);
    Rwidget_set_clipping(border, R_TRUE);
    m_root = border;

    Rid vbox = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(vbox, 9.0f);
    Rwidget_add_child(border, vbox);

    Rid header = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(header, 8.0f);
    Rwidget_add_child(vbox, header);
    Rid icon = makeIcon("arrow-right", 18.0f);
    Rslot_set_valign(icon, R_VALIGN_CENTER);
    Rwidget_add_child(header, icon);
    Rid title = makeStyledLabel("Go to Line", "title");
    Rlabel_set_text_size(title, 18.0f);
    Rslot_set_fill(title, 1.0f);
    Rslot_set_valign(title, R_VALIGN_CENTER);
    Rwidget_add_child(header, title);
    Rid closeBtn = makeIconButton("close", "Esc");
    Rbutton_set_style(closeBtn, R_BUTTON_FLAT);
    Rbutton_set_clicked_callback(closeBtn, &GotoLineDialog::onCloseClicked, this);
    Rwidget_add_child(header, closeBtn);

    Rwidget_add_child(vbox, makeMarkdownLabel(
        "Enter a **1-based** line number, or `line:column` (for example `42:8`)."));
    m_input = Rwidget_create(R_WIDGET_TEXT_INPUT);
    Rtext_input_set_placeholder(m_input, "Line or line:column");
    Rtext_input_set_committed_callback(m_input, &GotoLineDialog::onCommitted, this);
    Rwidget_add_child(vbox, m_input);

    m_error = makeStyledLabel("", "danger");
    Rwidget_add_child(vbox, m_error);

    Rid footer = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(footer, 8.0f);
    Rwidget_add_child(vbox, footer);
    Rid spacer = Rwidget_create(R_WIDGET_SPACER);
    Rslot_set_fill(spacer, 1.0f);
    Rwidget_add_child(footer, spacer);
    Rid cancelBtn = makeIconButton("close", "Cancel");
    Rbutton_set_clicked_callback(cancelBtn, &GotoLineDialog::onCloseClicked, this);
    Rwidget_add_child(footer, cancelBtn);
    Rid goBtn = makeIconButton("arrow-right", "Go");
    Rbutton_set_style(goBtn, R_BUTTON_PRIMARY);
    Rbutton_set_clicked_callback(goBtn, &GotoLineDialog::onGoClicked, this);
    Rwidget_add_child(footer, goBtn);

    Rdialog_open(m_window, m_root, &GotoLineDialog::onDialogClosed, this);
    Rwidget_focus(m_input);
}

void GotoLineDialog::onCommitted(Rid /*input*/, const char* /*text*/, void* userData) {
    if (auto* self = static_cast<GotoLineDialog*>(userData)) {
        self->submit();
    }
}

void GotoLineDialog::onGoClicked(Rid /*button*/, void* userData) {
    if (auto* self = static_cast<GotoLineDialog*>(userData)) {
        self->submit();
    }
}

void GotoLineDialog::onCloseClicked(Rid /*button*/, void* userData) {
    if (auto* self = static_cast<GotoLineDialog*>(userData)) {
        self->close();
    }
}

void GotoLineDialog::onDialogClosed(Rid /*dialog*/, int /*result*/, void* userData) {
    if (auto* self = static_cast<GotoLineDialog*>(userData)) {
        self->m_open = false;
        self->m_window = R_INVALID_ID;
        self->m_root = R_INVALID_ID;
        self->m_input = R_INVALID_ID;
        self->m_error = R_INVALID_ID;
    }
}

void GotoLineDialog::submit() {
    if (!m_open || m_input == R_INVALID_ID) {
        return;
    }
    const char* raw = Rtext_input_get_text(m_input);
    std::string text = raw ? raw : "";
    while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) {
        text.erase(text.begin());
    }
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t')) {
        text.pop_back();
    }
    if (text.empty()) {
        if (m_error != R_INVALID_ID) {
            Rlabel_set_text(m_error, "Enter a line number.");
        }
        return;
    }
    for (char& c : text) {
        if (c == ',' || c == ' ' || c == '\t') {
            c = ':';
        }
    }
    std::string linePart = text;
    std::string columnPart;
    const size_t colon = text.find(':');
    if (colon != std::string::npos) {
        linePart = text.substr(0, colon);
        columnPart = text.substr(colon + 1);
    }
    auto parsePositive = [](const std::string& value, int* out) {
        if (value.empty()) {
            return false;
        }
        for (const char c : value) {
            if (!std::isdigit(static_cast<unsigned char>(c))) {
                return false;
            }
        }
        try {
            const int parsed = std::stoi(value);
            if (parsed < 1) {
                return false;
            }
            *out = parsed;
            return true;
        } catch (...) {
            return false;
        }
    };
    int line = 1;
    int column = 1;
    if (!parsePositive(linePart, &line)) {
        if (m_error != R_INVALID_ID) {
            Rlabel_set_text(m_error, "Line must be a positive number.");
        }
        return;
    }
    if (!columnPart.empty() && !parsePositive(columnPart, &column)) {
        if (m_error != R_INVALID_ID) {
            Rlabel_set_text(m_error, "Column must be a positive number.");
        }
        return;
    }
    m_bridge.gotoLine(line, column);
    close();
}

void GotoLineDialog::close() {
    if (m_open && m_root != R_INVALID_ID) {
        Rdialog_close(m_root, 0);
    }
}

} // namespace hela::ui