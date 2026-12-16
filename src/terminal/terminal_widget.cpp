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
#else
#include <fcntl.h>
#include <pty.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <cstring>

namespace hela::terminal {

namespace {

void encodeUtf8(uint32_t cp, std::string& out) {
    if (cp == 0) {
        return;
    }
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

void resolveColor(const VTermScreen* screen, VTermColor col, float& r, float& g, float& b) {
    vterm_screen_convert_color_to_rgb(screen, &col);
    r = static_cast<float>(col.rgb.red) / 255.0f;
    g = static_cast<float>(col.rgb.green) / 255.0f;
    b = static_cast<float>(col.rgb.blue) / 255.0f;
}

VTermModifier mapVtModifiers(Ruint rMods) {
    int mods = VTERM_MOD_NONE;
    if (rMods & R_MOD_SHIFT) {
        mods |= VTERM_MOD_SHIFT;
    }
    if (rMods & R_MOD_ALT) {
        mods |= VTERM_MOD_ALT;
    }
    if (rMods & R_MOD_CTRL) {
        mods |= VTERM_MOD_CTRL;
    }
    return static_cast<VTermModifier>(mods);
}

VTermKey mapVtKey(RKey key) {
    switch (key) {
    case R_KEY_ENTER:
    case R_KEY_KP_ENTER:
        return VTERM_KEY_ENTER;
    case R_KEY_TAB:
        return VTERM_KEY_TAB;
    case R_KEY_BACKSPACE:
        return VTERM_KEY_BACKSPACE;
    case R_KEY_ESCAPE:
        return VTERM_KEY_ESCAPE;
    case R_KEY_UP:
        return VTERM_KEY_UP;
    case R_KEY_DOWN:
        return VTERM_KEY_DOWN;
    case R_KEY_LEFT:
        return VTERM_KEY_LEFT;
    case R_KEY_RIGHT:
        return VTERM_KEY_RIGHT;
    case R_KEY_INSERT:
        return VTERM_KEY_INS;
    case R_KEY_DELETE:
        return VTERM_KEY_DEL;
    case R_KEY_HOME:
        return VTERM_KEY_HOME;
    case R_KEY_END:
        return VTERM_KEY_END;
    case R_KEY_PAGE_UP:
        return VTERM_KEY_PAGEUP;
    case R_KEY_PAGE_DOWN:
        return VTERM_KEY_PAGEDOWN;
    default:
        if (key >= R_KEY_F1 && key <= R_KEY_F12) {
            return static_cast<VTermKey>(VTERM_KEY_FUNCTION(1 + (key - R_KEY_F1)));
        }
        return VTERM_KEY_NONE;
    }
}

} // namespace

struct TerminalWidget::Impl {
#ifdef _WIN32
    HPCON hPC = nullptr;
    HANDLE hPipeInWrite = INVALID_HANDLE_VALUE;
    HANDLE hPipeOutRead = INVALID_HANDLE_VALUE;
    HANDLE hProcess = INVALID_HANDLE_VALUE;
    HANDLE hThread = INVALID_HANDLE_VALUE;
#else
    int masterFd = -1;
    pid_t childPid = -1;
#endif
};

TerminalWidget::TerminalWidget()
    : m_font(Rfont_get_monospace())
    , m_impl(new Impl()) {
    m_vt = vterm_new(m_rows, m_cols);
    vterm_set_utf8(m_vt, 1);
    vterm_output_set_callback(m_vt, &TerminalWidget::onVtOutput, this);

    static const VTermScreenCallbacks kScreenCallbacks = {
        &TerminalWidget::onDamage,
        nullptr,
        &TerminalWidget::onMoveCursor,
        nullptr,
        nullptr,
        &TerminalWidget::onResize,
        &TerminalWidget::onSbPushLine,
        &TerminalWidget::onSbPopLine,
        nullptr,
    };

    m_screen = vterm_obtain_screen(m_vt);
    vterm_screen_enable_altscreen(m_screen, 1);
    vterm_screen_set_callbacks(m_screen, &kScreenCallbacks, this);

    VTermColor defaultFg{};
    VTermColor defaultBg{};
    vterm_color_rgb(&defaultFg, 204, 224, 240);
    vterm_color_rgb(&defaultBg, 11, 14, 19);
    vterm_state_set_default_colors(vterm_obtain_state(m_vt), &defaultFg, &defaultBg);
    vterm_screen_reset(m_screen, 1);

    m_widget = Rwidget_create(R_WIDGET_CUSTOM);
    Rwidget_set_focusable(m_widget, R_TRUE);
    Rcustom_set_paint_callback(m_widget, &TerminalWidget::onPaint, this);
    Rcustom_set_measure_callback(m_widget, &TerminalWidget::onMeasure, this);
    Rwidget_set_event_callback(m_widget, &TerminalWidget::onEvent, this);
}

TerminalWidget::~TerminalWidget() {
    stop();
    if (m_vt) {
        vterm_free(m_vt);
        m_vt = nullptr;
        m_screen = nullptr;
    }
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
            feedBytes(std::string_view(buf, bytesRead));
        }
        m_running.store(false);
    });

    return true;
