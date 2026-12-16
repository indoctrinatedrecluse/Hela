#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>

namespace hela::continuity {

/// Note recovered from the on-disk snapshot plus journal replay.
struct RecoveredNote {
    std::string note;
    std::string text;
    uint64_t revision = 0;
    size_t journalEntries = 0; // patches replayed on top of the snapshot
};

/// Host-owned persistence for the Continuity journal (the SDK creates no database):
///   note.snapshot.json  atomic base snapshot (revision, note, text)
///   note.journal.jsonl  append-only single-region patches since the snapshot
/// Recovery loads the snapshot, then replays complete journal lines, so a crash
/// mid-write loses at most the torn final line.
class ContinuityStore {
public:
    explicit ContinuityStore(std::filesystem::path directory);

    const std::filesystem::path& directory() const { return m_directory; }
    std::filesystem::path snapshotPath() const;
    std::filesystem::path journalPath() const;

    /// Append one mirrored edit patch to the journal (flushed per entry).
    bool appendPatch(uint64_t revision, int64_t timestampMs, const std::string& note,
                     size_t offset, size_t removedBytes, const std::string& inserted);

    /// Write the atomic base snapshot, then truncate the journal it supersedes.
    bool checkpoint(uint64_t revision, int64_t timestampMs, const std::string& note,
                    const std::string& text);

    /// Load the snapshot (if any) and replay journal patches newer than its revision.
    std::optional<RecoveredNote> recover();

    /// Number of journal entries appended since the last checkpoint (or recovered).
    size_t journalEntryCount() const { return m_journalEntries; }

    /// Preserve an unclaimed recovered note as recovered-<note>-rev<N>.md before its
    /// snapshot is superseded by journaling a different note.
    std::optional<std::filesystem::path> archiveNote(const RecoveredNote& note);

private:
    bool ensureDirectory();
    void closeJournal();

    std::filesystem::path m_directory;
    std::ofstream m_journal;
    size_t m_journalEntries = 0;
};

} // namespace hela::continuity
