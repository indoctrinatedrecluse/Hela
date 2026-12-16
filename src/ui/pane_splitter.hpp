#pragma once

#include <Raven.h>

#include <cstddef>
#include <vector>

namespace hela::ui {

/// Constrained pane layout built on Raven's splitter.
///
/// Every pane is defined by its baseline share (normalised among visible panes)
/// and may be dragged only within `tolerance` of that baseline share (30% by
/// default). Window borders are never draggable handles; only the internal
/// splitters move, and `enforce()` clamps whatever Raven's drag produced before
/// each frame is laid out.
class PaneSplitter {
public:
    explicit PaneSplitter(ROrientation orientation);

    /// The Raven splitter widget (add it to a parent container).
    Rid widget() const { return m_widget; }
    ROrientation orientation() const { return m_orientation; }

    /// Adds a pane; `baseline` is a relative weight (normalised automatically).
    void addPane(Rid widget, float baseline, float tolerance = 0.30f, float minSize = 80.0f);

    size_t paneCount() const { return m_panes.size(); }
    Rid paneAt(size_t index) const;
    bool isVisible(size_t index) const;

    /// Collapses or restores a pane and redistributes the remaining baseline.
    void setVisible(size_t index, bool visible);

    /// Resets slot fills to the normalised baseline among visible panes.
    void applyBaseline();

    /// Clamps the current pane sizes to their allowed share envelopes. Returns
    /// true when a correction was written back (layout invalidated).
    bool enforce();

    /// Pure clamping helper (exposed for tests): projects `current` (sum ≈ 1)
    /// into `[lo, hi]` while preserving the unit sum as closely as possible.
    static std::vector<float> clampShares(const std::vector<float>& current,
                                          const std::vector<float>& lo,
                                          const std::vector<float>& hi);

private:
    struct Pane {
        Rid widget = R_INVALID_ID;
        float baseline = 1.0f;
        float tolerance = 0.30f;
        float minSize = 80.0f;
        bool visible = true;
    };

    float visibleBaselineSum() const;

    ROrientation m_orientation = R_HORIZONTAL;
    Rid m_widget = R_INVALID_ID;
    std::vector<Pane> m_panes;
};

} // namespace hela::ui
