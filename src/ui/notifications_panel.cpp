#include "ui/notifications_panel.hpp"
#include "core/notifications.hpp"
#include "ui/ui_utils.hpp"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <string>
#include <utility>
#include <vector>

namespace hela::ui {

namespace {

std::string formatClock(std::chrono::system_clock::time_point time) {
    const std::time_t seconds = std::chrono::system_clock::to_time_t(time);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &seconds);
#else
    localtime_r(&seconds, &local);
#endif
    char buffer[16] = {};
    std::strftime(buffer, sizeof(buffer), "%H:%M:%S", &local);
    return buffer;
}

Rgb severityRgb(int severity) {
    const SeverityColor c = notificationColor(severity);
    return Rgb{c.r, c.g, c.b};
}

} // namespace

NotificationsPanel::NotificationsPanel(std::function<void()> onChanged)
    : m_onChanged(std::move(onChanged)) {
    m_root = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(m_root, 8.0f);
    Rwidget_set_clipping(m_root, R_TRUE);

    Rid header = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(header, 6.0f);
    Rwidget_add_child(m_root, header);

    Rid title = makeSectionHeader("bell", "Notifications");
    Rslot_set_fill(title, 1.0f);
    Rwidget_add_child(header, title);

    Rid clearMissingBtn = makeIconButton("search", "Clear Misses");
    Rwidget_set_tooltip(clearMissingBtn, "Dismiss every missing-tool/watch entry");
    Rbutton_set_clicked_callback(clearMissingBtn, &NotificationsPanel::onClearMissingClicked, this);
    Rwidget_add_child(header, clearMissingBtn);

    Rid clearBtn = makeIconButton("delete", "Clear");
    Rbutton_set_clicked_callback(clearBtn, &NotificationsPanel::onClearClicked, this);
    Rwidget_add_child(header, clearBtn);

    m_summaryLabel = makeMarkdownLabel("No notifications");
    Rwidget_add_child(m_root, m_summaryLabel);

    m_filterInput = Rwidget_create(R_WIDGET_TEXT_INPUT);
    Rtext_input_set_placeholder(m_filterInput, "Filter notifications by source, title or detail...");
    Rtext_input_set_changed_callback(m_filterInput, &NotificationsPanel::onFilterChanged, this);
    Rwidget_add_child(m_root, m_filterInput);

    m_scroll = Rwidget_create(R_WIDGET_SCROLL_BOX);
    Rslot_set_fill(m_scroll, 1.0f);
    configureHiddenScroll(m_scroll);
    Rwidget_add_child(m_root, m_scroll);

    m_content = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(m_content, 6.0f);
    Rwidget_set_clipping(m_content, R_TRUE);
    Rwidget_add_child(m_scroll, m_content);

    refresh();
}

void NotificationsPanel::onClearClicked(Rid /*button*/, void* userData) {
    auto* self = static_cast<NotificationsPanel*>(userData);
    notifications().clear();
    self->m_renderedGeneration = UINT64_MAX;
    self->refresh();
    if (self->m_onChanged) {
        self->m_onChanged();
    }
}

void NotificationsPanel::onClearMissingClicked(Rid /*button*/, void* userData) {
    auto* self = static_cast<NotificationsPanel*>(userData);
    notifications().clearBySeverity(NotificationSeverity::Missing);
    self->m_renderedGeneration = UINT64_MAX;
    self->refresh();
    if (self->m_onChanged) {
        self->m_onChanged();
    }
}

void NotificationsPanel::onFilterChanged(Rid /*input*/, const char* text, void* userData) {
    auto* self = static_cast<NotificationsPanel*>(userData);
    if (!self) {
        return;
    }
    self->m_filter = text ? text : "";
    self->m_renderedGeneration = UINT64_MAX;
    self->refresh();
}

void NotificationsPanel::onDismissClicked(Rid button, void* userData) {
    auto* self = static_cast<NotificationsPanel*>(userData);
    if (!self) {
        return;
    }
    for (const auto& binding : self->m_dismissBindings) {
        if (binding.button == button) {
            notifications().dismiss(binding.sequence);
            self->m_renderedGeneration = UINT64_MAX;
            self->refresh();
            if (self->m_onChanged) {
                self->m_onChanged();
            }
            return;
        }
    }
}

