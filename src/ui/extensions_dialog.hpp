#pragma once

#include "extensions/extension_manager.hpp"

#include <Raven.h>

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace hela::ui {

/// View -> Extensions modal: browse the loaded language support packs, toggle
/// them on/off, inspect detected toolchains and resolved conflicts without
/// leaving the editor surface.
class ExtensionsDialog {
public:
    explicit ExtensionsDialog(ext::ExtensionManager& manager);

    /// Opens the modal on `window`. No-op when already open.
    void open(Rid window);

    /// Rebuilds the modal content if the extension snapshot changed while open.
    void tick();

    bool isOpen() const { return m_open; }

private:
    struct ToggleBinding {
        Rid checkbox = R_INVALID_ID;
        std::string extensionId;
    };

    static void onToggle(Rid checkbox, int checked, void* userData);
    static void onReloadClicked(Rid button, void* userData);
    static void onScanClicked(Rid button, void* userData);
    static void onCloseClicked(Rid button, void* userData);
    static void onDialogClosed(Rid dialog, int result, void* userData);

    void rebuild();
    void close();

    ext::ExtensionManager& m_manager;
    Rid m_window = R_INVALID_ID;
    Rid m_root = R_INVALID_ID;
    Rid m_content = R_INVALID_ID;
    Rid m_summaryLabel = R_INVALID_ID;
    bool m_open = false;
    uint64_t m_renderedGeneration = UINT64_MAX;
    std::vector<ToggleBinding> m_toggles;
};

} // namespace hela::ui