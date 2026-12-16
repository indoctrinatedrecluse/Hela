#include "continuity/continuity_store.hpp"
#include "continuity/text_diff.hpp"
#include "core/logger.hpp"

#include <continuity_engine.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <sstream>
#include <system_error>

namespace hela::continuity {

namespace {

constexpr int64_t kStoreFormat = 1;

std::string sanitizeNoteName(const std::string& note) {
    std::string out;
    out.reserve(std::min<size_t>(note.size(), 64));
    for (char c : note) {
        if (out.size() >= 64) {
            break;
        }
        const auto uc = static_cast<unsigned char>(c);
        if (std::isalnum(uc) != 0 || c == '.' || c == '-' || c == '_') {
            out.push_back(c);
        } else {
            out.push_back('_');
        }
    }
    while (!out.empty() && (out.front() == '.' || out.front() == '_')) {
        out.erase(out.begin());
    }
    if (out.empty()) {
        out = "note";
    }
    return out;
}

} // namespace

ContinuityStore::ContinuityStore(std::filesystem::path directory)
    : m_directory(std::move(directory)) {
}

std::filesystem::path ContinuityStore::snapshotPath() const {
    return m_directory / "note.snapshot.json";
}

std::filesystem::path ContinuityStore::journalPath() const {
    return m_directory / "note.journal.jsonl";
}

bool ContinuityStore::ensureDirectory() {
    if (m_directory.empty()) {
        return false;
    }
    std::error_code ec;
    if (std::filesystem::is_directory(m_directory, ec)) {
        return true;
    }
    std::filesystem::create_directories(m_directory, ec);
    if (ec) {
        logger()->warn("Continuity: could not create journal directory {}: {}",
                       m_directory.string(), ec.message());
        return false;
    }
    return std::filesystem::is_directory(m_directory, ec);
}

void ContinuityStore::closeJournal() {
    if (m_journal.is_open()) {
        m_journal.close();
    }
}

bool ContinuityStore::appendPatch(uint64_t revision, int64_t timestampMs, const std::string& note,
                                  size_t offset, size_t removedBytes, const std::string& inserted) {
    if (!ensureDirectory()) {
        return false;
    }
    if (!m_journal.is_open()) {
        m_journal.open(journalPath(), std::ios::out | std::ios::app | std::ios::binary);
        if (!m_journal) {
            logger()->warn("Continuity: cannot open journal {}", journalPath().string());
            return false;
        }
    }

    const nlohmann::json entry = {
        {"format", kStoreFormat},
        {"rev", revision},
        {"atMs", timestampMs},
        {"note", note},
        {"offset", offset},
        {"removedBytes", removedBytes},
        {"inserted", inserted},
    };
    m_journal << entry.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace) << '\n';
    m_journal.flush();
    if (!m_journal) {
        logger()->warn("Continuity: failed writing journal entry to {}", journalPath().string());
        return false;
    }
    ++m_journalEntries;
    return true;
}

bool ContinuityStore::checkpoint(uint64_t revision, int64_t timestampMs, const std::string& note,
                                 const std::string& text) {
    if (!ensureDirectory()) {
        return false;
    }

    const nlohmann::json snapshot = {
        {"format", kStoreFormat},
        {"engine", "continuity"},
        {"sdkVersion", CONTINUITY_ENGINE_SDK_VERSION},
        {"abiMajor", CONTINUITY_ENGINE_ABI_MAJOR},
        {"revision", revision},
        {"note", note},
        {"updatedAtMs", timestampMs},
        {"text", text},
    };
    const std::string payload =
        snapshot.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);

    const std::string temporary = snapshotPath().string() + ".tmp";
    {
        std::ofstream out(temporary, std::ios::out | std::ios::binary | std::ios::trunc);
        if (!out) {
            logger()->warn("Continuity: cannot write snapshot {}", temporary);
            return false;
        }
        out.write(payload.data(), static_cast<std::streamsize>(payload.size()));
        out.flush();
        if (!out) {
            logger()->warn("Continuity: failed writing snapshot {}", temporary);
            return false;
        }
    }

    std::error_code ec;
    std::filesystem::rename(temporary, snapshotPath(), ec);
    if (ec) {
        // Windows rename-over-existing fallback: drop the destination, then retry once.
        std::error_code removeEc;
        std::filesystem::remove(snapshotPath(), removeEc);
        ec.clear();
        std::filesystem::rename(temporary, snapshotPath(), ec);
    }
    if (ec) {
        logger()->warn("Continuity: cannot replace snapshot {}: {}",
                       snapshotPath().string(), ec.message());
        return false;
    }

    // The snapshot now covers every journaled patch; truncate the journal it supersedes.
    closeJournal();
    {
        std::ofstream truncate(journalPath(), std::ios::out | std::ios::binary | std::ios::trunc);
    }
    m_journalEntries = 0;
    return true;
}

