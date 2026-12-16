#include "ui/notifications_panel.hpp"
#include "core/notifications.hpp"
#include "ui/ui_utils.hpp"

#include <algorithm>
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

} // namespace

NotificationsPanel::NotificationsPanel(std::function<void()> onChanged)
    : m_onChanged(std::move(onChanged)) {
    m_root = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(m_root, 6.0f);
    Rwidget_set_clipping(m_root, R_TRUE);

    Rid header = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(header, 6.0f);
    Rwidget_add_child(m_root, header);

    Rid title = makeWrappedLabel("Notifications");
    Rslot_set_fill(title, 1.0f);
    Rwidget_add_child(header, title);

    Rid clearBtn = Rbutton_create("Clear");
    Rbutton_set_clicked_callback(clearBtn, &NotificationsPanel::onClearClicked, this);
    Rwidget_add_child(header, clearBtn);

    m_summaryLabel = makeWrappedLabel("No notifications");
    Rwidget_add_child(m_root, m_summaryLabel);

    m_scroll = Rwidget_create(R_WIDGET_SCROLL_BOX);
    Rslot_set_fill(m_scroll, 1.0f);
    configureHiddenScroll(m_scroll);
    Rwidget_add_child(m_root, m_scroll);

    m_content = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(m_content, 5.0f);
    Rwidget_set_clipping(m_content, R_TRUE);
    Rwidget_add_child(m_scroll, m_content);

    refresh();
}

void NotificationsPanel::onClearClicked(Rid /*button*/, void* userData) {
    auto* self = static_cast<NotificationsPanel*>(userData);
    notifications().clear();
    self->refresh();
    if (self->m_onChanged) {
        self->m_onChanged();
    }
}

void NotificationsPanel::refresh() {
    const uint64_t generation = notifications().generation();
    if (generation == m_renderedGeneration) {
        return;
    }
    m_renderedGeneration = generation;

    const NotificationCounts counts = notifications().counts();
    std::string summary = std::to_string(counts.total) + " entries";
    if (counts.error > 0 || counts.crash > 0) {
        summary += " · " + std::to_string(counts.error + counts.crash) + " errors";
    }
    if (counts.crash > 0) {
        summary += " (" + std::to_string(counts.crash) + " crash)";
    }
    if (counts.warning > 0) {
        summary += " · " + std::to_string(counts.warning) + " warnings";
    }
    if (counts.missing > 0) {
        summary += " · " + std::to_string(counts.missing) + " missing";
    }
    if (counts.unseen > 0) {
        summary += " · " + std::to_string(counts.unseen) + " unseen";
    }
    Rlabel_set_text(m_summaryLabel, summary.c_str());

    Rwidget_clear_children(m_content);

    const auto entries = notifications().snapshot();
    if (entries.empty()) {
        Rwidget_add_child(m_content, makeWrappedLabel("No notifications — runtime issues will appear here."));
        return;
    }

    constexpr size_t kMaxRendered = 200;
    const size_t start = entries.size() > kMaxRendered ? entries.size() - kMaxRendered : 0;
    if (start > 0) {
        Rwidget_add_child(m_content, makeWrappedLabel("Showing the newest entries; earlier entries were trimmed."));
    }

    // Newest first so the latest issue is visible without scrolling.
    for (size_t i = entries.size(); i > start; --i) {
        const NotificationEntry& entry = entries[i - 1];
        std::string text = "[";
        text += notificationSeverityName(entry.severity);
        text += "] ";
        text += formatClock(entry.time);
        text += " · ";
        text += entry.source.empty() ? "Editor" : entry.source;
        text += " · ";
        text += entry.title;
        if (entry.repeats > 1) {
            text += "  (x" + std::to_string(entry.repeats) + ")";
        }
        if (!entry.detail.empty()) {
            text += "\n";
            text += entry.detail;
        }
        Rid label = makeWrappedLabel(text.c_str());
        const SeverityColor color = notificationColor(static_cast<int>(entry.severity));
        Rlabel_set_color(label, color.r, color.g, color.b, 1.0f);
        Rwidget_add_child(m_content, label);
    }
}

} // namespace hela::ui
