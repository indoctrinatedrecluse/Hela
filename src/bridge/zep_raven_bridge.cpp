#include "bridge/zep_raven_bridge.hpp"
#include "core/logger.hpp"
#include "editor/search_engine.hpp"
#include "syntax/hela_syntax.hpp"
#include "syntax/syntax_profiles.hpp"
#include "ui/theme.hpp"

#include <zep/buffer.h>
#include <zep/commands.h>
#include <zep/display.h>
#include <zep/mode.h>
#include <zep/mode_standard.h>
#include <zep/mode_vim.h>
#include <zep/range_markers.h>
#include <zep/tab_window.h>
#include <zep/theme.h>
#include <zep/window.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <string>

namespace hela {

namespace {

uint32_t mapModifiers(Ruint rMods) {
    uint32_t mods = Zep::ModifierKey::None;
    if (rMods & R_MOD_CTRL) {
        mods |= Zep::ModifierKey::Ctrl;
    }
    if (rMods & R_MOD_SHIFT) {
        mods |= Zep::ModifierKey::Shift;
    }
    if (rMods & R_MOD_ALT) {
        mods |= Zep::ModifierKey::Alt;
    }
    return mods;
}

Zep::ZepMouseButton mapMouseButton(RMouseButton btn) {
    switch (btn) {
    case R_MOUSE_LEFT:
        return Zep::ZepMouseButton::Left;
    case R_MOUSE_MIDDLE:
        return Zep::ZepMouseButton::Middle;
    case R_MOUSE_RIGHT:
        return Zep::ZepMouseButton::Right;
    default:
        return Zep::ZepMouseButton::Unknown;
    }
}

uint32_t mapSpecialKey(RKey key) {
    switch (key) {
    case R_KEY_ENTER:
    case R_KEY_KP_ENTER:
        return Zep::ExtKeys::RETURN;
    case R_KEY_ESCAPE:
        return Zep::ExtKeys::ESCAPE;
    case R_KEY_BACKSPACE:
        return Zep::ExtKeys::BACKSPACE;
    case R_KEY_LEFT:
        return Zep::ExtKeys::LEFT;
    case R_KEY_RIGHT:
        return Zep::ExtKeys::RIGHT;
    case R_KEY_UP:
        return Zep::ExtKeys::UP;
    case R_KEY_DOWN:
        return Zep::ExtKeys::DOWN;
    case R_KEY_TAB:
        return Zep::ExtKeys::TAB;
    case R_KEY_DELETE:
        return Zep::ExtKeys::DEL;
    case R_KEY_HOME:
        return Zep::ExtKeys::HOME;
    case R_KEY_END:
        return Zep::ExtKeys::END;
    case R_KEY_PAGE_DOWN:
        return Zep::ExtKeys::PAGEDOWN;
    case R_KEY_PAGE_UP:
        return Zep::ExtKeys::PAGEUP;
    case R_KEY_F1:
        return Zep::ExtKeys::F1;
    case R_KEY_F2:
        return Zep::ExtKeys::F2;
    case R_KEY_F3:
        return Zep::ExtKeys::F3;
    case R_KEY_F4:
        return Zep::ExtKeys::F4;
    case R_KEY_F5:
        return Zep::ExtKeys::F5;
    case R_KEY_F6:
        return Zep::ExtKeys::F6;
    case R_KEY_F7:
        return Zep::ExtKeys::F7;
    case R_KEY_F8:
        return Zep::ExtKeys::F8;
    case R_KEY_F9:
        return Zep::ExtKeys::F9;
    case R_KEY_F10:
        return Zep::ExtKeys::F10;
    case R_KEY_F11:
        return Zep::ExtKeys::F11;
    case R_KEY_F12:
        return Zep::ExtKeys::F12;
    default:
        return Zep::ExtKeys::NONE;
    }
}

} // namespace

class ZepFontRaven final : public Zep::ZepFont {
public:
    ZepFontRaven(Zep::ZepDisplay& display, Rid ravenFont, int pixelHeight)
        : Zep::ZepFont(display)
        , m_ravenFont(ravenFont) {
        SetPixelHeight(pixelHeight);
    }

    void SetPixelHeight(int height) override {
        const int clamped = std::max(height, 6);
        if (m_pixelHeight != clamped) {
            m_pixelHeight = clamped;
            InvalidateCharCache();
        }
    }

    Zep::NVec2f GetTextSize(const uint8_t* pBegin, const uint8_t* pEnd = nullptr) const override {
        if (!pBegin) {
            return Zep::NVec2f(0.0f, float(m_pixelHeight));
        }

        std::string text = pEnd ? std::string(reinterpret_cast<const char*>(pBegin),
                                              reinterpret_cast<const char*>(pEnd))
                                : std::string(reinterpret_cast<const char*>(pBegin));
        if (text.empty()) {
            return Zep::NVec2f(0.0f, float(m_pixelHeight));
        }

        float w = 0.0f;
        float h = 0.0f;
        Rfont_measure_text(m_ravenFont, float(m_pixelHeight), text.c_str(), &w, &h);
        if (h <= 0.0f) {
            h = float(m_pixelHeight);
        }
        return Zep::NVec2f(w, h);
    }

private:
    Rid m_ravenFont = R_INVALID_ID;
};

class ZepDisplayRaven final : public Zep::ZepDisplay {
public:
    explicit ZepDisplayRaven(float defaultFontSize)
        : m_font(Rfont_get_monospace()) {
        m_defaultTextSize = std::max(defaultFontSize, 8.0f);
    }

    void setDefaultTextSize(float size) {
        const float clamped = std::max(size, 8.0f);
        if (std::fabs(clamped - m_defaultTextSize) < 0.01f) {
            return;
        }
        m_defaultTextSize = clamped;
        for (auto& font : m_fonts) {
            font.reset();
        }
    }

    void beginFrame(RPainter* painter) {
        m_painter = painter;
        m_clipDepth = 0;
    }

    void endFrame() {
        while (m_painter && m_clipDepth > 0) {
            Rdraw_pop_clip_rect(m_painter);
            --m_clipDepth;
        }
        m_painter = nullptr;
    }

    void DrawLine(const Zep::NVec2f& start, const Zep::NVec2f& end,
                  const Zep::NVec4f& color, float width) const override {
        if (!m_painter) {
            return;
        }
        Rdraw_line(m_painter, start.x, start.y, end.x, end.y, width,
                   color.x, color.y, color.z, color.w);
    }

    void DrawChars(Zep::ZepFont& font, const Zep::NVec2f& pos, const Zep::NVec4f& col,
                   const uint8_t* text_begin, const uint8_t* text_end) const override {
        if (!m_painter || !text_begin) {
            return;
        }

        std::string text = text_end ? std::string(reinterpret_cast<const char*>(text_begin),
                                                  reinterpret_cast<const char*>(text_end))
                                    : std::string(reinterpret_cast<const char*>(text_begin));
        if (text.empty()) {
            return;
        }

        Rdraw_text(m_painter, m_font, float(font.GetPixelHeight()), pos.x, pos.y,
                   text.c_str(), col.x, col.y, col.z, col.w);
    }

    void DrawRectFilled(const Zep::NRectf& rc, const Zep::NVec4f& col) const override {
        if (!m_painter) {
            return;
        }
        Rdraw_rect(m_painter, rc.topLeftPx.x, rc.topLeftPx.y, rc.Width(), rc.Height(),
                   0.0f, col.x, col.y, col.z, col.w);
    }

    void SetClipRect(const Zep::NRectf& rc) override {
        if (!m_painter) {
            return;
        }
        if (m_clipDepth > 0) {
            Rdraw_pop_clip_rect(m_painter);
            --m_clipDepth;
        }
        if (rc.Width() > 0.0f && rc.Height() > 0.0f) {
            Rdraw_push_clip_rect(m_painter, rc.topLeftPx.x, rc.topLeftPx.y,
                                 rc.Width(), rc.Height());
            ++m_clipDepth;
        }
    }

