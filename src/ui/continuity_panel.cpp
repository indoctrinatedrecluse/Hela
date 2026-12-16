#include "ui/continuity_panel.hpp"
#include "bridge/continuity_bridge.hpp"
#include "ui/ui_utils.hpp"

#include <ctime>
#include <string>
#include <utility>

namespace hela::ui {

namespace {

std::string formatClock(int64_t epochMs) {
    if (epochMs <= 0) {
        return "never";
    }
    const std::time_t seconds = static_cast<std::time_t>(epochMs / 1000);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &seconds);
#else
    localtime_r(&seconds, &local);
#endif
    char buffer[16] = {};
    std::strftime(buffer, sizeof(buffer), "%H:%M:%S", &local);
    return buffer;
}

} // namespace

ContinuityPanel::ContinuityPanel(ContinuityBridge& bridge,
                                 std::function<void()> onCheckpoint,
                                 std::function<void()> onRestore)
    : m_bridge(bridge)
    , m_onCheckpoint(std::move(onCheckpoint))
    , m_onRestore(std::move(onRestore)) {
    m_root = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(m_root, 6.0f);
    Rwidget_set_clipping(m_root, R_TRUE);

    Rid headerRow = Rwidget_create(R_WIDGET_WRAP_BOX);
    Rpanel_set_spacing(headerRow, 4.0f);
    Rwidget_add_child(m_root, headerRow);

    Rid title = makeWrappedLabel("Continuity Notes Journal");
    Rwidget_add_child(headerRow, title);

    Rid refreshBtn = Rbutton_create("Refresh");
    Rbutton_set_clicked_callback(refreshBtn, [](Rid, void* ud) {
        static_cast<ContinuityPanel*>(ud)->refresh();
    }, this);
    Rwidget_add_child(headerRow, refreshBtn);

    Rid actionRow = Rwidget_create(R_WIDGET_WRAP_BOX);
    Rpanel_set_spacing(actionRow, 4.0f);
    Rwidget_add_child(m_root, actionRow);

    Rid checkpointBtn = Rbutton_create("Checkpoint Now");
    Rbutton_set_clicked_callback(checkpointBtn, [](Rid, void* ud) {
        auto* self = static_cast<ContinuityPanel*>(ud);
        if (self->m_onCheckpoint) {
            self->m_onCheckpoint();
        }
        self->refresh();
    }, this);
    Rwidget_add_child(actionRow, checkpointBtn);

    Rid restoreBtn = Rbutton_create("Restore Last Note");
    Rbutton_set_clicked_callback(restoreBtn, [](Rid, void* ud) {
        auto* self = static_cast<ContinuityPanel*>(ud);
        if (self->m_onRestore) {
            self->m_onRestore();
        }
        self->refresh();
    }, this);
    Rwidget_add_child(actionRow, restoreBtn);

    Rid scrollBox = Rwidget_create(R_WIDGET_SCROLL_BOX);
    Rslot_set_fill(scrollBox, 1.0f);
    configureHiddenScroll(scrollBox);
    Rwidget_add_child(m_root, scrollBox);

    Rid content = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(content, 6.0f);
    Rwidget_set_clipping(content, R_TRUE);
    Rwidget_add_child(scrollBox, content);

    m_engineLabel = makeWrappedLabel("Engine: (resolving...)");
    Rwidget_add_child(content, m_engineLabel);

    m_noteLabel = makeWrappedLabel("Note: (waiting for the active Zep buffer)");
    Rwidget_add_child(content, m_noteLabel);

    m_storeLabel = makeWrappedLabel("Journal: (idle)");
    Rwidget_add_child(content, m_storeLabel);

    m_recoveredLabel = makeWrappedLabel("");
    Rwidget_add_child(content, m_recoveredLabel);

    m_policyLabel = makeWrappedLabel("");
    Rwidget_add_child(content, m_policyLabel);

    refresh();
}

void ContinuityPanel::refresh() {
    const ContinuityStatus st = m_bridge.status();
    if (!st.enabled) {
        Rlabel_set_text(m_engineLabel, "Engine: disabled in hela.toml ([continuity] enabled = false)");
        Rlabel_set_text(m_noteLabel, "Note: (journaling off)");
        Rlabel_set_text(m_storeLabel, "Journal: (journaling off)");
        Rlabel_set_text(m_recoveredLabel, "");
        Rlabel_set_text(m_policyLabel, "");
        return;
    }

    std::string engineLine;
    if (st.engineAvailable) {
        engineLine = "Engine: Continuity " + st.engineVersion + "  ·  " + st.libraryPath;
    } else {
        engineLine = "Engine: unavailable — " + st.loadError;
    }
    Rlabel_set_text(m_engineLabel, engineLine.c_str());

    std::string noteLine;
    if (st.noteActive) {
        noteLine = "Note: " + st.noteName + "  ·  revision " + std::to_string(st.revision) +
                   "  ·  patches " + std::to_string(st.patchCount) +
                   "  ·  resets " + std::to_string(st.resetCount);
        if (st.resyncCount > 0) {
            noteLine += "  ·  resyncs " + std::to_string(st.resyncCount);
        }
        if (st.caretValid) {
            noteLine += "  ·  caret " + std::to_string(st.caretLine) + ":" +
                        std::to_string(st.caretByteInLine);
        }
    } else {
        noteLine = "Note: (waiting for the active Zep buffer)";
    }
    Rlabel_set_text(m_noteLabel, noteLine.c_str());

    std::string storeLine = "Journal: " + std::to_string(st.journalEntries) +
                            " pending entries  ·  last checkpoint " +
                            formatClock(st.lastCheckpointMs) + "\n         dir " +
                            st.storeDirectory;
    if (!st.lastError.empty()) {
        storeLine += "\n         last error: " + st.lastError;
    }
    Rlabel_set_text(m_storeLabel, storeLine.c_str());

    if (st.hasPendingRecovery) {
        const std::string recovered = "Recovered note: '" + st.recoveredNote + "'  ·  revision " +
                                      std::to_string(st.recoveredRevision) + "  ·  " +
                                      std::to_string(st.recoveredBytes) +
                                      " bytes — press Restore Last Note";
        Rlabel_set_text(m_recoveredLabel, recovered.c_str());
    } else {
        Rlabel_set_text(m_recoveredLabel, "");
    }

    const std::string policy = "Checkpoint cadence: every " +
                               std::to_string(st.checkpointIntervalMs) +
                               " ms  ·  storage owned by Hela (snapshot + journal)";
    Rlabel_set_text(m_policyLabel, policy.c_str());
}

} // namespace hela::ui