#else
    if (m_running.load()) {
        return true;
    }
    struct winsize ws{};
    ws.ws_col = static_cast<unsigned short>(m_cols);
    ws.ws_row = static_cast<unsigned short>(m_rows);
    int masterFd = -1;
    pid_t pid = forkpty(&masterFd, nullptr, nullptr, &ws);
    if (pid < 0) {
        return false;
    }
    if (pid == 0) {
        if (!workingDir.empty()) {
            chdir(workingDir.c_str());
        }
        setenv("TERM", "xterm-256color", 1);
        const char* shell = getenv("SHELL");
        if (!shell) {
            shell = "/bin/sh";
        }
        execlp(shell, shell, nullptr);
        _exit(127);
    }
    m_impl->masterFd = masterFd;
    m_impl->childPid = pid;
    m_running.store(true);
    m_readThread = std::thread([this]() {
        char buf[4096];
        while (m_running.load()) {
            ssize_t n = read(m_impl->masterFd, buf, sizeof(buf));
            if (n <= 0) {
                break;
            }
            feedBytes(std::string_view(buf, static_cast<size_t>(n)));
        }
        m_running.store(false);
    });
    return true;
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
#else
    m_running.store(false);
    if (m_impl->masterFd >= 0) {
        close(m_impl->masterFd);
        m_impl->masterFd = -1;
    }
    if (m_readThread.joinable()) {
        m_readThread.join();
    }
    if (m_impl->childPid > 0) {
        kill(m_impl->childPid, SIGTERM);
        waitpid(m_impl->childPid, nullptr, 0);
        m_impl->childPid = -1;
    }
#endif
}

void TerminalWidget::feedBytes(std::string_view bytes) {
    if (bytes.empty()) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_vt) {
            vterm_input_write(m_vt, bytes.data(), bytes.size());
        }
    }
    m_dirty.store(true);
}

std::string TerminalWidget::readRowText(int row) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_screen || row < 0 || row >= m_rows) {
        return {};
    }

    std::string line;
    VTermScreenCell cell{};
    for (int col = 0; col < m_cols; ++col) {
        if (!vterm_screen_get_cell(m_screen, VTermPos{row, col}, &cell)) {
            continue;
        }
        if (cell.chars[0] == 0) {
            line.push_back(' ');
        } else {
            for (int i = 0; i < VTERM_MAX_CHARS_PER_CELL && cell.chars[i] != 0; ++i) {
                encodeUtf8(cell.chars[i], line);
            }
        }
    }
    while (!line.empty() && line.back() == ' ') {
        line.pop_back();
    }
    return line;
}

VTermPos TerminalWidget::cursorPos() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_cursorPos;
}

bool TerminalWidget::consumeDirty() {
    return m_dirty.exchange(false);
}

void TerminalWidget::onVtOutput(const char* s, size_t len, void* userData) {
    if (auto* self = static_cast<TerminalWidget*>(userData)) {
        self->sendInput(std::string(s, len));
    }
}

int TerminalWidget::onDamage(VTermRect /*rect*/, void* userData) {
    if (auto* self = static_cast<TerminalWidget*>(userData)) {
        self->m_dirty.store(true);
    }
    return 1;
}

