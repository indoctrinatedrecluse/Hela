#pragma once

#include "core/config.hpp"

#include <Raven.h>
#include <zep/editor.h>

#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace Zep {
struct RangeMarker;
class ZepBuffer;
}

namespace hela {

class ZepDisplayRaven;

/// Adapter bridging Zep's headless editor core with Raven's custom widget drawing,
/// font metrics, input routing, focus/refresh lifecycle, file I/O, clipboard and
/// editor QoL features (search highlights, multi-cursor, line operations, zoom).
class ZepRavenBridge : public Zep::IZepComponent {
public:
    ZepRavenBridge(Rid window, const HelaConfig& config);
    ~ZepRavenBridge();

    ZepRavenBridge(const ZepRavenBridge&) = delete;
    ZepRavenBridge& operator=(const ZepRavenBridge&) = delete;

    Rid widget() const { return m_widget; }
    Zep::ZepEditor& editor() { return *m_editor; }

    bool openFile(const std::filesystem::path& path);
    bool openVirtualDocument(const std::string& name, const std::string& text);
    bool saveCurrentFile();
    bool saveCurrentFileAs(const std::filesystem::path& path);
    void toggleMode();

    std::string activeBufferSummary();
    std::filesystem::path activeFilePath();
    std::string activeBufferText();
    void setActiveBufferText(const std::string& text);
    bool isVimMode() const { return m_vimMode; }
    std::string activeBufferName();

    uint64_t documentGeneration() const { return m_documentGeneration.load(); }
    std::optional<size_t> activeCursorByteOffset();
    /// Every cursor byte offset in the active buffer (main + extra cursors), sorted and
    /// deduped. Used to mirror Zep's multi-cursor state into Continuity's engine carets.
    std::vector<size_t> activeCursorByteOffsets();

    // ---- presentation / zoom ----
    float fontSize() const { return m_fontSize; }
    void adjustFontSize(int steps);
    void resetFontSize();
    /// Lower the editor surface alpha so an app-canvas backdrop shows through the text
    /// region (1.0 = fully opaque classic editor). Panels, menus and tabs stay opaque.
    void setEditorBackdropAlpha(float alpha);

    // ---- cursor / navigation ----
    std::pair<int, int> activeCursorLineColumn();
    bool gotoLine(int line, int column = 1);

    // ---- search / replace ----
    /// Highlights ranges in the active buffer. `currentIndex` selects the active match
    /// (highlighted stronger), or -1 when none is current.
    void setSearchHighlights(const std::vector<std::pair<size_t, size_t>>& ranges, int currentIndex);
    void clearSearchHighlights();
    /// Replaces multiple non-overlapping ranges in one undo group. Ranges must be sorted
    /// ascending; replacements correspond to each range.
    bool replaceRanges(const std::vector<std::pair<size_t, size_t>>& ranges,
                       const std::vector<std::string>& replacements);

    // ---- line / editing commands ----
    void duplicateLine();
    void deleteLine();
    void moveLineUp();
    void moveLineDown();
    void toggleComment();
    void trimTrailingWhitespace();

    // ---- multi-cursor ----
    void addCursorBelow();
    void addCursorAbove();
    void addNextOccurrence();
    void clearExtraCursors();
    bool hasExtraCursors() const { return !m_extraCursors.empty(); }
    size_t extraCursorCount() const { return m_extraCursors.size(); }

    // ---- language support / snippets ----
    /// Registers pattern -> grammar syntax providers and refreshes the active buffer.
    void applySyntaxMappings(const std::vector<std::pair<std::string, std::string>>& mappings);
    /// Re-evaluates the active buffer's syntax provider (after extension changes).
    void refreshActiveSyntax();
    /// Returns the identifier immediately preceding the cursor (snippet prefix).
    std::string wordBeforeCursor();
    /// Replaces a range with expanded snippet/completion text and places the cursor
    /// or selection at the requested byte offsets within the inserted text.
    void insertSnippetText(size_t replaceStart, size_t replaceLength, const std::string& text,
                           size_t cursorStart, size_t cursorEnd, bool select);

    /// Registers a global shortcut dispatcher invoked for key-down events before Zep
    /// sees them. Return true when the shortcut was consumed.
    void setShortcutHandler(std::function<bool(uint32_t key, uint32_t modifiers)> handler);
    /// Invoked after a tab click switches or closes the active file.
    void setActiveBufferChangedHandler(std::function<void()> handler);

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

    void configureTheme();
    void clearSearchMarkersLocked();
    void applyExtraCursorMarkersLocked();
    void refreshLocked();
    void replaceRangeLocked(size_t start, size_t length, const std::string& replacement,
                            bool beginGroup = false);
    void replaceRangesLocked(const std::vector<std::pair<size_t, size_t>>& ranges,
                             const std::vector<std::string>& replacements);
    void lineOperationLocked(int kind);
    void insertTextAtAllCursorsLocked(const std::string& text);
    void deleteAtAllCursorsLocked(bool backward);
    void moveAllCursorsLocked(int dx, int dy);
    std::vector<size_t> allCursorOffsetsLocked(size_t mainOffset);
    void setCursorsLocked(size_t mainOffset, std::vector<size_t> extra);

    struct TabHit {
        int index = -1;
        float x = 0.0f;
        float width = 0.0f;
        float closeX = 0.0f;
    };

    void clearBufferMarkersLocked(Zep::ZepBuffer* buffer);
    bool activateTabLocked(int index);
    bool closeTabLocked(int index);
    void notifyActiveBufferChanged();
    std::vector<TabHit> tabHitsLocked(float width) const;
    void drawTabBar(RPainter* painter, float width);
    bool handleTabBarMouseLocked(const REvent* event, bool& switched);

    static constexpr float kTabBarHeight = 34.0f;

    Rid m_window = R_INVALID_ID;
    Rid m_widget = R_INVALID_ID;
    bool m_focused = true;
    bool m_vimMode = false;
    int m_tabWidth = 4;
    float m_fontSize = 16.0f;
    float m_defaultFontSize = 16.0f;
    float m_editorBackdropAlpha = 1.0f;
    std::function<bool(uint32_t key, uint32_t modifiers)> m_shortcutHandler;
    std::function<void()> m_activeBufferChangedHandler;
    std::vector<Zep::ZepBuffer*> m_openBuffers;
    int m_activeTab = -1;
    std::mutex m_mutex;
    std::atomic<uint64_t> m_documentGeneration{0};
    std::vector<size_t> m_extraCursors;
    std::vector<std::shared_ptr<Zep::RangeMarker>> m_searchMarkers;
    std::vector<std::shared_ptr<Zep::RangeMarker>> m_cursorMarkers;
    // Owned by ZepEditor (ZepEditor::~ZepEditor() deletes m_pDisplay).
    ZepDisplayRaven* m_display = nullptr;
    std::unique_ptr<Zep::ZepEditor> m_editor;
};

} // namespace hela
