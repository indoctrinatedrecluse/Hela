#include "ui/particle_overlay.hpp"

#include <algorithm>
#include <cmath>

namespace hela::ui {

namespace {

constexpr float kTwoPi = 6.28318530718f;

float randomRange(std::mt19937& rng, float low, float high) {
    std::uniform_real_distribution<float> dist(low, high);
    return dist(rng);
}

} // namespace

ParticleOverlay::ParticleOverlay()
    : m_rng(0x48454C41) // "HELA"
    , m_lastTick(std::chrono::steady_clock::now()) {
    m_widget = Rwidget_create(R_WIDGET_CUSTOM);
    Rwidget_set_hit_testable(m_widget, R_FALSE);
    Rcustom_set_paint_callback(m_widget, &ParticleOverlay::onPaint, this);
}

void ParticleOverlay::setEnabled(bool enabled) {
    m_enabled = enabled;
    Rwidget_set_visibility(m_widget, enabled ? R_VISIBLE : R_COLLAPSED);
    if (enabled) {
        m_lastTick = std::chrono::steady_clock::now();
        Rwidget_invalidate(m_widget);
    }
}

ParticleOverlay::Particle ParticleOverlay::spawnParticle(float width, float height) {
    Particle p;
    if (width <= 0.0f) {
        width = 1280.0f;
    }
    if (height <= 0.0f) {
        height = 800.0f;
    }
    p.depth = randomRange(m_rng, 0.55f, 1.30f);
    p.x = randomRange(m_rng, -16.0f, width + 16.0f);
    p.y = randomRange(m_rng, -16.0f, height + 16.0f);
    p.isEmber = randomRange(m_rng, 0.0f, 1.0f) < 0.22f;

    p.vx = randomRange(m_rng, -10.0f, 10.0f) * p.depth;
    if (p.isEmber) {
        // Muspel embers rise and glow warmer
        p.vy = -randomRange(m_rng, 8.0f, 22.0f) * p.depth;
        p.radius = randomRange(m_rng, 1.3f, 2.7f) * (0.75f + 0.3f * p.depth);
        p.alpha = randomRange(m_rng, 0.42f, 0.78f);
    } else {
        // Niflheim frost motes drift downward
        p.vy = randomRange(m_rng, 9.0f, 26.0f) * p.depth;
        p.radius = randomRange(m_rng, 1.5f, 3.3f) * (0.75f + 0.3f * p.depth);
        p.alpha = randomRange(m_rng, 0.32f, 0.68f);
    }
    p.phase = randomRange(m_rng, 0.0f, kTwoPi);
    p.twinkleSpeed = randomRange(m_rng, 0.55f, 1.75f);
    p.swayPhase = randomRange(m_rng, 0.0f, kTwoPi);
    p.swayAmount = randomRange(m_rng, 4.0f, 13.0f);
    return p;
}

void ParticleOverlay::ensurePopulation(float width, float height) {
    if (width <= 0.0f || height <= 0.0f) {
        return;
    }

    if (m_lastWidth > 1.0f && m_lastHeight > 1.0f &&
        (std::fabs(width - m_lastWidth) > 0.5f || std::fabs(height - m_lastHeight) > 0.5f)) {
        // Keep the field proportional when the canvas resizes.
        const float scaleX = width / m_lastWidth;
        const float scaleY = height / m_lastHeight;
        for (auto& p : m_particles) {
            p.x *= scaleX;
            p.y *= scaleY;
        }
    }
    m_lastWidth = width;
    m_lastHeight = height;

    const int target = std::clamp(static_cast<int>(width * height / 11500.0f), 56, 150);
    const size_t wanted = static_cast<size_t>(target);
    if (m_particles.size() > wanted) {
        m_particles.resize(wanted);
    }
    while (m_particles.size() < wanted) {
        m_particles.push_back(spawnParticle(width, height));
    }
}

void ParticleOverlay::tick() {
    if (!m_enabled) {
        return;
    }

    const auto now = std::chrono::steady_clock::now();
    float dt = std::chrono::duration<float>(now - m_lastTick).count();
    m_lastTick = now;
    if (dt <= 0.0f) {
        return;
    }
    dt = std::min(dt, 0.05f);
    m_time += dt;

    if (m_lastWidth > 0.0f && m_lastHeight > 0.0f) {
        const float width = m_lastWidth;
        const float height = m_lastHeight;
        for (auto& p : m_particles) {
            const float sway = std::sin(m_time * 0.36f + p.swayPhase) * p.swayAmount;
            p.x += (p.vx + sway) * dt;
            p.y += p.vy * dt;

            if (p.y > height + 16.0f) {
                p.y = -16.0f;
                p.x = randomRange(m_rng, 0.0f, width);
            } else if (p.y < -16.0f) {
                p.y = height + 16.0f;
                p.x = randomRange(m_rng, 0.0f, width);
            }
            if (p.x > width + 16.0f) {
                p.x = -16.0f;
            } else if (p.x < -16.0f) {
                p.x = width + 16.0f;
            }
        }
        Rwidget_invalidate(m_widget);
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

    ensurePopulation(width, height);

    for (const auto& p : m_particles) {
        const float twinkle = 0.64f + 0.36f * std::sin(m_time * p.twinkleSpeed + p.phase);
        const float alpha = std::clamp(p.alpha * twinkle, 0.0f, 1.0f);
        if (alpha <= 0.01f) {
            continue;
        }

        const float coreR = p.radius;
        const float haloR = p.radius * 2.7f;
        if (p.isEmber) {
            // Warm Muspel/Helheim ember with a soft glow
            Rdraw_circle(painter, p.x, p.y, haloR, 1.0f, 0.55f, 0.24f, alpha * 0.30f);
            Rdraw_circle(painter, p.x, p.y, coreR, 1.0f, 0.66f, 0.34f, alpha);
        } else {
            // Glacial Niflheim frost mote with a pale halo
            Rdraw_circle(painter, p.x, p.y, haloR, 0.55f, 0.82f, 0.98f, alpha * 0.24f);
            Rdraw_circle(painter, p.x, p.y, coreR, 0.64f, 0.88f, 1.0f, std::min(1.0f, alpha + 0.05f));
        }
    }
}

} // namespace hela::ui
