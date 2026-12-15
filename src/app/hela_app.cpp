#include "app/hela_app.hpp"
#include "bridge/zep_raven_bridge.hpp"

#include <Raven.h>

namespace hela {

HelaApp::HelaApp() = default;

HelaApp::~HelaApp() {
    shutdown();
}

bool HelaApp::init() {
    if (m_initialized) {
        return true;
    }

    Rinit(R_BACKEND_VULKAN);

    Rid window = Rwindow_create("Hela", 1280, 800, R_WINDOW_DEFAULT);
    m_bridge = std::make_unique<ZepRavenBridge>(window);

    Rwindow_set_content(window, m_bridge->widget());
    Rwidget_focus(m_bridge->widget());

    m_initialized = true;
    return true;
}

int HelaApp::run() {
    if (!m_initialized) {
        return 1;
    }

    while (Rwait_frame(-1.0)) {
        // Frame loop driven by Raven; Zep bridge ticks/renders via custom widget callbacks.
    }

    return 0;
}

void HelaApp::shutdown() {
    if (!m_initialized) {
        return;
    }

    m_bridge.reset();
    Rshutdown();
    m_initialized = false;
}

} // namespace hela
