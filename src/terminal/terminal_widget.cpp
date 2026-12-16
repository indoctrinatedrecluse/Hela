#include "terminal/terminal_widget.hpp"
#include "core/logger.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <algorithm>
#include <cstring>

namespace hela::terminal {

struct TerminalWidget::Impl {
#ifdef _WIN32
    HPCON hPC = nullptr;
    HANDLE hPipeInWrite = INVALID_HANDLE_VALUE;
    HANDLE hPipeOutRead = INVALID_HANDLE_VALUE;
    HANDLE hProcess = INVALID_HANDLE_VALUE;
    HANDLE hThread = INVALID_HANDLE_VALUE;
#endif
};

TerminalWidget::TerminalWidget()
    : m_font(Rfont_get_monospace())
    , m_impl(new Impl()) {
    m_lines.emplace_back("Helheim Terminal (ConPTY)");

    m_widget = Rwidget_create(R_WIDGET_CUSTOM);
    Rwidget_set_focusable(m_widget, R_TRUE);
    Rcustom_set_paint_callback(m_widget, &TerminalWidget::onPaint, this);
    Rcustom_set_measure_callback(m_widget, &TerminalWidget::onMeasure, this);
    Rwidget_set_event_callback(m_widget, &TerminalWidget::onEvent, this);
}

TerminalWidget::~TerminalWidget() {
    stop();
    delete m_impl;
    m_impl = nullptr;
}

bool TerminalWidget::start(const std::string& workingDir) {
#ifdef _WIN32
    if (m_running.load()) {
        return true;
    }

    HANDLE hPipeInRead = INVALID_HANDLE_VALUE;
    HANDLE hPipeOutWrite = INVALID_HANDLE_VALUE;
    if (!CreatePipe(&hPipeInRead, &m_impl->hPipeInWrite, nullptr, 0) ||
        !CreatePipe(&m_impl->hPipeOutRead, &hPipeOutWrite, nullptr, 0)) {
        logger()->error("ConPTY: CreatePipe failed");
        return false;
    }

    COORD size{static_cast<SHORT>(m_cols), static_cast<SHORT>(m_rows)};
    HRESULT hr = CreatePseudoConsole(size, hPipeInRead, hPipeOutWrite, 0, &m_impl->hPC);
    CloseHandle(hPipeInRead);
    CloseHandle(hPipeOutWrite);
    if (FAILED(hr)) {
        logger()->error("ConPTY: CreatePseudoConsole failed (0x{:08x})", static_cast<uint32_t>(hr));
        return false;
    }

    SIZE_T attrSize = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &attrSize);
    auto* attrList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(HeapAlloc(GetProcessHeap(), 0, attrSize));
    if (!attrList || !InitializeProcThreadAttributeList(attrList, 1, 0, &attrSize)) {
        if (attrList) {
            HeapFree(GetProcessHeap(), 0, attrList);
        }
        return false;
    }

    UpdateProcThreadAttribute(
        attrList, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE,
        m_impl->hPC, sizeof(HPCON), nullptr, nullptr);

    STARTUPINFOEXA si{};
    si.StartupInfo.cb = sizeof(STARTUPINFOEXA);
    si.lpAttributeList = attrList;

    PROCESS_INFORMATION pi{};
    char cmdLine[] = "powershell.exe -NoLogo";
    const char* cwd = workingDir.empty() ? nullptr : workingDir.c_str();
    BOOL ok = CreateProcessA(
        nullptr, cmdLine, nullptr, nullptr, FALSE,
        EXTENDED_STARTUPINFO_PRESENT, nullptr, cwd,
        &si.StartupInfo, &pi);

    DeleteProcThreadAttributeList(attrList);
    HeapFree(GetProcessHeap(), 0, attrList);

    if (!ok) {
        logger()->error("ConPTY: CreateProcessA failed ({})", GetLastError());
        return false;
    }

    m_impl->hProcess = pi.hProcess;
    m_impl->hThread = pi.hThread;
    m_running.store(true);

    m_readThread = std::thread([this]() {
        char buf[4096];
        DWORD bytesRead = 0;
        while (m_running.load()) {
            if (!ReadFile(m_impl->hPipeOutRead, buf, sizeof(buf), &bytesRead, nullptr) || bytesRead == 0) {
                break;
            }
            appendOutput(std::string(buf, bytesRead));
        }
        m_running.store(false);
    });

    return true;
#else
    (void)workingDir;
    return false;
#endif
}

