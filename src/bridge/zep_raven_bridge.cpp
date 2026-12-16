#include "bridge/zep_raven_bridge.hpp"
#include "core/logger.hpp"

#include <zep/buffer.h>
#include <zep/display.h>
#include <zep/mode.h>
#include <zep/mode_standard.h>
#include <zep/mode_vim.h>
#include <zep/tab_window.h>
#include <zep/window.h>

#include <algorithm>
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
    , m_display(new ZepDisplayRaven(config.fontSize))
    , m_editor(std::make_unique<Zep::ZepEditor>(
          m_display, std::filesystem::current_path(),
          Zep::ZepEditorFlags::DisableThreads)) {
    m_editor->RegisterCallback(this);
    m_editor->SetGlobalMode(m_vimMode ? Zep::ZepMode_Vim::StaticName()
                                      : Zep::ZepMode_Standard::StaticName());
    // Hela's design keeps scrolling wheel/key driven without visible scrollbars.
    m_editor->GetConfig().showScrollBar = 0;

    m_editor->InitWithText(
        "Helheim.md",
        "# HELA — Ruler of Helheim\n\n"
        "Welcome to Hela, forged from Zep (C++20) and Raven (C11 / Vulkan).\n\n"
        "- Press `Ctrl+Shift+P` for the Gjallarhorn Command Palette\n"
        "- Press `Ctrl+O` to open a file, `Ctrl+S` to save\n"
        "- Press `Ctrl+B` to toggle Yggdrasil File Explorer\n"
        "- Press `Ctrl+`` to toggle the Helheim ConPTY Terminal\n"
        "- Vim mode is active by default (`i` to insert, `Esc` for Normal, `:q` to exit)\n");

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
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_editor) {
            return false;
        }
        Zep::ZepBuffer* buf = m_editor->GetFileBuffer(path);
        if (!buf) {
            return false;
        }
        m_editor->EnsureWindow(*buf);
        m_editor->RequestRefresh();
    }
    m_documentGeneration.fetch_add(1);
    Rwidget_focus(m_widget);
    Rwidget_invalidate(m_widget);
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

void ZepRavenBridge::setActiveBufferText(const std::string& text) {
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_editor) {
            if (auto* buf = m_editor->GetActiveBuffer()) {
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
    m_editor->SetDisplayRegion(Zep::NVec2f(0.0f, 0.0f), Zep::NVec2f(width, height));
    m_editor->Display();
    m_display->endFrame();
}

int ZepRavenBridge::handleEvent(const REvent* event) {
    int handled = R_FALSE;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_editor) {
            return R_FALSE;
        }

        const Zep::NVec2f pos(event->local_x, event->local_y);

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
            const uint32_t mods = mapModifiers(event->modifiers);
            if (mods & (Zep::ModifierKey::Ctrl | Zep::ModifierKey::Alt)) {
                break;
            }
            mode->AddKeyPress(event->codepoint, mods);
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
