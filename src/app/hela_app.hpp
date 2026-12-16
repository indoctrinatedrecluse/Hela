#pragma once

#include "core/config.hpp"
#include "git/git_service.hpp"
#include "lsp/lsp_client.hpp"
#include "search/workspace_index.hpp"
#include "syntax/tree_sitter_session.hpp"

#include <Raven.h>

#include <cstdint>
#include <filesystem>
#include <limits>
#include <memory>
#include <optional>
#include <string>

namespace hela {

class ContinuityBridge;
class ZepRavenBridge;

namespace terminal {
class TerminalWidget;
}
namespace script {
class LuaHost;
class RavenScriptHost;
}
namespace ui {
class CommandPalette;
class ContinuityPanel;
class GitStudioPanel;
class ParticleOverlay;
}

/// Top-level application shell owning the Raven window lifecycle, file explorer,
/// resizable panes, ConPTY terminal, particle overlay, command palette, and Zep bridge.
class HelaApp {
public:
    HelaApp();
    ~HelaApp();

    HelaApp(const HelaApp&) = delete;
    HelaApp& operator=(const HelaApp&) = delete;

    /// Initialize logger, load config, start Raven backend, and build the IDE layout.
    bool init();

    /// Run the main Raven frame/event loop until the window closes.
    int run();

    /// Tear down subsystems and shut down Raven cleanly.
    void shutdown();

private:
    void buildMenuBar(Rid rootVBox);
    void openFileDialog();
    void openFolderDialog();
    void saveFile();
    void saveFileAsDialog();
    void toggleExplorer();
    void toggleTerminal();
    void toggleParticles();
    void toggleEditorMode();
    void reloadPlugins();
    void openCommandPalette();
    void openAbout();
    void setWorkspaceDirectory(const std::filesystem::path& dir);
    void updateStatusBar();
    void syncContinuity();
    void checkpointContinuity();
    void restoreRecoveredNote();

    bool m_initialized = false;
    bool m_explorerVisible = true;
    bool m_terminalVisible = true;

    HelaConfig m_config;
    std::filesystem::path m_workspaceDir;
    git::GitService m_git;
    search::WorkspaceIndex m_workspaceIndex;
    syntax::TreeSitterSession m_treeSitter;
    lsp::LspClient m_lsp;

    Rid m_window = R_INVALID_ID;
    Rid m_explorerPane = R_INVALID_ID;
    Rid m_fileBrowser = R_INVALID_ID;
    Rid m_terminalPane = R_INVALID_ID;
    Rid m_statusLabel = R_INVALID_ID;

    std::unique_ptr<ZepRavenBridge> m_bridge;
    std::unique_ptr<ContinuityBridge> m_continuity;
    uint64_t m_lastContinuityGeneration = std::numeric_limits<uint64_t>::max();
    std::optional<size_t> m_lastContinuityCaret;
    std::string m_lastContinuityStatusBar;
    std::unique_ptr<terminal::TerminalWidget> m_terminal;
    std::unique_ptr<script::LuaHost> m_lua;
    std::unique_ptr<script::RavenScriptHost> m_ravenScript;
    std::unique_ptr<ui::ParticleOverlay> m_particles;
    std::unique_ptr<ui::CommandPalette> m_palette;
    std::unique_ptr<ui::ContinuityPanel> m_continuityPanel;
    std::unique_ptr<ui::GitStudioPanel> m_gitStudio;
};

} // namespace hela
