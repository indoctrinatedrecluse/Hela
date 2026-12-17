#pragma once

#include "continuity/continuity_engine.hpp"
#include "continuity/continuity_store.hpp"
#include "continuity/text_diff.hpp"
#include "core/config.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace hela {

/// One engine-reported edit delta (continuity_engine_deltas_since) summarised for the
/// panel's activity readout: how many bytes were inserted/removed and where.
struct ContinuityDelta {
    uint64_t revision = 0;
    size_t at = 0;
    size_t removedBytes = 0;
    size_t insertedBytes = 0;
};

/// Snapshot of the Continuity bridge for the Raven panel, status bar, and logs.
struct ContinuityStatus {
    bool enabled = true;
    bool engineAvailable = false;
    bool engineOpen = false;
    std::string engineVersion;
    std::string libraryPath;
    std::string loadError;
    // Negotiated ABI capabilities (continuity_engine_capabilities flags).
    uint16_t abiMinor = 0;
    bool capUtf16 = false;
    bool capCallback = false;
    bool capMultiCursor = false;
    bool capBranchingUndo = false;
    bool noteActive = false;
    std::string noteName;
    uint64_t revision = 0;
    uint64_t patchCount = 0;
    uint64_t resetCount = 0;
    uint64_t resyncCount = 0;
    // Change-callback verification: engine-accepted revisions observed via the callback.
    uint64_t callbackCount = 0;
    uint64_t callbackAnomalies = 0;
    // deltas_since activity feed.
    uint64_t deltaCount = 0;
    std::vector<ContinuityDelta> recentDeltas;
    // UTF-16 mirror-verification path (CAP_UTF16): snapshot_utf16 read back after each
    // patch must decode to the same text as the authoritative UTF-8 mirror.
    uint64_t utf16Checks = 0;
    uint64_t utf16Mismatches = 0;
    // Per-revision diff gutter: 1-based buffer lines touched by recent engine deltas.
    std::vector<uint32_t> changedLines;
    // Multi-cursor mirroring.
    size_t caretCount = 0;
    // Branching undo/redo timeline depth (engine revisions we can step back/forward to).
    uint64_t undoSteps = 0;
    uint64_t redoSteps = 0;
    size_t journalEntries = 0;
    int64_t lastCheckpointMs = 0;
    int checkpointIntervalMs = 0;
    bool hasPendingRecovery = false;
    std::string recoveredNote;
    uint64_t recoveredRevision = 0;
    size_t recoveredBytes = 0;
    bool caretValid = false;
    uint32_t caretLine = 0;
    uint32_t caretByteInLine = 0;
    std::string storeDirectory;
    std::string lastMode;
    std::string lastError;
};

/// Bridges Hela's stack in tandem:
///   Zep active buffer -> Continuity engine (keystroke mirror, revisions, carets)
///                     -> ContinuityStore (snapshot + journal, crash recovery)
///   Continuity engine -> Zep editor (restore recovered notes, checkpoint actions)
///   Continuity status -> Raven panel / status bar (via ContinuityStatus)
/// The engine handle stays on the UI thread; Raven surfaces only read status.
class ContinuityBridge {
public:
    ContinuityBridge(const HelaConfig& config, std::filesystem::path workspaceDir);
    ~ContinuityBridge();

    ContinuityBridge(const ContinuityBridge&) = delete;
    ContinuityBridge& operator=(const ContinuityBridge&) = delete;

    /// Recover the persisted note, resolve the engine library, and open the engine.
    bool init();

    /// Checkpoint the active note, close the engine, and release the journal.
    void shutdown();

    /// Switch the journal to a new workspace directory and re-run recovery.
    void setWorkspace(const std::filesystem::path& dir);

    /// Mirror the active Zep buffer into the Continuity engine + journal.
    /// `noteName` is the active Zep buffer name, `text` its current contents.
    /// Cheap no-op when the text has not changed since the previous sync.
    void sync(const std::string& noteName, const std::string& text,
              std::optional<size_t> caretByteOffset = std::nullopt);

    /// Multi-cursor mirror: same as sync() but forwards every Zep cursor byte offset
    /// into the engine carets (CAP_MULTI_CURSOR). Offsets are clamped/deduped internally.
    void sync(const std::string& noteName, const std::string& text,
              const std::vector<size_t>& caretOffsets);