    Zep::ZepFont& GetFont(Zep::ZepTextType type) override {
        const auto idx = static_cast<size_t>(type);
        if (!m_fonts[idx]) {
            m_fonts[idx] = std::make_shared<ZepFontRaven>(
                *this, m_font, static_cast<int>(GetDefaultTextSize()));
        }
        return *m_fonts[idx];
    }

private:
    Rid m_font = R_INVALID_ID;
    RPainter* m_painter = nullptr;
    int m_clipDepth = 0;
};

ZepRavenBridge::ZepRavenBridge(Rid window, const HelaConfig& config)
    : m_window(window)
    , m_vimMode(config.vimMode)
    , m_tabWidth(std::max(1, config.tabWidth))
    , m_fontSize(std::max(8.0f, config.fontSize))
    , m_defaultFontSize(std::max(8.0f, config.fontSize))
    , m_display(new ZepDisplayRaven(config.fontSize))
    , m_editor(std::make_unique<Zep::ZepEditor>(
          m_display, std::filesystem::current_path(),
          Zep::ZepEditorFlags::DisableThreads)) {
    m_editor->RegisterCallback(this);
    m_editor->SetGlobalMode(m_vimMode ? Zep::ZepMode_Vim::StaticName()
                                      : Zep::ZepMode_Standard::StaticName());
    // Hela's design keeps scrolling wheel/key driven without visible scrollbars.
    m_editor->GetConfig().showScrollBar = 0;
    m_editor->GetConfig().cursorLineSolid = false;
    configureTheme();

    Zep::ZepBuffer* welcome = m_editor->InitWithText(
        "Helheim.md",
        "# HELA — Ruler of Helheim\n\n"
        "Welcome to Hela, forged from Zep (C++20), Raven (C11 / Vulkan) and Continuity.\n\n"
        "- `Ctrl+Shift+P` — Gjallarhorn Command Palette\n"
        "- `Ctrl+O` open a file, `Ctrl+S` save, `Ctrl+B` toggle Yggdrasil Explorer\n"
        "- `Ctrl+F` Find & Replace (regex, whole word, wrap), `Ctrl+G` Go to Line\n"
        "- `Ctrl+Alt+Up/Down` add cursors, `Ctrl+/` toggle comment, `Ctrl+=/-/0` zoom\n"
        "- `Ctrl+`` toggles the Helheim ConPTY Terminal\n"
        "- `Help -> Pantheon...` opens the Nine Realms repository\n"
        "- Standard editing by default; Editor -> Toggle Vim / Standard Mode (or `[editor] vim_mode`) enables Vim\n");
    if (welcome) {
        m_openBuffers.push_back(welcome);
        m_activeTab = 0;
    }

    m_widget = Rwidget_create(R_WIDGET_CUSTOM);
    Rwidget_set_focusable(m_widget, R_TRUE);
    Rcustom_set_paint_callback(m_widget, &ZepRavenBridge::onPaint, this);
    Rcustom_set_measure_callback(m_widget, &ZepRavenBridge::onMeasure, this);
    Rwidget_set_event_callback(m_widget, &ZepRavenBridge::onEvent, this);
}

ZepRavenBridge::~ZepRavenBridge() {
    if (m_editor) {
        m_editor->UnRegisterCallback(this);
    }
}

bool ZepRavenBridge::openFile(const std::filesystem::path& path) {
    if (path.empty() || std::filesystem::is_directory(path)) {
        return false;
    }
    bool opened = false;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_editor) {
            return false;
        }
        Zep::ZepBuffer* buf = m_editor->GetFileBuffer(path);
        if (!buf) {
            return false;
        }
        int index = -1;
        for (int i = 0; i < static_cast<int>(m_openBuffers.size()); ++i) {
            if (m_openBuffers[static_cast<size_t>(i)] == buf) {
                index = i;
                break;
            }
        }
        if (index < 0) {
            m_openBuffers.push_back(buf);
            index = static_cast<int>(m_openBuffers.size()) - 1;
        }
        opened = activateTabLocked(index);
    }
    if (opened) {
        m_documentGeneration.fetch_add(1);
        Rwidget_focus(m_widget);
        Rwidget_invalidate(m_widget);
    }
    return opened;
}

bool ZepRavenBridge::openVirtualDocument(const std::string& name, const std::string& text) {
    if (name.empty()) {
        return false;
    }
    bool opened = false;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_editor) {
            return false;
        }
        Zep::ZepBuffer* buffer = nullptr;
        for (auto* candidate : m_openBuffers) {
            if (candidate && candidate->GetName() == name) {
                buffer = candidate;
                break;
            }
        }
        if (!buffer) {
            buffer = m_editor->GetEmptyBuffer(name);
            if (!buffer) {
                return false;
            }
            m_openBuffers.push_back(buffer);
        }
        buffer->SetText(text);
        const auto found = std::find(m_openBuffers.begin(), m_openBuffers.end(), buffer);
        opened = found != m_openBuffers.end() &&
                 activateTabLocked(static_cast<int>(std::distance(m_openBuffers.begin(), found)));
    }
    if (opened) {
        m_documentGeneration.fetch_add(1);
        Rwidget_focus(m_widget);
        Rwidget_invalidate(m_widget);
        notifyActiveBufferChanged();
    }
    return opened;
}

void ZepRavenBridge::clearBufferMarkersLocked(Zep::ZepBuffer* buffer) {
    if (buffer) {
        for (auto& marker : m_searchMarkers) {
            if (marker) {
                buffer->ClearRangeMarker(marker);
            }
        }
        for (auto& marker : m_cursorMarkers) {
            if (marker) {
                buffer->ClearRangeMarker(marker);
            }
        }
    }
    m_searchMarkers.clear();
    m_cursorMarkers.clear();
    m_extraCursors.clear();
}

bool ZepRavenBridge::activateTabLocked(int index) {
    if (!m_editor || index < 0 || index >= static_cast<int>(m_openBuffers.size())) {
        return false;
    }
    Zep::ZepBuffer* target = m_openBuffers[static_cast<size_t>(index)];
    if (!target) {
        return false;
    }
    Zep::ZepBuffer* old = (m_activeTab >= 0 && m_activeTab < static_cast<int>(m_openBuffers.size()))
                              ? m_openBuffers[static_cast<size_t>(m_activeTab)]
                              : nullptr;
    if (old != target) {
        clearBufferMarkersLocked(old);
    }
    Zep::ZepWindow* win = m_editor->GetActiveWindow();
    if (!win) {
        win = m_editor->EnsureWindow(*target);
    } else if (&win->GetBuffer() != target) {
        win->SetBuffer(target);
        m_editor->SetCurrentWindow(win);
    }
    m_activeTab = index;
    m_editor->SetBufferSyntax(*target);
    m_editor->RequestRefresh();
    return true;
}

bool ZepRavenBridge::closeTabLocked(int index) {
    if (!m_editor || index < 0 || index >= static_cast<int>(m_openBuffers.size())) {
        return false;
    }
    const int count = static_cast<int>(m_openBuffers.size());
    Zep::ZepBuffer* closing = m_openBuffers[static_cast<size_t>(index)];
    const bool wasActive = index == m_activeTab;
    Zep::ZepBuffer* next = nullptr;

    if (wasActive) {
        clearBufferMarkersLocked(closing);
        if (count > 1) {
            const int nextIndex = (index + 1 < count) ? index + 1 : index - 1;
            next = m_openBuffers[static_cast<size_t>(nextIndex)];
        } else {
            next = m_editor->GetEmptyBuffer("Untitled");
            if (!next) {
                return false;
            }
        }
    }

    m_openBuffers.erase(m_openBuffers.begin() + index);
    if (!wasActive && index < m_activeTab) {
        --m_activeTab;
    }
    if (wasActive) {
        if (m_openBuffers.empty()) {
            m_openBuffers.push_back(next);
            m_activeTab = 0;
        } else {
            m_activeTab = index < static_cast<int>(m_openBuffers.size())
                              ? index
                              : static_cast<int>(m_openBuffers.size()) - 1;
        }
        Zep::ZepWindow* win = m_editor->GetActiveWindow();
        if (!win) {
            win = m_editor->EnsureWindow(*next);
        } else if (&win->GetBuffer() != next) {
            win->SetBuffer(next);
            m_editor->SetCurrentWindow(win);
        }
        m_editor->SetBufferSyntax(*next);
        m_editor->RequestRefresh();
    }
    if (closing != next) {
        m_editor->RemoveBuffer(closing);
    }
    return true;
}

void ZepRavenBridge::notifyActiveBufferChanged() {
    if (m_activeBufferChangedHandler) {
        m_activeBufferChangedHandler();
    }
}

std::vector<ZepRavenBridge::TabHit> ZepRavenBridge::tabHitsLocked(float width) const {
    std::vector<TabHit> hits;
    const int count = static_cast<int>(m_openBuffers.size());
    if (count <= 0 || width <= 0.0f) {
        return hits;
    }

    const Rid font = Rfont_get_monospace();
    constexpr float kFontSize = 13.0f;
    constexpr float kPadding = 12.0f;
    constexpr float kCloseBox = 20.0f;
    constexpr float kGap = 4.0f;
    float naturalTotal = 0.0f;
    std::vector<float> widths(static_cast<size_t>(count), 0.0f);
    for (int i = 0; i < count; ++i) {
        auto* buf = m_openBuffers[static_cast<size_t>(i)];
        std::string title = buf ? buf->GetName() : std::string("Untitled");
        if (buf && buf->HasFileFlags(Zep::FileFlags::Dirty)) {
            title += " *";
        }
        float textWidth = 0.0f;
        float textHeight = 0.0f;
        Rfont_measure_text(font, kFontSize, title.c_str(), &textWidth, &textHeight);
        widths[static_cast<size_t>(i)] =
            std::clamp(textWidth + kPadding * 2.0f + kCloseBox, 96.0f, 220.0f);
        naturalTotal += widths[static_cast<size_t>(i)] + kGap;
    }

    const float available = std::max(width, 1.0f);
    const float scale = (naturalTotal > available && naturalTotal > 0.0f)
                            ? std::max(0.45f, (available - kGap) / (naturalTotal - kGap))
                            : 1.0f;
    float x = 0.0f;
    for (int i = 0; i < count && x < width; ++i) {
        TabHit hit;
        hit.index = i;
        hit.x = x;
        hit.width = std::max(52.0f, widths[static_cast<size_t>(i)] * scale);
        if (x + hit.width > width) {
            hit.width = std::max(0.0f, width - x);
        }
        hit.closeX = hit.x + hit.width - kCloseBox - 4.0f;
        hits.push_back(hit);
        x += hit.width + kGap;
    }
    return hits;
}

