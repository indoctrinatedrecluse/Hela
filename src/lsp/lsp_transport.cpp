#include "lsp/lsp_transport.hpp"

#include <asio/post.hpp>

namespace hela::lsp {

LspTransport::LspTransport()
    : m_workGuard(asio::make_work_guard(m_io)) {}

LspTransport::~LspTransport() {
    stop();
}

void LspTransport::start() {
    if (m_thread.joinable()) {
        return;
    }
    m_thread = std::thread([this]() {
        m_io.run();
    });
}

void LspTransport::stop() {
    m_workGuard.reset();
    m_io.stop();
    if (m_thread.joinable()) {
        m_thread.join();
    }
}

void LspTransport::post(std::function<void()> task) {
    asio::post(m_io, std::move(task));
}

} // namespace hela::lsp
