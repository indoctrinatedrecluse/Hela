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

namespace hela {

/// Snapshot of the Continuity bridge for the Raven panel, status bar, and logs.
struct ContinuityStatus {
    bool enabled = true;
    bool engineAvailable = false;
    bool engineOpen = false;
    std::string engineVersion;
    std::string libraryPath;
    std::string loadError;
    bool noteActive = false;
    std::string noteName;
    uint64_t revision = 0;
    uint64_t patchCount = 0;
    uint64_t resetCount = 0;
    uint64_t resyncCount = 0;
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

    std::optional<continuity::RecoveredNote> m_pendingRecovery;
    bool m_pendingRecoveryArchived = false;

    bool m_noteActive = false;
    std::string m_noteName;
    std::string m_syncedText;
    uint64_t m_revision = 0;

    uint64_t m_patchCount = 0;
    uint64_t m_resetCount = 0;
    uint64_t m_resyncCount = 0;
    int64_t m_lastCheckpointMs = 0;
    bool m_dirtySinceCheckpoint = false;

    bool m_caretValid = false;
    uint32_t m_caretLine = 0;
    uint32_t m_caretByteInLine = 0;

    std::string m_lastMode = "idle";
    std::string m_lastError;
};

} // namespace hela