void ZepRavenBridge::drawTabBar(RPainter* painter, float width) {
    if (!painter || width <= 0.0f) {
        return;
    }
    using namespace ui;
    const auto hits = tabHitsLocked(width);

    Rdraw_rect(painter, 0.0f, 0.0f, width, kTabBarHeight, 0.0f,
               palette::kObsidian.r, palette::kObsidian.g, palette::kObsidian.b, 1.0f);
    Rdraw_line(painter, 0.0f, kTabBarHeight - 1.0f, width, kTabBarHeight - 1.0f, 1.0f,
               palette::kBorder.r, palette::kBorder.g, palette::kBorder.b, 0.9f);

    const Rid font = Rfont_get_monospace();
    constexpr float kFontSize = 13.0f;
    constexpr float kCloseBox = 20.0f;
    float textWidth = 0.0f;
    float textHeight = kFontSize;
    Rfont_measure_text(font, kFontSize, "Ag", &textWidth, &textHeight);
    const float textY = (kTabBarHeight - textHeight) * 0.5f;

    for (const auto& hit : hits) {
        if (hit.index < 0 || hit.index >= static_cast<int>(m_openBuffers.size())) {
            continue;
        }
        auto* buf = m_openBuffers[static_cast<size_t>(hit.index)];
        std::string title = buf ? buf->GetName() : std::string("Untitled");
        if (buf && buf->HasFileFlags(Zep::FileFlags::Dirty)) {
            title += " *";
        }
        const bool active = hit.index == m_activeTab;
        const Rgb& bg = active ? palette::kPanelRaised : palette::kPanel;
        Rdraw_rect(painter, hit.x, 0.0f, hit.width, kTabBarHeight - 1.0f, 0.0f,
                   bg.r, bg.g, bg.b, 1.0f);
        if (active) {
            Rdraw_rect(painter, hit.x, 0.0f, hit.width, 2.0f, 0.0f,
                       palette::kGold.r, palette::kGold.g, palette::kGold.b, 1.0f);
        }
        const Rgb& fg = active ? palette::kText : palette::kTextMuted;
        const float clipX = hit.x + 8.0f;
        const float clipW = std::max(0.0f, hit.width - 8.0f - kCloseBox - 6.0f);
        Rdraw_push_clip_rect(painter, clipX, 0.0f, clipW, kTabBarHeight);
        Rdraw_text(painter, font, kFontSize, clipX, textY, title.c_str(),
                   fg.r, fg.g, fg.b, 1.0f);
        Rdraw_pop_clip_rect(painter);

        Rdraw_push_clip_rect(painter, hit.x, 0.0f, hit.width, kTabBarHeight);
        const float cx = hit.closeX + kCloseBox * 0.5f;
        const float cy = kTabBarHeight * 0.5f;
        const float r = 4.5f;
        const Rgb& closeColor = active ? palette::kText : palette::kTextDim;
        Rdraw_line(painter, cx - r, cy - r, cx + r, cy + r, 1.4f,
                   closeColor.r, closeColor.g, closeColor.b, 1.0f);
        Rdraw_line(painter, cx + r, cy - r, cx - r, cy + r, 1.4f,
                   closeColor.r, closeColor.g, closeColor.b, 1.0f);
        Rdraw_pop_clip_rect(painter);
    }
}

bool ZepRavenBridge::handleTabBarMouseLocked(const REvent* event, bool& switched) {
    switched = false;
    if (!event || !m_editor || event->local_y < 0.0f || event->local_y >= kTabBarHeight) {
        return false;
    }
    if (event->type != R_EVENT_MOUSE_DOWN && event->type != R_EVENT_MOUSE_UP &&
        event->type != R_EVENT_MOUSE_MOVE && event->type != R_EVENT_MOUSE_WHEEL) {
        return false;
    }
    if (event->type != R_EVENT_MOUSE_DOWN) {
        return true;
    }
    float wx = 0.0f;
    float wy = 0.0f;
    float ww = 0.0f;
    float wh = 0.0f;
    Rwidget_get_rect(m_widget, &wx, &wy, &ww, &wh);
    const auto hits = tabHitsLocked(ww);
    for (const auto& hit : hits) {
        if (event->local_x < hit.x || event->local_x >= hit.x + hit.width) {
            continue;
        }
        const bool onClose = event->local_x >= hit.closeX;
        if ((event->button == R_MOUSE_LEFT && onClose) || event->button == R_MOUSE_MIDDLE) {
            if (closeTabLocked(hit.index)) {
                switched = true;
                m_documentGeneration.fetch_add(1);
            }
            return true;
        }
        if (event->button == R_MOUSE_LEFT) {
            if (hit.index != m_activeTab && activateTabLocked(hit.index)) {
                switched = true;
                m_documentGeneration.fetch_add(1);
            }
            return true;
        }
        return true;
    }
    return true;
}

bool ZepRavenBridge::saveCurrentFile() {
    bool saved = false;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_editor) {
            if (auto* buf = m_editor->GetActiveBuffer()) {
                if (!buf->GetFilePath().empty()) {
                    m_editor->SaveBuffer(*buf);
                    saved = true;
                }
            }
        }
    }
    if (saved) {
        Rwidget_invalidate(m_widget);
    }
    return saved;
}

bool ZepRavenBridge::saveCurrentFileAs(const std::filesystem::path& path) {
    if (path.empty()) {
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_editor) {
            return false;
        }
        if (auto* buf = m_editor->GetActiveBuffer()) {
            m_editor->SaveBufferAs(*buf, path);
            m_editor->RequestRefresh();
        }
    }
    Rwidget_invalidate(m_widget);
    return true;
}

void ZepRavenBridge::toggleMode() {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_vimMode = !m_vimMode;
        if (m_editor) {
            m_editor->SetGlobalMode(m_vimMode ? Zep::ZepMode_Vim::StaticName()
                                              : Zep::ZepMode_Standard::StaticName());
            m_editor->RequestRefresh();
        }
    }
    Rwidget_invalidate(m_widget);
}

std::string ZepRavenBridge::activeBufferSummary() {
    std::lock_guard<std::mutex> lock(m_mutex);
    std::string name = "[No Buffer]";
    if (m_editor) {
        if (auto* buf = m_editor->GetActiveBuffer()) {
            name = buf->GetName();
            if (buf->HasFileFlags(Zep::FileFlags::Dirty)) {
                name += " *";
            }
        }
    }
    return name + (m_vimMode ? "  |  VIM" : "  |  STANDARD");
}

std::filesystem::path ZepRavenBridge::activeFilePath() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_editor) {
        if (auto* buf = m_editor->GetActiveBuffer()) {
            return buf->GetFilePath();
        }
    }
    return {};
}

std::string ZepRavenBridge::activeBufferText() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_editor) {
        if (auto* buf = m_editor->GetActiveBuffer()) {
            std::string text = buf->GetWorkingBuffer().string();
            // Zep keeps a C-string terminator in the working buffer and strips it when
            // saving (FileFlags::TerminatedWithZero). The logical document text excludes
            // it, so mirror it out without the trailing NUL.
            if (!text.empty() && text.back() == '\0' &&
                buf->HasFileFlags(Zep::FileFlags::TerminatedWithZero)) {
                text.pop_back();
            }
            return text;
        }
    }
    return {};
}

std::string ZepRavenBridge::activeBufferName() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_editor) {
        if (auto* buf = m_editor->GetActiveBuffer()) {
            return buf->GetName();
        }
    }
    return {};
}

std::optional<size_t> ZepRavenBridge::activeCursorByteOffset() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_editor) {
        if (auto* win = m_editor->GetActiveWindow()) {
            const long index = win->GetBufferCursor().Index();
            if (index >= 0) {
                return static_cast<size_t>(index);
            }
        }
    }
    return std::nullopt;
}

std::vector<size_t> ZepRavenBridge::activeCursorByteOffsets() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_editor) {
        return {};
    }
    auto* win = m_editor->GetActiveWindow();
    if (!win) {
        return {};
    }
    const long index = win->GetBufferCursor().Index();
    const size_t mainOffset = index >= 0 ? static_cast<size_t>(index) : 0;
    return allCursorOffsetsLocked(mainOffset);
}

void ZepRavenBridge::setActiveBufferText(const std::string& text) {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_editor) {
            if (auto* buf = m_editor->GetActiveBuffer()) {
                clearSearchMarkersLocked();
                m_extraCursors.clear();
                applyExtraCursorMarkersLocked();
                buf->SetText(text);
                m_editor->RequestRefresh();
            }
        }
    }
    m_documentGeneration.fetch_add(1);
    if (m_widget != R_INVALID_ID) {
        Rwidget_invalidate(m_widget);
    }
}

void ZepRavenBridge::setEditorBackdropAlpha(float alpha) {
    if (alpha < 0.0f) {
        alpha = 0.0f;
    }
    if (alpha > 1.0f) {
        alpha = 1.0f;
    }
    if (m_editorBackdropAlpha == alpha) {
        return;
    }
    m_editorBackdropAlpha = alpha;
    configureTheme();
    if (m_widget != R_INVALID_ID) {
        Rwidget_invalidate(m_widget);
    }
}

