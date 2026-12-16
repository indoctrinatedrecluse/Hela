#pragma once

#include "extensions/extension_manager.hpp"

#include <Raven.h>

#include <cstdint>
#include <string>
#include <vector>

namespace hela::ui {

/// Extensions & language toolchains panel: lists language support extensions with
/// enable/disable toggles, resolved conflict records and compiler detection results.
class ExtensionsPanel {
public:
    explicit ExtensionsPanel(ext::ExtensionManager& manager);

    Rid widget() const { return m_root; }

    /// Rebuilds the panel when the extension manager snapshot changed.
    void refresh();

private:
    struct ToggleBinding {
        Rid checkbox = R_INVALID_ID;
        std::string extensionId;
    };

    static void onToggle(Rid checkbox, int checked, void* userData);
    static void onReloadClicked(Rid button, void* userData);
    static void onScanClicked(Rid button, void* userData);

    ext::ExtensionManager& m_manager;
    Rid m_root = R_INVALID_ID;
    Rid m_summaryLabel = R_INVALID_ID;
    Rid m_scroll = R_INVALID_ID;
    Rid m_content = R_INVALID_ID;
    uint64_t m_renderedGeneration = UINT64_MAX;
    std::vector<ToggleBinding> m_toggles;
};

} // namespace hela::ui