    /// Step the engine one revision back/forward through its branching undo history and
    /// adopt the resulting text as the journaled note. Returns the new note text so the
    /// caller can push it back into Zep, or std::nullopt when the step was unavailable.
    std::optional<std::string> undoNote();
    std::optional<std::string> redoNote();
    std::optional<std::string> redoAlternateNote();

    /// Flush a durable snapshot now (on demand, on shutdown, and on interval ticks).
    bool checkpoint(int64_t nowMs);

    /// Periodic checkpoint hook; call once per frame.
    /// Returns true when the tick wrote a durable checkpoint.
    bool tick(int64_t nowMs);

    /// True when a note recovered from disk still awaits the editor adopting it.
    bool hasPendingRecovery() const { return m_pendingRecovery.has_value(); }
    std::string pendingRecoveryNote() const;
    std::string pendingRecoveryText() const;
    /// Adopt the pending recovered note: the caller has pushed its text into Zep.
    bool acceptRecovery();

    ContinuityStatus status() const;
    std::string statusBarSummary() const;

    static int64_t nowMs();

private:
    bool openEngineFromText(const std::string& text, uint64_t revision);
    bool resetEngine(const std::string& noteName, const std::string& text, int64_t timestampMs,
                     bool countAsResync);
    bool applyPatchToEngine(const continuity::TextPatch& patch, const std::string& afterText,
                            int64_t timestampMs);
    bool applyCaret(std::optional<size_t> caretByteOffset, const std::string& text);
    /// Mirror every Zep cursor offset into the engine carets (multi-cursor).
    bool applyCarets(const std::vector<size_t>& caretOffsets, const std::string& text);
    /// Record the engine deltas produced since `sinceRevision` into the activity feed and
    /// cross-check the change callback revision against the engine revision (hardening).
    void observeEngineActivity(uint64_t sinceRevision, uint64_t expectedRevision);
    /// CAP_UTF16 hardening: decode snapshot_utf16 and confirm it matches the UTF-8 mirror.
    void verifyUtf16Mirror(const std::string& expectedText);
    /// Map recent engine deltas to 1-based buffer line numbers for the diff gutter.
    std::vector<uint32_t> computeChangedLines() const;
    /// Step the branching undo history and adopt the resulting text; `forward` selects redo.
    std::optional<std::string> stepHistory(bool forward, bool alternate);
    bool checkpointInternal(int64_t timestampMs);
    /// Archive a still-unclaimed recovered note before the active journal moves on to
    /// another note; the pending recovery stays available for Restore Last Note.
    void preservePendingRecoveryIfNeeded(const std::string& nextNote);

    HelaConfig m_config;
    std::filesystem::path m_workspaceDir;
    std::optional<continuity::ContinuityStore> m_store;

    continuity::ContinuityEngine m_engine;
    bool m_engineAvailable = false;
    std::string m_engineVersion;
    std::string m_libraryPath;
    std::string m_loadError;
    // Negotiated capability flags (see CONTINUITY_ENGINE_CAP_*).
    uint16_t m_abiMinor = 0;
    bool m_capUtf16 = false;
    bool m_capCallback = false;
    bool m_capMultiCursor = false;
    bool m_capBranchingUndo = false;

    std::optional<continuity::RecoveredNote> m_pendingRecovery;
    bool m_pendingRecoveryArchived = false;

    bool m_noteActive = false;
    std::string m_noteName;
    std::string m_syncedText;
    uint64_t m_revision = 0;

    uint64_t m_patchCount = 0;
    uint64_t m_resetCount = 0;
    uint64_t m_resyncCount = 0;
    // Change-callback verification counters.
    uint64_t m_callbackCount = 0;
    uint64_t m_callbackAnomalies = 0;
    // deltas_since activity feed (bounded ring of the most recent engine deltas).
    uint64_t m_deltaCount = 0;
    std::vector<ContinuityDelta> m_recentDeltas;
    // UTF-16 mirror-verification counters.
    uint64_t m_utf16Checks = 0;
    uint64_t m_utf16Mismatches = 0;
    // Multi-cursor mirroring: number of carets pushed on the last sync.
    size_t m_caretCount = 0;
    // Branching undo/redo timeline depth tracked across history steps.
    uint64_t m_undoSteps = 0;
    uint64_t m_redoSteps = 0;
    int64_t m_lastCheckpointMs = 0;
    bool m_dirtySinceCheckpoint = false;

    bool m_caretValid = false;
    uint32_t m_caretLine = 0;
    uint32_t m_caretByteInLine = 0;

    std::string m_lastMode = "idle";
    std::string m_lastError;
};

} // namespace hela