void ZepRavenBridge::configureTheme() {
    if (!m_editor) {
        return;
    }
    using Zep::NVec4f;
    using Zep::ThemeColor;
    Zep::ZepTheme& theme = m_editor->GetTheme();
    theme.SetColor(ThemeColor::Background, NVec4f(0.027f, 0.043f, 0.071f, m_editorBackdropAlpha));
    theme.SetColor(ThemeColor::LineNumberBackground, NVec4f(0.031f, 0.055f, 0.086f, m_editorBackdropAlpha));
    theme.SetColor(ThemeColor::Text, NVec4f(0.906f, 0.937f, 0.980f, 1.0f));
    theme.SetColor(ThemeColor::Normal, NVec4f(0.906f, 0.937f, 0.980f, 1.0f));
    theme.SetColor(ThemeColor::TextDim, NVec4f(0.431f, 0.506f, 0.608f, 1.0f));
    theme.SetColor(ThemeColor::LineNumber, NVec4f(0.33f, 0.43f, 0.56f, 0.9f));
    theme.SetColor(ThemeColor::LineNumberActive, NVec4f(0.95f, 0.76f, 0.31f, 1.0f));
    theme.SetColor(ThemeColor::CursorNormal, NVec4f(0.95f, 0.76f, 0.31f, 1.0f));
    theme.SetColor(ThemeColor::CursorInsert, NVec4f(0.95f, 0.76f, 0.31f, 0.95f));
    theme.SetColor(ThemeColor::CursorLineBackground, NVec4f(0.060f, 0.098f, 0.150f, 0.85f));
    theme.SetColor(ThemeColor::VisualSelectBackground, NVec4f(0.145f, 0.255f, 0.375f, 0.95f));
    theme.SetColor(ThemeColor::Keyword, NVec4f(0.50f, 0.78f, 0.97f, 1.0f));
    theme.SetColor(ThemeColor::Identifier, NVec4f(0.83f, 0.91f, 1.0f, 1.0f));
    theme.SetColor(ThemeColor::Number, NVec4f(0.95f, 0.71f, 0.42f, 1.0f));
    theme.SetColor(ThemeColor::String, NVec4f(0.61f, 0.84f, 0.66f, 1.0f));
    theme.SetColor(ThemeColor::Comment, NVec4f(0.43f, 0.51f, 0.61f, 1.0f));
    theme.SetColor(ThemeColor::Whitespace, NVec4f(0.22f, 0.30f, 0.40f, 0.7f));
    theme.SetColor(ThemeColor::Parenthesis, NVec4f(0.95f, 0.76f, 0.31f, 1.0f));
    theme.SetColor(ThemeColor::Error, NVec4f(0.95f, 0.43f, 0.43f, 1.0f));
    theme.SetColor(ThemeColor::Warning, NVec4f(0.95f, 0.76f, 0.31f, 1.0f));
    theme.SetColor(ThemeColor::Info, NVec4f(0.95f, 0.76f, 0.31f, 1.0f));
    theme.SetColor(ThemeColor::FlashColor, NVec4f(0.96f, 0.78f, 0.40f, 1.0f));
    theme.SetColor(ThemeColor::Mode, NVec4f(0.95f, 0.76f, 0.31f, 1.0f));
    theme.SetColor(ThemeColor::AirlineBackground, NVec4f(0.039f, 0.071f, 0.114f, 1.0f));
    theme.SetColor(ThemeColor::TabActive, NVec4f(0.082f, 0.149f, 0.239f, 1.0f));
    theme.SetColor(ThemeColor::TabInactive, NVec4f(0.039f, 0.071f, 0.114f, 1.0f));
    theme.SetColor(ThemeColor::TabBorder, NVec4f(0.137f, 0.196f, 0.29f, 1.0f));
    theme.SetColor(ThemeColor::WidgetBackground, NVec4f(0.08f, 0.13f, 0.20f, 1.0f));
    theme.SetColor(ThemeColor::WidgetBorder, NVec4f(0.25f, 0.36f, 0.50f, 1.0f));
    theme.SetColor(ThemeColor::HiddenText, NVec4f(0.95f, 0.43f, 0.43f, 1.0f));
}

void ZepRavenBridge::refreshLocked() {
    if (m_editor) {
        m_editor->RequestRefresh();
    }
    if (m_widget != R_INVALID_ID) {
        Rwidget_invalidate(m_widget);
    }
}

void ZepRavenBridge::adjustFontSize(int steps) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_fontSize = std::clamp(m_fontSize + static_cast<float>(steps) * 1.0f, 8.0f, 42.0f);
    if (m_display) {
        m_display->setDefaultTextSize(m_fontSize);
    }
    refreshLocked();
}

void ZepRavenBridge::resetFontSize() {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_fontSize = m_defaultFontSize;
    if (m_display) {
        m_display->setDefaultTextSize(m_fontSize);
    }
    refreshLocked();
}

std::pair<int, int> ZepRavenBridge::activeCursorLineColumn() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_editor) {
        return {1, 1};
    }
    auto* buf = m_editor->GetActiveBuffer();
    auto* win = m_editor->GetActiveWindow();
    if (!buf || !win) {
        return {1, 1};
    }
    std::string text = buf->GetWorkingBuffer().string();
    if (!text.empty() && text.back() == '\0' && buf->HasFileFlags(Zep::FileFlags::TerminatedWithZero)) {
        text.pop_back();
    }
    const long index = win->GetBufferCursor().Index();
    if (index < 0) {
        return {1, 1};
    }
    int line = 1;
    int column = 1;
    editor::lineColumnForOffset(text, static_cast<size_t>(index), &line, &column);
    return {line, column};
}

bool ZepRavenBridge::gotoLine(int line, int column) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_editor) {
        return false;
    }
    auto* buf = m_editor->GetActiveBuffer();
    auto* win = m_editor->GetActiveWindow();
    if (!buf || !win) {
        return false;
    }
    std::string text = buf->GetWorkingBuffer().string();
    if (!text.empty() && text.back() == '\0' && buf->HasFileFlags(Zep::FileFlags::TerminatedWithZero)) {
        text.pop_back();
    }
    const size_t offset = editor::offsetForLineColumn(text, line, column);
    win->SetBufferCursor(Zep::GlyphIterator(buf, static_cast<long>(offset)));
    refreshLocked();
    return true;
}

void ZepRavenBridge::applySyntaxMappings(
    const std::vector<std::pair<std::string, std::string>>& mappings) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_editor) {
        return;
    }
    for (const auto& [pattern, grammar] : mappings) {
        if (pattern.empty() || grammar.empty() || !syntax::profileById(grammar)) {
            continue;
        }
        const std::string providerId = "hela:" + grammar;
        Zep::SyntaxProvider provider;
        provider.syntaxID = providerId;
        provider.factory = [grammar](Zep::ZepBuffer* buffer) {
            return syntax::createHelaSyntax(buffer, grammar);
        };
        m_editor->RegisterSyntaxFactory({pattern}, provider);
    }
    if (auto* buf = m_editor->GetActiveBuffer()) {
        m_editor->SetBufferSyntax(*buf);
    }
    refreshLocked();
}

void ZepRavenBridge::refreshActiveSyntax() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_editor) {
        return;
    }
    if (auto* buf = m_editor->GetActiveBuffer()) {
        m_editor->SetBufferSyntax(*buf);
    }
    refreshLocked();
}

std::string ZepRavenBridge::wordBeforeCursor() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_editor) {
        return {};
    }
    auto* buf = m_editor->GetActiveBuffer();
    auto* win = m_editor->GetActiveWindow();
    if (!buf || !win) {
        return {};
    }
    std::string text = buf->GetWorkingBuffer().string();
    if (!text.empty() && text.back() == '\0' && buf->HasFileFlags(Zep::FileFlags::TerminatedWithZero)) {
        text.pop_back();
    }
    const long index = win->GetBufferCursor().Index();
    if (index <= 0) {
        return {};
    }
    size_t offset = std::min(static_cast<size_t>(index), text.size());
    size_t start = offset;
    while (start > 0) {
        const unsigned char ch = static_cast<unsigned char>(text[start - 1]);
        if (std::isalnum(ch) != 0 || text[start - 1] == '_') {
            --start;
        } else {
            break;
        }
    }
    return text.substr(start, offset - start);
}

void ZepRavenBridge::insertSnippetText(size_t replaceStart, size_t replaceLength,
                                       const std::string& text, size_t cursorStart,
                                       size_t cursorEnd, bool select) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_editor) {
        return;
    }
    auto* buf = m_editor->GetActiveBuffer();
    auto* win = m_editor->GetActiveWindow();
    if (!buf || !win) {
        return;
    }
    replaceRangeLocked(replaceStart, replaceLength, text, true);
    size_t limit = buf->GetWorkingBuffer().size();
    if (limit > 0) {
        --limit;
    }
    const size_t base = std::min(replaceStart, limit);
    size_t start = std::min(base + cursorStart, limit);
    size_t end = std::min(base + std::max(cursorStart, cursorEnd), limit);
    if (select && end > start) {
        buf->SetSelection(Zep::GlyphRange(Zep::GlyphIterator(buf, static_cast<long>(start)),
                                          Zep::GlyphIterator(buf, static_cast<long>(end))));
        win->SetBufferCursor(Zep::GlyphIterator(buf, static_cast<long>(end)));
    } else {
        buf->ClearSelection();
        start = std::min(base + cursorStart, limit);
        win->SetBufferCursor(Zep::GlyphIterator(buf, static_cast<long>(start)));
    }
    refreshLocked();
}

void ZepRavenBridge::clearSearchMarkersLocked() {
    if (m_editor) {
        if (auto* buf = m_editor->GetActiveBuffer()) {
            for (auto& marker : m_searchMarkers) {
                if (marker) {
                    buf->ClearRangeMarker(marker);
                }
            }
        }
    }
    m_searchMarkers.clear();
}

void ZepRavenBridge::setSearchHighlights(const std::vector<std::pair<size_t, size_t>>& ranges,
                                         int currentIndex) {
    std::lock_guard<std::mutex> lock(m_mutex);
    clearSearchMarkersLocked();
    if (!m_editor) {
        return;
    }
    auto* buf = m_editor->GetActiveBuffer();
    if (!buf) {
        return;
    }
    const size_t length = buf->GetWorkingBuffer().size();
    for (size_t i = 0; i < ranges.size(); ++i) {
        const size_t start = ranges[i].first;
        const size_t len = ranges[i].second;
        if (len == 0 || start >= length) {
            continue;
        }
        const size_t end = std::min(start + len, length);
        auto marker = std::make_shared<Zep::RangeMarker>(*buf);
        marker->SetRange(Zep::ByteRange(static_cast<long>(start), static_cast<long>(end)));
        marker->markerType = Zep::RangeMarkerType::Search;
        marker->displayType = Zep::RangeMarkerDisplayType::Background;
        const bool current = static_cast<int>(i) == currentIndex;
        marker->SetColors(current ? Zep::ThemeColor::FlashColor : Zep::ThemeColor::Info,
                          Zep::ThemeColor::Text, Zep::ThemeColor::Info);
        marker->SetAlpha(current ? 0.85f : 0.32f);
        buf->AddRangeMarker(marker);
        m_searchMarkers.push_back(std::move(marker));
    }
    refreshLocked();
}

void ZepRavenBridge::clearSearchHighlights() {
    std::lock_guard<std::mutex> lock(m_mutex);
    clearSearchMarkersLocked();
    refreshLocked();
}

