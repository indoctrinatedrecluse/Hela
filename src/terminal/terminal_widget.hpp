#pragma once

#include <Raven.h>

#include <atomic>
#include <deque>
#include <mutex>
#include <string>
#include <thread>

namespace hela::terminal {

/// Embedded ConPTY (Windows) terminal rendered inside a Raven custom widget.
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

    /// Returns true if new output arrived since last check (and clears dirty flag).
    bool consumeDirty();

private:
    static void onPaint(Rid widget, RPainter* painter, float width, float height, void* userData);
    static void onMeasure(Rid widget, float* width, float* height, void* userData);
    static int onEvent(Rid widget, const REvent* event, void* userData);

    void handlePaint(RPainter* painter, float width, float height);
    int handleEvent(const REvent* event);
    void appendOutput(const std::string& chunk);
    void sendInput(const std::string& bytes);
    void updatePtySize(int cols, int rows);

    Rid m_widget = R_INVALID_ID;
    Rid m_font = R_INVALID_ID;

    std::mutex m_mutex;
    std::deque<std::string> m_lines;
    std::string m_partialLine;
    int m_scrollOffset = 0;
    bool m_inEscape = false;
    bool m_inOsc = false;

    std::atomic<bool> m_dirty{false};
    std::atomic<bool> m_running{false};
    std::thread m_readThread;

    int m_cols = 100;
    int m_rows = 24;

    struct Impl;
    Impl* m_impl = nullptr;
};

} // namespace hela::terminal
