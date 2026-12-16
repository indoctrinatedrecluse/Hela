#pragma once

#include <Raven.h>

#include <functional>

namespace hela {

class ContinuityBridge;

namespace ui {

/// Raven panel for the Continuity notes journal: engine/ABI status, active note
/// revision counters, journal/checkpoint state, crash-recovery state, and
/// Checkpoint / Restore actions.
class ContinuityPanel {
public:
    ContinuityPanel(ContinuityBridge& bridge,
                    std::function<void()> onCheckpoint,
                    std::function<void()> onRestore);

    Rid widget() const { return m_root; }
    void refresh();

private:
    ContinuityBridge& m_bridge;
    std::function<void()> m_onCheckpoint;
    std::function<void()> m_onRestore;

    Rid m_root = R_INVALID_ID;
    Rid m_engineLabel = R_INVALID_ID;
    Rid m_noteLabel = R_INVALID_ID;
    Rid m_storeLabel = R_INVALID_ID;
    Rid m_recoveredLabel = R_INVALID_ID;
    Rid m_policyLabel = R_INVALID_ID;
};

} // namespace ui
} // namespace hela