void TerminalWidget::stop() {
#ifdef _WIN32
    m_running.store(false);
    if (m_impl->hPC) {
        ClosePseudoConsole(m_impl->hPC);
        m_impl->hPC = nullptr;
    }
    if (m_impl->hPipeInWrite != INVALID_HANDLE_VALUE) {
        CloseHandle(m_impl->hPipeInWrite);
        m_impl->hPipeInWrite = INVALID_HANDLE_VALUE;
    }
    if (m_impl->hPipeOutRead != INVALID_HANDLE_VALUE) {
        CloseHandle(m_impl->hPipeOutRead);
        m_impl->hPipeOutRead = INVALID_HANDLE_VALUE;
    }
    if (m_readThread.joinable()) {
        m_readThread.join();
    }
    if (m_impl->hProcess != INVALID_HANDLE_VALUE) {
        TerminateProcess(m_impl->hProcess, 0);
        CloseHandle(m_impl->hProcess);
        m_impl->hProcess = INVALID_HANDLE_VALUE;
    }
    if (m_impl->hThread != INVALID_HANDLE_VALUE) {
        CloseHandle(m_impl->hThread);
        m_impl->hThread = INVALID_HANDLE_VALUE;
    }
#endif
}

bool TerminalWidget::consumeDirty() {
    return m_dirty.exchange(false);
}

void TerminalWidget::appendOutput(const std::string& chunk) {
    std::lock_guard<std::mutex> lock(m_mutex);
    for (size_t i = 0; i < chunk.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(chunk[i]);
        if (m_inOsc) {
            if (c == 0x07) {
                m_inOsc = false;
            } else if (c == 0x1B && i + 1 < chunk.size() && chunk[i + 1] == '\\') {
                m_inOsc = false;
                ++i;
            }
            continue;
        }
        if (m_inEscape) {
            if (c == ']') {
                m_inOsc = true;
                m_inEscape = false;
            } else if ((c >= '@' && c <= '~') && c != '[') {
                m_inEscape = false;
            }
            continue;
        }
        if (c == 0x1B) {
            m_inEscape = true;
            continue;
        }
        if (c == '\r') {
            m_partialLine.clear();
            continue;
        }
        if (c == '\n') {
            m_lines.push_back(std::move(m_partialLine));
            m_partialLine.clear();
            while (m_lines.size() > 500) {
                m_lines.pop_front();
            }
            m_scrollOffset = 0;
            continue;
        }
        if (c == '\b') {
            if (!m_partialLine.empty()) {
                m_partialLine.pop_back();
            }
            continue;
        }
        if (c >= 32 || c == '\t') {
            m_partialLine.push_back(static_cast<char>(c));
        }
    }
    m_dirty.store(true);
}

