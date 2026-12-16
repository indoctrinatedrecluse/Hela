#pragma once

#include <Raven.h>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace hela::ui {

/// Editor notification center: renders the NotificationManager journal (errors,
/// misses, warnings, crashes) with severity colors, wrapped details, filtering,
/// per-entry dismissal and hidden scrollbars.
class NotificationsPanel {
public:
    explicit NotificationsPanel(std::function<void()> onChanged = {});

    Rid widget() const { return m_root; }

    /// Rebuilds the list when the notification journal changed.
    void refresh();

private:
    struct DismissBinding {
        Rid button = R_INVALID_ID;
        uint64_t sequence = 0;
    };

    static void onClearClicked(Rid button, void* userData);
    static void onClearMissingClicked(Rid button, void* userData);
    static void onFilterChanged(Rid input, const char* text, void* userData);
    static void onDismissClicked(Rid button, void* userData);

    Rid m_root = R_INVALID_ID;
    Rid m_summaryLabel = R_INVALID_ID;
    Rid m_filterInput = R_INVALID_ID;
    Rid m_scroll = R_INVALID_ID;
    Rid m_content = R_INVALID_ID;
    uint64_t m_renderedGeneration = UINT64_MAX;
    std::string m_filter;
    std::vector<DismissBinding> m_dismissBindings;
    std::function<void()> m_onChanged;
};

} // namespace hela::ui
