#pragma once

#include "ui/theme.hpp"

#include <Raven.h>

#include <algorithm>
#include <string>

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

/// Label wearing a theme style class ("title", "section", "eyebrow", "muted"...).
inline Rid makeStyledLabel(const char* text, const char* styleClass) {
    Rid label = makeWrappedLabel(text);
    if (styleClass != nullptr && styleClass[0] != '\0') {
        Rwidget_set_class(label, styleClass);
    }
    return label;
}

/// Wrapped Markdown label rendered with the theme's rich text colors.
inline Rid makeMarkdownLabel(const char* markdownText) {
    Rid label = Rlabel_create(markdownText);
    Rlabel_set_markdown(label, R_TRUE);
    Rlabel_set_wrap(label, R_TRUE);
    return label;
}

/// Markdown label whose text the user can select and copy.
inline Rid makeSelectableMarkdownLabel(const char* markdownText) {
    Rid label = makeMarkdownLabel(markdownText);
    Rlabel_set_selectable(label, R_TRUE);
    return label;
}

/// Escapes Markdown control characters so dynamic strings render literally.
inline std::string mdEscape(const std::string& text) {
    std::string out;
    out.reserve(text.size() + 16);
    for (const char c : text) {
        switch (c) {
        case '\\': case '*': case '_': case '`': case '[': case ']':
        case '~': case '#': case '<': case '>': case '|':
            out += '\\';
            out += c;
            break;
        default:
            out += c;
            break;
        }
    }
    return out;
}

/// A bounded card surface with rounded corners, fill, outline and inner padding.
inline Rid makeCard(float padding = 12.0f,
                    Rgb background = palette::kPanel,
                    Rgb border = palette::kBorder,
                    float radius = 10.0f,
                    float borderAlpha = 1.0f) {
    Rid card = Rwidget_create(R_WIDGET_BORDER);
    Rborder_set_background(card, background.r, background.g, background.b, 1.0f);
    Rborder_set_outline(card, 1.0f, border.r, border.g, border.b, borderAlpha);
    Rborder_set_corner_radius(card, radius, radius, radius, radius);
    Rborder_set_padding(card, padding, padding, padding, padding);
    return card;
}

/// A raised card used for hero surfaces, dialogs and grouped headers.
inline Rid makeRaisedCard(float padding = 14.0f) {
    return makeCard(padding, palette::kPanelRaised, palette::kBorderBright, 12.0f, 0.85f);
}

/// A compact rounded tag / chip with tinted background and outline.
inline Rid makePill(const char* text,
                    Rgb color,
                    float fontSize = 11.0f,
                    float backgroundAlpha = 0.16f) {
    Rid pill = Rwidget_create(R_WIDGET_BORDER);
    Rborder_set_background(pill, color.r, color.g, color.b, backgroundAlpha);
    Rborder_set_outline(pill, 1.0f, color.r, color.g, color.b, 0.45f);
    Rborder_set_corner_radius(pill, 10.0f, 10.0f, 10.0f, 10.0f);
    Rborder_set_padding(pill, 8.0f, 2.0f, 8.0f, 2.0f);

    Rid label = Rlabel_create(text);
    Rlabel_set_text_size(label, fontSize);
    const Rgb bright{std::min(1.0f, color.r * 1.08f + 0.06f),
                     std::min(1.0f, color.g * 1.08f + 0.06f),
                     std::min(1.0f, color.b * 1.08f + 0.06f)};
    Rlabel_set_color(label, bright.r, bright.g, bright.b, 1.0f);
    Rwidget_add_child(pill, label);
    return pill;
}

/// Icon rendered from Raven's bundled Lucide set, tinted with the current text color.
inline Rid makeIcon(const char* iconName, float size = 16.0f) {
    Rid image = Rwidget_create(R_WIDGET_IMAGE);
    Rid texture = Ricon_get(iconName);
    if (texture != R_INVALID_ID) {
        Rimage_set_texture(image, texture);
    }
    Rimage_set_tint_text(image, R_TRUE);
    Rimage_set_stretch(image, R_STRETCH_FIT);
    Rwidget_set_size(image, size, size);
    return image;
}

/// Button whose label is preceded by a themed icon (Lucide name without "raven:").
inline Rid makeIconButton(const char* iconName, const char* text) {
    Rid button = Rwidget_create(R_WIDGET_BUTTON);
    Rid row = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(row, 6.0f);
    Rid icon = makeIcon(iconName, 14.0f);
    Rslot_set_valign(icon, R_VALIGN_CENTER);
    Rwidget_add_child(row, icon);
    Rid label = Rlabel_create(text);
    Rslot_set_valign(label, R_VALIGN_CENTER);
    Rwidget_add_child(row, label);
    Rwidget_add_child(button, row);
    return button;
}

/// Header row: icon + styled section title, optionally followed by extra widgets.
inline Rid makeSectionHeader(const char* iconName, const char* title, float iconSize = 15.0f) {
    Rid row = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(row, 7.0f);
    if (iconName != nullptr && iconName[0] != '\0') {
        Rid icon = makeIcon(iconName, iconSize);
        Rslot_set_valign(icon, R_VALIGN_CENTER);
        Rwidget_add_child(row, icon);
    }
    Rid label = makeStyledLabel(title, "section");
    Rslot_set_fill(label, 1.0f);
    Rslot_set_valign(label, R_VALIGN_CENTER);
    Rwidget_add_child(row, label);
    return row;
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
        return {palette::kFrost.r, palette::kFrost.g, palette::kFrost.b};
    case 1:
        return {palette::kWarning.r, palette::kWarning.g, palette::kWarning.b};
    case 2:
        return {0.58f, 0.86f, 0.99f};
    case 3:
        return {palette::kDanger.r, palette::kDanger.g, palette::kDanger.b};
    case 4:
        return {1.00f, 0.36f, 0.40f};
    default:
        return {0.82f, 0.88f, 0.96f};
    }
}

} // namespace hela::ui
