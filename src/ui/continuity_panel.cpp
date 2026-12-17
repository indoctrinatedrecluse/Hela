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

Rid makeInfoCard(Rid& outLabel, const char* eyebrowTitle, const char* initialText,
                 Rgb border = palette::kBorder) {
    Rid card = makeCard(10.0f, palette::kPanel, border, 9.0f, 0.85f);
    Rid box = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(box, 4.0f);
    Rwidget_add_child(card, box);
    Rwidget_add_child(box, makeStyledLabel(eyebrowTitle, "eyebrow"));
    outLabel = makeMarkdownLabel(initialText);
    Rwidget_add_child(box, outLabel);
    return card;
}

} // namespace

ContinuityPanel::ContinuityPanel(ContinuityBridge& bridge,
                                 std::function<void()> onCheckpoint,
                                 std::function<void()> onRestore)
    : m_bridge(bridge)
    , m_onCheckpoint(std::move(onCheckpoint))
    , m_onRestore(std::move(onRestore)) {
    m_root = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(m_root, 8.0f);
    Rwidget_set_clipping(m_root, R_TRUE);

    Rid headerRow = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(headerRow, 6.0f);
    Rwidget_add_child(m_root, headerRow);

    Rid title = makeSectionHeader("clock", "Notes Journal");
    Rslot_set_fill(title, 1.0f);
    Rwidget_add_child(headerRow, title);

    Rid refreshBtn = makeIconButton("refresh", "");
    Rwidget_set_tooltip(refreshBtn, "Refresh continuity status");
    Rbutton_set_clicked_callback(refreshBtn, [](Rid, void* ud) {
        static_cast<ContinuityPanel*>(ud)->refresh();
    }, this);
    Rwidget_add_child(headerRow, refreshBtn);

    Rid actionRow = Rwidget_create(R_WIDGET_WRAP_BOX);
    Rpanel_set_spacing(actionRow, 4.0f);
    Rwidget_add_child(m_root, actionRow);

    Rid checkpointBtn = makeIconButton("save", "Checkpoint Now");
    Rbutton_set_style(checkpointBtn, R_BUTTON_PRIMARY);
    Rbutton_set_clicked_callback(checkpointBtn, [](Rid, void* ud) {
        auto* self = static_cast<ContinuityPanel*>(ud);
        if (self->m_onCheckpoint) {
            self->m_onCheckpoint();
        }
        self->refresh();
    }, this);
    Rwidget_add_child(actionRow, checkpointBtn);

    Rid restoreBtn = makeIconButton("undo", "Restore Last Note");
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
    Rpanel_set_spacing(content, 8.0f);
    Rwidget_set_clipping(content, R_TRUE);
    Rwidget_add_child(scrollBox, content);

    Rwidget_add_child(content, makeInfoCard(m_engineLabel, "ENGINE",
                                            "`Resolving the Continuity engine...`"));
    Rwidget_add_child(content, makeInfoCard(m_noteLabel, "ACTIVE NOTE",
                                            "`Waiting for the active Zep buffer...`"));
    Rwidget_add_child(content, makeInfoCard(m_storeLabel, "JOURNAL",
                                            "`Idle`", palette::kFrost));
    Rwidget_add_child(content, makeInfoCard(m_recoveredLabel, "CRASH RECOVERY",
                                            "", palette::kWarning));
    Rwidget_add_child(content, makeInfoCard(m_policyLabel, "CHECKPOINT POLICY",
                                            "", palette::kGoldDim));

    refresh();
}