int TerminalWidget::onMoveCursor(VTermPos pos, VTermPos /*oldpos*/, int visible, void* userData) {
    if (auto* self = static_cast<TerminalWidget*>(userData)) {
        self->m_cursorPos = pos;
        self->m_cursorVisible = (visible != 0);
        self->m_dirty.store(true);
    }
    return 1;
}

int TerminalWidget::onSbPushLine(int cols, const VTermScreenCell* cells, void* userData) {
    auto* self = static_cast<TerminalWidget*>(userData);
    if (!self || !cells || cols <= 0) {
        return 0;
    }
    ScrollbackLine line;
    line.reserve(static_cast<size_t>(cols));
    for (int i = 0; i < cols; ++i) {
        ScrollbackCell c{};
        std::memcpy(c.chars, cells[i].chars, sizeof(c.chars));
        c.width = cells[i].width;
        c.fg = cells[i].fg;
        c.bg = cells[i].bg;
        line.push_back(c);
    }
    self->m_scrollback.push_back(std::move(line));
    while (self->m_scrollback.size() > 1000) {
        self->m_scrollback.pop_front();
    }
    return 1;
}

int TerminalWidget::onSbPopLine(int cols, VTermScreenCell* cells, void* userData) {
    auto* self = static_cast<TerminalWidget*>(userData);
    if (!self || self->m_scrollback.empty() || !cells) {
        return 0;
    }
    const auto& line = self->m_scrollback.back();
    const int n = std::min(cols, static_cast<int>(line.size()));
    for (int i = 0; i < n; ++i) {
        std::memcpy(cells[i].chars, line[i].chars, sizeof(cells[i].chars));
        cells[i].width = static_cast<char>(line[i].width);
        cells[i].fg = line[i].fg;
        cells[i].bg = line[i].bg;
    }
    self->m_scrollback.pop_back();
    return 1;
}

int TerminalWidget::onResize(int rows, int cols, void* userData) {
    if (auto* self = static_cast<TerminalWidget*>(userData)) {
        self->m_rows = rows;
        self->m_cols = cols;
        self->m_dirty.store(true);
    }
    return 1;
}

