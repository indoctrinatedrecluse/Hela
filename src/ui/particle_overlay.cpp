#include "ui/particle_overlay.hpp"

#include <random>

namespace hela::ui {

ParticleOverlay::ParticleOverlay()
    : m_lastTick(std::chrono::steady_clock::now()) {
    m_widget = Rwidget_create(R_WIDGET_CUSTOM);
    Rwidget_set_hit_testable(m_widget, R_FALSE);
    Rcustom_set_paint_callback(m_widget, &ParticleOverlay::onPaint, this);
}

void ParticleOverlay::setEnabled(bool enabled) {
    m_enabled = enabled;
    Rwidget_set_visibility(m_widget, enabled ? R_VISIBLE : R_COLLAPSED);
    if (enabled) {
        Rwidget_invalidate(m_widget);
    }
}

void ParticleOverlay::tick() {
    if (!m_enabled) {
        return;
    }

    const auto now = std::chrono::steady_clock::now();
    const float dt = std::min(0.08f, std::chrono::duration<float>(now - m_lastTick).count());
    m_lastTick = now;

    if (m_lastWidth > 0.0f && m_lastHeight > 0.0f) {
        for (auto& p : m_particles) {
            p.x += p.vx * dt;
            p.y += p.vy * dt;
            if (p.y > m_lastHeight + 8.0f) {
                p.y = -8.0f;
            } else if (p.y < -8.0f) {
                p.y = m_lastHeight + 8.0f;
            }
            if (p.x > m_lastWidth + 8.0f) {
                p.x = -8.0f;
            } else if (p.x < -8.0f) {
                p.x = m_lastWidth + 8.0f;
            }
        }
        Rwidget_invalidate(m_widget);
    }
}

void ParticleOverlay::ensureInitialized(float width, float height) {
    m_lastWidth = width;
    m_lastHeight = height;
    if (m_seeded || width <= 0.0f || height <= 0.0f) {
        return;
    }
    m_seeded = true;

    std::mt19937 rng(0x48454C41); // "HELA"
    std::uniform_real_distribution<float> distX(0.0f, width);
    std::uniform_real_distribution<float> distY(0.0f, height);
    std::uniform_real_distribution<float> distVx(-12.0f, 12.0f);
    std::uniform_real_distribution<float> distVy(10.0f, 28.0f);
    std::uniform_real_distribution<float> distR(1.0f, 2.6f);
    std::uniform_real_distribution<float> distA(0.08f, 0.26f);

    m_particles.reserve(48);
    for (int i = 0; i < 48; ++i) {
        Particle p;
        p.x = distX(rng);
        p.y = distY(rng);
        p.vx = distVx(rng);
        p.isEmber = (i % 6 == 0);
        p.vy = p.isEmber ? -distVy(rng) * 0.7f : distVy(rng);
        p.radius = distR(rng);
        p.alpha = distA(rng);
        m_particles.push_back(p);
    }
}

void ParticleOverlay::onPaint(Rid /*widget*/, RPainter* painter, float width, float height, void* userData) {
    if (auto* self = static_cast<ParticleOverlay*>(userData)) {
        self->handlePaint(painter, width, height);
    }
}

void ParticleOverlay::handlePaint(RPainter* painter, float width, float height) {
    if (!m_enabled || !painter || width <= 0.0f || height <= 0.0f) {
        return;
    }

    ensureInitialized(width, height);

    for (const auto& p : m_particles) {
        if (p.isEmber) {
            // Pale Muspel/Helheim ember glow
            Rdraw_circle(painter, p.x, p.y, p.radius, 0.85f, 0.55f, 0.30f, p.alpha * 0.85f);
        } else {
            // Glacial Niflheim frost mote
            Rdraw_circle(painter, p.x, p.y, p.radius, 0.55f, 0.85f, 0.98f, p.alpha);
        }
    }
}

} // namespace hela::ui
