#include "ui/pane_splitter.hpp"

#include <algorithm>
#include <cmath>

namespace hela::ui {

namespace {

constexpr float kFillScale = 1000.0f;

float clampUnit(float value) {
    if (!(value >= 0.0f)) {
        return 0.0f;
    }
    return value > 1.0f ? 1.0f : value;
}

} // namespace

PaneSplitter::PaneSplitter(ROrientation orientation)
    : m_orientation(orientation) {
    m_widget = Rwidget_create(R_WIDGET_SPLITTER);
    Rsplitter_set_orientation(m_widget, orientation);
    Rsplitter_set_min_pane_size(m_widget, 48.0f);
    Rwidget_set_clipping(m_widget, R_TRUE);
}

void PaneSplitter::addPane(Rid widget, float baseline, float tolerance, float minSize) {
    Pane pane;
    pane.widget = widget;
    pane.baseline = baseline > 0.0f ? baseline : 1.0f;
    pane.tolerance = std::clamp(tolerance, 0.0f, 0.95f);
    pane.minSize = std::max(0.0f, minSize);
    pane.visible = true;
    m_panes.push_back(pane);
    Rwidget_add_child(m_widget, widget);
    applyBaseline();
}

Rid PaneSplitter::paneAt(size_t index) const {
    return index < m_panes.size() ? m_panes[index].widget : R_INVALID_ID;
}

bool PaneSplitter::isVisible(size_t index) const {
    return index < m_panes.size() && m_panes[index].visible;
}

float PaneSplitter::visibleBaselineSum() const {
    float sum = 0.0f;
    for (const auto& pane : m_panes) {
        if (pane.visible) {
            sum += pane.baseline > 0.0f ? pane.baseline : 1.0f;
        }
    }
    return sum;
}

void PaneSplitter::applyBaseline() {
    const float sum = visibleBaselineSum();
    if (sum <= 0.0f || m_widget == R_INVALID_ID) {
        return;
    }
    for (const auto& pane : m_panes) {
        if (!pane.visible) {
            continue;
        }
        Rslot_set_fill(pane.widget, std::max(pane.baseline, 0.0001f) / sum * kFillScale);
    }
    Rwidget_invalidate(m_widget);
}

void PaneSplitter::setVisible(size_t index, bool visible) {
    if (index >= m_panes.size()) {
        return;
    }
    Pane& pane = m_panes[index];
    if (pane.visible == visible) {
        return;
    }
    pane.visible = visible;
    Rwidget_set_visibility(pane.widget, visible ? R_VISIBLE : R_COLLAPSED);
    applyBaseline();
}

std::vector<float> PaneSplitter::clampShares(const std::vector<float>& current,
                                             const std::vector<float>& lo,
                                             const std::vector<float>& hi) {
    const size_t count = current.size();
    if (count == 0 || lo.size() != count || hi.size() != count) {
        return current;
    }

    std::vector<float> low(count);
    std::vector<float> high(count);
    double sumLow = 0.0;
    double sumHigh = 0.0;
    for (size_t i = 0; i < count; ++i) {
        low[i] = clampUnit(lo[i]);
        high[i] = std::max(low[i], clampUnit(hi[i]));
        sumLow += low[i];
        sumHigh += high[i];
    }

    // Keep the bounds feasible: sum(low) <= 1 <= sum(high).
    if (sumLow > 1.0) {
        const double inv = 1.0 / sumLow;
        for (size_t i = 0; i < count; ++i) {
            low[i] = static_cast<float>(low[i] * inv);
            high[i] = std::max(low[i], clampUnit(static_cast<float>(high[i] * inv)));
        }
    } else if (sumHigh < 1.0) {
        if (sumHigh <= 1e-9) {
            const float uniform = 1.0f / static_cast<float>(count);
            std::fill(low.begin(), low.end(), uniform);
            std::fill(high.begin(), high.end(), uniform);
        } else {
            const double inv = 1.0 / sumHigh;
            for (size_t i = 0; i < count; ++i) {
                high[i] = clampUnit(static_cast<float>(high[i] * inv));
                if (high[i] < low[i]) {
                    high[i] = low[i];
                }
            }
        }
    }

    std::vector<float> out(count);
    double sum = 0.0;
    for (size_t i = 0; i < count; ++i) {
        const float value = std::isfinite(current[i]) ? current[i] : low[i];
        out[i] = std::clamp(value, low[i], high[i]);
        sum += out[i];
    }

    const double deficit = 1.0 - sum;
    if (std::fabs(deficit) > 1e-6) {
        if (deficit > 0.0) {
            double room = 0.0;
            for (size_t i = 0; i < count; ++i) {
                room += high[i] - out[i];
            }
            if (room > 1e-9) {
                const double gain = std::min(deficit, room) / room;
                for (size_t i = 0; i < count; ++i) {
                    out[i] += static_cast<float>((high[i] - out[i]) * gain);
                }
            }
        } else {
            double room = 0.0;
            for (size_t i = 0; i < count; ++i) {
                room += out[i] - low[i];
            }
            if (room > 1e-9) {
                const double loss = std::min(-deficit, room) / room;
                for (size_t i = 0; i < count; ++i) {
                    out[i] -= static_cast<float>((out[i] - low[i]) * loss);
                }
            }
        }
    }
    return out;
}

bool PaneSplitter::enforce() {
    size_t visibleCount = 0;
    for (const auto& pane : m_panes) {
        if (pane.visible) {
            ++visibleCount;
        }
    }
    if (visibleCount < 2 || m_widget == R_INVALID_ID) {
        return false;
    }

    float sx = 0.0f, sy = 0.0f, sw = 0.0f, sh = 0.0f;
    Rwidget_get_rect(m_widget, &sx, &sy, &sw, &sh);
    (void)sx;
    (void)sy;
    const bool horizontal = m_orientation == R_HORIZONTAL;
    const float total = horizontal ? sw : sh;
    if (total <= 1.0f) {
        return false;
    }

    const float baselineSum = visibleBaselineSum();
    if (baselineSum <= 0.0f) {
        return false;
    }

    std::vector<float> current;
    std::vector<float> low;
    std::vector<float> high;
    current.reserve(visibleCount);
    low.reserve(visibleCount);
    high.reserve(visibleCount);

    double measuredTotal = 0.0;
    for (const auto& pane : m_panes) {
        if (!pane.visible) {
            continue;
        }
        float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
        Rwidget_get_rect(pane.widget, &x, &y, &w, &h);
        measuredTotal += std::max(0.0f, horizontal ? w : h);
    }
    if (measuredTotal <= 1.0) {
        return false;
    }

    for (const auto& pane : m_panes) {
        if (!pane.visible) {
            continue;
        }
        float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
        Rwidget_get_rect(pane.widget, &x, &y, &w, &h);
        const float size = std::max(0.0f, horizontal ? w : h);
        const float share = pane.baseline / baselineSum;
        const float tolerance = pane.tolerance * share;
        const float minShare = pane.minSize > 0.0f ? pane.minSize / total : 0.0f;
        float lower = std::max(share - tolerance, minShare);
        float upper = std::min(share + tolerance, 1.0f);
        if (lower > upper) {
            lower = upper = share;
        }
        current.push_back(static_cast<float>(size / measuredTotal));
        low.push_back(lower);
        high.push_back(upper);
    }

    const std::vector<float> clamped = clampShares(current, low, high);
    bool changed = false;
    for (size_t i = 0; i < clamped.size(); ++i) {
        if (std::fabs(clamped[i] - current[i]) > 0.0015f) {
            changed = true;
            break;
        }
    }
    if (!changed) {
        return false;
    }

    size_t index = 0;
    for (auto& pane : m_panes) {
        if (!pane.visible) {
            continue;
        }
        Rslot_set_fill(pane.widget, std::max(clamped[index] * kFillScale, 0.0001f));
        ++index;
    }
    Rwidget_invalidate(m_widget);
    return true;
}

} // namespace hela::ui


