#include "ui/particle_overlay.hpp"
#include "ui/theme.hpp"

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

ParticleOverlay::ParticleOverlay(Rid window)
    : m_widget(R_INVALID_ID)
    , m_window(window)
    , m_rng(0x48454C41) // "HELA"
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

void ParticleOverlay::setGilded(bool gilded) {
    if (m_gilded == gilded) {
        return;
    }
    m_gilded = gilded;
    // Respawn the field so the gilded palette and higher density apply immediately.
    m_particles.clear();
    m_mist.clear();
    m_sparks.clear();
    m_lastWidth = 0.0f;
    m_lastHeight = 0.0f;
    if (m_widget != R_INVALID_ID) {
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
    p.depth = randomRange(m_rng, 0.55f, 1.32f);
    p.layer = p.depth < 0.86f ? 0 : (p.depth > 1.12f ? 2 : 1);
    p.x = randomRange(m_rng, -12.0f, width + 12.0f);
    p.y = randomRange(m_rng, -12.0f, height + 12.0f);
    p.prevX = p.x;
    p.prevY = p.y;
    p.isEmber = m_gilded ? true : (randomRange(m_rng, 0.0f, 1.0f) < 0.24f);

    const float sizeFactor = 0.62f + 0.5f * p.depth;
    if (p.isEmber) {
        p.baseVy = -randomRange(m_rng, 9.0f, 24.0f) * p.depth;
        p.baseVx = randomRange(m_rng, -13.0f, 13.0f) * p.depth;
        p.radius = randomRange(m_rng, 1.2f, 2.5f) * sizeFactor * (m_gilded ? 1.25f : 1.0f);
        p.alpha = randomRange(m_rng, 0.44f, 0.82f) * (m_gilded ? 1.3f : 1.0f);
        p.hasTrail = m_gilded || p.layer >= 1;
    } else {
        p.baseVy = randomRange(m_rng, 6.0f, 20.0f) * p.depth;
        p.baseVx = randomRange(m_rng, -8.0f, 8.0f) * p.depth;
        p.radius = randomRange(m_rng, 1.3f, 3.0f) * sizeFactor;
        p.alpha = randomRange(m_rng, 0.30f, 0.68f);
    }
    p.vx = p.baseVx;
    p.vy = p.baseVy;
    p.phase = randomRange(m_rng, 0.0f, kTwoPi);
    p.twinkleSpeed = randomRange(m_rng, 0.6f, 1.9f) * (m_gilded ? 1.7f : 1.0f);
    p.swirlPhase = randomRange(m_rng, 0.0f, kTwoPi);
    return p;
}

ParticleOverlay::MistBlob ParticleOverlay::spawnMist(float width, float height) {
    MistBlob blob;
    if (width <= 0.0f) {
        width = 1280.0f;
    }
    if (height <= 0.0f) {
        height = 800.0f;
    }
    blob.x = randomRange(m_rng, 0.0f, width);
    blob.y = randomRange(m_rng, 0.0f, height);
    blob.radius = randomRange(m_rng, 120.0f, 250.0f);
    blob.vx = randomRange(m_rng, -5.0f, 5.0f);
    blob.vy = randomRange(m_rng, -3.0f, 3.0f);
    blob.phase = randomRange(m_rng, 0.0f, kTwoPi);
    blob.pulseSpeed = randomRange(m_rng, 0.18f, 0.4f);
    blob.alpha = randomRange(m_rng, 0.03f, 0.065f);
    if (m_gilded) {
        const bool goldTint = randomRange(m_rng, 0.0f, 1.0f) < 0.6f;
        const Rgb c = goldTint ? palette::kGold : palette::kEmber;
        blob.r = c.r; blob.g = c.g; blob.b = c.b;
        blob.alpha = randomRange(m_rng, 0.05f, 0.10f);
        return blob;
    }
    const int tint = static_cast<int>(randomRange(m_rng, 0.0f, 1.0f) * 5.0f);
    switch (tint) {
    case 0:
        blob.r = palette::kFrost.r; blob.g = palette::kFrost.g; blob.b = palette::kFrost.b;
        break;
    case 1:
        blob.r = palette::kViolet.r; blob.g = palette::kViolet.g; blob.b = palette::kViolet.b;
        break;
    case 2:
        blob.r = palette::kFrostDim.r; blob.g = palette::kFrostDim.g; blob.b = palette::kFrostDim.b;
        break;
    case 3:
        blob.r = palette::kEmber.r; blob.g = palette::kEmber.g; blob.b = palette::kEmber.b;
        break;
    default:
        blob.r = 0.25f; blob.g = 0.45f; blob.b = 0.82f;
        break;
    }
    return blob;
}

void ParticleOverlay::spawnSparkBurst(float width, float height, size_t count) {
    if (width <= 0.0f || height <= 0.0f) {
        return;
    }
    const size_t room = m_sparks.size() < 120 ? 120 - m_sparks.size() : 0;
    count = std::min(count, room);
    for (size_t i = 0; i < count; ++i) {
        Spark s;
        s.x = randomRange(m_rng, width * 0.06f, width * 0.94f);
        s.y = height - randomRange(m_rng, 0.0f, 46.0f);
        s.prevX = s.x;
        s.prevY = s.y;
        s.vx = randomRange(m_rng, -26.0f, 26.0f);
        s.vy = -randomRange(m_rng, 38.0f, 95.0f);
        s.maxLife = randomRange(m_rng, 1.5f, 3.1f);
        s.life = s.maxLife;
        s.radius = randomRange(m_rng, 1.1f, 2.1f);
        s.frost = randomRange(m_rng, 0.0f, 1.0f) < 0.18f;
        m_sparks.push_back(s);
    }
}

void ParticleOverlay::ensurePopulation(float width, float height) {
    if (width <= 0.0f || height <= 0.0f) {
        return;
    }

    if (m_lastWidth > 1.0f && m_lastHeight > 1.0f &&
        (std::fabs(width - m_lastWidth) > 0.5f || std::fabs(height - m_lastHeight) > 0.5f)) {
        const float scaleX = width / m_lastWidth;
        const float scaleY = height / m_lastHeight;
        for (auto& p : m_particles) {
            p.x *= scaleX;
            p.y *= scaleY;
            p.prevX = p.x;
            p.prevY = p.y;
        }
        for (auto& b : m_mist) {
            b.x *= scaleX;
            b.y *= scaleY;
        }
        for (auto& s : m_sparks) {
            s.x *= scaleX;
            s.y *= scaleY;
            s.prevX = s.x;
            s.prevY = s.y;
        }
    }
    m_lastWidth = width;
    m_lastHeight = height;

    const float area = width * height;
    const int target = std::clamp(static_cast<int>(area / (m_gilded ? 6200.0f : 10500.0f)),
                                  60, m_gilded ? 280 : 170);
    const size_t wanted = static_cast<size_t>(target);
    if (m_particles.size() > wanted) {
        m_particles.resize(wanted);
    }
    while (m_particles.size() < wanted) {
        m_particles.push_back(spawnParticle(width, height));
    }

    const int mistTarget = std::clamp(static_cast<int>(area / 130000.0f), 4, 8);
    const size_t mistWanted = static_cast<size_t>(mistTarget);
    if (m_mist.size() > mistWanted) {
        m_mist.resize(mistWanted);
    }
    while (m_mist.size() < mistWanted) {
        m_mist.push_back(spawnMist(width, height));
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

    // Pointer influence (window coordinates in logical units)
    float pointerTarget = 0.0f;
    if (m_window != R_INVALID_ID) {
        float mx = 0.0f;
        float my = 0.0f;
        Rwindow_get_mouse_position(m_window, &mx, &my);
        if (m_lastWidth > 1.0f && m_lastHeight > 1.0f && mx >= 0.0f && my >= 0.0f &&
            mx <= m_lastWidth && my <= m_lastHeight) {
            m_pointerX = mx;
            m_pointerY = my;
            pointerTarget = 1.0f;
        }
    }
    m_pointerStrength += (pointerTarget - m_pointerStrength) * std::min(1.0f, dt * 4.0f);

    // Slow global wind plus local curl
    m_windX = std::sin(m_time * 0.13f) * 9.5f + std::sin(m_time * 0.29f + 1.3f) * 4.0f;
    m_windY = std::cos(m_time * 0.11f) * 6.0f + std::sin(m_time * 0.23f) * 3.0f;

    if (m_lastWidth > 0.0f && m_lastHeight > 0.0f) {
        const float width = m_lastWidth;
        const float height = m_lastHeight;
        const float margin = 18.0f;
        for (auto& p : m_particles) {
            p.prevX = p.x;
            p.prevY = p.y;
            const float curl = std::sin(p.y * 0.0042f + m_time * 0.24f + p.swirlPhase) +
                               std::cos(p.x * 0.0036f - m_time * 0.20f + p.swirlPhase * 1.3f);
            const float cross = std::cos(p.y * 0.0042f + m_time * 0.24f + p.swirlPhase) -
                                std::sin(p.x * 0.0036f - m_time * 0.20f + p.swirlPhase * 1.3f);
            const float parallax = 0.35f + 0.35f * p.depth;
            float targetVx = p.baseVx + m_windX * parallax + curl * 5.5f * (0.5f + p.depth * 0.5f);
            float targetVy = p.baseVy + m_windY * parallax + cross * 4.5f * (0.5f + p.depth * 0.5f);

            if (m_pointerStrength > 0.01f) {
                const float dx = p.x - m_pointerX;
                const float dy = p.y - m_pointerY;
                const float d2 = dx * dx + dy * dy;
                const float radius = 155.0f;
                if (d2 < radius * radius && d2 > 1.0f) {
                    const float d = std::sqrt(d2);
                    float inf = 1.0f - d / radius;
                    inf = inf * inf * m_pointerStrength;
                    // Swirl around the pointer and nudge particles gently outward.
                    targetVx += (-dy / d) * 46.0f * inf * p.depth - (dx / d) * 20.0f * inf;
                    targetVy += (dx / d) * 46.0f * inf * p.depth - (dy / d) * 20.0f * inf;
                }
            }

            const float blend = std::min(1.0f, dt * 1.8f);
            p.vx += (targetVx - p.vx) * blend;
            p.vy += (targetVy - p.vy) * blend;
            p.x += p.vx * dt;
            p.y += p.vy * dt;

            bool wrapped = false;
            if (p.y > height + margin) {
                p.y = -margin;
                p.x = randomRange(m_rng, 0.0f, width);
                wrapped = true;
            } else if (p.y < -margin) {
                p.y = height + margin;
                p.x = randomRange(m_rng, 0.0f, width);
                wrapped = true;
            }
            if (p.x > width + margin) {
                p.x = -margin;
                wrapped = true;
            } else if (p.x < -margin) {
                p.x = width + margin;
                wrapped = true;
            }
            if (wrapped) {
                p.prevX = p.x;
                p.prevY = p.y;
            }
        }

        // Drifting mist nebulas
        for (auto& b : m_mist) {
            b.x += (b.vx + m_windX * 0.12f) * dt;
            b.y += (b.vy + m_windY * 0.08f) * dt;
            const float pad = b.radius * 0.9f;
            if (b.x > width + pad) b.x = -pad;
            if (b.x < -pad) b.x = width + pad;
            if (b.y > height + pad) b.y = -pad;
            if (b.y < -pad) b.y = height + pad;
        }

        // Transient gust embers
        m_gustTimer -= dt;
        if (m_gustTimer <= 0.0f) {
            spawnSparkBurst(width, height, static_cast<size_t>(randomRange(m_rng, 5.0f, 11.0f)));
            m_gustTimer = randomRange(m_rng, 2.8f, 5.6f);
        }
        for (auto& s : m_sparks) {
            s.prevX = s.x;
            s.prevY = s.y;
            s.vx += m_windX * 0.4f * dt;
            s.vy -= 6.0f * dt; // warm embers accelerate upward
            s.x += s.vx * dt;
            s.y += s.vy * dt;
            s.life -= dt;
        }
        m_sparks.erase(
            std::remove_if(m_sparks.begin(), m_sparks.end(),
                           [](const Spark& s) { return s.life <= 0.0f; }),
            m_sparks.end());
    }

    Rwidget_invalidate(m_widget);
}

void ParticleOverlay::onPaint(Rid /*widget*/, RPainter* painter, float width, float height,
                              void* userData) {
    if (auto* self = static_cast<ParticleOverlay*>(userData)) {
        self->handlePaint(painter, width, height);
    }
}

void ParticleOverlay::handlePaint(RPainter* painter, float width, float height) {
    if (!m_enabled || !painter || width <= 0.0f || height <= 0.0f) {
        return;
    }

    ensurePopulation(width, height);

    // Soft mist nebulas behind the motes (single blurred glow, no hard rings)
    for (const auto& b : m_mist) {
        const float pulse = 0.72f + 0.28f * std::sin(m_time * b.pulseSpeed + b.phase);
        const float a = std::min(0.14f, b.alpha * pulse * 1.35f);
        if (a <= 0.002f) {
            continue;
        }
        Rdraw_shadow(painter, b.x - b.radius, b.y - b.radius, b.radius * 2.0f, b.radius * 2.0f,
                     b.radius, b.radius * 0.95f, b.r, b.g, b.b, a);
    }

    // Layered particle passes: far -> mid -> near
    for (int layer = 0; layer < 3; ++layer) {
        for (const auto& p : m_particles) {
            if (p.layer != layer) {
                continue;
            }
            const float twinkle = 0.62f + 0.38f * std::sin(m_time * p.twinkleSpeed + p.phase);
            const float depthAlpha = layer == 0 ? 0.72f : (layer == 2 ? 1.0f : 0.88f);
            const float alpha = std::clamp(p.alpha * twinkle * depthAlpha, 0.0f, 1.0f);
            if (alpha <= 0.015f) {
                continue;
            }

            if (p.isEmber) {
                const float haloR = p.radius * 3.0f;
                if (p.hasTrail) {
                    Rdraw_line(painter, p.prevX, p.prevY, p.x, p.y, std::max(1.0f, p.radius * 0.9f),
                               palette::kEmber.r, palette::kEmber.g, palette::kEmber.b, alpha * 0.42f);
                }
                Rdraw_circle(painter, p.x, p.y, haloR, 1.0f, 0.52f, 0.22f, alpha * 0.22f);
                Rdraw_circle(painter, p.x, p.y, p.radius * 1.7f, 1.0f, 0.58f, 0.26f, alpha * 0.4f);
                Rdraw_circle(painter, p.x, p.y, p.radius, 1.0f, 0.70f, 0.36f, alpha);
                Rdraw_circle(painter, p.x, p.y, p.radius * 0.45f, 1.0f, 0.92f, 0.72f,
                             std::min(1.0f, alpha + 0.12f));
            } else {
                const float haloR = p.radius * 2.7f;
                Rdraw_circle(painter, p.x, p.y, haloR, 0.50f, 0.78f, 0.98f, alpha * 0.17f);
                Rdraw_circle(painter, p.x, p.y, p.radius, 0.66f, 0.89f, 1.0f, alpha);
                if (layer == 2) {
                    // Near frost motes get a four-point glint.
                    const float glint = p.radius * 3.4f;
                    Rdraw_line(painter, p.x - glint, p.y, p.x + glint, p.y, 0.9f,
                               0.82f, 0.95f, 1.0f, alpha * 0.34f);
                    Rdraw_line(painter, p.x, p.y - glint, p.x, p.y + glint, 0.9f,
                               0.82f, 0.95f, 1.0f, alpha * 0.34f);
                }
                Rdraw_circle(painter, p.x, p.y, p.radius * 0.42f, 0.94f, 0.99f, 1.0f,
                             std::min(1.0f, alpha + 0.1f));
            }
        }
    }

    // Transient gust embers with streaks
    for (const auto& s : m_sparks) {
        const float fade = std::clamp(s.life / s.maxLife, 0.0f, 1.0f);
        if (fade <= 0.02f) {
            continue;
        }
        const Rgb color = s.frost ? palette::kFrost : palette::kEmber;
        Rdraw_line(painter, s.prevX, s.prevY, s.x, s.y, std::max(1.0f, s.radius * 0.95f),
                   color.r, color.g, color.b, fade * 0.55f);
        Rdraw_circle(painter, s.x, s.y, s.radius * 2.4f, color.r, color.g, color.b, fade * 0.16f);
        Rdraw_circle(painter, s.x, s.y, s.radius, color.r * 1.1f, color.g * 1.1f, color.b * 1.1f,
                     fade * 0.95f);
    }
}

} // namespace hela::ui