void ZepRavenBridge::replaceRangeLocked(size_t start, size_t length, const std::string& replacement,
                                        bool beginGroup) {
    if (!m_editor) {
        return;
    }
    auto* buf = m_editor->GetActiveBuffer();
    auto* mode = buf ? buf->GetMode() : nullptr;
    if (!buf || !mode) {
        return;
    }
    size_t limit = buf->GetWorkingBuffer().size();
    if (limit > 0) {
        --limit; // Zep keeps a trailing NUL in the working buffer
    }
    start = std::min(start, limit);
    length = std::min(length, limit - start);
    const auto itrStart = Zep::GlyphIterator(buf, static_cast<long>(start));
    const auto itrEnd = Zep::GlyphIterator(buf, static_cast<long>(start + length));
    if (beginGroup) {
        mode->AddCommand(std::make_shared<Zep::ZepCommand_GroupMarker>(*buf));
    }
    if (length == 0 && !replacement.empty()) {
        const auto after = Zep::GlyphIterator(buf, static_cast<long>(start + replacement.size()));
        mode->AddCommand(std::make_shared<Zep::ZepCommand_Insert>(*buf, itrStart, replacement,
                                                                  itrStart, after));
    } else if (length > 0 && replacement.empty()) {
        mode->AddCommand(std::make_shared<Zep::ZepCommand_DeleteRange>(*buf, itrStart, itrEnd,
                                                                       itrStart, itrStart));
    } else if (length > 0) {
        const auto after = Zep::GlyphIterator(buf, static_cast<long>(start + replacement.size()));
        mode->AddCommand(std::make_shared<Zep::ZepCommand_ReplaceRange>(
            *buf, Zep::ReplaceRangeMode::Replace, itrStart, itrEnd, replacement, itrStart, after));
    }
}

bool ZepRavenBridge::replaceRanges(const std::vector<std::pair<size_t, size_t>>& ranges,
                                   const std::vector<std::string>& replacements) {
    std::lock_guard<std::mutex> lock(m_mutex);
    replaceRangesLocked(ranges, replacements);
    return true;
}

void ZepRavenBridge::replaceRangesLocked(const std::vector<std::pair<size_t, size_t>>& ranges,
                                         const std::vector<std::string>& replacements) {
    if (!m_editor || ranges.empty()) {
        return;
    }
    auto* buf = m_editor->GetActiveBuffer();
    auto* mode = buf ? buf->GetMode() : nullptr;
    if (!buf || !mode) {
        return;
    }
    clearSearchMarkersLocked();
    m_extraCursors.clear();
    applyExtraCursorMarkersLocked();

    const size_t count = std::min(ranges.size(), replacements.size());
    if (count == 0) {
        return;
    }
    mode->AddCommand(std::make_shared<Zep::ZepCommand_GroupMarker>(*buf));

    size_t limit = buf->GetWorkingBuffer().size();
    if (limit > 0) {
        --limit;
    }
    // Descending order keeps earlier offsets valid for each edit.
    for (size_t k = count; k > 0; --k) {
        const size_t index = k - 1;
        size_t start = std::min(ranges[index].first, limit);
        size_t length = ranges[index].second;
        if (start + length > limit) {
            length = limit - start;
        }
        const std::string& replacement = replacements[index];
        const auto itrStart = Zep::GlyphIterator(buf, static_cast<long>(start));
        const auto itrEnd = Zep::GlyphIterator(buf, static_cast<long>(start + length));
        if (length == 0 && !replacement.empty()) {
            const auto after = Zep::GlyphIterator(buf, static_cast<long>(start + replacement.size()));
            mode->AddCommand(std::make_shared<Zep::ZepCommand_Insert>(*buf, itrStart, replacement,
                                                                      itrStart, after));
        } else if (length > 0 && replacement.empty()) {
            mode->AddCommand(std::make_shared<Zep::ZepCommand_DeleteRange>(*buf, itrStart, itrEnd,
                                                                           itrStart, itrStart));
        } else if (length > 0) {
            const auto after = Zep::GlyphIterator(buf, static_cast<long>(start + replacement.size()));
            mode->AddCommand(std::make_shared<Zep::ZepCommand_ReplaceRange>(
                *buf, Zep::ReplaceRangeMode::Replace, itrStart, itrEnd, replacement, itrStart,
                after));
        }
    }
    if (auto* win = m_editor->GetActiveWindow()) {
        const size_t target = std::min(ranges.front().first, limit);
        win->SetBufferCursor(Zep::GlyphIterator(buf, static_cast<long>(target)));
    }
    refreshLocked();
}

void ZepRavenBridge::duplicateLine() {
    std::lock_guard<std::mutex> lock(m_mutex);
    lineOperationLocked(0);
}

void ZepRavenBridge::deleteLine() {
    std::lock_guard<std::mutex> lock(m_mutex);
    lineOperationLocked(1);
}

void ZepRavenBridge::moveLineUp() {
    std::lock_guard<std::mutex> lock(m_mutex);
    lineOperationLocked(2);
}

void ZepRavenBridge::moveLineDown() {
    std::lock_guard<std::mutex> lock(m_mutex);
    lineOperationLocked(3);
}

void ZepRavenBridge::toggleComment() {
    std::lock_guard<std::mutex> lock(m_mutex);
    lineOperationLocked(4);
}

void ZepRavenBridge::trimTrailingWhitespace() {
    std::lock_guard<std::mutex> lock(m_mutex);
    lineOperationLocked(5);
}

void ZepRavenBridge::lineOperationLocked(int kind) {
    if (!m_editor) {
        return;
    }
    auto* buf = m_editor->GetActiveBuffer();
    auto* win = m_editor->GetActiveWindow();
    auto* mode = buf ? buf->GetMode() : nullptr;
    if (!buf || !win || !mode) {
        return;
    }
    std::string text = buf->GetWorkingBuffer().string();
    if (!text.empty() && text.back() == '\0' && buf->HasFileFlags(Zep::FileFlags::TerminatedWithZero)) {
        text.pop_back();
    }
    const size_t cursor = static_cast<size_t>(std::max<long>(0, win->GetBufferCursor().Index()));
    const auto starts = editor::lineStarts(text);
    size_t lineIndex = 0;
    for (size_t i = 0; i < starts.size(); ++i) {
        if (starts[i] <= cursor) {
            lineIndex = i;
        } else {
            break;
        }
    }
    const auto lineRange = [&](size_t idx, size_t* start, size_t* contentEnd, size_t* endWithNl) {
        *start = starts[idx];
        *endWithNl = idx + 1 < starts.size() ? starts[idx + 1] : text.size();
        *contentEnd = *endWithNl;
        if (*contentEnd > *start && text[*contentEnd - 1] == '\n') {
            --(*contentEnd);
        }
        if (*contentEnd > *start && text[*contentEnd - 1] == '\r') {
            --(*contentEnd);
        }
    };
    const auto setCursor = [&](size_t offset) {
        const size_t limit = std::max<size_t>(0, text.size());
        win->SetBufferCursor(Zep::GlyphIterator(buf, static_cast<long>(std::min(offset, limit))));
    };

    if (kind == 0) {
        size_t start = 0, contentEnd = 0, endWithNl = 0;
        lineRange(lineIndex, &start, &contentEnd, &endWithNl);
        const std::string line = text.substr(start, contentEnd - start);
        const size_t column = cursor - start;
        const bool hasNewline = endWithNl > contentEnd;
        const std::string insertText = hasNewline ? (line + "\n") : ("\n" + line);
        replaceRangeLocked(endWithNl, 0, insertText, true);
        setCursor((hasNewline ? endWithNl + column : contentEnd + 1 + column));
    } else if (kind == 1) {
        size_t start = 0, contentEnd = 0, endWithNl = 0;
        lineRange(lineIndex, &start, &contentEnd, &endWithNl);
        size_t eraseStart = start;
        size_t eraseEnd = endWithNl;
        if (eraseEnd == eraseStart && eraseStart > 0) {
            eraseStart = starts[lineIndex] - 1;
        }
        replaceRangeLocked(eraseStart, eraseEnd > eraseStart ? eraseEnd - eraseStart : 0, "", true);
        setCursor(std::min(eraseStart, text.size() > (eraseEnd - eraseStart) ? text.size() - (eraseEnd - eraseStart) : 0));
    } else if (kind == 2 && lineIndex > 0) {
        size_t prevStart = 0, prevContentEnd = 0, prevEnd = 0;
        size_t curStart = 0, curContentEnd = 0, curEnd = 0;
        lineRange(lineIndex - 1, &prevStart, &prevContentEnd, &prevEnd);
        lineRange(lineIndex, &curStart, &curContentEnd, &curEnd);
        const std::string prev = text.substr(prevStart, prevContentEnd - prevStart);
        const std::string cur = text.substr(curStart, curContentEnd - curStart);
        const bool trailingNewline = curEnd > curContentEnd;
        std::string replacement = cur + "\n" + prev;
        if (trailingNewline) {
            replacement += "\n";
        }
        const size_t column = cursor - curStart;
        replaceRangeLocked(prevStart, curEnd - prevStart, replacement, true);
        setCursor(prevStart + column);
    } else if (kind == 3 && lineIndex + 1 < starts.size()) {
        size_t curStart = 0, curContentEnd = 0, curEnd = 0;
        size_t nextStart = 0, nextContentEnd = 0, nextEnd = 0;
        lineRange(lineIndex, &curStart, &curContentEnd, &curEnd);
        lineRange(lineIndex + 1, &nextStart, &nextContentEnd, &nextEnd);
        const std::string cur = text.substr(curStart, curContentEnd - curStart);
        const std::string next = text.substr(nextStart, nextContentEnd - nextStart);
        const bool trailingNewline = nextEnd > nextContentEnd;
        std::string replacement = next + "\n" + cur;
        if (trailingNewline) {
            replacement += "\n";
        }
        const size_t column = cursor - curStart;
        replaceRangeLocked(curStart, nextEnd - curStart, replacement, true);
        setCursor(curStart + next.size() + 1 + column);
    } else if (kind == 4) {
        size_t start = 0, contentEnd = 0, endWithNl = 0;
        lineRange(lineIndex, &start, &contentEnd, &endWithNl);
        size_t indent = start;
        while (indent < contentEnd && (text[indent] == ' ' || text[indent] == '\t')) {
            ++indent;
        }
        const std::string file = buf->GetFilePath().string();
        std::string token = syntax::lineCommentForFile(file);
        if (token.empty()) {
            token = "//";
        }
        const std::string prefix = token + " ";
        const size_t column = cursor > start ? cursor - start : 0;
        std::string newLine;
        size_t newColumn = column;
        const bool commented = contentEnd > indent &&
                               text.compare(indent, prefix.size(), prefix) == 0;
        if (commented) {
            size_t removeLen = prefix.size();
            if (indent + removeLen < contentEnd && text[indent + removeLen] == ' ') {
                ++removeLen;
            }
            newLine = text.substr(start, indent - start) +
                      text.substr(indent + removeLen, contentEnd - indent - removeLen);
            if (column >= (indent - start) + removeLen) {
                newColumn = column - removeLen;
            } else if (column > indent - start) {
                newColumn = indent - start;
            }
        } else {
            newLine = text.substr(start, indent - start) + prefix +
                      text.substr(indent, contentEnd - indent);
            if (column >= indent - start) {
                newColumn = column + prefix.size();
            }
        }
        replaceRangeLocked(start, contentEnd - start, newLine, true);
        setCursor(start + std::min(newColumn, newLine.size()));
    } else if (kind == 5) {
        struct TrimEdit {
            size_t start;
            size_t length;
        };
        std::vector<TrimEdit> edits;
        for (size_t idx = 0; idx < starts.size(); ++idx) {
            size_t start = 0, contentEnd = 0, endWithNl = 0;
            lineRange(idx, &start, &contentEnd, &endWithNl);
            size_t trimStart = contentEnd;
            while (trimStart > start && (text[trimStart - 1] == ' ' || text[trimStart - 1] == '\t')) {
                --trimStart;
            }
            if (trimStart < contentEnd) {
                edits.push_back({trimStart, contentEnd - trimStart});
            }
        }
        if (!edits.empty()) {
            mode->AddCommand(std::make_shared<Zep::ZepCommand_GroupMarker>(*buf));
            size_t removedBefore = 0;
            for (const auto& edit : edits) {
                if (edit.start < cursor) {
                    removedBefore += edit.length;
                }
            }
            for (auto it = edits.rbegin(); it != edits.rend(); ++it) {
                replaceRangeLocked(it->start, it->length, "", false);
            }
            setCursor(cursor > removedBefore ? cursor - removedBefore : 0);
        }
    }
    refreshLocked();
}