void TerminalWidget::sendInput(const std::string& bytes) {
#ifdef _WIN32
    if (!m_running.load() || m_impl->hPipeInWrite == INVALID_HANDLE_VALUE || bytes.empty()) {
        return;
    }
    DWORD written = 0;
    WriteFile(m_impl->hPipeInWrite, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
#else
    (void)bytes;
#endif
}

void TerminalWidget::updatePtySize(int cols, int rows) {
#ifdef _WIN32
    cols = std::clamp(cols, 20, 400);
    rows = std::clamp(rows, 4, 200);
    if (cols == m_cols && rows == m_rows) {
        return;
    }
    m_cols = cols;
    m_rows = rows;
    if (m_impl->hPC) {
        COORD size{static_cast<SHORT>(m_cols), static_cast<SHORT>(m_rows)};
        ResizePseudoConsole(m_impl->hPC, size);
    }
#else
    (void)cols;
    (void)rows;
#endif
}

void TerminalWidget::onPaint(Rid /*widget*/, RPainter* painter, float width, float height, void* userData) {
    if (auto* self = static_cast<TerminalWidget*>(userData)) {
        self->handlePaint(painter, width, height);
    }
}

void TerminalWidget::onMeasure(Rid /*widget*/, float* width, float* height, void* /*userData*/) {
    if (width) {
        *width = 600.0f;
    }
    if (height) {
        *height = 200.0f;
    }
}

int TerminalWidget::onEvent(Rid /*widget*/, const REvent* event, void* userData) {
    auto* self = static_cast<TerminalWidget*>(userData);
    return (self && event) ? self->handleEvent(event) : R_FALSE;
}

void TerminalWidget::handlePaint(RPainter* painter, float width, float height) {
    if (!painter || width <= 0.0f || height <= 0.0f) {
        return;
    }

    const float fontSize = 14.0f;
    float charW = 8.0f;
    float lineH = 18.0f;
    Rfont_measure_text(m_font, fontSize, "M", &charW, &lineH);
    if (charW <= 0.0f) {
        charW = 8.0f;
    }
    if (lineH <= 0.0f) {
        lineH = 18.0f;
    }

    const float padX = 10.0f;
    const float padY = 8.0f;
    const int visCols = std::max(20, static_cast<int>((width - padX * 2.0f) / charW));
    const int visRows = std::max(2, static_cast<int>((height - padY * 2.0f) / lineH));
    updatePtySize(visCols, visRows);

    // Helheim abyssal terminal surface
    Rdraw_rect(painter, 0.0f, 0.0f, width, height, 0.0f, 0.045f, 0.055f, 0.075f, 0.96f);
    Rdraw_line(painter, 0.0f, 0.5f, width, 0.5f, 1.0f, 0.20f, 0.35f, 0.45f, 0.50f);
    Rdraw_push_clip_rect(painter, 0.0f, 0.0f, width, height);

    std::lock_guard<std::mutex> lock(m_mutex);
    const int totalLines = static_cast<int>(m_lines.size()) + 1;
    const int maxScroll = std::max(0, totalLines - visRows);
    m_scrollOffset = std::clamp(m_scrollOffset, 0, maxScroll);

    const int endIdx = std::max(0, totalLines - m_scrollOffset);
    const int startIdx = std::max(0, endIdx - visRows);

    float y = padY;
    for (int idx = startIdx; idx < endIdx; ++idx) {
        const std::string& line = (idx < static_cast<int>(m_lines.size())) ? m_lines[idx] : m_partialLine;
        if (!line.empty()) {
            Rdraw_text(painter, m_font, fontSize, padX, y, line.c_str(), 0.78f, 0.88f, 0.95f, 1.0f);
        }
        if (idx == totalLines - 1 && Rwidget_is_focused(m_widget)) {
            float cursorW = 0.0f;
            float cursorH = 0.0f;
            if (!m_partialLine.empty()) {
                Rfont_measure_text(m_font, fontSize, m_partialLine.c_str(), &cursorW, &cursorH);
            }
            Rdraw_rect(painter, padX + cursorW, y, charW, lineH, 1.0f, 0.40f, 0.80f, 0.95f, 0.75f);
        }
        y += lineH;
    }

    Rdraw_pop_clip_rect(painter);
}

int TerminalWidget::handleEvent(const REvent* event) {
    switch (event->type) {
    case R_EVENT_MOUSE_DOWN:
        Rwidget_focus(m_widget);
        Rwidget_invalidate(m_widget);
        return R_TRUE;

    case R_EVENT_MOUSE_WHEEL: {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_scrollOffset = std::max(0, m_scrollOffset + static_cast<int>(event->wheel_y * 3.0f));
        Rwidget_invalidate(m_widget);
        return R_TRUE;
    }

    case R_EVENT_KEY_DOWN: {
        if (event->modifiers & R_MOD_CTRL) {
            if (event->key >= R_KEY_A && event->key <= R_KEY_Z) {
                char ctrlChar = static_cast<char>(1 + (event->key - R_KEY_A));
                sendInput(std::string(1, ctrlChar));
                return R_TRUE;
            }
        }
        switch (event->key) {
        case R_KEY_ENTER:
        case R_KEY_KP_ENTER:
            sendInput("\r");
            return R_TRUE;
        case R_KEY_BACKSPACE:
            sendInput("\b");
            return R_TRUE;
        case R_KEY_TAB:
            sendInput("\t");
            return R_TRUE;
        case R_KEY_ESCAPE:
            sendInput("\x1b");
            return R_TRUE;
        case R_KEY_UP:
            sendInput("\x1b[A");
            return R_TRUE;
        case R_KEY_DOWN:
            sendInput("\x1b[B");
            return R_TRUE;
        case R_KEY_RIGHT:
            sendInput("\x1b[C");
            return R_TRUE;
        case R_KEY_LEFT:
            sendInput("\x1b[D");
            return R_TRUE;
        default:
            return R_FALSE;
        }
    }

    case R_EVENT_TEXT: {
        if (event->codepoint < 32 || (event->modifiers & (R_MOD_CTRL | R_MOD_ALT))) {
            return R_FALSE;
        }
        if (event->codepoint < 0x80) {
            sendInput(std::string(1, static_cast<char>(event->codepoint)));
        }
        return R_TRUE;
    }

    default:
        return R_FALSE;
    }
}

} // namespace hela::terminal