void NotificationsPanel::refresh() {
    const uint64_t generation = notifications().generation();
    if (generation == m_renderedGeneration) {
        return;
    }
    m_renderedGeneration = generation;

    const NotificationCounts counts = notifications().counts();
    std::string summary = "**" + std::to_string(counts.total) + "** journal entries";
    if (counts.error > 0 || counts.crash > 0) {
        summary += "  \xe2\x80\xa2  **" + std::to_string(counts.error + counts.crash) + "** errors";
    }
    if (counts.crash > 0) {
        summary += " (`" + std::to_string(counts.crash) + "` crash)";
    }
    if (counts.warning > 0) {
        summary += "  \xe2\x80\xa2  **" + std::to_string(counts.warning) + "** warnings";
    }
    if (counts.missing > 0) {
        summary += "  \xe2\x80\xa2  **" + std::to_string(counts.missing) + "** missing";
    }
    if (counts.unseen > 0) {
        summary += "  \xe2\x80\xa2  **" + std::to_string(counts.unseen) + "** unseen";
    }
    Rlabel_set_text(m_summaryLabel, summary.c_str());

    Rwidget_clear_children(m_content);
    m_dismissBindings.clear();

    const auto entries = notifications().snapshot();
    std::string filterLower = m_filter;
    std::transform(filterLower.begin(), filterLower.end(), filterLower.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    std::vector<NotificationEntry> filtered;
    filtered.reserve(entries.size());
    for (const auto& entry : entries) {
        if (filterLower.empty()) {
            filtered.push_back(entry);
            continue;
        }
        std::string haystack = entry.source + " " + entry.title + " " + entry.detail;
        std::transform(haystack.begin(), haystack.end(), haystack.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (haystack.find(filterLower) != std::string::npos) {
            filtered.push_back(entry);
        }
    }
    if (!m_filter.empty()) {
        const std::string suffix = "  \xe2\x80\xa2  **" + std::to_string(filtered.size()) +
                                   "** match the filter";
        Rlabel_set_text(m_summaryLabel, (summary + suffix).c_str());
    }

    if (entries.empty()) {
        Rid card = makeCard(12.0f);
        Rid row = Rwidget_create(R_WIDGET_HBOX);
        Rpanel_set_spacing(row, 8.0f);
        Rid icon = makeIcon("info", 16.0f);
        Rslot_set_valign(icon, R_VALIGN_TOP);
        Rwidget_add_child(row, icon);
        Rid label = makeMarkdownLabel(
            "No notifications yet.\n\nRuntime issues, missing tools and crashes will appear here with full details.");
        Rslot_set_fill(label, 1.0f);
        Rwidget_add_child(row, label);
        Rwidget_add_child(card, row);
        Rwidget_add_child(m_content, card);
        return;
    }
    if (filtered.empty()) {
        Rid card = makeCard(12.0f);
        Rwidget_add_child(card, makeMarkdownLabel(
            "No notifications match the current filter.\n\nClear the filter to see the full journal."));
        Rwidget_add_child(m_content, card);
        return;
    }

    constexpr size_t kMaxRendered = 200;
    const size_t start = filtered.size() > kMaxRendered ? filtered.size() - kMaxRendered : 0;
    if (start > 0) {
        Rwidget_add_child(m_content,
                          makeStyledLabel("Showing the newest entries; earlier entries were trimmed.", "dim"));
    }

    m_dismissBindings.reserve(filtered.size() - start);

    // Newest first so the latest issue is visible without scrolling.
    for (size_t i = filtered.size(); i > start; --i) {
        const NotificationEntry& entry = filtered[i - 1];
        const Rgb color = severityRgb(static_cast<int>(entry.severity));

        Rid card = makeCard(10.0f, palette::kPanel, color, 9.0f, 0.42f);
        Rid box = Rwidget_create(R_WIDGET_VBOX);
        Rpanel_set_spacing(box, 4.0f);
        Rwidget_add_child(card, box);
        Rwidget_add_child(m_content, card);

        Rid metaRow = Rwidget_create(R_WIDGET_HBOX);
        Rpanel_set_spacing(metaRow, 6.0f);
        Rwidget_add_child(box, metaRow);

        Rid pill = makePill(notificationSeverityName(entry.severity), color);
        Rwidget_add_child(metaRow, pill);

        Rid source = makeStyledLabel(entry.source.empty() ? "Editor" : entry.source.c_str(), "muted");
        Rslot_set_valign(source, R_VALIGN_CENTER);
        Rwidget_add_child(metaRow, source);

        Rid spacer = Rwidget_create(R_WIDGET_SPACER);
        Rslot_set_fill(spacer, 1.0f);
        Rwidget_add_child(metaRow, spacer);

        if (entry.repeats > 1) {
            Rid repeatsPill = makePill(("x" + std::to_string(entry.repeats)).c_str(), palette::kGold);
            Rwidget_add_child(metaRow, repeatsPill);
        }

        Rid clock = makeStyledLabel(formatClock(entry.time).c_str(), "dim");
        Rslot_set_valign(clock, R_VALIGN_CENTER);
        Rwidget_add_child(metaRow, clock);

        Rid dismissBtn = makeIconButton("close", "");
        Rwidget_set_tooltip(dismissBtn, "Dismiss this entry");
        Rbutton_set_style(dismissBtn, R_BUTTON_FLAT);
        Rslot_set_valign(dismissBtn, R_VALIGN_CENTER);
        m_dismissBindings.push_back(DismissBinding{dismissBtn, entry.sequence});
        Rbutton_set_clicked_callback(dismissBtn, &NotificationsPanel::onDismissClicked, this);
        Rwidget_add_child(metaRow, dismissBtn);

        const std::string titleMd = "**" + mdEscape(entry.title) + "**";
        Rwidget_add_child(box, makeMarkdownLabel(titleMd.c_str()));

        if (!entry.detail.empty()) {
            Rid detail = makeWrappedLabel(entry.detail.c_str());
            Rlabel_set_color(detail, palette::kTextMuted.r, palette::kTextMuted.g,
                             palette::kTextMuted.b, 1.0f);
            Rwidget_add_child(box, detail);
        }
    }
}

} // namespace hela::ui