void ContinuityPanel::refresh() {
    const ContinuityStatus st = m_bridge.status();
    if (!st.enabled) {
        Rlabel_set_text(m_engineLabel, "`Disabled in hela.toml ([continuity] enabled = false)`");
        Rlabel_set_text(m_noteLabel, "`Journaling is off`");
        Rlabel_set_text(m_storeLabel, "`Journaling is off`");
        Rlabel_set_text(m_recoveredLabel, "`No recovery pending`");
        Rlabel_set_text(m_policyLabel, "`Journaling disabled`");
        return;
    }

    std::string engineLine;
    if (st.engineAvailable) {
        engineLine = "**Continuity " + mdEscape(st.engineVersion) + "**  \xe2\x80\xa2  `" +
                     mdEscape(st.libraryPath) + "`";
        std::string caps;
        if (st.capUtf16) {
            caps += "utf16 ";
        }
        if (st.capCallback) {
            caps += "callback ";
        }
        if (st.capMultiCursor) {
            caps += "multi-cursor ";
        }
        if (st.capBranchingUndo) {
            caps += "branching-undo ";
        }
        if (!caps.empty()) {
            engineLine += "\n\n`ABI 1." + std::to_string(st.abiMinor) + " caps: " + caps + "`";
        }
    } else {
        engineLine = "**Unavailable**  \xe2\x80\x94  " + mdEscape(st.loadError);
    }
    Rlabel_set_text(m_engineLabel, engineLine.c_str());

    std::string noteLine;
    if (st.noteActive) {
        noteLine = "**" + mdEscape(st.noteName) + "**  \xe2\x80\xa2  revision **" +
                   std::to_string(st.revision) + "**  \xe2\x80\xa2  patches **" +
                   std::to_string(st.patchCount) + "**  \xe2\x80\xa2  resets **" +
                   std::to_string(st.resetCount) + "**";
        if (st.resyncCount > 0) {
            noteLine += "  \xe2\x80\xa2  resyncs **" + std::to_string(st.resyncCount) + "**";
        }
        if (st.caretValid) {
            noteLine += "  \xe2\x80\xa2  caret `" + std::to_string(st.caretLine) + ":" +
                        std::to_string(st.caretByteInLine) + "`";
        }
        if (st.caretCount > 1) {
            noteLine += "  \xe2\x80\xa2  carets **" + std::to_string(st.caretCount) + "**";
        }
        noteLine += "  \xe2\x80\xa2  deltas **" + std::to_string(st.deltaCount) + "**";
        if (st.capUtf16) {
            noteLine += "  \xe2\x80\xa2  utf16 mirror **" + std::to_string(st.utf16Checks) + "**";
            if (st.utf16Mismatches > 0) {
                noteLine += " (" + std::to_string(st.utf16Mismatches) + " mismatch)";
            }
        }
        if (st.capBranchingUndo) {
            noteLine += "  \xe2\x80\xa2  undo **" + std::to_string(st.undoSteps) +
                        "** / redo **" + std::to_string(st.redoSteps) + "**";
        }
        if (st.callbackAnomalies > 0) {
            noteLine += "  \xe2\x80\xa2  callback anomalies **" +
                        std::to_string(st.callbackAnomalies) + "**";
        }
    } else {
        noteLine = "`Waiting for the active Zep buffer...`";
    }
    Rlabel_set_text(m_noteLabel, noteLine.c_str());

    std::string storeLine = "**" + std::to_string(st.journalEntries) +
                            "** pending entries  \xe2\x80\xa2  last checkpoint `" +
                            formatClock(st.lastCheckpointMs) + "`\n\n`" +
                            mdEscape(st.storeDirectory) + "`";
    if (!st.changedLines.empty()) {
        std::string gutter = "\n\n**Diff gutter** \xe2\x80\x94 changed lines: ";
        for (size_t i = 0; i < st.changedLines.size() && i < 12; ++i) {
            if (i > 0) {
                gutter += ", ";
            }
            gutter += std::to_string(st.changedLines[i]);
        }
        if (st.changedLines.size() > 12) {
            gutter += ", \xe2\x80\xa6";
        }
        storeLine += gutter;
    }
    if (!st.lastError.empty()) {
        storeLine += "\n\n**Last error:** " + mdEscape(st.lastError);
    }
    Rlabel_set_text(m_storeLabel, storeLine.c_str());

    if (st.hasPendingRecovery) {
        const std::string recovered = "Recovered note **'" + mdEscape(st.recoveredNote) + "'**  \xe2\x80\xa2  revision **" +
                                      std::to_string(st.recoveredRevision) + "**  \xe2\x80\xa2  **" +
                                      std::to_string(st.recoveredBytes) +
                                      " bytes** \xe2\x80\x94 press **Restore Last Note**";
        Rlabel_set_text(m_recoveredLabel, recovered.c_str());
    } else {
        Rlabel_set_text(m_recoveredLabel, "`No recovered note pending`");
    }

    const std::string policy = "Checkpoint cadence: every **" +
                               std::to_string(st.checkpointIntervalMs) +
                               " ms**  \xe2\x80\xa2  storage owned by Hela (snapshot + journal)";
    Rlabel_set_text(m_policyLabel, policy.c_str());
}

} // namespace hela::ui