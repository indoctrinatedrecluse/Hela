#include "core/notifications.hpp"
#include "core/logger.hpp"

#include <spdlog/sinks/base_sink.h>

#include <algorithm>
#include <cctype>

namespace hela {

namespace {

std::string lowercase(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

bool looksLikeMiss(const std::string& text) {
    const std::string lower = lowercase(text);
    return lower.find("not found") != std::string::npos ||
           lower.find("unavailable") != std::string::npos ||
           lower.find("missing") != std::string::npos ||
           lower.find("could not find") != std::string::npos;
}

/// spdlog sink forwarding warn+ records into the notification journal. It never
/// logs itself, so the logger can never recurse into the notification manager.
class NotificationLogSink final : public spdlog::sinks::base_sink<std::mutex> {
protected:
    void sink_it_(const spdlog::details::log_msg& msg) override {
        if (msg.level < spdlog::level::warn) {
            return;
        }
        const std::string text(msg.payload.data(), msg.payload.size());
        if (text.empty()) {
            return;
        }

        NotificationSeverity severity = NotificationSeverity::Warning;
        if (msg.level >= spdlog::level::critical) {
            severity = NotificationSeverity::Crash;
        } else if (msg.level >= spdlog::level::err) {
            severity = looksLikeMiss(text) ? NotificationSeverity::Missing : NotificationSeverity::Error;
        } else if (looksLikeMiss(text)) {
            severity = NotificationSeverity::Missing;
        }

        // Keep the first line as the title, the rest as detail.
        std::string title = text;
        std::string detail;
        const size_t newline = text.find('\n');
        if (newline != std::string::npos) {
            title = text.substr(0, newline);
            detail = text.substr(newline + 1);
        }
        NotificationManager::instance().post(severity, "Runtime", std::move(title), std::move(detail));
    }

    void flush_() override {}
};

} // namespace

const char* notificationSeverityName(NotificationSeverity severity) {
    switch (severity) {
    case NotificationSeverity::Info:
        return "INFO";
    case NotificationSeverity::Warning:
        return "WARN";
    case NotificationSeverity::Missing:
        return "MISS";
    case NotificationSeverity::Error:
        return "ERROR";
    case NotificationSeverity::Crash:
        return "CRASH";
    }
    return "INFO";
}

NotificationManager& NotificationManager::instance() {
    static NotificationManager manager;
    return manager;
}

NotificationManager& notifications() {
    return NotificationManager::instance();
}

uint64_t NotificationManager::post(NotificationSeverity severity, std::string source,
                                   std::string title, std::string detail) {
    const auto now = std::chrono::system_clock::now();
    std::lock_guard<std::mutex> lock(m_mutex);

    // Fold repeated identical events into the latest entry while the burst lasts.
    if (!m_entries.empty()) {
        NotificationEntry& last = m_entries.back();
        const auto ageMs = std::chrono::duration_cast<std::chrono::milliseconds>(now - last.time).count();
        if (last.severity == severity && last.source == source && last.title == title &&
            last.detail == detail && ageMs >= 0 && ageMs <= kDedupeWindowMs) {
            ++last.repeats;
            m_generation.fetch_add(1, std::memory_order_release);
            return last.sequence;
        }
    }

    NotificationEntry entry;
    entry.sequence = m_sequence.fetch_add(1, std::memory_order_acq_rel) + 1;
    entry.time = now;
    entry.severity = severity;
    entry.source = std::move(source);
    entry.title = std::move(title);
    entry.detail = std::move(detail);

    if (m_entries.size() >= kCapacity) {
        m_entries.erase(m_entries.begin());
        if (m_unseen > 0) {
            --m_unseen;
        }
    }
    m_entries.push_back(std::move(entry));
    ++m_unseen;
    m_generation.fetch_add(1, std::memory_order_release);
    return m_entries.back().sequence;
}

std::vector<NotificationEntry> NotificationManager::snapshot() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_entries;
}

NotificationCounts NotificationManager::counts() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    NotificationCounts c;
    for (const auto& entry : m_entries) {
        switch (entry.severity) {
        case NotificationSeverity::Info:
            ++c.info;
            break;
        case NotificationSeverity::Warning:
            ++c.warning;
            break;
        case NotificationSeverity::Missing:
            ++c.missing;
            break;
        case NotificationSeverity::Error:
            ++c.error;
            break;
        case NotificationSeverity::Crash:
            ++c.crash;
            break;
        }
    }
    c.total = m_entries.size();
    c.unseen = m_unseen;
    return c;
}

void NotificationManager::clear() {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_entries.clear();
    m_unseen = 0;
    m_generation.fetch_add(1, std::memory_order_release);
}

bool NotificationManager::dismiss(uint64_t sequence) {
    std::lock_guard<std::mutex> lock(m_mutex);
    const auto it = std::find_if(m_entries.begin(), m_entries.end(),
                                 [sequence](const NotificationEntry& entry) {
                                     return entry.sequence == sequence;
                                 });
    if (it == m_entries.end()) {
        return false;
    }
    m_entries.erase(it);
    m_unseen = std::min(m_unseen, m_entries.size());
    m_generation.fetch_add(1, std::memory_order_release);
    return true;
}

size_t NotificationManager::clearBySeverity(NotificationSeverity severity) {
    std::lock_guard<std::mutex> lock(m_mutex);
    const size_t before = m_entries.size();
    m_entries.erase(std::remove_if(m_entries.begin(), m_entries.end(),
                                   [severity](const NotificationEntry& entry) {
                                       return entry.severity == severity;
                                   }),
                    m_entries.end());
    const size_t removed = before - m_entries.size();
    if (removed > 0) {
        m_unseen = std::min(m_unseen, m_entries.size());
        m_generation.fetch_add(1, std::memory_order_release);
    }
    return removed;
}

void NotificationManager::markAllSeen() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_unseen == 0) {
        return;
    }
    m_unseen = 0;
    m_generation.fetch_add(1, std::memory_order_release);
}

void installNotificationLogSink() {
    static std::once_flag once;
    std::call_once(once, []() {
        // Use the spdlog registry directly: calling logger() here would re-enter
        // initLogger()'s call_once while it is still running.
        auto log = spdlog::get("hela");
        if (log) {
            log->sinks().push_back(std::make_shared<NotificationLogSink>());
        }
    });
}

} // namespace hela
