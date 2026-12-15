#pragma once

#include <memory>

namespace hela {

class ZepRavenBridge;

/// Top-level application shell owning the Raven window lifecycle and Zep bridge.
class HelaApp {
public:
    HelaApp();
    ~HelaApp();

    HelaApp(const HelaApp&) = delete;
    HelaApp& operator=(const HelaApp&) = delete;

    /// Initialize Raven backend, create main window, and mount the Zep bridge.
    bool init();

    /// Run the main Raven frame/event loop until the window closes.
    int run();

    /// Tear down Zep bridge and shut down Raven cleanly.
    void shutdown();

private:
    bool m_initialized = false;
    std::unique_ptr<ZepRavenBridge> m_bridge;
};

} // namespace hela
