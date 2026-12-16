#pragma once

#include <Raven.h>
#include <vterm.h>

#include <atomic>
#include <deque>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace hela::terminal {

/// Embedded VT100/xterm terminal powered by `libvterm` + Windows ConPTY (or POSIX `forkpty`),
/// rendered inside a Raven `R_WIDGET_CUSTOM` widget.
class TerminalWidget {
public:
    TerminalWidget();
    ~TerminalWidget();

    TerminalWidget(const TerminalWidget&) = delete;
    TerminalWidget& operator=(const TerminalWidget&) = delete;

    Rid widget() const { return m_widget; }

    /// Start the shell process in `workingDir` if not already running.
    bool start(const std::string& workingDir);
    void stop();

    /// Feed raw VT/ANSI bytes into `libvterm` (used by PTY reader and headless tests).
    void feedBytes(std::string_view bytes);

    /// Read a rendered row as UTF-8 text from the active `libvterm` screen.
    std::string readRowText(int row) const;

    /// Current cursor position reported by `libvterm`.
    VTermPos cursorPos() const;

    /// Returns true if new output arrived since last check (and clears dirty flag).
    bool consumeDirty();

private:
    struct ScrollbackCell {
        uint32_t chars[VTERM_MAX_CHARS_PER_CELL]{};
        int width = 1;
        VTermColor fg{};
        VTermColor bg{};
    };
    using ScrollbackLine = std::vector<ScrollbackCell>;

    static void onPaint(Rid widget, RPainter* painter, float width, float height, void* userData);
    static void onMeasure(Rid widget, float* width, float* height, void* userData);
    static int onEvent(Rid widget, const REvent* event, void* userData);

    static void onVtOutput(const char* s, size_t len, void* userData);
    static int onDamage(VTermRect rect, void* userData);
    static int onMoveCursor(VTermPos pos, VTermPos oldpos, int visible, void* userData);
    static int onSbPushLine(int cols, const VTermScreenCell* cells, void* userData);
    static int onSbPopLine(int cols, VTermScreenCell* cells, void* userData);
    static int onResize(int rows, int cols, void* userData);

    void handlePaint(RPainter* painter, float width, float height);
    int handleEvent(const REvent* event);
    void sendInput(const std::string& bytes);
    void updatePtySize(int cols, int rows);

    Rid m_widget = R_INVALID_ID;
    Rid m_font = R_INVALID_ID;

    mutable std::mutex m_mutex;
    VTerm* m_vt = nullptr;
    VTermScreen* m_screen = nullptr;
    VTermPos m_cursorPos{0, 0};
    bool m_cursorVisible = true;
    std::deque<ScrollbackLine> m_scrollback;
    int m_scrollOffset = 0;

    std::atomic<bool> m_dirty{false};
    std::atomic<bool> m_running{false};
    std::thread m_readThread;

    int m_cols = 100;
    int m_rows = 24;

    struct Impl;
    Impl* m_impl = nullptr;
};

} // namespace hela::terminal