namespace {

size_t prevCharStart(const std::string& text, size_t offset) {
    if (offset == 0) {
        return 0;
    }
    size_t i = std::min(offset, text.size()) - 1;
    while (i > 0 && (static_cast<unsigned char>(text[i]) & 0xC0) == 0x80) {
        --i;
    }
    return i;
}

size_t nextCharEnd(const std::string& text, size_t offset) {
    if (offset >= text.size()) {
        return text.size();
    }
    size_t i = offset + 1;
    while (i < text.size() && (static_cast<unsigned char>(text[i]) & 0xC0) == 0x80) {
        ++i;
    }
    return i;
}

bool isWordByte(char c) {
    const unsigned char u = static_cast<unsigned char>(c);
    return std::isalnum(u) != 0 || c == '_';
}

} // namespace

std::vector<size_t> ZepRavenBridge::allCursorOffsetsLocked(size_t mainOffset) {
    std::vector<size_t> offsets = m_extraCursors;
    offsets.push_back(mainOffset);
    std::sort(offsets.begin(), offsets.end());
    offsets.erase(std::unique(offsets.begin(), offsets.end()), offsets.end());
    return offsets;
}

void ZepRavenBridge::applyExtraCursorMarkersLocked() {
    if (!m_editor) {
        return;
    }
    auto* buf = m_editor->GetActiveBuffer();
    if (!buf) {
        return;
    }
    for (auto& marker : m_cursorMarkers) {
        if (marker) {
            buf->ClearRangeMarker(marker);
        }
    }
    m_cursorMarkers.clear();
    size_t limit = buf->GetWorkingBuffer().size();
    if (limit > 0) {
        --limit;
    }
    for (const size_t offset : m_extraCursors) {
        if (offset >= limit) {
            continue;
        }
        auto marker = std::make_shared<Zep::RangeMarker>(*buf);
        marker->SetRange(Zep::ByteRange(static_cast<long>(offset),
                                        static_cast<long>(std::min(offset + 1, limit))));
        marker->markerType = Zep::RangeMarkerType::Mark;
        marker->displayType = Zep::RangeMarkerDisplayType::Background;
        marker->SetColors(Zep::ThemeColor::FlashColor, Zep::ThemeColor::Text,
                          Zep::ThemeColor::FlashColor);
        marker->SetAlpha(0.8f);
        buf->AddRangeMarker(marker);
        m_cursorMarkers.push_back(std::move(marker));
    }
}

void ZepRavenBridge::setCursorsLocked(size_t mainOffset, std::vector<size_t> extra) {
    if (m_editor) {
        if (auto* buf = m_editor->GetActiveBuffer()) {
            size_t limit = buf->GetWorkingBuffer().size();
            if (limit > 0) {
                --limit;
            }
            mainOffset = std::min(mainOffset, limit);
            for (auto& value : extra) {
                value = std::min(value, limit);
            }
            std::sort(extra.begin(), extra.end());
            extra.erase(std::unique(extra.begin(), extra.end()), extra.end());
            extra.erase(std::remove(extra.begin(), extra.end(), mainOffset), extra.end());
            if (auto* win = m_editor->GetActiveWindow()) {
                win->SetBufferCursor(Zep::GlyphIterator(buf, static_cast<long>(mainOffset)));
            }
        }
    }
    m_extraCursors = std::move(extra);
    applyExtraCursorMarkersLocked();
    refreshLocked();
}

void ZepRavenBridge::addCursorBelow() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_editor) {
        return;
    }
    auto* buf = m_editor->GetActiveBuffer();
    auto* win = m_editor->GetActiveWindow();
    if (!buf || !win) {
        return;
    }
    std::string text = buf->GetWorkingBuffer().string();
    if (!text.empty() && text.back() == '\0' && buf->HasFileFlags(Zep::FileFlags::TerminatedWithZero)) {
        text.pop_back();
    }
    const size_t mainOffset = static_cast<size_t>(std::max<long>(0, win->GetBufferCursor().Index()));
    const auto starts = editor::lineStarts(text);
    int line = 1;
    int column = 1;
    editor::lineColumnForOffset(text, mainOffset, &line, &column);
    if (line >= static_cast<int>(starts.size())) {
        return;
    }
    const size_t offset = editor::offsetForLineColumn(text, line + 1, column);
    if (offset != mainOffset &&
        std::find(m_extraCursors.begin(), m_extraCursors.end(), offset) == m_extraCursors.end()) {
        m_extraCursors.push_back(offset);
    }
    setCursorsLocked(mainOffset, m_extraCursors);
}

void ZepRavenBridge::addCursorAbove() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_editor) {
        return;
    }
    auto* buf = m_editor->GetActiveBuffer();
    auto* win = m_editor->GetActiveWindow();
    if (!buf || !win) {
        return;
    }
    std::string text = buf->GetWorkingBuffer().string();
    if (!text.empty() && text.back() == '\0' && buf->HasFileFlags(Zep::FileFlags::TerminatedWithZero)) {
        text.pop_back();
    }
    const size_t mainOffset = static_cast<size_t>(std::max<long>(0, win->GetBufferCursor().Index()));
    int line = 1;
    int column = 1;
    editor::lineColumnForOffset(text, mainOffset, &line, &column);
    if (line <= 1) {
        return;
    }
    const size_t offset = editor::offsetForLineColumn(text, line - 1, column);
    if (offset != mainOffset &&
        std::find(m_extraCursors.begin(), m_extraCursors.end(), offset) == m_extraCursors.end()) {
        m_extraCursors.push_back(offset);
    }
    setCursorsLocked(mainOffset, m_extraCursors);
}

void ZepRavenBridge::addNextOccurrence() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_editor) {
        return;
    }
    auto* buf = m_editor->GetActiveBuffer();
    auto* win = m_editor->GetActiveWindow();
    if (!buf || !win) {
        return;
    }
    std::string text = buf->GetWorkingBuffer().string();
    if (!text.empty() && text.back() == '\0' && buf->HasFileFlags(Zep::FileFlags::TerminatedWithZero)) {
        text.pop_back();
    }
    const size_t mainOffset = static_cast<size_t>(std::max<long>(0, win->GetBufferCursor().Index()));
    if (text.empty()) {
        return;
    }
    size_t probe = std::min(mainOffset, text.size());
    if (probe < text.size() && isWordByte(text[probe])) {
        // cursor sits on the word start
    } else if (probe > 0 && isWordByte(text[probe - 1])) {
        --probe;
    } else {
        return;
    }
    size_t wordStart = probe;
    while (wordStart > 0 && isWordByte(text[wordStart - 1])) {
        --wordStart;
    }
    size_t wordEnd = probe;
    while (wordEnd < text.size() && isWordByte(text[wordEnd])) {
        ++wordEnd;
    }
    if (wordEnd <= wordStart) {
        return;
    }
    const std::string word = text.substr(wordStart, wordEnd - wordStart);
    auto already = [&](size_t candidate) {
        if (candidate == mainOffset) {
            return true;
        }
        return std::find(m_extraCursors.begin(), m_extraCursors.end(), candidate) != m_extraCursors.end();
    };
    size_t chosen = std::string::npos;
    for (int pass = 0; pass < 2 && chosen == std::string::npos; ++pass) {
        size_t pos = pass == 0 ? wordEnd : 0;
        const size_t stop = pass == 0 ? text.size() : wordStart;
        while ((pos = text.find(word, pos)) != std::string::npos && pos < stop) {
            const bool leftOk = pos == 0 || !isWordByte(text[pos - 1]);
            const bool rightOk =
                pos + word.size() >= text.size() || !isWordByte(text[pos + word.size()]);
            if (leftOk && rightOk && !already(pos)) {
                chosen = pos;
                break;
            }
            pos += std::max<size_t>(1, word.size());
        }
    }
    if (chosen != std::string::npos) {
        m_extraCursors.push_back(chosen);
        setCursorsLocked(mainOffset, m_extraCursors);
    }
}

