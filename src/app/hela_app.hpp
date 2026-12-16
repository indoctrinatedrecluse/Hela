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

namespace ext {
class ExtensionManager;
}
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
class ExtensionsPanel;
class GitStudioPanel;
class NotificationsPanel;
class PaneSplitter;
class ParticleOverlay;
class ProblemsPanel;
}

/// Top-level application shell owning the Raven window lifecycle, constrained pane
/// layout, file explorer, ConPTY terminal, Problems/Notifications/Extensions panels,
/// particle overlay, command palette, and Zep bridge.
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
    void openPath(const std::filesystem::path& path);
    void toggleExplorer();
    void toggleTerminal();
    void toggleParticles();
    void toggleEditorMode();
    void reloadPlugins();
    void reloadExtensions();
    void rescanCompilers();
    void clearNotifications();
    void showProblemsPanel();
    void showNotificationsPanel();
    void showExtensionsPanel();
    void showBottomTab(Rid content);
    void openCommandPalette();
    void openAbout();
    void setWorkspaceDirectory(const std::filesystem::path& dir);
    void updateStatusBar();
    void updateNotificationStatus();
    void syncContinuity();
    void checkpointContinuity();
    void restoreRecoveredNote();
    void refreshProblems(bool force = false);

    static void onFrame(double deltaSeconds, void* userData);
    static void onRavenError(RError code, RSeverity severity, const char* detail);
    static void onLeftTabChanged(Rid tabView, int index, void* userData);
    static void onBottomTabChanged(Rid tabView, int index, void* userData);

    void frameTick(double deltaSeconds);

    bool m_initialized = false;
    bool m_explorerVisible = true;
    bool m_terminalVisible = true;

    HelaConfig m_config;
    std::filesystem::path m_workspaceDir;
    git::GitService m_git;
    search::WorkspaceIndex m_workspaceIndex;
    syntax::TreeSitterSession m_treeSitter;
    lsp::LspClient m_lsp;
    std::string m_lspToolNote;

    Rid m_window = R_INVALID_ID;
    Rid m_explorerPane = R_INVALID_ID;
    Rid m_fileBrowser = R_INVALID_ID;
    Rid m_terminalPane = R_INVALID_ID;
    Rid m_statusLabel = R_INVALID_ID;
    Rid m_notifyLabel = R_INVALID_ID;
    Rid m_terminalTab = R_INVALID_ID;

    std::unique_ptr<ui::PaneSplitter> m_mainSplitter;
    std::unique_ptr<ui::PaneSplitter> m_rightSplitter;

    std::unique_ptr<ext::ExtensionManager> m_extensions;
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
    std::unique_ptr<ui::ExtensionsPanel> m_extensionsPanel;
    std::unique_ptr<ui::NotificationsPanel> m_notificationsPanel;
    std::unique_ptr<ui::ProblemsPanel> m_problemsPanel;

    uint64_t m_lastNotificationGen = std::numeric_limits<uint64_t>::max();
    uint64_t m_lastExtensionGen = std::numeric_limits<uint64_t>::max();
    uint64_t m_frameCounter = 0;
    std::string m_lastStatusActivePath;
};

} // namespace hela
