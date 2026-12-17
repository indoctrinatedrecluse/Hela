#include "ui/backdrop_layer.hpp"

#include "core/logger.hpp"
#include "ui/theme.hpp"

#include <algorithm>
#include <filesystem>

namespace hela::ui {

const char* backdropModeName(BackdropMode mode) {
    switch (mode) {
    case BackdropMode::ObsidianParticles:
        return "Obsidian Veil (particles)";
    case BackdropMode::ObsidianPlain:
        return "Obsidian Veil (still)";
    case BackdropMode::Cinematic:
        return "Cinematic Helheim (video loop)";
    case BackdropMode::Thematic:
        return "Gilded Realm (still + embers)";
    }
    return "Obsidian Veil";
}

namespace {

// The scrim keeps text legible over a bright video/still: a soft obsidian wash.
constexpr float kScrimAlpha = 0.42f;

void makeTransparent(Rid widget) {
    if (widget != R_INVALID_ID) {
        Rwidget_set_hit_testable(widget, R_FALSE);
    }
}

} // namespace

BackdropLayer::BackdropLayer(Rid window) : m_window(window) {
    // Bottom-most overlay: base -> still -> video -> readability scrim.
    m_root = Rwidget_create(R_WIDGET_OVERLAY);
    Rslot_set_fill(m_root, 1.0f);
    makeTransparent(m_root);

    m_base = Rwidget_create(R_WIDGET_BORDER);
    Rslot_set_fill(m_base, 1.0f);
    Rborder_set_background(m_base, palette::kObsidian.r, palette::kObsidian.g,
                           palette::kObsidian.b, 1.0f);
    Rborder_set_corner_radius(m_base, 0.0f, 0.0f, 0.0f, 0.0f);
    makeTransparent(m_base);
    Rwidget_add_child(m_root, m_base);

    m_still = Rwidget_create(R_WIDGET_IMAGE);
    Rslot_set_fill(m_still, 1.0f);
    Rimage_set_stretch(m_still, R_STRETCH_COVER);
    Rwidget_set_opacity(m_still, m_opacity);
    makeTransparent(m_still);
    Rwidget_set_visibility(m_still, R_COLLAPSED);
    Rwidget_add_child(m_root, m_still);

    // The VideoView exists even where media is unsupported; it stays collapsed unless a
    // cinematic loop actually loads, so an unsupported backend never paints an error.
    m_video = Rvideo_view_create();
    Rslot_set_fill(m_video, 1.0f);
    Rvideo_view_set_stretch(m_video, R_STRETCH_COVER);
    Rvideo_view_set_controls(m_video, R_FALSE);
    Rvideo_view_set_autoplay(m_video, R_TRUE);
    Rwidget_set_opacity(m_video, m_opacity);
    makeTransparent(m_video);
    Rwidget_set_visibility(m_video, R_COLLAPSED);
    Rwidget_add_child(m_root, m_video);

    m_scrim = Rwidget_create(R_WIDGET_BORDER);
    Rslot_set_fill(m_scrim, 1.0f);
    Rborder_set_background(m_scrim, palette::kObsidian.r, palette::kObsidian.g,
                           palette::kObsidian.b, kScrimAlpha);
    Rborder_set_corner_radius(m_scrim, 0.0f, 0.0f, 0.0f, 0.0f);
    makeTransparent(m_scrim);
    Rwidget_set_visibility(m_scrim, R_COLLAPSED);
    Rwidget_add_child(m_root, m_scrim);
}

BackdropLayer::~BackdropLayer() {
    if (m_video != R_INVALID_ID) {
        Rmedia_player_pause(Rvideo_view_get_player(m_video));
    }
    if (m_stillTexture != R_INVALID_ID) {
        Rtexture_destroy(m_stillTexture);
        m_stillTexture = R_INVALID_ID;
    }
    if (m_root != R_INVALID_ID) {
        Rwidget_destroy(m_root);
        m_root = R_INVALID_ID;
    }
}

void BackdropLayer::setMode(BackdropMode mode) {
    if (m_mode == mode) {
        applyMode();
        return;
    }
    m_mode = mode;
    applyMode();
}

void BackdropLayer::setOpacity(float opacity) {
    m_opacity = std::clamp(opacity, 0.0f, 1.0f);
    if (m_still != R_INVALID_ID) {
        Rwidget_set_opacity(m_still, m_opacity);
    }
    if (m_video != R_INVALID_ID) {
        Rwidget_set_opacity(m_video, m_opacity);
    }
}

void BackdropLayer::setVideoPath(const std::string& path) {
    if (m_videoPath == path) {
        return;
    }
    m_videoPath = path;
    m_videoLoaded = false;
    if (m_mode == BackdropMode::Cinematic) {
        applyMode();
    }
}

void BackdropLayer::setStillPath(const std::string& path) {
    if (m_stillPath == path) {
        return;
    }
    m_stillPath = path;
    m_stillLoaded = false;
    if (m_stillTexture != R_INVALID_ID) {
        Rtexture_destroy(m_stillTexture);
        m_stillTexture = R_INVALID_ID;
    }
    if (m_mode == BackdropMode::Thematic) {
        applyMode();
    }
}

void BackdropLayer::ensureStill() {
    if (m_stillLoaded) {
        return;
    }
    m_stillLoaded = true;
    if (m_stillPath.empty() || !std::filesystem::exists(m_stillPath)) {
        return;
    }
    m_stillTexture = Rtexture_create_from_file(m_stillPath.c_str());
    if (m_stillTexture != R_INVALID_ID) {
        Rimage_set_texture(m_still, m_stillTexture);
    } else {
        logger()->warn("Backdrop: could not decode still image '{}'", m_stillPath);
    }
}

void BackdropLayer::ensureVideo() {
    if (m_videoLoaded) {
        return;
    }
    m_videoLoaded = true;
    if (m_videoPath.empty() || !std::filesystem::exists(m_videoPath)) {
        return;
    }
    if (Rmedia_is_supported() == R_FALSE) {
        logger()->warn("Backdrop: no media backend available for '{}'", m_videoPath);
        return;
    }
    const Rid player = Rvideo_view_get_player(m_video);
    Rmedia_player_set_loop(player, R_TRUE);
    Rmedia_player_set_muted(player, R_TRUE);
    Rmedia_player_set_volume(player, 0.0f);
    if (Rvideo_view_load_file(m_video, m_videoPath.c_str()) == R_FALSE) {
        logger()->warn("Backdrop: could not open video loop '{}'", m_videoPath);
        return;
    }
    Rmedia_player_play(player);
}

void BackdropLayer::applyMode() {
    const bool cinematic = (m_mode == BackdropMode::Cinematic);
    const bool thematic = (m_mode == BackdropMode::Thematic);

    m_mediaActive = false;
    m_statusNote.clear();

    if (cinematic) {
        ensureVideo();
    }
    if (thematic) {
        ensureStill();
    }

    const bool showStill = thematic && m_stillTexture != R_INVALID_ID;
    const bool showVideo = cinematic && m_videoLoaded && !m_videoPath.empty() &&
                           std::filesystem::exists(m_videoPath) &&
                           Rmedia_is_supported() != R_FALSE;

    Rwidget_set_visibility(m_still, showStill ? R_VISIBLE : R_COLLAPSED);
    Rwidget_set_visibility(m_video, showVideo ? R_VISIBLE : R_COLLAPSED);
    Rwidget_set_visibility(m_scrim, (showStill || showVideo) ? R_VISIBLE : R_COLLAPSED);

    m_mediaActive = showStill || showVideo;

    if (showVideo) {
        Rmedia_player_play(Rvideo_view_get_player(m_video));
        m_statusNote = "Cinematic loop";
    } else if (cinematic) {
        m_statusNote = "Cinematic loop unavailable — obsidian fallback";
    } else if (showStill) {
        m_statusNote = "Thematic still";
    } else if (thematic) {
        m_statusNote = "Thematic still unavailable — obsidian fallback";
    }

    if (m_root != R_INVALID_ID) {
        Rwidget_invalidate(m_root);
    }
}

std::string BackdropLayer::statusSummary() const {
    std::string summary = backdropModeName(m_mode);
    if (!m_statusNote.empty()) {
        summary += " — ";
        summary += m_statusNote;
    }
    return summary;
}

void BackdropLayer::tick() {
    // A playing VideoView drives its own frames, but invalidate to be sure the loop
    // advances smoothly alongside the rest of the shell.
    if (m_mode == BackdropMode::Cinematic && m_mediaActive && m_video != R_INVALID_ID) {
        Rwidget_invalidate(m_video);
    }
}

} // namespace hela::ui
