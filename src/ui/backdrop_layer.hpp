#pragma once

#include <Raven.h>

#include <string>

namespace hela::ui {

/// The four app-canvas backdrop moods. Each combines a bottom-layer canvas treatment
/// with a matching particle-overlay setting (see HelaApp::applyBackgroundMode):
///   ObsidianParticles - sleek black canvas + frost/ember particles (the classic look)
///   ObsidianPlain     - sleek black canvas, no particles
///   Cinematic         - looping muted video backdrop, no particles
///   Thematic          - thematic still backdrop + flashier gold/amber particles
enum class BackdropMode {
    ObsidianParticles = 0,
    ObsidianPlain = 1,
    Cinematic = 2,
    Thematic = 3,
};

/// Number of backdrop moods (for cycling in the UI).
inline constexpr int kBackdropModeCount = 4;

/// Human-readable name of a backdrop mood, for menus, the palette and notifications.
const char* backdropModeName(BackdropMode mode);

/// Full-window app-canvas backdrop painted BEHIND the IDE shell (the bottom layer of
/// the root overlay). Every child is hit-test transparent, so it never intercepts the
/// mouse or keyboard and cannot disturb the UI above it.
///
/// Layers (bottom to top): an opaque obsidian base, an optional still image, an optional
/// looping muted video (Raven's VideoView -> Media Foundation on Windows), and a dark
/// readability scrim. The video/still strength is a configurable opacity so text over the
/// translucent editor stays legible. When no asset is present the layer simply shows the
/// obsidian base, so a missing file degrades gracefully to the classic black canvas.
class BackdropLayer {
public:
    explicit BackdropLayer(Rid window = R_INVALID_ID);
    ~BackdropLayer();

    BackdropLayer(const BackdropLayer&) = delete;
    BackdropLayer& operator=(const BackdropLayer&) = delete;

    /// The overlay widget to add as the FIRST child of the app's root overlay.
    Rid widget() const { return m_root; }

    void setMode(BackdropMode mode);
    BackdropMode mode() const { return m_mode; }

    /// 0..1 strength of the video/still image over the obsidian base.
    void setOpacity(float opacity);
    float opacity() const { return m_opacity; }

    /// File paths for the cinematic video loop and the thematic still image. Setting a
    /// path (re)loads it lazily the next time its mood is shown.
    void setVideoPath(const std::string& path);
    void setStillPath(const std::string& path);

    /// True when a video/still is actually showing (an asset exists and decoded).
    bool mediaActive() const { return m_mediaActive; }
    /// One-line readout for the status bar / notifications.
    std::string statusSummary() const;

    /// Keep a playing video pulling frames; call once per frame from the app frame loop.
    void tick();

private:
    void applyMode();
    void ensureStill();
    void ensureVideo();

    Rid m_root = R_INVALID_ID;
    Rid m_window = R_INVALID_ID;
    Rid m_base = R_INVALID_ID;
    Rid m_still = R_INVALID_ID;
    Rid m_stillTexture = R_INVALID_ID;
    Rid m_video = R_INVALID_ID;
    Rid m_scrim = R_INVALID_ID;

    BackdropMode m_mode = BackdropMode::ObsidianParticles;
    float m_opacity = 0.35f;
    std::string m_videoPath;
    std::string m_stillPath;
    bool m_stillLoaded = false;
    bool m_videoLoaded = false;
    bool m_mediaActive = false;
    std::string m_statusNote;
};

} // namespace hela::ui