void ZepRavenBridge::clearExtraCursors() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_extraCursors.empty() && m_cursorMarkers.empty()) {
        return;
    }
    size_t mainOffset = 0;
    if (m_editor) {
        if (auto* win = m_editor->GetActiveWindow()) {
            mainOffset = static_cast<size_t>(std::max<long>(0, win->GetBufferCursor().Index()));
        }
    }
    setCursorsLocked(mainOffset, {});
}

void ZepRavenBridge::insertTextAtAllCursorsLocked(const std::string& insertText) {
    if (!m_editor || insertText.empty()) {
        return;
    }
    auto* buf = m_editor->GetActiveBuffer();
    auto* win = m_editor->GetActiveWindow();
    auto* mode = buf ? buf->GetMode() : nullptr;
    if (!buf || !win || !mode) {
        return;
    }
    std::string doc = buf->GetWorkingBuffer().string();
    if (!doc.empty() && doc.back() == '\0' && buf->HasFileFlags(Zep::FileFlags::TerminatedWithZero)) {
        doc.pop_back();
    }
    const size_t mainOffset =
        std::min(static_cast<size_t>(std::max<long>(0, win->GetBufferCursor().Index())), doc.size());
    const auto offsets = allCursorOffsetsLocked(mainOffset);
    if (offsets.size() == 1) {
        replaceRangeLocked(mainOffset, 0, insertText, true);
        setCursorsLocked(mainOffset + insertText.size(), {});
        return;
    }
    mode->AddCommand(std::make_shared<Zep::ZepCommand_GroupMarker>(*buf));
    for (size_t k = offsets.size(); k > 0; --k) {
        const size_t off = offsets[k - 1];
        const auto itr = Zep::GlyphIterator(buf, static_cast<long>(off));
        const auto after = Zep::GlyphIterator(buf, static_cast<long>(off + insertText.size()));
        mode->AddCommand(std::make_shared<Zep::ZepCommand_Insert>(*buf, itr, insertText, itr, after));
    }
    std::vector<size_t> newOffsets;
    newOffsets.reserve(offsets.size());
    for (size_t k = 0; k < offsets.size(); ++k) {
        newOffsets.push_back(offsets[k] + insertText.size() * (k + 1));
    }
    const size_t mainIndex =
        static_cast<size_t>(std::find(offsets.begin(), offsets.end(), mainOffset) - offsets.begin());
    const size_t newMain = mainIndex < newOffsets.size() ? newOffsets[mainIndex]
                                                         : mainOffset + insertText.size();
    std::vector<size_t> extra;
    for (size_t k = 0; k < newOffsets.size(); ++k) {
        if (k != mainIndex) {
            extra.push_back(newOffsets[k]);
        }
    }
    setCursorsLocked(newMain, std::move(extra));
}

void ZepRavenBridge::deleteAtAllCursorsLocked(bool backward) {
    if (!m_editor) {
        return;
    }
    auto* buf = m_editor->GetActiveBuffer();
    auto* win = m_editor->GetActiveWindow();
    auto* mode = buf ? buf->GetMode() : nullptr;
    if (!buf || !win || !mode) {
        return;
    }
    std::string doc = buf->GetWorkingBuffer().string();
    if (!doc.empty() && doc.back() == '\0' && buf->HasFileFlags(Zep::FileFlags::TerminatedWithZero)) {
        doc.pop_back();
    }
    const size_t mainOffset =
        std::min(static_cast<size_t>(std::max<long>(0, win->GetBufferCursor().Index())), doc.size());
    const auto offsets = allCursorOffsetsLocked(mainOffset);

    struct Deletion {
        size_t start;
        size_t length;
    };
    std::vector<Deletion> deletions;
    deletions.reserve(offsets.size());
    bool any = false;
    for (const size_t off : offsets) {
        if (backward) {
            const size_t start = off > 0 ? prevCharStart(doc, off) : 0;
            deletions.push_back({start, off > start ? off - start : 0});
        } else {
            const size_t end = nextCharEnd(doc, off);
            deletions.push_back({off, end > off ? end - off : 0});
        }
        if (deletions.back().length > 0) {
            any = true;
        }
    }
    if (!any) {
        return;
    }
    mode->AddCommand(std::make_shared<Zep::ZepCommand_GroupMarker>(*buf));
    for (size_t k = deletions.size(); k > 0; --k) {
        const auto& del = deletions[k - 1];
        if (del.length > 0) {
            replaceRangeLocked(del.start, del.length, "", false);
        }
    }
    std::vector<size_t> newOffsets;
    newOffsets.reserve(deletions.size());
    size_t deletedBefore = 0;
    for (const auto& del : deletions) {
        newOffsets.push_back(del.start > deletedBefore ? del.start - deletedBefore : 0);
        deletedBefore += del.length;
    }
    const size_t mainIndex =
        static_cast<size_t>(std::find(offsets.begin(), offsets.end(), mainOffset) - offsets.begin());
    const size_t newMain = mainIndex < newOffsets.size() ? newOffsets[mainIndex] : newOffsets.front();
    std::vector<size_t> extra;
    for (size_t k = 0; k < newOffsets.size(); ++k) {
        if (k != mainIndex) {
            extra.push_back(newOffsets[k]);
        }
    }
    setCursorsLocked(newMain, std::move(extra));
}

void ZepRavenBridge::moveAllCursorsLocked(int dx, int dy) {
    if (!m_editor) {
        return;
    }
    auto* buf = m_editor->GetActiveBuffer();
    auto* win = m_editor->GetActiveWindow();
    if (!buf || !win) {
        return;
    }
    std::string doc = buf->GetWorkingBuffer().string();
    if (!doc.empty() && doc.back() == '\0' && buf->HasFileFlags(Zep::FileFlags::TerminatedWithZero)) {
        doc.pop_back();
    }
    const auto starts = editor::lineStarts(doc);
    const size_t mainOffset =
        std::min(static_cast<size_t>(std::max<long>(0, win->GetBufferCursor().Index())), doc.size());
    const auto offsets = allCursorOffsetsLocked(mainOffset);
    const auto moveOne = [&](size_t off) -> size_t {
        off = std::min(off, doc.size());
        if (dy != 0) {
            int line = 1;
            int column = 1;
            editor::lineColumnForOffset(doc, off, &line, &column);
            const int targetLine = std::clamp(line + dy, 1, static_cast<int>(starts.size()));
            size_t target = editor::offsetForLineColumn(doc, targetLine, column);
            const size_t lineStart = starts[static_cast<size_t>(targetLine - 1)];
            while (target > lineStart && target < doc.size() &&
                   (static_cast<unsigned char>(doc[target]) & 0xC0) == 0x80) {
                --target;
            }
            return target;
        }
        if (dx < 0) {
            return prevCharStart(doc, off);
        }
        if (dx > 0) {
            return nextCharEnd(doc, off);
        }
        return off;
    };
    std::vector<size_t> mapped;
    mapped.reserve(offsets.size());
    for (const size_t off : offsets) {
        mapped.push_back(moveOne(off));
    }
    const size_t mainIndex =
        static_cast<size_t>(std::find(offsets.begin(), offsets.end(), mainOffset) - offsets.begin());
    const size_t newMain = mainIndex < mapped.size() ? mapped[mainIndex] : mapped.front();
    std::vector<size_t> extra;
    for (size_t k = 0; k < mapped.size(); ++k) {
        if (k != mainIndex) {
            extra.push_back(mapped[k]);
        }
    }
    setCursorsLocked(newMain, std::move(extra));
}

namespace {

std::string encodeUtf8(uint32_t codepoint) {
    std::string out;
    if (codepoint < 0x80) {
        out.push_back(static_cast<char>(codepoint));
    } else if (codepoint < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else if (codepoint < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
    return out;
}

} // namespace

// MULTI_EVENT_MARKER

void ZepRavenBridge::setShortcutHandler(std::function<bool(uint32_t key, uint32_t modifiers)> handler) {
    m_shortcutHandler = std::move(handler);
}

void ZepRavenBridge::setActiveBufferChangedHandler(std::function<void()> handler) {
    m_activeBufferChangedHandler = std::move(handler);
}

void ZepRavenBridge::tick() {
    bool needsRedraw = false;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_editor && m_editor->RefreshRequired()) {
            needsRedraw = true;
        }
    }
    if (needsRedraw && m_widget != R_INVALID_ID) {
        Rwidget_invalidate(m_widget);
    }
}

