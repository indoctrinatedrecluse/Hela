#pragma once

#include <Raven.h>

#include <chrono>
#include <vector>

namespace hela::ui {

/// Ambient Norse/Helheim frost & ember particle overlay rendered across the app canvas.
/// Hit-test transparent so it never intercepts mouse or keyboard input.
class ParticleOverlay {
public:
    ParticleOverlay();

    Rid widget() const { return m_widget; }

    void setEnabled(bool enabled);
    bool isEnabled() const { return m_enabled; }

    /// Advance particle simulation and invalidate overlay if enabled.
    void tick();

private:
    struct Particle {
        float x = 0.0f;
        float y = 0.0f;
        float vx = 0.0f;
        float vy = 0.0f;
        float radius = 1.5f;
        float alpha = 0.25f;
        bool isEmber = false;
    };

    static void onPaint(Rid widget, RPainter* painter, float width, float height, void* userData);
    void handlePaint(RPainter* painter, float width, float height);
    void ensureInitialized(float width, float height);

    Rid m_widget = R_INVALID_ID;
    bool m_enabled = true;
    bool m_seeded = false;
    float m_lastWidth = 0.0f;
    float m_lastHeight = 0.0f;
    std::vector<Particle> m_particles;
    std::chrono::steady_clock::time_point m_lastTick;
};

} // namespace hela::ui
