#include "ui/deity_portrait.hpp"

#include <algorithm>
#include <cmath>

namespace hela::ui {

namespace {

Rgb shade(const Rgb& c, float factor) {
    return Rgb{std::clamp(c.r * factor, 0.0f, 1.0f),
               std::clamp(c.g * factor, 0.0f, 1.0f),
               std::clamp(c.b * factor, 0.0f, 1.0f)};
}

void drawRune(RPainter* painter, int rune, float cx, float cy, float h, float thickness,
              const Rgb& color, float alpha) {
    const float w = h * 0.62f;
    const auto seg = [&](float x0, float y0, float x1, float y1) {
        Rdraw_line(painter, cx + x0 * w, cy + y0 * h * 0.5f, cx + x1 * w, cy + y1 * h * 0.5f,
                   thickness, color.r, color.g, color.b, alpha);
    };
    switch (((rune % 16) + 16) % 16) {
    case 0: // Algiz
        seg(0.0f, -1.0f, 0.0f, 1.0f);
        seg(0.0f, -0.1f, -0.75f, -0.75f);
        seg(0.0f, -0.1f, 0.75f, -0.75f);
        break;
    case 1: // Tiwaz
        seg(0.0f, -1.0f, 0.0f, 1.0f);
        seg(0.0f, -1.0f, -0.7f, -0.35f);
        seg(0.0f, -1.0f, 0.7f, -0.35f);
        break;
    case 2: // Thurisaz
        seg(0.0f, -1.0f, 0.0f, 1.0f);
        seg(-0.55f, -0.45f, 0.6f, 0.0f);
        seg(0.6f, 0.0f, -0.55f, 0.45f);
        break;
    case 3: // Ansuz
        seg(0.0f, -1.0f, 0.0f, 1.0f);
        seg(0.0f, -0.95f, 0.65f, -0.45f);
        seg(0.0f, -0.4f, 0.65f, 0.1f);
        break;
    case 4: // Raidho
        seg(0.0f, -1.0f, 0.0f, 1.0f);
        seg(0.0f, -1.0f, 0.65f, -0.55f);
        seg(0.65f, -0.55f, 0.0f, -0.1f);
        seg(0.0f, -0.1f, 0.65f, 0.45f);
        seg(0.65f, 0.45f, 0.0f, 1.0f);
        break;
    case 5: // Kaunaz
        seg(-0.6f, -0.8f, 0.55f, -0.1f);
        seg(0.55f, -0.1f, -0.6f, 0.6f);
        break;
    case 6: // Gebo
        seg(-0.65f, -0.85f, 0.65f, 0.85f);
        seg(0.65f, -0.85f, -0.65f, 0.85f);
        break;
    case 7: // Wunjo
        seg(0.0f, -1.0f, 0.0f, 1.0f);
        seg(0.0f, -1.0f, 0.65f, -0.55f);
        seg(0.65f, -0.55f, 0.0f, -0.1f);
        break;
    case 8: // Hagalaz
        seg(-0.6f, -1.0f, -0.6f, 1.0f);
        seg(0.6f, -1.0f, 0.6f, 1.0f);
        seg(-0.6f, -0.75f, 0.6f, 0.75f);
        break;
    case 9: // Isa
        seg(0.0f, -1.0f, 0.0f, 1.0f);
        break;
    case 10: // Jera
        seg(-0.7f, -0.8f, -0.1f, -0.15f);
        seg(-0.1f, -0.15f, -0.7f, 0.5f);
        seg(0.7f, -0.5f, 0.1f, 0.15f);
        seg(0.1f, 0.15f, 0.7f, 0.8f);
        break;
    case 11: // Eihwaz
        seg(0.0f, -1.0f, 0.0f, 1.0f);
        seg(0.0f, -1.0f, 0.5f, -0.65f);
        seg(0.0f, 1.0f, -0.5f, 0.65f);
        break;
    case 12: // Perthro
        seg(0.0f, -1.0f, 0.0f, 1.0f);
        seg(-0.55f, -0.75f, 0.55f, -0.25f);
        seg(0.55f, -0.25f, -0.55f, 0.25f);
        seg(-0.55f, 0.25f, 0.55f, 0.75f);
        break;
    case 13: // Sowilo
        seg(0.6f, -1.0f, -0.5f, -0.15f);
        seg(-0.5f, -0.15f, 0.5f, 0.15f);
        seg(0.5f, 0.15f, -0.6f, 1.0f);
        break;
    case 14: // Berkana
        seg(0.0f, -1.0f, 0.0f, 1.0f);
        seg(0.0f, -1.0f, 0.6f, -0.55f);
        seg(0.6f, -0.55f, 0.0f, -0.1f);
        seg(0.0f, -0.1f, 0.6f, 0.35f);
        seg(0.6f, 0.35f, 0.0f, 0.85f);
        break;
    default: { // Othala
        seg(0.0f, -1.0f, 0.7f, -0.35f);
        seg(0.7f, -0.35f, 0.0f, 0.3f);
        seg(0.0f, 0.3f, -0.7f, -0.35f);
        seg(-0.7f, -0.35f, 0.0f, -1.0f);
        seg(0.0f, 0.3f, -0.55f, 1.0f);
        seg(0.0f, 0.3f, 0.55f, 1.0f);
        break;
    }
    }
}

} // namespace

void paintDeityPortrait(RPainter* painter, float width, float height, const PortraitStyle& st) {
    if (!painter || width <= 0.0f || height <= 0.0f) {
        return;
    }
    const float s = std::min(width, height);
    const float cx = width * 0.5f;
    const float cy = height * 0.5f;
    const float R = s * 0.5f - 1.5f;
    const float headR = R * 0.37f;
    const float headY = cy - R * 0.05f;
    const Rgb skinShade = shade(st.skin, 0.78f);
    const Rgb hairShade = shade(st.hair, 0.7f);
    const Rgb corpse{0.42f, 0.56f, 0.66f};

    // Medallion backdrop with glow and subtle layered sheen
    Rdraw_shadow(painter, cx - R, cy - R, R * 2.0f, R * 2.0f, R, s * 0.16f,
                 st.accent.r, st.accent.g, st.accent.b, 0.38f);
    Rdraw_circle(painter, cx, cy, R, st.backdrop.r, st.backdrop.g, st.backdrop.b, 0.98f);
    Rdraw_circle(painter, cx, cy - R * 0.14f, R * 0.76f,
                 std::min(1.0f, st.backdrop.r + 0.07f), std::min(1.0f, st.backdrop.g + 0.10f),
                 std::min(1.0f, st.backdrop.b + 0.15f), 0.55f);
    Rdraw_circle(painter, cx, cy - R * 0.26f, R * 0.46f,
                 std::min(1.0f, st.accent.r), std::min(1.0f, st.accent.g),
                 std::min(1.0f, st.accent.b), 0.08f);
    Rdraw_rect_outline(painter, cx - R, cy - R, R * 2.0f, R * 2.0f, R, 1.8f,
                       st.accent.r, st.accent.g, st.accent.b, 0.85f);
    Rdraw_rect_outline(painter, cx - R * 0.9f, cy - R * 0.9f, R * 1.8f, R * 1.8f, R * 0.9f, 1.0f,
                       palette::kFrost.r, palette::kFrost.g, palette::kFrost.b, 0.16f);

    // Cloak / shoulders clipped inside the medallion bounds
    Rdraw_push_clip_rect(painter, cx - R * 0.96f, cy - R * 0.96f, R * 1.92f, R * 1.92f);
    const Rgb cloak = shade(st.accent, 0.38f);
    Rdraw_rect(painter, cx - R * 0.58f, cy + R * 0.5f, R * 1.16f, R * 0.62f, R * 0.22f,
               cloak.r, cloak.g, cloak.b, 0.95f);
    Rdraw_rect(painter, cx - R * 0.16f, cy + R * 0.36f, R * 0.32f, R * 0.3f, R * 0.08f,
               skinShade.r, skinShade.g, skinShade.b, 1.0f);

    // Hair / hood silhouette behind the face
    if (st.hairStyle == PortraitHair::Hooded || st.headgear == PortraitHeadgear::Hood) {
        const Rgb hood = st.headgear == PortraitHeadgear::Hood ? shade(st.accent, 0.45f)
                                                               : shade(st.hair, 0.8f);
        Rdraw_circle(painter, cx, headY - R * 0.06f, headR * 1.42f, hood.r, hood.g, hood.b, 0.98f);
        Rdraw_circle(painter, cx, headY + R * 0.12f, headR * 1.12f,
                     std::min(1.0f, hood.r + 0.04f), std::min(1.0f, hood.g + 0.05f),
                     std::min(1.0f, hood.b + 0.06f), 1.0f);
    } else if (st.hairStyle != PortraitHair::Bald) {
        Rdraw_circle(painter, cx, headY - headR * 0.2f, headR * 1.16f,
                     st.hair.r, st.hair.g, st.hair.b, 0.98f);
        if (st.hairStyle == PortraitHair::Long || st.hairStyle == PortraitHair::Braided) {
            const float lockW = headR * 0.36f;
            Rdraw_rect(painter, cx - headR * 1.12f, headY - headR * 0.1f, lockW, headR * 1.7f,
                       lockW * 0.5f, st.hair.r, st.hair.g, st.hair.b, 0.98f);
            Rdraw_rect(painter, cx + headR * 1.12f - lockW, headY - headR * 0.1f, lockW,
                       headR * 1.7f, lockW * 0.5f, st.hair.r, st.hair.g, st.hair.b, 0.98f);
            if (st.hairStyle == PortraitHair::Braided) {
                for (int k = 0; k < 4; ++k) {
                    const float yy = headY + headR * (0.45f + 0.36f * float(k));
                    Rdraw_circle(painter, cx - headR * 0.98f, yy, headR * 0.16f,
                                 hairShade.r, hairShade.g, hairShade.b, 0.95f);
                    Rdraw_circle(painter, cx + headR * 0.98f, yy, headR * 0.16f,
                                 hairShade.r, hairShade.g, hairShade.b, 0.95f);
                }
            }
        } else if (st.hairStyle == PortraitHair::Wild) {
            for (int k = 0; k < 7; ++k) {
                const float a = 3.14159f * (1.08f + 0.14f * float(k));
                const float bx = cx + std::cos(a) * headR * 0.98f;
                const float by = headY - std::sin(a) * headR * 0.9f;
                const float tx = cx + std::cos(a) * headR * 1.65f;
                const float ty = headY - std::sin(a) * headR * 1.55f;
                Rdraw_line(painter, bx, by, tx, ty, headR * 0.22f,
                           st.hair.r, st.hair.g, st.hair.b, 0.98f);
            }
        }
    }

    // Ears
    Rdraw_circle(painter, cx - headR * 0.98f, headY + headR * 0.08f, headR * 0.19f,
                 skinShade.r, skinShade.g, skinShade.b, 1.0f);
    Rdraw_circle(painter, cx + headR * 0.98f, headY + headR * 0.08f, headR * 0.19f,
                 skinShade.r, skinShade.g, skinShade.b, 1.0f);

    // Face base (slightly taller oval for long faces)
    const float faceRx = st.feminine ? headR * 0.94f : headR;
    const float faceRy = headR * (st.feminine ? 1.06f : 1.02f);
    Rdraw_circle(painter, cx, headY, faceRx, skinShade.r, skinShade.g, skinShade.b, 1.0f);
    Rdraw_circle(painter, cx, headY - headR * 0.04f, faceRx * 0.96f,
                 st.skin.r, st.skin.g, st.skin.b, 1.0f);
    Rdraw_circle(painter, cx, headY + faceRy * 0.16f, faceRx * 0.82f,
                 st.skin.r, st.skin.g, st.skin.b, 0.55f);

    // Half-dead Hela split: corpse-blue right half with a stitched seam
    if (st.halfDead) {
        Rdraw_push_clip_rect(painter, cx, headY - faceRy - 1.0f, faceRx + 1.0f, faceRy * 2.0f + 2.0f);
        Rdraw_circle(painter, cx, headY - headR * 0.04f, faceRx * 0.99f,
                     corpse.r, corpse.g, corpse.b, 0.97f);
        Rdraw_circle(painter, cx, headY + faceRy * 0.16f, faceRx * 0.84f,
                     corpse.r, corpse.g, corpse.b, 0.55f);
        Rdraw_pop_clip_rect(painter);
        for (int k = 0; k < 5; ++k) {
            const float yy = headY - headR * 0.62f + headR * 0.28f * float(k);
            const Rgb seam = shade(st.skin, 0.45f);
            Rdraw_line(painter, cx - headR * 0.14f, yy + headR * 0.05f,
                       cx + headR * 0.12f, yy - headR * 0.04f, 1.0f,
                       seam.r, seam.g, seam.b, 0.85f);
        }
    }

    // Hair fringe over the forehead
    if (st.hairStyle != PortraitHair::Bald && st.headgear != PortraitHeadgear::Helm &&
        st.hairStyle != PortraitHair::Hooded) {
        Rdraw_circle(painter, cx, headY - headR * 0.72f, headR * 0.92f,
                     st.hair.r, st.hair.g, st.hair.b, 1.0f);
        if (st.feminine) {
            Rdraw_line(painter, cx - headR * 0.75f, headY - headR * 0.42f,
                       cx - headR * 0.35f, headY - headR * 0.12f, headR * 0.12f,
                       st.hair.r, st.hair.g, st.hair.b, 0.95f);
            Rdraw_line(painter, cx + headR * 0.75f, headY - headR * 0.42f,
                       cx + headR * 0.35f, headY - headR * 0.12f, headR * 0.12f,
                       st.hair.r, st.hair.g, st.hair.b, 0.95f);
        }
    }

    // Beard and moustache
    if (st.beard != PortraitBeard::None) {
        const float bw = headR * (st.beard == PortraitBeard::Short ? 0.72f : 0.92f);
        const float bh = st.beard == PortraitBeard::Short ? headR * 0.72f : headR * 1.12f;
        Rdraw_triangle(painter, cx - bw, headY + headR * 0.18f, cx + bw, headY + headR * 0.18f,
                       cx, headY + bh, st.hair.r, st.hair.g, st.hair.b, 0.98f);
        Rdraw_circle(painter, cx, headY + headR * 0.34f, headR * 0.55f,
                     st.hair.r, st.hair.g, st.hair.b, 0.95f);
        if (st.beard == PortraitBeard::Forked) {
            Rdraw_triangle(painter, cx - bw * 0.78f, headY + headR * 0.72f,
                           cx - bw * 0.18f, headY + headR * 0.72f, cx - bw * 0.55f,
                           headY + headR * 1.5f, st.hair.r, st.hair.g, st.hair.b, 0.98f);
            Rdraw_triangle(painter, cx + bw * 0.18f, headY + headR * 0.72f,
                           cx + bw * 0.78f, headY + headR * 0.72f, cx + bw * 0.55f,
                           headY + headR * 1.5f, st.hair.r, st.hair.g, st.hair.b, 0.98f);
        }
        Rdraw_line(painter, cx - headR * 0.42f, headY + headR * 0.4f,
                   cx - headR * 0.12f, headY + headR * 0.52f, headR * 0.14f,
                   hairShade.r, hairShade.g, hairShade.b, 0.95f);
        Rdraw_line(painter, cx + headR * 0.42f, headY + headR * 0.4f,
                   cx + headR * 0.12f, headY + headR * 0.52f, headR * 0.14f,
                   hairShade.r, hairShade.g, hairShade.b, 0.95f);
    } else {
        const float mouthY = headY + headR * 0.5f;
        const Rgb lip = shade(st.skin, 0.5f);
        Rdraw_line(painter, cx - headR * 0.3f, mouthY, cx + headR * 0.3f, mouthY,
                   headR * 0.1f, lip.r, lip.g, lip.b, 0.95f);
    }

    // Nose
    Rdraw_line(painter, cx, headY - headR * 0.06f, cx - headR * 0.07f, headY + headR * 0.3f,
               headR * 0.09f, skinShade.r, skinShade.g, skinShade.b, 0.9f);

    // Eyes: sockets, glowing irises, brows
    const float eyeY = headY - headR * 0.1f;
    const float eyeDx = headR * 0.42f;
    for (int side = 0; side < 2; ++side) {
        const float ex = cx + (side == 0 ? -eyeDx : eyeDx);
        const Rgb socket = shade(st.skin, 0.42f);
        Rdraw_circle(painter, ex, eyeY, headR * 0.16f, socket.r, socket.g, socket.b, 0.9f);
        Rgb iris = st.eye;
        if (st.halfDead && side == 1) {
            iris = palette::kFrost;
        }
        if (st.glowingEyes || (st.halfDead && side == 1)) {
            Rdraw_shadow(painter, ex - headR * 0.12f, eyeY - headR * 0.12f, headR * 0.24f,
                         headR * 0.24f, headR * 0.12f, headR * 0.3f, iris.r, iris.g, iris.b, 0.55f);
        }
        Rdraw_circle(painter, ex, eyeY, headR * 0.09f, iris.r, iris.g, iris.b, 1.0f);
        Rdraw_circle(painter, ex, eyeY, headR * 0.036f, 0.04f, 0.05f, 0.07f, 0.95f);
        const Rgb brow = st.hairStyle == PortraitHair::Bald ? hairShade : st.hair;
        Rdraw_line(painter, ex - headR * 0.22f, eyeY - headR * 0.3f, ex + headR * 0.22f,
                   eyeY - headR * 0.24f, headR * 0.1f, brow.r, brow.g, brow.b, 0.95f);
    }

    // Headgear drawn over the brow
    const Rgb metal = palette::kGold;
    const Rgb metalHi = palette::kGoldBright;
    switch (st.headgear) {
    case PortraitHeadgear::Crown: {
        Rdraw_rect(painter, cx - headR * 0.92f, headY - headR * 0.88f, headR * 1.84f,
                   headR * 0.26f, headR * 0.06f, metal.r, metal.g, metal.b, 0.98f);
        for (int k = -1; k <= 1; ++k) {
            const float bx = cx + headR * 0.55f * float(k);
            Rdraw_triangle(painter, bx - headR * 0.16f, headY - headR * 0.84f,
                           bx + headR * 0.16f, headY - headR * 0.84f, bx,
                           headY - headR * (k == 0 ? 1.32f : 1.12f), metalHi.r, metalHi.g,
                           metalHi.b, 0.98f);
        }
        Rdraw_circle(painter, cx, headY - headR * 0.78f, headR * 0.09f,
                     palette::kFrost.r, palette::kFrost.g, palette::kFrost.b, 1.0f);
        break;
    }
    case PortraitHeadgear::Horned: {
        for (int side = 0; side < 2; ++side) {
            const float dir = side == 0 ? -1.0f : 1.0f;
            const float sx = cx + dir * headR * 0.62f;
            const float sy = headY - headR * 0.58f;
            Rdraw_curve(painter, sx, sy, cx + dir * headR * 1.35f, headY - headR * 1.05f,
                        cx + dir * headR * 1.85f, headY - headR * 0.95f,
                        cx + dir * headR * 1.5f, headY - headR * 1.65f,
                        headR * 0.22f, 0.82f, 0.77f, 0.66f, 0.98f);
            Rdraw_curve(painter, sx, sy, cx + dir * headR * 1.3f, headY - headR * 1.0f,
                        cx + dir * headR * 1.75f, headY - headR * 0.9f,
                        cx + dir * headR * 1.45f, headY - headR * 1.55f,
                        headR * 0.09f, 0.96f, 0.91f, 0.78f, 0.85f);
        }
        break;
    }
    case PortraitHeadgear::Winged: {
        for (int side = 0; side < 2; ++side) {
            const float dir = side == 0 ? -1.0f : 1.0f;
            for (int k = 0; k < 3; ++k) {
                const float bx = cx + dir * headR * 0.72f;
                const float by = headY - headR * (0.55f + 0.22f * float(k));
                Rdraw_triangle(painter, bx, by + headR * 0.22f,
                               bx + dir * headR * (1.45f + 0.2f * float(k)), by - headR * 0.1f,
                               bx + dir * headR * 0.6f, by - headR * 0.35f,
                               0.94f, 0.97f, 1.0f, 0.9f);
            }
        }
        break;
    }
    case PortraitHeadgear::Helm: {
        const Rgb helmDark = shade(metal, 0.72f);
        Rdraw_circle(painter, cx, headY - headR * 0.34f, headR * 1.05f,
                     helmDark.r, helmDark.g, helmDark.b, 0.98f);
        Rdraw_circle(painter, cx, headY - headR * 0.46f, headR * 0.86f,
                     metal.r, metal.g, metal.b, 0.98f);
        Rdraw_rect(painter, cx - headR * 0.1f, headY - headR * 0.22f, headR * 0.2f,
                   headR * 0.95f, headR * 0.05f, metalHi.r, metalHi.g, metalHi.b, 0.95f);
        break;
    }
    case PortraitHeadgear::Hood: {
        Rdraw_rect_outline(painter, cx - headR * 1.12f, headY - headR * 1.15f,
                           headR * 2.24f, headR * 2.45f, headR * 1.05f, headR * 0.12f,
                           shade(st.accent, 0.7f).r, shade(st.accent, 0.7f).g,
                           shade(st.accent, 0.7f).b, 0.85f);
        break;
    }
    case PortraitHeadgear::Antlers: {
        for (int side = 0; side < 2; ++side) {
            const float dir = side == 0 ? -1.0f : 1.0f;
            const Rgb bone{0.63f, 0.7f, 0.68f};
            const float bx = cx + dir * headR * 0.5f;
            const float by = headY - headR * 0.75f;
            Rdraw_line(painter, bx, by, bx + dir * headR * 0.75f, by - headR * 1.15f,
                       headR * 0.14f, bone.r, bone.g, bone.b, 0.96f);
            Rdraw_line(painter, bx + dir * headR * 0.35f, by - headR * 0.6f,
                       bx + dir * headR * 0.95f, by - headR * 0.7f, headR * 0.11f,
                       bone.r, bone.g, bone.b, 0.95f);
            Rdraw_line(painter, bx + dir * headR * 0.55f, by - headR * 0.95f,
                       bx + dir * headR * 0.35f, by - headR * 1.55f, headR * 0.1f,
                       bone.r, bone.g, bone.b, 0.95f);
            Rdraw_line(painter, bx + dir * headR * 0.72f, by - headR * 1.12f,
                       bx + dir * headR * 1.25f, by - headR * 1.4f, headR * 0.09f,
                       bone.r, bone.g, bone.b, 0.95f);
        }
        break;
    }
    case PortraitHeadgear::Circlet: {
        Rdraw_line(painter, cx - headR * 0.92f, headY - headR * 0.62f, cx,
                   headY - headR * 0.84f, headR * 0.09f, metal.r, metal.g, metal.b, 0.95f);
        Rdraw_line(painter, cx, headY - headR * 0.84f, cx + headR * 0.92f,
                   headY - headR * 0.62f, headR * 0.09f, metal.r, metal.g, metal.b, 0.95f);
        Rdraw_circle(painter, cx, headY - headR * 0.84f, headR * 0.1f,
                     st.eye.r, st.eye.g, st.eye.b, 1.0f);
        break;
    }
    default:
        break;
    }

    Rdraw_pop_clip_rect(painter);

    // Rune sigil medallion at the lower left of the portrait
    const float runeX = cx - R * 0.62f;
    const float runeY = cy + R * 0.6f;
    const float runeR = R * 0.21f;
    Rdraw_circle(painter, runeX, runeY, runeR, palette::kObsidian.r, palette::kObsidian.g,
                 palette::kObsidian.b, 0.96f);
    Rdraw_rect_outline(painter, runeX - runeR, runeY - runeR, runeR * 2.0f, runeR * 2.0f, runeR,
                       1.2f, st.accent.r, st.accent.g, st.accent.b, 0.9f);
    drawRune(painter, st.rune, runeX, runeY, runeR * 1.25f, std::max(1.2f, runeR * 0.12f),
             palette::kFrost, 0.92f);
}

namespace {

void onPortraitPaint(Rid /*widget*/, RPainter* painter, float width, float height, void* userData) {
    if (painter && userData) {
        paintDeityPortrait(painter, width, height, *static_cast<const PortraitStyle*>(userData));
    }
}

void onPortraitDestroy(Rid /*widget*/, void* userData) {
    delete static_cast<PortraitStyle*>(userData);
}

void onPortraitMeasure(Rid /*widget*/, float* width, float* height, void* /*userData*/) {
    if (width) {
        *width = 72.0f;
    }
    if (height) {
        *height = 72.0f;
    }
}

} // namespace

Rid makeDeityPortraitWidget(const PortraitStyle& style, float size) {
    auto* owned = new PortraitStyle(style);
    Rid widget = Rwidget_create(R_WIDGET_CUSTOM);
    Rcustom_set_paint_callback(widget, &onPortraitPaint, owned);
    Rcustom_set_measure_callback(widget, &onPortraitMeasure, nullptr);
    Rwidget_set_size(widget, size, size);
    Rwidget_set_destroy_callback(widget, &onPortraitDestroy, owned);
    return widget;
}

} // namespace hela::ui