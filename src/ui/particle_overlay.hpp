#pragma once

#include <Raven.h>

#include <chrono>
#include <random>
#include <vector>

namespace hela::ui {

/// Ambient Norse/Helheim frost & ember particle overlay rendered across the app canvas.
/// Hit-test transparent so it never intercepts mouse or keyboard input.
/// Particles drift, sway and twinkle; the population scales with the canvas area and
/// positions are rescaled when the window resizes so the field stays balanced.
class ParticleOverlay {
public:
    ParticleOverlay();

    Rid widget() const { return m_widget; }

    void setEnabled(bool enabled);
    bool isEnabled() const { return m_enabled; }

    /// Advance particle simulation and invalidate overlay if enabled.
    /// Driven from Raven's frame callback so it also animates during OS resize loops.
    void tick();

    /// Current simulation time in seconds (exposed for tests/diagnostics).
    float time() const { return m_time; }

private:
    struct Particle {
        float x = 0.0f;
        float y = 0.0f;
        float vx = 0.0f;
        float vy = 0.0f;
        float radius = 2.0f;
        float alpha = 0.4f;
        float phase = 0.0f;
        float twinkleSpeed = 1.0f;
        float swayPhase = 0.0f;
        float swayAmount = 6.0f;
        float depth = 1.0f;
        bool isEmber = false;
    };

    static void onPaint(Rid widget, RPainter* painter, float width, float height, void* userData);
    void handlePaint(RPainter* painter, float width, float height);
    void ensurePopulation(float width, float height);
    Particle spawnParticle(float width, float height);

    Rid m_widget = R_INVALID_ID;
    bool m_enabled = true;
    float m_time = 0.0f;
    float m_lastWidth = 0.0f;
    float m_lastHeight = 0.0f;
    std::vector<Particle> m_particles;
    std::mt19937 m_rng;
    std::chrono::steady_clock::time_point m_lastTick;
};

} // namespace hela::ui
