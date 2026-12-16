#pragma once

#include "ui/theme.hpp"

#include <Raven.h>

namespace hela::ui {

/// Hair silhouette used by the procedural deity portraits.
enum class PortraitHair {
    Bald,
    Short,
    Long,
    Braided,
    Wild,
    Hooded
};

/// Headgear options for the procedural deity portraits.
enum class PortraitHeadgear {
    None,
    Crown,
    Horned,
    Winged,
    Helm,
    Hood,
    Antlers,
    Circlet
};

enum class PortraitBeard {
    None,
    Short,
    Long,
    Forked
};

/// Complete description of a stylized Norse face sprite.
struct PortraitStyle {
    Rgb skin = {0.86f, 0.69f, 0.55f};
    Rgb hair = {0.32f, 0.21f, 0.14f};
    Rgb eye = {0.38f, 0.72f, 0.95f};
    Rgb accent = palette::kGold;
    Rgb backdrop = {0.07f, 0.11f, 0.18f};
    PortraitHair hairStyle = PortraitHair::Short;
    PortraitHeadgear headgear = PortraitHeadgear::None;
    PortraitBeard beard = PortraitBeard::None;
    int rune = 8;
    bool feminine = false;
    bool halfDead = false;
    bool glowingEyes = false;
};

/// Paints a stylized face medallion at the given size (square canvas).
void paintDeityPortrait(RPainter* painter, float width, float height, const PortraitStyle& style);

/// Creates a self-contained custom widget showing the portrait, owning a copy of the style.
Rid makeDeityPortraitWidget(const PortraitStyle& style, float size);

} // namespace hela::ui