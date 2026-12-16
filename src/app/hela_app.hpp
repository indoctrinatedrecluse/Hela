#pragma once

#include "core/config.hpp"

#include <memory>

namespace hela {

class ZepRavenBridge;

/// Top-level application shell owning the Raven window lifecycle, config, and Zep bridge.
class HelaApp {
public:
    HelaApp();
    ~HelaApp();

    HelaApp(const HelaApp&) = delete;
    HelaApp& operator=(const HelaApp&) = delete;

    /// Initialize logger, load config, start Raven backend, and mount the Zep bridge.
    bool init();

    /// Run the main Raven frame/event loop until the window closes.
    int run();

    /// Tear down Zep bridge and shut down Raven cleanly.
    void shutdown();

private:
    bool m_initialized = false;
    HelaConfig m_config;
    std::unique_ptr<ZepRavenBridge> m_bridge;
};

} // namespace hela
