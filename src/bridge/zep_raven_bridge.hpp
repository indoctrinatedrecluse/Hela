#pragma once

#include "core/config.hpp"

#include <Raven.h>
#include <zep/editor.h>

#include <atomic>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

namespace hela {

class ZepDisplayRaven;

/// Adapter bridging Zep's headless editor core with Raven's custom widget drawing,
/// font metrics, input routing, focus/refresh lifecycle, file I/O, and clipboard.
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

    /// Open a file into Zep and focus it.
    bool openFile(const std::filesystem::path& path);

    /// Save the active buffer (returns false if no path is associated yet).
    bool saveCurrentFile();

    /// Save the active buffer to `path`.
    bool saveCurrentFileAs(const std::filesystem::path& path);

    /// Toggle between Vim and Standard editing modes.
    void toggleMode();

    /// Returns a human-readable summary of active file & mode for the status bar.
    std::string activeBufferSummary();
    std::filesystem::path activeFilePath();
    std::string activeBufferText();
    void setActiveBufferText(const std::string& text);
    bool isVimMode() const { return m_vimMode; }

    /// Name of the active Zep buffer (labels Continuity notes).
    std::string activeBufferName();

    /// Monotonic counter bumped whenever the active buffer's text changes or the
    /// active buffer switches; lets the Continuity bridge skip unchanged frames.
    uint64_t documentGeneration() const { return m_documentGeneration.load(); }

    /// Byte offset of the active window's cursor within activeBufferText().
    std::optional<size_t> activeCursorByteOffset();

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
    bool m_vimMode = true;
    std::mutex m_mutex;
    std::atomic<uint64_t> m_documentGeneration{0};
    // Owned by ZepEditor (ZepEditor::~ZepEditor() deletes m_pDisplay).
    ZepDisplayRaven* m_display = nullptr;
    std::unique_ptr<Zep::ZepEditor> m_editor;
};

} // namespace hela
