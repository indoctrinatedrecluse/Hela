#include "bridge/continuity_bridge.hpp"
#include "continuity/text_diff.hpp"
#include "core/logger.hpp"

#include <algorithm>
#include <chrono>
#include <utility>

namespace hela {

ContinuityBridge::ContinuityBridge(const HelaConfig& config, std::filesystem::path workspaceDir)
    : m_config(config)
    , m_workspaceDir(std::move(workspaceDir)) {
}

ContinuityBridge::~ContinuityBridge() {
    shutdown();
}

int64_t ContinuityBridge::nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

bool ContinuityBridge::init() {
    m_lastError.clear();
    m_lastMode = "idle";
    m_pendingRecovery.reset();
    m_pendingRecoveryArchived = false;
    m_noteActive = false;
    m_noteName.clear();
    m_syncedText.clear();
    m_revision = 0;
    m_patchCount = 0;
    m_resetCount = 0;
    m_resyncCount = 0;
    m_callbackCount = 0;
    m_callbackAnomalies = 0;
    m_deltaCount = 0;
    m_recentDeltas.clear();
    m_utf16Checks = 0;
    m_utf16Mismatches = 0;
    m_caretCount = 0;
    m_undoSteps = 0;
    m_redoSteps = 0;
    m_dirtySinceCheckpoint = false;
    m_lastCheckpointMs = 0;
    m_caretValid = false;
    m_caretLine = 0;
    m_caretByteInLine = 0;

    if (!m_config.continuityEnabled) {
        logger()->info("Continuity: disabled by configuration ([continuity] enabled = false)");
        m_lastMode = "disabled";
        return false;
    }

    m_store.emplace(m_workspaceDir / m_config.continuityDirectory);
    if (auto recovered = m_store->recover()) {
        m_pendingRecovery = std::move(*recovered);
        logger()->info("Continuity: recovered note '{}' rev {} ({} bytes, {} journal entries) from {}",
                       m_pendingRecovery->note, m_pendingRecovery->revision,
                       m_pendingRecovery->text.size(), m_pendingRecovery->journalEntries,
                       m_store->directory().string());
    }

    m_engineAvailable = continuity::ContinuityEngine::isAvailable();
    m_libraryPath = continuity::ContinuityEngine::libraryPath();
    m_loadError = continuity::ContinuityEngine::loadError();
    m_engineVersion.clear();
    m_abiMinor = 0;
    m_capUtf16 = m_capCallback = m_capMultiCursor = m_capBranchingUndo = false;
    if (m_engineAvailable) {
        if (const auto caps = continuity::ContinuityEngine::capabilities()) {
            m_engineVersion = caps->versionString();
            m_abiMinor = caps->abiMinor;
            m_capUtf16 = (caps->flags & CONTINUITY_ENGINE_CAP_UTF16) != 0;
            m_capCallback = (caps->flags & CONTINUITY_ENGINE_CAP_CALLBACK) != 0;
            m_capMultiCursor = (caps->flags & CONTINUITY_ENGINE_CAP_MULTI_CURSOR) != 0;
            m_capBranchingUndo = (caps->flags & CONTINUITY_ENGINE_CAP_BRANCHING_UNDO) != 0;
        }
        logger()->info("Continuity: engine {} loaded from {} (caps{}{}{}{})",
                       m_engineVersion, m_libraryPath,
                       m_capUtf16 ? " utf16" : "",
                       m_capCallback ? " callback" : "",
                       m_capMultiCursor ? " multi-cursor" : "",
                       m_capBranchingUndo ? " branching-undo" : "");
    } else {
        logger()->warn("Continuity: engine unavailable ({}) — keystroke journaling disabled",
                       m_loadError);
    }

    if (m_engineAvailable && m_pendingRecovery) {
        if (openEngineFromText(m_pendingRecovery->text, m_pendingRecovery->revision)) {
            m_noteActive = true;
            m_noteName = m_pendingRecovery->note;
            m_syncedText = m_pendingRecovery->text;
            m_revision = m_pendingRecovery->revision;
        } else {
            logger()->warn("Continuity: could not open recovered note in engine: {}", m_lastError);
        }
    }
    return true;
}

void ContinuityBridge::shutdown() {
    if (m_store && m_noteActive) {
        checkpointInternal(nowMs());
    }
    m_engine.close();
    if (m_store) {
        m_store.reset();
    }
    m_lastMode = "idle";
}

void ContinuityBridge::setWorkspace(const std::filesystem::path& dir) {
    if (dir.empty() || dir == m_workspaceDir) {
        return;
    }
    shutdown();
    m_workspaceDir = dir;
    init();
}

void ContinuityBridge::sync(const std::string& noteName, const std::string& text,
                            std::optional<size_t> caretByteOffset) {
    std::vector<size_t> carets;
    if (caretByteOffset) {
        carets.push_back(*caretByteOffset);
    }
    sync(noteName, text, carets);
}

void ContinuityBridge::sync(const std::string& noteName, const std::string& text,
                            const std::vector<size_t>& caretOffsets) {
    m_lastError.clear();
    if (!m_config.continuityEnabled) {
        m_lastMode = "disabled";
        return;
    }
    if (!m_store) {
        m_lastMode = "idle";
        return;
    }
    if (!m_engineAvailable) {
        m_lastMode = "unavailable";
        return;
    }
    if (!continuity::isValidUtf8(text)) {
        m_lastError = "active buffer is not valid UTF-8; Continuity mirror skipped";
        m_lastMode = "skipped";
        return;
    }

    const int64_t timestamp = nowMs();
    const std::string effectiveNote = noteName.empty() ? std::string("untitled") : noteName;

    if (m_pendingRecovery) {
        if (effectiveNote == m_pendingRecovery->note || text == m_pendingRecovery->text) {
            // The editor is already showing the recovered note: adopt it as-is.
            if (!m_engine.isOpen() || m_syncedText != m_pendingRecovery->text ||
                m_revision != m_pendingRecovery->revision) {
                openEngineFromText(m_pendingRecovery->text, m_pendingRecovery->revision);
            }
            m_noteActive = true;
            m_noteName = effectiveNote;
            m_syncedText = m_pendingRecovery->text;
            m_revision = m_pendingRecovery->revision;
            m_pendingRecovery.reset();
            m_pendingRecoveryArchived = false;
            logger()->info("Continuity: adopted recovered note as '{}'", effectiveNote);
            // The recovered note is now the active journaled note; persist it immediately
            // so the on-disk snapshot supersedes any previous note.
            checkpointInternal(timestamp);
        } else {
            // Journaling moved to a different note: preserve the recovered text on disk first.
            preservePendingRecoveryIfNeeded(effectiveNote);
        }
    }

    // Active note unchanged and already mirrored: nothing to journal.
    if (m_noteActive && text == m_syncedText) {
        if (effectiveNote != m_noteName) {
            m_noteName = effectiveNote; // restored note continues under the buffer's name
            m_dirtySinceCheckpoint = true; // persist the renamed note on the next checkpoint
        }
        m_lastMode = "in-sync";
        applyCarets(caretOffsets, text);
        return;
    }

    if (!m_noteActive || effectiveNote != m_noteName) {
        resetEngine(effectiveNote, text, timestamp, false);
        applyCarets(caretOffsets, text);
        return;
    }

    const auto patch = continuity::computePatch(m_syncedText, text);
    if (!patch) {
        m_lastMode = "in-sync";
        applyCarets(caretOffsets, text);
        return;
    }

    const uint64_t revisionBeforePatch = m_revision;
    if (applyPatchToEngine(*patch, text, timestamp)) {
        m_syncedText = text;
        if (const auto revision = m_engine.revision()) {
            m_revision = *revision;
        }
        ++m_patchCount;
        m_dirtySinceCheckpoint = true;
        m_lastMode = "patch";
        if (m_store) {
            m_store->appendPatch(m_revision, timestamp, m_noteName, patch->offset,
                                 patch->removedBytes, patch->inserted);
        }
        // New ABI use: read back the engine deltas for this revision range as an activity
        // feed, and cross-check the change callback against the engine revision.
        observeEngineActivity(revisionBeforePatch, m_revision);
        // CAP_UTF16 hardening: confirm the UTF-16 snapshot decodes to the same mirror.
        verifyUtf16Mirror(text);
        // A fresh edit invalidates any redo branch we had stepped back into.
        m_redoSteps = 0;
        ++m_undoSteps;
    } else {
        // Verification failed: recreate the engine from the authoritative editor text.
        logger()->warn("Continuity: incremental mirror failed ({}); resyncing from editor text",
                       m_lastError);
        resetEngine(effectiveNote, text, timestamp, true);
    }
    applyCarets(caretOffsets, text);
}

bool ContinuityBridge::resetEngine(const std::string& noteName, const std::string& text,
                                   int64_t timestampMs, bool countAsResync) {
    const uint64_t nextRevision = m_revision + 1;
    if (!openEngineFromText(text, nextRevision)) {
        m_lastMode = "error";
        return false;
    }
    m_revision = nextRevision;
    m_noteName = noteName;
    m_noteActive = true;
    m_syncedText = text;
    m_dirtySinceCheckpoint = true;
    // A freshly (re)opened engine has no undo/redo branch to step through.
    m_undoSteps = 0;
    m_redoSteps = 0;
    ++m_resetCount;
    if (countAsResync) {
        ++m_resyncCount;
    }
    m_lastMode = countAsResync ? "reset" : "note";
    // Durable base for this note: snapshot supersedes the previous note and clears the journal.
    checkpointInternal(timestampMs);
    return true;
}

bool ContinuityBridge::openEngineFromText(const std::string& text, uint64_t revision) {
    m_engine.close();
    std::string error;
    if (!m_engine.open(text, revision, &error)) {
        m_lastError = error.empty() ? std::string("continuity_engine_create_utf8 failed") : error;
        return false;
    }
    // Register the post-mutation callback so the engine reports each accepted revision.
    // The callback only records the revision: re-entering the engine here is an ABI error.
    if (m_capCallback) {
        m_engine.setChangeCallback([this](uint64_t) { ++m_callbackCount; });
    }
    return true;
}

bool ContinuityBridge::applyPatchToEngine(const continuity::TextPatch& patch,
                                          const std::string& afterText, int64_t timestampMs) {
    if (patch.removedBytes > 0) {
        // DeleteBack removes exactly one Unicode scalar per call, moving the caret left.
        const continuity::TextPosition caretPos =
            continuity::positionForByteOffset(m_syncedText, patch.offset + patch.removedBytes);
        if (!m_engine.setCarets({{caretPos.line, caretPos.byteInLine}})) {
            m_lastError = "set_carets failed before delete: " +
                          continuity::ContinuityEngine::lastError();
            return false;
        }
        for (size_t i = 0; i < patch.removedChars; ++i) {
            if (!m_engine.deleteBackward(timestampMs)) {
                m_lastError = "delete_backward failed: " +
                              continuity::ContinuityEngine::lastError();
                return false;
            }
        }
    }

    if (!patch.inserted.empty()) {
        // The removed region starts at patch.offset, so the prefix position is unchanged.
        const continuity::TextPosition insertPos =
            continuity::positionForByteOffset(m_syncedText, patch.offset);
        if (!m_engine.setCarets({{insertPos.line, insertPos.byteInLine}})) {
            m_lastError = "set_carets failed before insert: " +
                          continuity::ContinuityEngine::lastError();
            return false;
        }
        if (!m_engine.insertUtf8(patch.inserted, timestampMs)) {
            m_lastError = "insert_utf8 failed: " + continuity::ContinuityEngine::lastError();
            return false;
        }
    }

    const auto snapshot = m_engine.text();
    if (!snapshot || *snapshot != afterText) {
        m_lastError = "mirror snapshot mismatch after patch";
        return false;
    }
    return true;
}

bool ContinuityBridge::applyCaret(std::optional<size_t> caretByteOffset, const std::string& text) {
    if (!caretByteOffset || !m_engine.isOpen()) {
        m_caretValid = false;
        return false;
    }
    const continuity::TextPosition pos =
        continuity::positionForByteOffset(text, *caretByteOffset);
    if (!m_engine.setCarets({{pos.line, pos.byteInLine}})) {
        m_caretValid = false;
        return false;
    }
    m_caretValid = true;
    m_caretLine = pos.line;
    m_caretByteInLine = pos.byteInLine;
    return true;
}

bool ContinuityBridge::applyCarets(const std::vector<size_t>& caretOffsets, const std::string& text) {
    if (caretOffsets.empty() || !m_engine.isOpen()) {
        m_caretValid = false;
        m_caretCount = 0;
        return false;
    }

    // Normalise: clamp to the text, back up to a scalar boundary, drop duplicates, sort.
    std::vector<size_t> offsets;
    offsets.reserve(caretOffsets.size());
    for (const size_t raw : caretOffsets) {
        const auto pos = continuity::positionForByteOffset(text, std::min(raw, text.size()));
        offsets.push_back(continuity::byteOffsetForPosition(text, pos));
    }
    std::sort(offsets.begin(), offsets.end());
    offsets.erase(std::unique(offsets.begin(), offsets.end()), offsets.end());

    std::vector<continuity::EngineCaret> carets;
    carets.reserve(offsets.size());
    for (const size_t offset : offsets) {
        const auto pos = continuity::positionForByteOffset(text, offset);
        carets.push_back(continuity::EngineCaret{pos.line, pos.byteInLine});
    }

    // Without CAP_MULTI_CURSOR the engine only tracks one caret: mirror the primary (last).
    if (!m_capMultiCursor && carets.size() > 1) {
        carets = {carets.back()};
    }
    if (!m_engine.setCarets(carets)) {
        m_caretValid = false;
        m_caretCount = 0;
        return false;
    }
    m_caretCount = carets.size();
    m_caretValid = true;
    m_caretLine = carets.front().line;
    m_caretByteInLine = carets.front().byteInLine;
    return true;
}

void ContinuityBridge::observeEngineActivity(uint64_t sinceRevision, uint64_t expectedRevision) {
    // deltas_since: surface the engine's own record of what changed as an activity feed.
    if (const auto deltas = m_engine.deltasSince(sinceRevision)) {
        for (const auto& delta : *deltas) {
            ContinuityDelta entry;
            entry.revision = expectedRevision;
            entry.at = delta.at;
            entry.removedBytes = delta.removedBytes;
            entry.insertedBytes = delta.insertedBytes;
            m_recentDeltas.push_back(entry);
            ++m_deltaCount;
        }
        // Keep only the most recent handful for the panel readout.
        constexpr size_t kMaxRecent = 8;
        if (m_recentDeltas.size() > kMaxRecent) {
            m_recentDeltas.erase(m_recentDeltas.begin(),
                                 m_recentDeltas.end() - static_cast<long>(kMaxRecent));
        }
    }

    // Hardening: when the engine reports accepted revisions through the change callback,
    // the callback revision must match the engine revision after a mutation. A mismatch
    // means we observed a revision the engine never confirmed, so flag it (the authoritative
    // snapshot check in applyPatchToEngine already guards correctness).
    if (m_capCallback && m_engine.callbackRevision() != expectedRevision) {
        ++m_callbackAnomalies;
        logger()->warn("Continuity: change callback revision {} != engine revision {}",
                       m_engine.callbackRevision(), expectedRevision);
    }
}

void ContinuityBridge::verifyUtf16Mirror(const std::string& expectedText) {
    if (!m_capUtf16 || !continuity::ContinuityEngine::utf16Supported() || !m_engine.isOpen()) {
        return;
    }
    const auto wide = m_engine.snapshotUtf16();
    if (!wide) {
        return;
    }
    ++m_utf16Checks;
    // Decode the UTF-16 snapshot (handling surrogate pairs) to UTF-8 and compare.
    std::string decoded;
    decoded.reserve(expectedText.size());
    const std::u16string& u = *wide;
    for (size_t i = 0; i < u.size(); ++i) {
        uint32_t cp = u[i];
        if (cp >= 0xD800u && cp <= 0xDBFFu && i + 1 < u.size() &&
            u[i + 1] >= 0xDC00u && u[i + 1] <= 0xDFFFu) {
            cp = 0x10000u + ((cp - 0xD800u) << 10) + (u[i + 1] - 0xDC00u);
            ++i;
        }
        if (cp < 0x80u) {
            decoded.push_back(static_cast<char>(cp));
        } else if (cp < 0x800u) {
            decoded.push_back(static_cast<char>(0xC0u | (cp >> 6)));
            decoded.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else if (cp < 0x10000u) {
            decoded.push_back(static_cast<char>(0xE0u | (cp >> 12)));
            decoded.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
            decoded.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        } else {
            decoded.push_back(static_cast<char>(0xF0u | (cp >> 18)));
            decoded.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
            decoded.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
            decoded.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
        }
    }
    if (decoded != expectedText) {
        ++m_utf16Mismatches;
        logger()->warn("Continuity: UTF-16 mirror diverged from the UTF-8 snapshot");
    }
}

std::vector<uint32_t> ContinuityBridge::computeChangedLines() const {
    std::vector<uint32_t> lines;
    if (m_recentDeltas.empty()) {
        return lines;
    }
    // Line-start byte offsets of the mirrored text; delta.at indexes into it.
    std::vector<size_t> lineStarts;
    lineStarts.push_back(0);
    for (size_t i = 0; i < m_syncedText.size(); ++i) {
        if (m_syncedText[i] == '\n') {
            lineStarts.push_back(i + 1);
        }
    }
    for (const auto& delta : m_recentDeltas) {
        const size_t offset = std::min(delta.at, m_syncedText.size());
        const auto it = std::upper_bound(lineStarts.begin(), lineStarts.end(), offset);
        const size_t index = (it == lineStarts.begin())
                                 ? 0
                                 : static_cast<size_t>(std::distance(lineStarts.begin(), it) - 1);
        lines.push_back(static_cast<uint32_t>(index + 1)); // 1-based for the gutter readout
    }
    std::sort(lines.begin(), lines.end());
    lines.erase(std::unique(lines.begin(), lines.end()), lines.end());
    return lines;
}

std::optional<std::string> ContinuityBridge::stepHistory(bool forward, bool alternate) {
    if (!m_config.continuityEnabled || !m_engineAvailable || !m_noteActive || !m_engine.isOpen()) {
        return std::nullopt;
    }
    if (!m_capBranchingUndo) {
        m_lastError = "engine does not advertise branching undo";
        return std::nullopt;
    }
    const int64_t timestamp = nowMs();
    bool ok = false;
    if (forward) {
        ok = alternate ? m_engine.redoAlternate(timestamp) : m_engine.redo(timestamp);
    } else {
        ok = m_engine.undo(timestamp);
    }
    if (!ok) {
        m_lastError = std::string(forward ? (alternate ? "redo_alternate" : "redo") : "undo") +
                      " failed: " + continuity::ContinuityEngine::lastError();
        m_lastMode = "history-end";
        return std::nullopt;
    }
    const auto text = m_engine.text();
    if (!text) {
        m_lastError = "history step produced no snapshot";
        return std::nullopt;
    }
    m_syncedText = *text;
    if (const auto revision = m_engine.revision()) {
        m_revision = *revision;
    }
    if (forward) {
        if (m_redoSteps > 0) {
            --m_redoSteps;
        }
        ++m_undoSteps;
    } else {
        if (m_undoSteps > 0) {
            --m_undoSteps;
        }
        ++m_redoSteps;
    }
    m_dirtySinceCheckpoint = true;
    m_lastMode = forward ? (alternate ? "redo-alt" : "redo") : "undo";
    // Persist the time-travelled note so a crash recovers the revision we landed on.
    checkpointInternal(timestamp);
    logger()->info("Continuity: {} to rev {} ({} bytes)", m_lastMode, m_revision, m_syncedText.size());
    return m_syncedText;
}

std::optional<std::string> ContinuityBridge::undoNote() {
    return stepHistory(false, false);
}

std::optional<std::string> ContinuityBridge::redoNote() {
    return stepHistory(true, false);
}

std::optional<std::string> ContinuityBridge::redoAlternateNote() {
    return stepHistory(true, true);
}

bool ContinuityBridge::checkpoint(int64_t timestampMs) {
    return checkpointInternal(timestampMs);
}

bool ContinuityBridge::checkpointInternal(int64_t timestampMs) {
    if (!m_store || !m_noteActive) {
        return false;
    }
    if (m_pendingRecovery && m_pendingRecovery->note != m_noteName) {
        preservePendingRecoveryIfNeeded(m_noteName);
    }
    if (!m_store->checkpoint(m_revision, timestampMs, m_noteName, m_syncedText)) {
        m_lastError = "checkpoint failed";
        return false;
    }
    m_lastCheckpointMs = timestampMs;
    m_dirtySinceCheckpoint = false;
    return true;
}

bool ContinuityBridge::tick(int64_t nowMs) {
    if (!m_config.continuityEnabled || !m_store || !m_noteActive || !m_dirtySinceCheckpoint) {
        return false;
    }
    const int64_t interval = std::max(100, m_config.continuityCheckpointMs);
    if (m_lastCheckpointMs > 0 && nowMs - m_lastCheckpointMs < interval) {
        return false;
    }
    return checkpointInternal(nowMs);
}

std::string ContinuityBridge::pendingRecoveryNote() const {
    return m_pendingRecovery ? m_pendingRecovery->note : std::string();
}

std::string ContinuityBridge::pendingRecoveryText() const {
    return m_pendingRecovery ? m_pendingRecovery->text : std::string();
}

bool ContinuityBridge::acceptRecovery() {
    if (!m_pendingRecovery) {
        return false;
    }
    const continuity::RecoveredNote recovered = *m_pendingRecovery;
    m_pendingRecovery.reset();
    m_pendingRecoveryArchived = false;
    if (m_engineAvailable) {
        if (!m_engine.isOpen() || m_syncedText != recovered.text ||
            m_revision != recovered.revision) {
            if (!openEngineFromText(recovered.text, recovered.revision)) {
                logger()->warn("Continuity: engine rejected the recovered note: {}", m_lastError);
                return false;
            }
        }
        m_noteActive = true;
        m_noteName = recovered.note;
        m_syncedText = recovered.text;
        m_revision = recovered.revision;
        m_caretValid = false;
    }
    logger()->info("Continuity: restored note '{}' rev {} ({} bytes) into the editor",
                   recovered.note, recovered.revision, recovered.text.size());
    return true;
}

void ContinuityBridge::preservePendingRecoveryIfNeeded(const std::string& nextNote) {
    if (!m_pendingRecovery || m_pendingRecoveryArchived || !m_store ||
        m_pendingRecovery->note == nextNote) {
        return;
    }
    if (m_store->archiveNote(*m_pendingRecovery)) {
        logger()->info("Continuity: pending recovered note '{}' preserved before journaling '{}'",
                       m_pendingRecovery->note, nextNote);
    }
    // The bytes are archived on disk, but the note stays pending in memory so Raven's
    // Restore Last Note action keeps working for the rest of the session.
    m_pendingRecoveryArchived = true;
}

ContinuityStatus ContinuityBridge::status() const {
    ContinuityStatus snapshot;
    snapshot.enabled = m_config.continuityEnabled;
    snapshot.engineAvailable = m_engineAvailable;
    snapshot.engineOpen = m_engine.isOpen();
    snapshot.engineVersion = m_engineVersion;
    snapshot.libraryPath = m_libraryPath;
    snapshot.loadError = m_loadError;
    snapshot.abiMinor = m_abiMinor;
    snapshot.capUtf16 = m_capUtf16;
    snapshot.capCallback = m_capCallback;
    snapshot.capMultiCursor = m_capMultiCursor;
    snapshot.capBranchingUndo = m_capBranchingUndo;
    snapshot.noteActive = m_noteActive;
    snapshot.noteName = m_noteName;
    snapshot.revision = m_revision;
    snapshot.patchCount = m_patchCount;
    snapshot.resetCount = m_resetCount;
    snapshot.resyncCount = m_resyncCount;
    snapshot.callbackCount = m_callbackCount;
    snapshot.callbackAnomalies = m_callbackAnomalies;
    snapshot.deltaCount = m_deltaCount;
    snapshot.recentDeltas = m_recentDeltas;
    snapshot.utf16Checks = m_utf16Checks;
    snapshot.utf16Mismatches = m_utf16Mismatches;
    snapshot.changedLines = computeChangedLines();
    snapshot.caretCount = m_caretCount;
    snapshot.undoSteps = m_undoSteps;
    snapshot.redoSteps = m_redoSteps;
    snapshot.journalEntries = m_store ? m_store->journalEntryCount() : 0;
    snapshot.lastCheckpointMs = m_lastCheckpointMs;
    snapshot.checkpointIntervalMs = m_config.continuityCheckpointMs;
    snapshot.hasPendingRecovery = m_pendingRecovery.has_value();
    if (m_pendingRecovery) {
        snapshot.recoveredNote = m_pendingRecovery->note;
        snapshot.recoveredRevision = m_pendingRecovery->revision;
        snapshot.recoveredBytes = m_pendingRecovery->text.size();
    }
    snapshot.caretValid = m_caretValid;
    snapshot.caretLine = m_caretLine;
    snapshot.caretByteInLine = m_caretByteInLine;
    snapshot.storeDirectory = m_store ? m_store->directory().string() : std::string();
    snapshot.lastMode = m_lastMode;
    snapshot.lastError = m_lastError;
    return snapshot;
}

std::string ContinuityBridge::statusBarSummary() const {
    if (!m_config.continuityEnabled) {
        return {};
    }
    if (!m_engineAvailable) {
        return "continuity:unavailable";
    }
    if (!m_noteActive) {
        return m_pendingRecovery ? std::string("continuity:recovery pending")
                                 : std::string("continuity:ready");
    }
    std::string summary = "continuity:rev " + std::to_string(m_revision);
    if (m_pendingRecovery) {
        summary += " (recovered note pending)";
    }
    return summary;
}

} // namespace hela



