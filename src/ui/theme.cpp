#include "ui/theme.hpp"

#include <Raven.h>

namespace hela::ui {

namespace {

// The Helheim theme: obsidian surfaces, frost-blue text, gold accent, subtle
// glass-friendly rims and per-class text styles used across the UI.
const char* const kHelheimThemeXml = R"XML(<?xml version="1.0" encoding="UTF-8"?>
<Theme Name="Helheim" Look="RavenDark" Dark="true" Material="Solid" Accent="#E9B44C" CornerRadius="8">
    <Colors
        Window="#070B12" Panel="#0C131E" Border="#23324A"
        Text="#DCE7F5" TextDisabled="#6D7C92" TextPlaceholder="#5A6A82"
        Accent="#E9B44C" AccentHovered="#F5C667" AccentPressed="#C4902C" AccentText="#1A1305"
        Control="#141F30" ControlHovered="#1D2C43" ControlPressed="#101A29" ControlBorder="#2C3F5C"
        Input="#070C15" Focus="#6FD3FF" Selection="#2A4866" RowHovered="#152238"
        Track="#1B2A3F" Handle="#3A5378" HandleHovered="#4D6E9C"
        Separator="#FFFFFF14" Header="#0A121D" HeaderHovered="#15243A" TabActive="#15263D"
        Popup="#101A2A" PopupBorder="#2D4260" Shadow="#000000AA"
        Tooltip="#1A283D" TooltipText="#E7EFFA" Switch="#E9B44C"
        Success="#67D08F" Warning="#F2C14E" Danger="#F26D6D" Link="#6FD3FF"
        Code="#0A1421" SearchMatch="#F2C14E40" SearchCurrent="#F2C14ECC" Spelling="#F26D6D"
        DiffAdded="#3BA55D33" DiffRemoved="#F26D6D33"
        DiffAddedWord="#3BA55D66" DiffRemovedWord="#F26D6D66"/>
    <Metrics
        FontSize="14" CornerRadius="8" BorderWidth="1"
        ControlHeight="30" PaddingX="10" PaddingY="6" Spacing="8"
        ScrollbarSize="8" RowHeight="28" Indent="18" SplitterSize="5"
        CheckSize="16" SliderHandleSize="14" PopupRadius="10" BlurRadius="16"/>
    <Syntax
        Comment="#6E819B" String="#9BD7A8" Number="#F2B56B" Keyword="#7FC8F8"
        Type="#E9B44C" Function="#D3E7FF" Tag="#7FC8F8" Attribute="#E9B44C"
        Punctuation="#8FA3BC" Directive="#B48CFF"
        Heading="#F2C14E" Strong="#FFFFFF" Emphasis="#B7CDE6" Link="#6FD3FF"/>

    <!-- Typography classes (Labels and Markdown labels) -->
    <Style Widget="Label" Class="hero" Text="#F4D58D" FontSize="26"/>
    <Style Widget="Label" Class="title" Text="#EDF4FD" FontSize="20"/>
    <Style Widget="Label" Class="section" Text="#F2C14E" FontSize="15"/>
    <Style Widget="Label" Class="eyebrow" Text="#E9B44C" FontSize="11"/>
    <Style Widget="Label" Class="subtitle" Text="#8FA3BC" FontSize="12"/>
    <Style Widget="Label" Class="muted" Text="#8FA3BC"/>
    <Style Widget="Label" Class="dim" Text="#6E819B" FontSize="12"/>
    <Style Widget="Label" Class="accent" Text="#F2C14E"/>
    <Style Widget="Label" Class="success" Text="#67D08F"/>
    <Style Widget="Label" Class="warning" Text="#F2C14E"/>
    <Style Widget="Label" Class="danger" Text="#F26D6D"/>
    <Style Widget="Label" Class="mono" Text="#B7CDE6" FontSize="12"/>

    <!-- Surfaces -->
    <Style Class="card" Panel="#0F1928" Border="#263A56" CornerRadius="10" Material="Solid"/>
    <Style Class="card-raised" Panel="#132033" Border="#324C6E" CornerRadius="12" Material="Solid"/>
    <Style Class="dialog" Panel="#0B1420" Border="#3B5678" CornerRadius="14" Material="Solid"/>
    <Style Class="banner" Panel="#122136" Border="#3A587E" CornerRadius="10"/>
    <Style Class="statusbar" Panel="#08101A" Border="#1D2C42" CornerRadius="0"/>
    <Style Widget="Button" CornerRadius="8"/>
    <Style Widget="Checkbox" Part="Track" State="Checked" Background="#E9B44C" BorderColor="#E9B44C"/>
    <Style Widget="Label" Class="pill-gold" Text="#F6D58A"/>
    <Style Widget="Label" Class="pill-frost" Text="#8FD8FF"/>
    <Style Widget="Label" Class="pill-success" Text="#7BE0A0"/>
    <Style Widget="Label" Class="pill-danger" Text="#FF8A8A"/>
</Theme>)XML";

} // namespace

void applyHelaTheme() {
    // Start from Raven's flat dark look so shapes and metrics remain crisp.
    Rlook_set(R_LOOK_RAVEN_DARK);
    if (const char* name = Rtheme_load_from_memory(kHelheimThemeXml, 0)) {
        if (Rtheme_use(name)) {
            return;
        }
    }
    // Fallback if the theme XML ever fails to parse: set the core palette directly.
    Rtheme_set_accent(palette::kGold.r, palette::kGold.g, palette::kGold.b);
    Rtheme_set_color(R_COLOR_WINDOW, palette::kObsidian.r, palette::kObsidian.g, palette::kObsidian.b, 1.0f);
    Rtheme_set_color(R_COLOR_PANEL, palette::kPanel.r, palette::kPanel.g, palette::kPanel.b, 1.0f);
    Rtheme_set_color(R_COLOR_TEXT, palette::kText.r, palette::kText.g, palette::kText.b, 1.0f);
    Rtheme_set_color(R_COLOR_BORDER, palette::kBorder.r, palette::kBorder.g, palette::kBorder.b, 1.0f);
}

} // namespace hela::ui