void ZepRavenBridge::Notify(std::shared_ptr<Zep::ZepMessage> message) {
    if (!message) {
        return;
    }

    if (message->messageId == Zep::Msg::GetClipBoard) {
        const char* clip = Rclipboard_get_text();
        message->str = clip ? clip : "";
        message->handled = true;
    } else if (message->messageId == Zep::Msg::SetClipBoard) {
        Rclipboard_set_text(message->str.c_str());
        message->handled = true;
    } else if (message->messageId == Zep::Msg::Buffer) {
        const auto* bufferMessage = static_cast<const Zep::BufferMessage*>(message.get());
        switch (bufferMessage->type) {
        case Zep::BufferMessageType::TextChanged:
        case Zep::BufferMessageType::TextDeleted:
        case Zep::BufferMessageType::TextAdded:
        case Zep::BufferMessageType::Loaded:
            m_documentGeneration.fetch_add(1);
            break;
        default:
            break;
        }
    } else if (message->messageId == Zep::Msg::RequestQuit) {
        logger()->info("Zep requested quit; closing Raven window");
        if (m_window != R_INVALID_ID) {
            Rwindow_close(m_window);
        }
        message->handled = true;
    }
}

void ZepRavenBridge::onPaint(Rid /*widget*/, RPainter* painter, float width, float height, void* userData) {
    auto* self = static_cast<ZepRavenBridge*>(userData);
    if (self) {
        self->handlePaint(painter, width, height);
    }
}

void ZepRavenBridge::onMeasure(Rid /*widget*/, float* width, float* height, void* /*userData*/) {
    if (width) {
        *width = 800.0f;
    }
    if (height) {
        *height = 600.0f;
    }
}

int ZepRavenBridge::onEvent(Rid /*widget*/, const REvent* event, void* userData) {
    auto* self = static_cast<ZepRavenBridge*>(userData);
    return (self && event) ? self->handleEvent(event) : R_FALSE;
}

void ZepRavenBridge::handlePaint(RPainter* painter, float width, float height) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_editor || !m_display || width <= 0.0f || height <= 0.0f) {
        return;
    }

    m_display->beginFrame(painter);
    if (height > kTabBarHeight) {
        m_editor->SetDisplayRegion(Zep::NVec2f(0.0f, kTabBarHeight),
                                   Zep::NVec2f(width, height));
        m_editor->Display();
    }
    m_display->endFrame();
    drawTabBar(painter, width);
}

int ZepRavenBridge::handleEvent(const REvent* event) {
    // Editor-level multi-cursor shortcuts are dispatched before taking the bridge lock
    // because the public helpers acquire it themselves.
    if (event && event->type == R_EVENT_KEY_DOWN) {
        const bool ctrl = (event->modifiers & R_MOD_CTRL) != 0;
        const bool alt = (event->modifiers & R_MOD_ALT) != 0;
        if (ctrl && alt && event->key == R_KEY_DOWN) {
            addCursorBelow();
            return R_TRUE;
        }
        if (ctrl && alt && event->key == R_KEY_UP) {
            addCursorAbove();
            return R_TRUE;
        }
        if (ctrl && !alt && event->key == R_KEY_SLASH) {
            toggleComment();
            return R_TRUE;
        }
        if (ctrl && !alt && !((event->modifiers & R_MOD_SHIFT) != 0) && event->key == R_KEY_D) {
            if (!m_vimMode) {
                addNextOccurrence();
                return R_TRUE;
            }
        }
        if (m_shortcutHandler && m_shortcutHandler(event->key, event->modifiers)) {
            return R_TRUE;
        }
    }

    int handled = R_FALSE;
    bool activeBufferChanged = false;
    {
        std::unique_lock<std::mutex> lock(m_mutex);
        if (!m_editor) {
            return R_FALSE;
        }

        const bool inTabBar = event->local_y >= 0.0f && event->local_y < kTabBarHeight;
        if (inTabBar && (event->type == R_EVENT_MOUSE_DOWN || event->type == R_EVENT_MOUSE_UP ||
                         event->type == R_EVENT_MOUSE_MOVE ||
                         event->type == R_EVENT_MOUSE_WHEEL)) {
            bool switched = false;
            handled = handleTabBarMouseLocked(event, switched) ? R_TRUE : R_FALSE;
            activeBufferChanged = switched;
            if (event->type == R_EVENT_MOUSE_DOWN) {
                Rwidget_focus(m_widget);
            }
            if (handled == R_TRUE && m_widget != R_INVALID_ID) {
                Rwidget_invalidate(m_widget);
            }
            lock.unlock();
            if (activeBufferChanged) {
                notifyActiveBufferChanged();
            }
            return handled;
        }

        const Zep::NVec2f pos(event->local_x, std::max(0.0f, event->local_y - kTabBarHeight));

        switch (event->type) {
        case R_EVENT_FOCUS_GAINED:
            m_focused = true;
            m_editor->ResetCursorTimer();
            handled = R_TRUE;
            break;

        case R_EVENT_FOCUS_LOST:
            m_focused = false;
            handled = R_TRUE;
            break;

        case R_EVENT_MOUSE_DOWN:
            if (!m_extraCursors.empty()) {
                m_extraCursors.clear();
                applyExtraCursorMarkersLocked();
            }
            Rwidget_focus(m_widget);
            m_editor->OnMouseDown(pos, mapMouseButton(event->button));
            handled = R_TRUE;
            break;

        case R_EVENT_MOUSE_UP:
            m_editor->OnMouseUp(pos, mapMouseButton(event->button));
            handled = R_TRUE;
            break;

        case R_EVENT_MOUSE_MOVE:
            m_editor->OnMouseMove(pos);
            handled = R_TRUE;
            break;

        case R_EVENT_MOUSE_WHEEL:
            m_editor->OnMouseWheel(pos, event->wheel_y);
            handled = R_TRUE;
            break;

        case R_EVENT_KEY_DOWN: {
            auto* win = m_editor->GetActiveWindow();
            auto* mode = win ? win->GetBuffer().GetMode() : nullptr;
            if (!mode) {
                break;
            }

            const uint32_t mods = mapModifiers(event->modifiers);
            if (!m_extraCursors.empty()) {
                if (event->key == R_KEY_ESCAPE) {
                    m_extraCursors.clear();
                    applyExtraCursorMarkersLocked();
                    refreshLocked();
                    // Continue into Zep so Vim can leave insert mode.
                } else if ((mods & (Zep::ModifierKey::Ctrl | Zep::ModifierKey::Alt)) != 0) {
                    m_extraCursors.clear();
                    applyExtraCursorMarkersLocked();
                } else if (event->key == R_KEY_BACKSPACE) {
                    deleteAtAllCursorsLocked(true);
                    handled = R_TRUE;
                    break;
                } else if (event->key == R_KEY_DELETE) {
                    deleteAtAllCursorsLocked(false);
                    handled = R_TRUE;
                    break;
                } else if (event->key == R_KEY_ENTER || event->key == R_KEY_KP_ENTER) {
                    insertTextAtAllCursorsLocked("\n");
                    handled = R_TRUE;
                    break;
                } else if (event->key == R_KEY_TAB) {
                    insertTextAtAllCursorsLocked(std::string(static_cast<size_t>(m_tabWidth), ' '));
                    handled = R_TRUE;
                    break;
                } else if (event->key == R_KEY_LEFT) {
                    moveAllCursorsLocked(-1, 0);
                    handled = R_TRUE;
                    break;
                } else if (event->key == R_KEY_RIGHT) {
                    moveAllCursorsLocked(1, 0);
                    handled = R_TRUE;
                    break;
                } else if (event->key == R_KEY_UP) {
                    moveAllCursorsLocked(0, -1);
                    handled = R_TRUE;
                    break;
                } else if (event->key == R_KEY_DOWN) {
                    moveAllCursorsLocked(0, 1);
                    handled = R_TRUE;
                    break;
                }
            }

            const uint32_t extKey = mapSpecialKey(event->key);
            if (extKey != Zep::ExtKeys::NONE) {
                mode->AddKeyPress(extKey, mods);
                handled = R_TRUE;
                break;
            }

            if ((mods & (Zep::ModifierKey::Ctrl | Zep::ModifierKey::Alt)) &&
                event->key >= R_KEY_A && event->key <= R_KEY_Z) {
                const uint32_t ch = static_cast<uint32_t>('a' + (event->key - R_KEY_A));
                mode->AddKeyPress(ch, mods);
                handled = R_TRUE;
                break;
            }
            if ((mods & Zep::ModifierKey::Ctrl) && event->key == R_KEY_LEFT_BRACKET) {
                mode->AddKeyPress(Zep::ExtKeys::ESCAPE, Zep::ModifierKey::None);
                handled = R_TRUE;
                break;
            }
            break;
        }

        case R_EVENT_TEXT: {
            auto* win = m_editor->GetActiveWindow();
            auto* mode = win ? win->GetBuffer().GetMode() : nullptr;
            if (!mode || event->codepoint < 32) {
                break;
            }
            // Hardening: reject UTF-16 surrogate halves and out-of-range scalars so
            // encodeUtf8 never emits invalid UTF-8 (which would poison the buffer and make
            // Continuity skip mirroring the whole document as non-UTF-8).
            const uint32_t codepoint = event->codepoint;
            if ((codepoint >= 0xD800u && codepoint <= 0xDFFFu) || codepoint > 0x10FFFFu) {
                logger()->warn("Zep-Raven: dropped invalid text codepoint U+{:04X}", codepoint);
                break;
            }
            const uint32_t mods = mapModifiers(event->modifiers);
            if (mods & (Zep::ModifierKey::Ctrl | Zep::ModifierKey::Alt)) {
                break;
            }
            if (!m_extraCursors.empty()) {
                insertTextAtAllCursorsLocked(encodeUtf8(codepoint));
                handled = R_TRUE;
                break;
            }
            mode->AddKeyPress(codepoint, mods);
            handled = R_TRUE;
            break;
        }

        default:
            break;
        }
    }

    if (handled == R_TRUE && m_widget != R_INVALID_ID) {
        Rwidget_invalidate(m_widget);
    }
    return handled;
}

} // namespace hela
