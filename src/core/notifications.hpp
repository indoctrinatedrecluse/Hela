#pragma once

#include <spdlog/fmt/fmt.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace hela {

/// Severity classes tracked by the editor notification manager.
/// `Missing` covers "not found" diagnostics (missing compiler, tool, file, language server...).
enum class NotificationSeverity {
    Info = 0,
    Warning,
    Missing,
    Error,
    Crash,
};

/// Short uppercase tag used by the log line and the Notifications panel.
const char* notificationSeverityName(NotificationSeverity severity);

struct NotificationEntry {
    uint64_t sequence = 0;
    std::chrono::system_clock::time_point time;
    NotificationSeverity severity = NotificationSeverity::Info;
    std::string source; // subsystem: Extensions, Compilers, LSP, Git, Editor, Raven...
    std::string title;
    std::string detail;
    uint32_t repeats = 1; // identical follow-ups folded into this entry
};

struct NotificationCounts {
    size_t info = 0;
    size_t warning = 0;
    size_t missing = 0;
    size_t error = 0;
    size_t crash = 0;
    size_t total = 0;
    size_t unseen = 0;
};

/// Process-wide, thread-safe notification journal for the editor shell.
/// It records runtime errors, misses, warnings and crashes (never source code
/// diagnostics, which belong to the Problems panel) and is fed both by direct
/// posts from subsystems and by the failure log sink installed on the Hela logger.
class NotificationManager {
public:
    static NotificationManager& instance();

    NotificationManager(const NotificationManager&) = delete;
    NotificationManager& operator=(const NotificationManager&) = delete;

    /// Record a notification. Identical events within a short window are folded
    /// into the previous entry (repeats++) so periodic misses do not flood the log.
    uint64_t post(NotificationSeverity severity, std::string source, std::string title,
                  std::string detail = {});

    template <typename... Args>
    uint64_t info(const std::string& source, fmt::format_string<Args...> title, Args&&... args) {
        return post(NotificationSeverity::Info, source, fmt::format(title, std::forward<Args>(args)...));
    }
    template <typename... Args>
    uint64_t warning(const std::string& source, fmt::format_string<Args...> title, Args&&... args) {
        return post(NotificationSeverity::Warning, source, fmt::format(title, std::forward<Args>(args)...));
    }
    template <typename... Args>
    uint64_t missing(const std::string& source, fmt::format_string<Args...> title, Args&&... args) {
        return post(NotificationSeverity::Missing, source, fmt::format(title, std::forward<Args>(args)...));
    }
    template <typename... Args>
    uint64_t error(const std::string& source, fmt::format_string<Args...> title, Args&&... args) {
        return post(NotificationSeverity::Error, source, fmt::format(title, std::forward<Args>(args)...));
    }
    template <typename... Args>
    uint64_t crash(const std::string& source, fmt::format_string<Args...> title, Args&&... args) {
        return post(NotificationSeverity::Crash, source, fmt::format(title, std::forward<Args>(args)...));
    }

    /// Oldest-first copy of the retained entries (up to `capacity`).
    std::vector<NotificationEntry> snapshot() const;
    NotificationCounts counts() const;

    /// Removes one entry by sequence number. Returns true when an entry was removed.
    bool dismiss(uint64_t sequence);
    /// Removes every entry with the given severity and returns the count removed.
    size_t clearBySeverity(NotificationSeverity severity);

    /// Clears the journal (the UI treats this as a change).
    void clear();

    /// Marks every entry as seen (called when the Notifications panel is shown).
    void markAllSeen();

    /// Bumped on every mutation so the UI can refresh lazily from its frame hook.
    uint64_t generation() const { return m_generation.load(std::memory_order_acquire); }

    static constexpr size_t kCapacity = 500;
    static constexpr int64_t kDedupeWindowMs = 4000;

private:
    NotificationManager() = default;

    mutable std::mutex m_mutex;
    std::vector<NotificationEntry> m_entries;
    std::atomic<uint64_t> m_generation{0};
    std::atomic<uint64_t> m_sequence{0};
    size_t m_unseen = 0;
};

/// Convenience accessor mirroring `logger()`.
NotificationManager& notifications();

/// Installs the failure log sink that mirrors warn/error/critical log records
/// into NotificationManager (idempotent; called by `initLogger`).
void installNotificationLogSink();

} // namespace hela
