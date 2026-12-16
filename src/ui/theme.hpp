#pragma once

namespace hela::ui {

/// A simple RGB color used by custom-painted widgets (particles, portraits, graphs).
struct Rgb {
    float r;
    float g;
    float b;
};

/// Helheim palette shared by custom painters, pills and graph widgets.
/// Kept in sync with the "Helheim" Raven theme defined in theme.cpp.
namespace palette {
inline constexpr Rgb kObsidian{0.027f, 0.043f, 0.071f}; // window backdrop
inline constexpr Rgb kPanel{0.047f, 0.075f, 0.118f};    // panel surface
inline constexpr Rgb kPanelRaised{0.059f, 0.098f, 0.157f};
inline constexpr Rgb kBorder{0.137f, 0.196f, 0.290f};
inline constexpr Rgb kBorderBright{0.220f, 0.318f, 0.451f};
inline constexpr Rgb kText{0.906f, 0.937f, 0.980f};
inline constexpr Rgb kTextMuted{0.561f, 0.639f, 0.737f};
inline constexpr Rgb kTextDim{0.431f, 0.506f, 0.608f};
inline constexpr Rgb kGold{0.914f, 0.706f, 0.298f};
inline constexpr Rgb kGoldBright{0.961f, 0.776f, 0.404f};
inline constexpr Rgb kGoldDim{0.769f, 0.565f, 0.173f};
inline constexpr Rgb kFrost{0.435f, 0.827f, 1.0f};
inline constexpr Rgb kFrostDim{0.31f, 0.56f, 0.72f};
inline constexpr Rgb kEmber{1.0f, 0.56f, 0.26f};
inline constexpr Rgb kSuccess{0.404f, 0.816f, 0.561f};
inline constexpr Rgb kWarning{0.949f, 0.757f, 0.306f};
inline constexpr Rgb kDanger{0.949f, 0.427f, 0.427f};
inline constexpr Rgb kViolet{0.706f, 0.549f, 1.0f};
} // namespace palette

/// Applies the "Helheim" dark obsidian + gold + frost theme to Raven.
/// Call once after Rinit() and before creating windows/widgets.
void applyHelaTheme();

} // namespace hela::ui