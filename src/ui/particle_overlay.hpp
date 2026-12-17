#pragma once

#include <Raven.h>

#include <chrono>
#include <random>
#include <vector>

namespace hela::ui {

/// Ambient Norse/Helheim frost & ember particle overlay rendered across the app canvas.
/// Hit-test transparent so it never intercepts mouse or keyboard input.
///
/// Mechanics:
///  - layered field (far / mid / near) with parallax depth
///  - drifting mist nebulas behind the motes for an atmospheric sheen
///  - curl-like wind flow plus a gentle pointer swirl/repulsion field
///  - twinkling frost glints, rising Muspel embers with motion trails and
///    occasional transient ember gusts
/// Population scales with the canvas area and particles are rescaled on resize.
class ParticleOverlay {
public:
    explicit ParticleOverlay(Rid window = R_INVALID_ID);

    Rid widget() const { return m_widget; }

    void setEnabled(bool enabled);
    bool isEnabled() const { return m_enabled; }

    /// Bias the whole field toward flashier gold/amber embers (Gilded Realm backdrop).
    /// Respawns the population so the new palette and density take effect at once.
    void setGilded(bool gilded);
    bool isGilded() const { return m_gilded; }

    /// Advance particle simulation and invalidate overlay if enabled.
    /// Driven from Raven's frame callback so it also animates during OS resize loops.
    void tick();

    /// Current simulation time in seconds (exposed for tests/diagnostics).
    float time() const { return m_time; }

private:
    struct Particle {
        float x = 0.0f;
        float y = 0.0f;
        float prevX = 0.0f;
        float prevY = 0.0f;
        float vx = 0.0f;
        float vy = 0.0f;
        float baseVx = 0.0f;
        float baseVy = 0.0f;
        float radius = 2.0f;
        float alpha = 0.4f;
        float phase = 0.0f;
        float twinkleSpeed = 1.0f;
        float swirlPhase = 0.0f;
        float depth = 1.0f;
        int layer = 1;
        bool isEmber = false;
        bool hasTrail = false;
    };

    struct MistBlob {
        float x = 0.0f;
        float y = 0.0f;
        float radius = 120.0f;
        float vx = 0.0f;
        float vy = 0.0f;
        float phase = 0.0f;
        float pulseSpeed = 0.25f;
        float alpha = 0.05f;
        float r = 0.3f;
        float g = 0.6f;
        float b = 0.9f;
    };

    struct Spark {
        float x = 0.0f;
        float y = 0.0f;
        float prevX = 0.0f;
        float prevY = 0.0f;
        float vx = 0.0f;
        float vy = 0.0f;
        float life = 1.0f;
        float maxLife = 1.0f;
        float radius = 1.6f;
        bool frost = false;
    };

    static void onPaint(Rid widget, RPainter* painter, float width, float height, void* userData);
    void handlePaint(RPainter* painter, float width, float height);
    void ensurePopulation(float width, float height);
    Particle spawnParticle(float width, float height);
    MistBlob spawnMist(float width, float height);
    void spawnSparkBurst(float width, float height, size_t count);

    Rid m_widget = R_INVALID_ID;
    Rid m_window = R_INVALID_ID;
    bool m_enabled = true;
    bool m_gilded = false;
    float m_time = 0.0f;
    float m_lastWidth = 0.0f;
    float m_lastHeight = 0.0f;
    float m_windX = 0.0f;
    float m_windY = 0.0f;
    float m_pointerX = -10000.0f;
    float m_pointerY = -10000.0f;
    float m_pointerStrength = 0.0f;
    float m_gustTimer = 2.4f;
    std::vector<Particle> m_particles;
    std::vector<MistBlob> m_mist;
    std::vector<Spark> m_sparks;
    std::mt19937 m_rng;
    std::chrono::steady_clock::time_point m_lastTick;
};

} // namespace hela::ui
