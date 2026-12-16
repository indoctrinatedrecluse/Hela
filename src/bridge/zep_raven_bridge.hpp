#pragma once

#include "core/config.hpp"

#include <Raven.h>
#include <zep/editor.h>

#include <memory>
#include <mutex>

namespace hela {

class ZepDisplayRaven;

/// Adapter bridging Zep's headless editor core with Raven's custom widget drawing,
/// font metrics, input routing, focus/refresh lifecycle, and clipboard.
class ZepRavenBridge : public Zep::IZepComponent {
public:
    ZepRavenBridge(Rid window, const HelaConfig& config);
    ~ZepRavenBridge();

    ZepRavenBridge(const ZepRavenBridge&) = delete;
    ZepRavenBridge& operator=(const ZepRavenBridge&) = delete;

    /// Returns the Raven custom widget ID hosting the Zep editor surface.
    Rid widget() const { return m_widget; }

    /// Access the underlying Zep editor instance.
    Zep::ZepEditor& editor() { return *m_editor; }

    /// Polls Zep for cursor blink / pending refresh and invalidates the Raven widget when needed.
    void tick();

    // IZepComponent
    void Notify(std::shared_ptr<Zep::ZepMessage> message) override;
    Zep::ZepEditor& GetEditor() const override { return *m_editor; }

private:
    static void onPaint(Rid widget, RPainter* painter, float width, float height, void* userData);
    static void onMeasure(Rid widget, float* width, float* height, void* userData);
    static int onEvent(Rid widget, const REvent* event, void* userData);

    void handlePaint(RPainter* painter, float width, float height);
    int handleEvent(const REvent* event);

    Rid m_window = R_INVALID_ID;
    Rid m_widget = R_INVALID_ID;
    bool m_focused = true;
    std::mutex m_mutex;
    // Owned by ZepEditor (ZepEditor::~ZepEditor() deletes m_pDisplay).
    ZepDisplayRaven* m_display = nullptr;
    std::unique_ptr<Zep::ZepEditor> m_editor;
};

} // namespace hela
