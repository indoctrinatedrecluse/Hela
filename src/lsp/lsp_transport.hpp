#pragma once

#include <asio/executor_work_guard.hpp>
#include <asio/io_context.hpp>

#include <functional>
#include <thread>

namespace hela::lsp {

/// Background Asio event loop for non-blocking LSP I/O and async editor tasks.
class LspTransport {
public:
    LspTransport();
    ~LspTransport();

    LspTransport(const LspTransport&) = delete;
    LspTransport& operator=(const LspTransport&) = delete;

    void start();
    void stop();
    void post(std::function<void()> task);

    bool isRunning() const { return m_thread.joinable(); }

private:
    asio::io_context m_io;
    asio::executor_work_guard<asio::io_context::executor_type> m_workGuard;
    std::thread m_thread;
};

} // namespace hela::lsp
