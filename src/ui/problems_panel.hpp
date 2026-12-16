#pragma once

#include "lsp/lsp_client.hpp"

#include <Raven.h>

#include <filesystem>
#include <string>

namespace hela::ui {

/// Problems panel (lives in the terminal pane): code diagnostics from the
/// language server (LSP publishDiagnostics). This is separate from the editor
/// notification journal, which records runtime/extension issues.
class ProblemsPanel {
public:
    ProblemsPanel();

    Rid widget() const { return m_root; }

    /// Forces the next refresh to rebuild even if the diagnostics key is unchanged.
    void invalidate() { m_lastKey.clear(); }

    /// Refreshes the list for the active file; cheap when nothing changed.
    void refresh(const std::vector<lsp::Diagnostic>& diagnostics,
                 const std::filesystem::path& activePath, bool lspRunning,
                 const std::string& lspNote, const std::string& serverName = {});

private:
    static void onRefreshClicked(Rid button, void* userData);

    Rid m_root = R_INVALID_ID;
    Rid m_summaryLabel = R_INVALID_ID;
    Rid m_scroll = R_INVALID_ID;
    Rid m_content = R_INVALID_ID;
    std::string m_lastKey;
    std::string m_lastPath;
    bool m_lastLspRunning = false;
    std::string m_lastLspNote;
};

} // namespace hela::ui
