#pragma once

#include <Raven.h>

namespace hela::ui {

/// Scroll box with wheel/trackpad scrolling but no visible scrollbar, clipped to its bounds.
inline void configureHiddenScroll(Rid scrollBox) {
    Rwidget_set_metric(scrollBox, R_METRIC_SCROLLBAR_SIZE, 0.0f);
    Rwidget_set_clipping(scrollBox, R_TRUE);
}

/// Single-line or wrapped label that clips to its arranged width.
inline Rid makeWrappedLabel(const char* text) {
    Rid label = Rlabel_create(text);
    Rlabel_set_wrap(label, R_TRUE);
    return label;
}

/// Severity color used by notification and problem entries.
struct SeverityColor {
    float r;
    float g;
    float b;
};

inline SeverityColor notificationColor(int severity) {
    // 0 Info, 1 Warning, 2 Missing, 3 Error, 4 Crash
    switch (severity) {
    case 0:
        return {0.72f, 0.84f, 0.96f};
    case 1:
        return {0.98f, 0.80f, 0.42f};
    case 2:
        return {0.58f, 0.86f, 0.99f};
    case 3:
        return {0.98f, 0.48f, 0.44f};
    case 4:
        return {1.00f, 0.36f, 0.40f};
    default:
        return {0.85f, 0.88f, 0.92f};
    }
}

} // namespace hela::ui
