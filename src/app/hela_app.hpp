#pragma once

#include "ai/ai_settings.hpp"
#include "core/config.hpp"
#include "git/git_service.hpp"
#include "lsp/lsp_manager.hpp"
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
namespace update {
class UpdateService;
}
namespace ui {
class AiChatPanel;
class AiSettingsDialog;
class AntigravityPanel;
class CommandPalette;
class CompletionDialog;
class ContinuityPanel;
class ExtensionsDialog;
class ExtensionsPanel;
class FindReplaceDialog;
class GitStudioPanel;
class GotoLineDialog;
class NotificationsPanel;
class PaneSplitter;
class ParticleOverlay;
class BackdropLayer;
class ProblemsPanel;
class UpdateDialog;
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
    /// Cycle the app-canvas backdrop mood (Obsidian -> plain -> cinematic -> gilded).
    void cycleBackground();
    /// Push the configured backdrop mood to the backdrop, particles and editor alpha.
    void applyBackgroundMode();
    void toggleEditorMode();
    void reloadPlugins();
    void reloadExtensions();
    void rescanCompilers();
    void clearNotifications();
    void showProblemsPanel();
    void showNotificationsPanel();
    void showExtensionsPanel();
    void showExtensionsModal();
    void showAIChatPanel();
    void showAIProviderSettings();
    void showAntigravityPanel();
    void showBottomTab(Rid content);
    void openCommandPalette();
    void openAbout();
    void openUpdateDialog();
    void openPantheon();
    void openFindReplace(bool replaceMode);
    void openGotoLine();
    void openSnippetsAndCompletions();
    void applyLanguageSupport();
    void openLanguageServerForActiveFile();
    bool expandSnippetPrefixAtCursor();
    bool handleGlobalShortcut(uint32_t key, uint32_t modifiers);
    void setWorkspaceDirectory(const std::filesystem::path& dir);
    void updateStatusBar();
    void updateNotificationStatus();
    /// Toggle the bell-icon notification center flyout anchored above the status bar.
    void toggleNotificationCenter();
    /// Lazily build the reusable popup content (a raised card holding a NotificationsPanel).
    void ensureNotificationPopup();
    void syncContinuity();
    void checkpointContinuity();
    void undoContinuityRevision();
    void redoContinuityRevision();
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
    bool m_hadOpenDialog = false;

    HelaConfig m_config;
    std::filesystem::path m_workspaceDir;
    git::GitService m_git;
    search::WorkspaceIndex m_workspaceIndex;
    syntax::TreeSitterSession m_treeSitter;
    lsp::LspManager m_lsp;

    // Completion / snippet insertion context captured when Mimir opens.
    size_t m_completionOffset = 0;
    size_t m_completionWordLength = 0;
    int m_completionLine = 0;
    int m_completionChar = 0;
    std::string m_completionLanguage;
    uint64_t m_completionRequest = 0;
    uint64_t m_lastSyncedDocGen = std::numeric_limits<uint64_t>::max();
    uint64_t m_lastObservedDocGen = std::numeric_limits<uint64_t>::max();
    int m_lspIdleFrames = 0;
    uint64_t m_lastSyntaxGen = std::numeric_limits<uint64_t>::max();

    Rid m_window = R_INVALID_ID;
    Rid m_explorerPane = R_INVALID_ID;
    Rid m_fileBrowser = R_INVALID_ID;
    Rid m_terminalPane = R_INVALID_ID;
    Rid m_statusLabel = R_INVALID_ID;
    Rid m_notifyLabel = R_INVALID_ID;
    Rid m_notifyBell = R_INVALID_ID;
    Rid m_notifyPopup = R_INVALID_ID;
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
    std::unique_ptr<ui::BackdropLayer> m_backdrop;
    Rid m_backdropButton = R_INVALID_ID;
    int m_backgroundMode = 0;
    std::unique_ptr<ui::CommandPalette> m_palette;
    std::unique_ptr<ui::ContinuityPanel> m_continuityPanel;
    std::unique_ptr<ui::GitStudioPanel> m_gitStudio;
    std::unique_ptr<ui::ExtensionsPanel> m_extensionsPanel;
    std::unique_ptr<ui::NotificationsPanel> m_notificationsPanel;
    std::unique_ptr<ui::NotificationsPanel> m_notifyPopupPanel;
    std::unique_ptr<ui::ProblemsPanel> m_problemsPanel;
    std::unique_ptr<ui::AiChatPanel> m_aiChatPanel;
    std::unique_ptr<ui::AiSettingsDialog> m_aiSettingsDialog;
    std::unique_ptr<ui::AntigravityPanel> m_antigravityPanel;
    std::unique_ptr<ai::SettingsStore> m_aiSettingsStore;
    ai::Settings m_aiSettings;
    std::unique_ptr<ui::ExtensionsDialog> m_extensionsDialog;
    std::unique_ptr<ui::CompletionDialog> m_completion;
    std::unique_ptr<ui::FindReplaceDialog> m_findReplace;
    std::unique_ptr<ui::GotoLineDialog> m_gotoLine;
    std::unique_ptr<update::UpdateService> m_updater;
    std::unique_ptr<ui::UpdateDialog> m_updateDialog;

    uint64_t m_lastNotificationGen = std::numeric_limits<uint64_t>::max();
    uint64_t m_lastExtensionGen = std::numeric_limits<uint64_t>::max();
    uint64_t m_frameCounter = 0;
    int m_lastStatusLine = -1;
    int m_lastStatusColumn = -1;
    int m_lastStatusFontStep = -1;
    std::string m_lastStatusActivePath;
};

} // namespace hela
