#include "core/logger.hpp"
#include "core/notifications.hpp"

#include <spdlog/sinks/stdout_color_sinks.h>

#include <mutex>

namespace hela {

namespace {
std::once_flag g_loggerOnce;
std::shared_ptr<spdlog::logger> g_logger;
} // namespace

void initLogger() {
    std::call_once(g_loggerOnce, []() {
        g_logger = spdlog::stdout_color_mt("hela");
        g_logger->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%^%l%$] [t:%t] %v");
#ifndef NDEBUG
        g_logger->set_level(spdlog::level::debug);
#else
        g_logger->set_level(spdlog::level::info);
#endif
        installNotificationLogSink();
    });
}

std::shared_ptr<spdlog::logger> logger() {
    initLogger();
    return g_logger;
}

} // namespace hela