std::optional<RecoveredNote> ContinuityStore::recover() {
    closeJournal();
    m_journalEntries = 0;

    RecoveredNote result;
    bool haveBase = false;
    {
        std::ifstream in(snapshotPath(), std::ios::in | std::ios::binary);
        if (in) {
            std::ostringstream buffer;
            buffer << in.rdbuf();
            try {
                const auto json = nlohmann::json::parse(buffer.str());
                result.note = json.value("note", std::string());
                result.text = json.value("text", std::string());
                result.revision = json.value("revision", uint64_t{0});
                haveBase = true;
            } catch (const nlohmann::json::exception& err) {
                logger()->warn("Continuity: snapshot {} is unreadable: {}",
                               snapshotPath().string(), err.what());
            }
        }
    }
    if (!haveBase) {
        return std::nullopt;
    }

    size_t replayed = 0;
    {
        std::ifstream journal(journalPath(), std::ios::in | std::ios::binary);
        std::string line;
        while (journal && std::getline(journal, line)) {
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            if (line.empty()) {
                continue;
            }
            nlohmann::json entry;
            try {
                entry = nlohmann::json::parse(line);
            } catch (const nlohmann::json::exception&) {
                logger()->warn("Continuity: stopping journal replay at torn entry ({} bytes)",
                               line.size());
                break;
            }
            const uint64_t revision = entry.value("rev", uint64_t{0});
            if (revision <= result.revision) {
                continue; // already covered by the snapshot base
            }
            const size_t offset = entry.value("offset", size_t{0});
            const size_t removed = entry.value("removedBytes", size_t{0});
            const std::string inserted = entry.value("inserted", std::string());
            if (!applyPatch(result.text, offset, removed, inserted)) {
                logger()->warn("Continuity: journal entry rev {} no longer applies; stopping replay",
                               revision);
                break;
            }
            result.revision = revision;
            const std::string note = entry.value("note", std::string());
            if (!note.empty()) {
                result.note = note;
            }
            ++replayed;
        }
    }

    result.journalEntries = replayed;
    m_journalEntries = replayed;
    return result;
}

std::optional<std::filesystem::path> ContinuityStore::archiveNote(const RecoveredNote& note) {
    if (note.text.empty() || !ensureDirectory()) {
        return std::nullopt;
    }
    const std::filesystem::path target =
        m_directory /
        ("recovered-" + sanitizeNoteName(note.note) + "-rev" + std::to_string(note.revision) + ".md");
    std::ofstream out(target, std::ios::out | std::ios::binary | std::ios::trunc);
    if (!out) {
        logger()->warn("Continuity: cannot archive recovered note to {}", target.string());
        return std::nullopt;
    }
    out.write(note.text.data(), static_cast<std::streamsize>(note.text.size()));
    out.flush();
    if (!out) {
        return std::nullopt;
    }
    logger()->info("Continuity: archived unclaimed recovered note to {}", target.string());
    return target;
}

} // namespace hela::continuity

