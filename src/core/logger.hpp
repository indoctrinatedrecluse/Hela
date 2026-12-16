#pragma once

#include <spdlog/spdlog.h>

#include <memory>

namespace hela {

/// Initialize the global multithreaded Hela logger.
void initLogger();

/// Access the shared Hela logger instance (auto-initializes if needed).
std::shared_ptr<spdlog::logger> logger();

} // namespace hela