void TerminalWidget::sendInput(const std::string& bytes) {
    if (bytes.empty()) {
        return;
    }
#ifdef _WIN32
    if (!m_running.load() || m_impl->hPipeInWrite == INVALID_HANDLE_VALUE) {
        return;
    }
    DWORD written = 0;
    WriteFile(m_impl->hPipeInWrite, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
#else
    if (!m_running.load() || m_impl->masterFd < 0) {
        return;
    }
    (void)write(m_impl->masterFd, bytes.data(), bytes.size());
#endif
}

void TerminalWidget::updatePtySize(int cols, int rows) {
    cols = std::clamp(cols, 20, 400);
    rows = std::clamp(rows, 4, 200);
    if (cols == m_cols && rows == m_rows) {
        return;
    }
    m_cols = cols;
    m_rows = rows;
    if (m_vt) {
        vterm_set_size(m_vt, m_rows, m_cols);
    }
#ifdef _WIN32
    if (m_impl->hPC) {
        COORD size{static_cast<SHORT>(m_cols), static_cast<SHORT>(m_rows)};
        ResizePseudoConsole(m_impl->hPC, size);
    }
#else
    if (m_impl->masterFd >= 0) {
        struct winsize ws{};
        ws.ws_col = static_cast<unsigned short>(m_cols);
        ws.ws_row = static_cast<unsigned short>(m_rows);
        ioctl(m_impl->masterFd, TIOCSWINSZ, &ws);
    }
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
    const int visRows = std::max(4, static_cast<int>((height - padY * 2.0f) / lineH));

    std::lock_guard<std::mutex> lock(m_mutex);
    updatePtySize(visCols, visRows);

    // Helheim abyssal terminal surface
    Rdraw_rect(painter, 0.0f, 0.0f, width, height, 0.0f, 0.043f, 0.055f, 0.075f, 0.96f);
    Rdraw_line(painter, 0.0f, 0.5f, width, 0.5f, 1.0f, 0.20f, 0.35f, 0.45f, 0.50f);
    Rdraw_push_clip_rect(painter, 0.0f, 0.0f, width, height);

    const int maxScroll = static_cast<int>(m_scrollback.size());
    m_scrollOffset = std::clamp(m_scrollOffset, 0, maxScroll);

    VTermScreenCell cell{};
    std::string glyph;
    glyph.reserve(8);

    for (int row = 0; row < visRows; ++row) {
        const float y = padY + static_cast<float>(row) * lineH;
        const int sbIndex = static_cast<int>(m_scrollback.size()) - m_scrollOffset + row;

        for (int col = 0; col < visCols; ++col) {
            VTermColor fg{};
            VTermColor bg{};
            uint32_t firstChar = 0;
            bool reverse = false;

            if (m_scrollOffset > 0 && sbIndex >= 0 && sbIndex < static_cast<int>(m_scrollback.size())) {
                const auto& sbLine = m_scrollback[static_cast<size_t>(sbIndex)];
                if (col < static_cast<int>(sbLine.size())) {
                    firstChar = sbLine[static_cast<size_t>(col)].chars[0];
                    fg = sbLine[static_cast<size_t>(col)].fg;
                    bg = sbLine[static_cast<size_t>(col)].bg;
                } else {
                    continue;
                }
            } else {
                const int screenRow = row - (m_scrollOffset > 0 ? m_scrollOffset : 0);
                if (screenRow < 0 || screenRow >= m_rows || !m_screen) {
                    continue;
                }
                if (!vterm_screen_get_cell(m_screen, VTermPos{screenRow, col}, &cell)) {
                    continue;
                }
                firstChar = cell.chars[0];
                fg = cell.fg;
                bg = cell.bg;
                reverse = (cell.attrs.reverse != 0);
            }

            if (reverse) {
                std::swap(fg, bg);
            }

            float br = 0.0f, bgC = 0.0f, bb = 0.0f;
            resolveColor(m_screen, bg, br, bgC, bb);
            if (reverse || std::abs(br - 0.043f) > 0.02f || std::abs(bgC - 0.055f) > 0.02f || std::abs(bb - 0.075f) > 0.02f) {
                Rdraw_rect(painter, padX + static_cast<float>(col) * charW, y, charW, lineH,
                           0.0f, br, bgC, bb, 1.0f);
            }

            if (firstChar != 0 && firstChar != ' ') {
                float fr = 0.8f, fgC = 0.88f, fb = 0.95f;
                resolveColor(m_screen, fg, fr, fgC, fb);
                glyph.clear();
                encodeUtf8(firstChar, glyph);
                Rdraw_text(painter, m_font, fontSize, padX + static_cast<float>(col) * charW, y,
                           glyph.c_str(), fr, fgC, fb, 1.0f);
            }
        }
    }

    if (m_scrollOffset == 0 && m_cursorVisible && Rwidget_is_focused(m_widget)) {
        const float cx = padX + static_cast<float>(m_cursorPos.col) * charW;
        const float cy = padY + static_cast<float>(m_cursorPos.row) * lineH;
        Rdraw_rect(painter, cx, cy, charW, lineH, 1.0f, 0.40f, 0.80f, 0.95f, 0.72f);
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
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_vt) {
            return R_FALSE;
        }
        const VTermModifier mods = mapVtModifiers(event->modifiers);
        const VTermKey vtKey = mapVtKey(event->key);
        if (vtKey != VTERM_KEY_NONE) {
            m_scrollOffset = 0;
            vterm_keyboard_key(m_vt, vtKey, mods);
            return R_TRUE;
        }
        if ((event->modifiers & R_MOD_CTRL) && event->key >= R_KEY_A && event->key <= R_KEY_Z) {
            m_scrollOffset = 0;
            const uint32_t ch = static_cast<uint32_t>('a' + (event->key - R_KEY_A));
            vterm_keyboard_unichar(m_vt, ch, mods);
            return R_TRUE;
        }
        return R_FALSE;
    }

    case R_EVENT_TEXT: {
        if (event->codepoint < 32 || (event->modifiers & (R_MOD_CTRL | R_MOD_ALT))) {
            return R_FALSE;
        }
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_vt) {
            m_scrollOffset = 0;
            vterm_keyboard_unichar(m_vt, event->codepoint, VTERM_MOD_NONE);
            return R_TRUE;
        }
        return R_FALSE;
    }

    default:
        return R_FALSE;
    }
}

} // namespace hela::terminal
