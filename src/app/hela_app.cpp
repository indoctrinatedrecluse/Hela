#include "app/hela_app.hpp"
#include "bridge/continuity_bridge.hpp"
#include "bridge/zep_raven_bridge.hpp"
#include "ai/ai_settings.hpp"
#include "ai/chat_store.hpp"
#include "core/logger.hpp"
#include "core/notifications.hpp"
#include "core/version.hpp"
#include "editor/snippet_engine.hpp"
#include "extensions/compiler_detector.hpp"
#include "extensions/extension_manager.hpp"
#include "script/lua_host.hpp"
#include "script/raven_script_host.hpp"
#include "search/project_search.hpp"
#include "terminal/terminal_widget.hpp"
#include "ui/about_dialog.hpp"
#include "ui/ai_chat_panel.hpp"
#include "ui/ai_settings_dialog.hpp"
#include "ui/antigravity_panel.hpp"
#include "ui/command_palette.hpp"
#include "ui/completion_dialog.hpp"
#include "ui/continuity_panel.hpp"
#include "ui/editor_dialogs.hpp"
#include "ui/extensions_dialog.hpp"
#include "ui/extensions_panel.hpp"
#include "ui/git_studio_panel.hpp"
#include "ui/notifications_panel.hpp"
#include "ui/pane_splitter.hpp"
#include "ui/pantheon_dialog.hpp"
#include "ui/particle_overlay.hpp"
#include "ui/backdrop_layer.hpp"
#include "ui/problems_panel.hpp"
#include "ui/theme.hpp"
#include "ui/ui_utils.hpp"
#include "ui/update_dialog.hpp"
#include "update/update_service.hpp"

#include <Raven.h>

#include <filesystem>
#include <string>
#include <vector>

extern "C" const TSLanguage* tree_sitter_cpp();

namespace hela {

namespace {

// Pane indices and baseline proportions. The editor owns the majority of the
// window (sidebar 20% / editor column 80%; editor 76% / bottom pane 24%) and
// every pane may be dragged only within +/-30% of its baseline share.
constexpr size_t kMainSidebarPane = 0;
constexpr size_t kRightBottomPane = 1;
constexpr float kPaneTolerance = 0.30f;

// Tab indices in the bottom tab view: Terminal | Problems | Notifications | Extensions.
constexpr int kBottomTabTerminal = 0;

std::string joinItems(const std::vector<std::string>& items, const std::string& separator) {
    std::string out;
    for (size_t i = 0; i < items.size(); ++i) {
        if (i > 0) {
            out += separator;
        }
        out += items[i];
    }
    return out;
}

} // namespace

void HelaApp::showAIChatPanel() {
    if (m_aiChatPanel) {
        showBottomTab(m_aiChatPanel->widget());
    }
}

void HelaApp::showAIProviderSettings() {
    if (m_aiSettingsDialog) {
        m_aiSettingsDialog->open(m_window);
    }
}

void HelaApp::showAntigravityPanel() {
    if (m_antigravityPanel) {
        showBottomTab(m_antigravityPanel->widget());
    }
}

HelaApp::HelaApp() = default;

HelaApp::~HelaApp() {
    shutdown();
}

bool HelaApp::init() {
    if (m_initialized) {
        return true;
    }

    initLogger();
    m_lastContinuityGeneration = std::numeric_limits<uint64_t>::max();
    m_workspaceDir = std::filesystem::current_path();
    m_config = HelaConfig::loadFromFile(m_workspaceDir / "hela.toml");
    logger()->info("Starting Hela ({}x{}, fontSize={}, vimMode={}, theme={})",
                   m_config.windowWidth, m_config.windowHeight,
                   m_config.fontSize, m_config.vimMode, m_config.theme);

    // Extension manager + compiler detection start before the UI so language
    // panels can bind to the first snapshot immediately.
    m_extensions = std::make_unique<ext::ExtensionManager>();
    m_extensions->init(m_config, m_workspaceDir);

    // Start every session with a fresh notification journal: it auto-clears on startup
    // and logs anew from here (the journal is in-memory, so nothing stale carries over).
    notifications().clear();
    Rerror_set_callback(&HelaApp::onRavenError);
    Rinit(R_BACKEND_VULKAN);
    ui::applyHelaTheme();

    m_window = Rwindow_create(
        "HELA — Ruler of Helheim", m_config.windowWidth, m_config.windowHeight, R_WINDOW_DEFAULT);
    Rwindow_set_icon(m_window, nullptr, 0, 0);

    m_aiSettingsStore = std::make_unique<ai::SettingsStore>(
        ai::ChatStore::defaultDataRoot().string());
    std::string aiSettingsError;
    if (!m_aiSettingsStore->load(m_aiSettings, aiSettingsError)) {
        logger()->warn("AI settings could not be loaded: {}", aiSettingsError);
    }

    // Root overlay: layer 0 = app-canvas backdrop, layer 1 = IDE shell, layer 2 = particles
    Rid rootOverlay = Rwidget_create(R_WIDGET_OVERLAY);

    // The backdrop is the FIRST (bottom) child, painted behind the whole shell. Every one
    // of its widgets is hit-test transparent, so it can never steal focus or clicks.
    m_backdrop = std::make_unique<ui::BackdropLayer>(m_window);
    m_backdrop->setVideoPath(m_config.backgroundVideoPath);
    m_backdrop->setStillPath(m_config.backgroundStillPath);
    m_backdrop->setOpacity(m_config.backgroundOpacity);
    Rwidget_add_child(rootOverlay, m_backdrop->widget());

    Rid rootVBox = Rwidget_create(R_WIDGET_VBOX);
    Rwidget_set_clipping(rootVBox, R_TRUE);
    Rwidget_add_child(rootOverlay, rootVBox);

    buildMenuBar(rootVBox);

    // Outer horizontal splitter: [Left sidebar ~20%] | [Editor column ~80%]
    m_mainSplitter = std::make_unique<ui::PaneSplitter>(R_HORIZONTAL);
    Rid mainSplitter = m_mainSplitter->widget();
    Rslot_set_fill(mainSplitter, 1.0f);
    Rwidget_add_child(rootVBox, mainSplitter);

    // Left pane: Yggdrasil Explorer / Git Studio / Continuity / Extensions
    m_explorerPane = Rwidget_create(R_WIDGET_TAB_VIEW);
    Rwidget_set_clipping(m_explorerPane, R_TRUE);
    Rtab_view_set_changed_callback(m_explorerPane, &HelaApp::onLeftTabChanged, this);

    Rid explorerTab = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(explorerTab, 6.0f);
    Rtab_view_add_tab(m_explorerPane, "Files", explorerTab);

    Rid explorerHeader = ui::makeSectionHeader("folder", "Yggdrasil");
    Rwidget_add_child(explorerTab, explorerHeader);

    Rid folderBtn = ui::makeIconButton("open", "Folder");
    Rwidget_set_tooltip(folderBtn, "Choose a workspace folder");
    Rbutton_set_clicked_callback(folderBtn, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->openFolderDialog();
    }, this);
    Rwidget_add_child(explorerHeader, folderBtn);

    m_fileBrowser = Rfile_browser_create();
    Rwidget_set_color(m_fileBrowser, R_COLOR_TEXT, 0.72f, 0.82f, 0.94f, 1.0f);
    Rfile_browser_set_mode(m_fileBrowser, R_FILE_BROWSER_OPEN);
    Rfile_browser_set_controls_visible(m_fileBrowser, R_FALSE);
    Rfile_browser_set_places_visible(m_fileBrowser, R_FALSE);
    Rfile_browser_set_directory(m_fileBrowser, m_workspaceDir.string().c_str());
    Rslot_set_fill(m_fileBrowser, 1.0f);
    Rfile_browser_set_accepted_callback(m_fileBrowser, [](Rid, const char* path, void* ud) {
        if (path) {
            static_cast<HelaApp*>(ud)->openPath(path);
        }
    }, this);
    Rwidget_add_child(explorerTab, m_fileBrowser);

    m_gitStudio = std::make_unique<ui::GitStudioPanel>(
        m_git,
        [this](const std::filesystem::path& path) { openPath(path); },
        [this]() { updateStatusBar(); });
    m_gitStudio->setWorkspace(m_workspaceDir);
    Rtab_view_add_tab(m_explorerPane, "Git", m_gitStudio->widget());

    // Right vertical splitter: [Zep Editor Canvas ~76%] / [Terminal pane ~24%]
    m_rightSplitter = std::make_unique<ui::PaneSplitter>(R_VERTICAL);

    m_bridge = std::make_unique<ZepRavenBridge>(m_window, m_config);
    Rslot_set_fill(m_bridge->widget(), 1.0f);
    Rwidget_set_clipping(m_bridge->widget(), R_TRUE);
    applyLanguageSupport();

    // Continuity notes journal: mirrors the Zep buffer into the Continuity engine (C ABI)
    // and persists a crash-safe snapshot + journal owned by Hela.
    m_continuity = std::make_unique<ContinuityBridge>(m_config, m_workspaceDir);
    m_continuity->init();
    m_lastContinuityCaret.reset();
    if (m_continuity->hasPendingRecovery()) {
        const std::string recoveredNote = m_continuity->pendingRecoveryNote();
        const std::string recoveredText = m_continuity->pendingRecoveryText();
        // Zep always boots with the Helheim.md welcome buffer. If the crashed note is a
        // workspace file, reopen that buffer first so the recovered text lands under its
        // own name and Ctrl+S saves back to the right file.
        bool reopenedBuffer = false;
        const bool plainName = !recoveredNote.empty() &&
                               recoveredNote.find_first_of("/\\") == std::string::npos &&
                               recoveredNote.find("..") == std::string::npos &&
                               recoveredNote != m_bridge->activeBufferName();
        if (plainName) {
            const std::filesystem::path candidate = m_workspaceDir / recoveredNote;
            if (std::filesystem::is_regular_file(candidate)) {
                reopenedBuffer = m_bridge->openFile(candidate);
            }
        }
        if (m_continuity->acceptRecovery()) {
            const std::string bufferTag =
                reopenedBuffer ? " [" + m_bridge->activeBufferName() + "]" : std::string();
            m_bridge->setActiveBufferText(recoveredText);
            logger()->info("Continuity: restored recovered note '{}' into Zep{} ({} bytes)",
                           recoveredNote, bufferTag, recoveredText.size());
        }
    }
    m_continuityPanel = std::make_unique<ui::ContinuityPanel>(
        *m_continuity,
        [this]() { checkpointContinuity(); },
        [this]() { restoreRecoveredNote(); });
    Rtab_view_add_tab(m_explorerPane, "Continuity", m_continuityPanel->widget());

    // Bottom pane: tabbed Terminal / Problems / Notifications / Extensions
    m_terminalPane = Rwidget_create(R_WIDGET_TAB_VIEW);
    Rwidget_set_clipping(m_terminalPane, R_TRUE);

    m_terminalTab = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(m_terminalTab, 4.0f);
    Rtab_view_add_tab(m_terminalPane, "Terminal", m_terminalTab);

    Rid termHeader = ui::makeSectionHeader("code", "Helheim Terminal (ConPTY)");
    Rwidget_add_child(m_terminalTab, termHeader);

    m_terminal = std::make_unique<terminal::TerminalWidget>();
    Rslot_set_fill(m_terminal->widget(), 1.0f);
    Rwidget_add_child(m_terminalTab, m_terminal->widget());

    m_problemsPanel = std::make_unique<ui::ProblemsPanel>();
    Rtab_view_add_tab(m_terminalPane, "Problems", m_problemsPanel->widget());

    m_notificationsPanel = std::make_unique<ui::NotificationsPanel>([this]() {
        updateNotificationStatus();
    });
    Rtab_view_add_tab(m_terminalPane, "Notifications", m_notificationsPanel->widget());

    m_extensionsPanel = std::make_unique<ui::ExtensionsPanel>(*m_extensions);
    Rtab_view_add_tab(m_terminalPane, "Extensions", m_extensionsPanel->widget());

    m_aiChatPanel = std::make_unique<ui::AiChatPanel>(
        m_aiSettings, *m_aiSettingsStore, m_workspaceDir,
        [this](const std::string& title, const std::string& diff) {
            if (!m_bridge || !m_bridge->openVirtualDocument(title, diff)) {
                notifications().post(NotificationSeverity::Error, "AI Chat",
                                     "Could not open the requested diff", title);
            }
        },
        [this]() { showAIProviderSettings(); });
    m_aiChatPanel->setWindow(m_window);
    Rtab_view_add_tab(m_terminalPane, "AI Chat", m_aiChatPanel->widget());
    m_aiSettingsDialog = std::make_unique<ui::AiSettingsDialog>(
        m_aiSettings, *m_aiSettingsStore, [this]() {
            if (m_aiChatPanel) {
                m_aiChatPanel->refreshModels();
            }
        });
    m_antigravityPanel = std::make_unique<ui::AntigravityPanel>(
        m_aiSettings, m_workspaceDir, *m_aiSettingsStore,
        [this](const std::string& title, const std::string& diff) {
            if (!m_bridge || !m_bridge->openVirtualDocument(title, diff)) {
                notifications().post(NotificationSeverity::Error, "Antigravity",
                                     "Could not open the requested diff", title);
            }
        });
    m_antigravityPanel->setWindow(m_window);
    Rtab_view_add_tab(m_terminalPane, "Antigravity", m_antigravityPanel->widget());
    Rtab_view_set_changed_callback(m_terminalPane, &HelaApp::onBottomTabChanged, this);

    // Assemble the constrained splits: sidebar 20% / editor column 80%,
    // editor 76% / bottom pane 24%. Every pane is clamped to +/-30% of baseline.
    m_mainSplitter->addPane(m_explorerPane, 0.20f, kPaneTolerance, 170.0f);
    m_mainSplitter->addPane(m_rightSplitter->widget(), 0.80f, kPaneTolerance, 320.0f);
    m_rightSplitter->addPane(m_bridge->widget(), 0.76f, kPaneTolerance, 180.0f);
    m_rightSplitter->addPane(m_terminalPane, 0.24f, kPaneTolerance, 100.0f);

    if (!m_terminal->start(m_workspaceDir.string())) {
        notifications().post(NotificationSeverity::Error, "Terminal",
                             "Could not start the integrated terminal",
                             "ConPTY/forkpty initialization failed; see the log for details.");
    }

    // Bottom status bar: editor status (left) + notification counters (right)
    Rid statusBar = Rwidget_create(R_WIDGET_BORDER);
    Rborder_set_background(statusBar, ui::palette::kObsidian.r, ui::palette::kObsidian.g,
                           ui::palette::kObsidian.b, 0.98f);
    Rborder_set_outline(statusBar, 1.0f, ui::palette::kBorder.r, ui::palette::kBorder.g,
                        ui::palette::kBorder.b, 0.6f);
    Rborder_set_padding(statusBar, 10.0f, 5.0f, 10.0f, 5.0f);
    Rwidget_add_child(rootVBox, statusBar);

    Rid statusRow = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(statusRow, 10.0f);
    Rwidget_set_clipping(statusRow, R_TRUE);
    Rwidget_add_child(statusBar, statusRow);

    Rid brandPill = ui::makePill("HELHEIM", ui::palette::kGold, 10.0f, 0.2f);
    Rslot_set_valign(brandPill, R_VALIGN_CENTER);
    Rwidget_add_child(statusRow, brandPill);

    m_statusLabel = Rlabel_create("Helheim Ready");
    Rlabel_set_color(m_statusLabel, ui::palette::kTextMuted.r, ui::palette::kTextMuted.g,
                     ui::palette::kTextMuted.b, 1.0f);
    Rslot_set_fill(m_statusLabel, 1.0f);
    Rslot_set_valign(m_statusLabel, R_VALIGN_CENTER);
    Rwidget_add_child(statusRow, m_statusLabel);

    // Notification-center bell: clicking it expands a flyout listing every journal entry
    // with clear-all / clear-misses / per-entry dismiss. The label beside it is the badge.
    m_notifyBell = ui::makeIconButton("bell", "");
    Rwidget_set_tooltip(m_notifyBell, "Notification center");
    Rbutton_set_style(m_notifyBell, R_BUTTON_FLAT);
    Rslot_set_valign(m_notifyBell, R_VALIGN_CENTER);
    Rbutton_set_clicked_callback(m_notifyBell, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->toggleNotificationCenter();
    }, this);
    Rwidget_add_child(statusRow, m_notifyBell);

    m_notifyLabel = Rlabel_create("");
    Rlabel_set_color(m_notifyLabel, ui::palette::kGold.r, ui::palette::kGold.g,
                     ui::palette::kGold.b, 1.0f);
    Rslot_set_valign(m_notifyLabel, R_VALIGN_CENTER);
    Rwidget_add_child(statusRow, m_notifyLabel);

    // App-canvas backdrop switcher (cycles the four moods). Sits in the status bar so it
    // is always reachable and never overlaps the editor canvas.
    m_backdropButton = ui::makeIconButton("image", "Canvas");
    Rwidget_set_tooltip(m_backdropButton, "Cycle the app-canvas backdrop mood");
    Rslot_set_valign(m_backdropButton, R_VALIGN_CENTER);
    Rbutton_set_clicked_callback(m_backdropButton, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->cycleBackground();
    }, this);
    Rwidget_add_child(statusRow, m_backdropButton);

    // Ambient particle overlay across the entire app canvas
    m_particles = std::make_unique<ui::ParticleOverlay>(m_window);
    Rwidget_add_child(rootOverlay, m_particles->widget());

    m_palette = std::make_unique<ui::CommandPalette>(m_window);
    m_extensionsDialog = std::make_unique<ui::ExtensionsDialog>(*m_extensions);
    m_completion = std::make_unique<ui::CompletionDialog>(m_window);
    m_findReplace = std::make_unique<ui::FindReplaceDialog>(*m_bridge);
    m_gotoLine = std::make_unique<ui::GotoLineDialog>(*m_bridge);
    m_updater = std::make_unique<update::UpdateService>();
    m_updateDialog = std::make_unique<ui::UpdateDialog>(*m_updater);
    m_bridge->setShortcutHandler([this](uint32_t key, uint32_t modifiers) {
        return handleGlobalShortcut(key, modifiers);
    });
    m_bridge->setActiveBufferChangedHandler([this]() {
        if (!m_bridge) {
            return;
        }
        m_bridge->refreshActiveSyntax();
        openLanguageServerForActiveFile();
        m_lastSyncedDocGen = m_bridge->documentGeneration();
        m_lastObservedDocGen = m_lastSyncedDocGen;
        updateStatusBar();
        refreshProblems(true);
    });
    m_workspaceIndex.setRoot(m_workspaceDir);
    m_treeSitter.setLanguage(tree_sitter_cpp());

    // Multi-language language-server orchestration: diagnostics feed the Problems panel,
    // completion responses merge into the Mimir modal, and server lifecycle events
    // reach the notification journal.
    m_lsp.setDiagnosticsCallback(
        [this](const std::filesystem::path&, const std::vector<lsp::Diagnostic>&,
               const std::string&) {
            refreshProblems(true);
            updateStatusBar();
        });
    m_lsp.setCompletionCallback(
        [this](uint64_t requestId, const std::string& languageId,
               std::vector<lsp::CompletionItem> items) {
            if (!m_completion || !m_completion->isOpen() || requestId == 0 ||
                requestId != m_completion->activeRequestId()) {
                return;
            }
            std::vector<ui::CompletionEntry> entries;
            entries.reserve(items.size());
            for (const auto& item : items) {
                ui::CompletionEntry entry;
                entry.label = item.label;
                entry.detail = item.detail;
                entry.insertText = item.insertText;
                entry.source = "LSP";
                entry.languageId = languageId;
                entry.isSnippet = false;
                entry.snippetFormat = item.isSnippet;
                entry.startLine = item.startLine;
                entry.startCharacter = item.startCharacter;
                entry.endLine = item.endLine;
                entry.endCharacter = item.endCharacter;
                entries.push_back(std::move(entry));
            }
            const std::string server = m_lsp.serverNameForLanguage(languageId);
            std::string note = server.empty()
                                   ? m_lsp.noteForLanguage(languageId)
                                   : "**LSP:** " + server + "  \xe2\x80\xa2  " +
                                         std::to_string(items.size()) + " completions";
            m_completion->mergeLspEntries(requestId, std::move(entries), note);
        });
    m_lsp.setServerEventCallback(
        [this](const std::string& languageId, const std::string& serverName, bool running,
               bool missing, const std::string& detail) {
            std::string display = languageId;
            if (m_extensions) {
                display = m_extensions->languageDisplayName(languageId);
            }
            if (running) {
                notifications().post(NotificationSeverity::Info, "LSP",
                                     serverName + " ready for " + display, detail);
            } else if (missing) {
                notifications().post(NotificationSeverity::Missing, "LSP",
                                     display + " language server unavailable", detail);
            }
            updateStatusBar();
            refreshProblems(true);
        });

    // Scripting hosts: Lua 5.4 + sol2 (editor plugins) and Raven Script (UI actions)
    m_lua = std::make_unique<script::LuaHost>();
    m_lua->setEditorHooks({
        [this](const std::string& p) { openPath(p); },
        [this]() { return m_bridge->activeBufferText(); },
        [this](const std::string& t) {
            m_bridge->setActiveBufferText(t);
            updateStatusBar();
        },
        [this]() { return m_bridge->isVimMode() ? std::string("VIM") : std::string("STANDARD"); }
    });

    m_ravenScript = std::make_unique<script::RavenScriptHost>();
    m_ravenScript->init({
        {"hela.save", [this]() { saveFile(); }},
        {"hela.toggle_explorer", [this]() { toggleExplorer(); }},
        {"hela.toggle_terminal", [this]() { toggleTerminal(); }},
        {"hela.toggle_particles", [this]() { toggleParticles(); }},
        {"hela.cycle_background", [this]() { cycleBackground(); }},
        {"hela.open_palette", [this]() { openCommandPalette(); }},
        {"hela.continuity_checkpoint", [this]() { checkpointContinuity(); }},
        {"hela.continuity_restore", [this]() { restoreRecoveredNote(); }},
        {"hela.continuity_undo", [this]() { undoContinuityRevision(); }},
        {"hela.continuity_redo", [this]() { redoContinuityRevision(); }},
        {"hela.extensions_reload", [this]() { reloadExtensions(); }},
        {"hela.extensions_scan", [this]() { rescanCompilers(); }},
        {"hela.notifications_clear", [this]() { clearNotifications(); }},
        {"hela.show_problems", [this]() { showProblemsPanel(); }},
        {"hela.show_notifications", [this]() { showNotificationsPanel(); }},
        {"hela.show_extensions", [this]() { showExtensionsPanel(); }},
        {"hela.check_updates", [this]() { openUpdateDialog(); }},
    });
    reloadPlugins();

    Rwindow_set_content(m_window, rootOverlay);
    Rwidget_focus(m_bridge->widget());
    Rset_frame_callback(&HelaApp::onFrame, this);
    syncContinuity();
    updateStatusBar();
    updateNotificationStatus();
    refreshProblems(true);
    applyBackgroundMode();

    // Auto-updater: optionally consult the release feed once the shell is live.
    if (m_config.updateEnabled && m_config.updateCheckOnStartup && m_updater) {
        m_updater->checkForUpdate();
    }

    m_initialized = true;
    return true;
}

void HelaApp::buildMenuBar(Rid rootVBox) {
    Rid menuBar = Rwidget_create(R_WIDGET_MENU_BAR);
    Rmenu_bar_set_native(menuBar, R_FALSE);
    Rwidget_add_child(rootVBox, menuBar);

    // File menu
    Rid fileMenu = Rmenu_add_menu(menuBar, "File");
    Rid openItem = Rmenu_add_item(fileMenu, "Open File...");
    Rmenu_item_set_shortcut(openItem, R_KEY_O, R_MOD_CTRL);
    Rmenu_item_set_clicked_callback(openItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->openFileDialog();
    }, this);

    Rid openFolderItem = Rmenu_add_item(fileMenu, "Open Folder...");
    Rmenu_item_set_shortcut(openFolderItem, R_KEY_O, R_MOD_CTRL | R_MOD_SHIFT);
    Rmenu_item_set_clicked_callback(openFolderItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->openFolderDialog();
    }, this);

    Rmenu_add_separator(fileMenu);

    Rid saveItem = Rmenu_add_item(fileMenu, "Save");
    Rmenu_item_set_shortcut(saveItem, R_KEY_S, R_MOD_CTRL);
    Rmenu_item_set_clicked_callback(saveItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->saveFile();
    }, this);

    Rid saveAsItem = Rmenu_add_item(fileMenu, "Save As...");
    Rmenu_item_set_shortcut(saveAsItem, R_KEY_S, R_MOD_CTRL | R_MOD_SHIFT);
    Rmenu_item_set_clicked_callback(saveAsItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->saveFileAsDialog();
    }, this);

    Rmenu_add_separator(fileMenu);

    Rid exitItem = Rmenu_add_item(fileMenu, "Exit");
    Rmenu_item_set_clicked_callback(exitItem, [](Rid, void* ud) {
        auto* app = static_cast<HelaApp*>(ud);
        if (app->m_window != R_INVALID_ID) {
            Rwindow_close(app->m_window);
        }
    }, this);

    // View menu
    Rid viewMenu = Rmenu_add_menu(menuBar, "View");
    Rid paletteItem = Rmenu_add_item(viewMenu, "Command Palette...");
    Rmenu_item_set_shortcut(paletteItem, R_KEY_P, R_MOD_CTRL | R_MOD_SHIFT);
    Rmenu_item_set_clicked_callback(paletteItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->openCommandPalette();
    }, this);

    Rid quickOpenItem = Rmenu_add_item(viewMenu, "Quick Open File...");
    Rmenu_item_set_shortcut(quickOpenItem, R_KEY_P, R_MOD_CTRL);
    Rmenu_item_set_clicked_callback(quickOpenItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->openCommandPalette();
    }, this);

    Rmenu_add_separator(viewMenu);

    Rid aiChatItem = Rmenu_add_item(viewMenu, "AI Chat: Show Panel");
    Rmenu_item_set_clicked_callback(aiChatItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->showAIChatPanel();
    }, this);
    Rid aiKeysItem = Rmenu_add_item(viewMenu, "AI Chat: Provider Keys...");
    Rmenu_item_set_clicked_callback(aiKeysItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->showAIProviderSettings();
    }, this);
    Rid antigravityItem = Rmenu_add_item(viewMenu, "Antigravity: Show Panel");
    Rmenu_item_set_clicked_callback(antigravityItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->showAntigravityPanel();
    }, this);

    Rid explorerItem = Rmenu_add_item(viewMenu, "Toggle File Explorer");
    Rmenu_item_set_shortcut(explorerItem, R_KEY_B, R_MOD_CTRL);
    Rmenu_item_set_clicked_callback(explorerItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->toggleExplorer();
    }, this);

    Rid terminalItem = Rmenu_add_item(viewMenu, "Toggle Terminal");
    Rmenu_item_set_shortcut(terminalItem, R_KEY_GRAVE, R_MOD_CTRL);
    Rmenu_item_set_clicked_callback(terminalItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->toggleTerminal();
    }, this);

    Rid particlesItem = Rmenu_add_item(viewMenu, "Toggle Helheim Particles");
    Rmenu_item_set_clicked_callback(particlesItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->toggleParticles();
    }, this);

    Rid backdropItem = Rmenu_add_item(viewMenu, "Cycle App-Canvas Backdrop");
    Rmenu_item_set_clicked_callback(backdropItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->cycleBackground();
    }, this);

    Rmenu_add_separator(viewMenu);

    Rid checkpointItem = Rmenu_add_item(viewMenu, "Continuity: Checkpoint Note Now");
    Rmenu_item_set_clicked_callback(checkpointItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->checkpointContinuity();
    }, this);

    Rid restoreItem = Rmenu_add_item(viewMenu, "Continuity: Restore Recovered Note");
    Rmenu_item_set_clicked_callback(restoreItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->restoreRecoveredNote();
    }, this);

    Rmenu_add_separator(viewMenu);

    Rid problemsItem = Rmenu_add_item(viewMenu, "Problems: Show Panel");
    Rmenu_item_set_clicked_callback(problemsItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->showProblemsPanel();
    }, this);

    Rid notificationsItem = Rmenu_add_item(viewMenu, "Notifications: Show Panel");
    Rmenu_item_set_clicked_callback(notificationsItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->showNotificationsPanel();
    }, this);

    Rid clearNotificationsItem = Rmenu_add_item(viewMenu, "Notifications: Clear All");
    Rmenu_item_set_clicked_callback(clearNotificationsItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->clearNotifications();
    }, this);

    Rid extensionsItem = Rmenu_add_item(viewMenu, "Extensions: Show Manager");
    Rmenu_item_set_clicked_callback(extensionsItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->showExtensionsPanel();
    }, this);

    Rid extensionsModalItem = Rmenu_add_item(viewMenu, "Extensions: Open Modal...");
    Rmenu_item_set_shortcut(extensionsModalItem, R_KEY_E, R_MOD_CTRL | R_MOD_SHIFT);
    Rmenu_item_set_clicked_callback(extensionsModalItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->showExtensionsModal();
    }, this);

    Rid reloadExtensionsItem = Rmenu_add_item(viewMenu, "Extensions: Reload Manifests");
    Rmenu_item_set_clicked_callback(reloadExtensionsItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->reloadExtensions();
    }, this);

    Rid scanCompilersItem = Rmenu_add_item(viewMenu, "Extensions: Rescan Compilers");
    Rmenu_item_set_clicked_callback(scanCompilersItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->rescanCompilers();
    }, this);

    // Editor menu
    Rid editorMenu = Rmenu_add_menu(menuBar, "Editor");
    Rid modeItem = Rmenu_add_item(editorMenu, "Toggle Vim / Standard Mode");
    Rmenu_item_set_clicked_callback(modeItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->toggleEditorMode();
    }, this);

    Rmenu_add_separator(editorMenu);

    Rid findItem = Rmenu_add_item(editorMenu, "Find & Replace...");
    Rmenu_item_set_shortcut(findItem, R_KEY_F, R_MOD_CTRL);
    Rmenu_item_set_clicked_callback(findItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->openFindReplace(true);
    }, this);

    Rid gotoItem = Rmenu_add_item(editorMenu, "Go to Line...");
    Rmenu_item_set_shortcut(gotoItem, R_KEY_G, R_MOD_CTRL);
    Rmenu_item_set_clicked_callback(gotoItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->openGotoLine();
    }, this);

    Rid mimirItem = Rmenu_add_item(editorMenu, "Mimir: Snippets & Completions...");
    Rmenu_item_set_shortcut(mimirItem, R_KEY_SPACE, R_MOD_CTRL);
    Rmenu_item_set_clicked_callback(mimirItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->openSnippetsAndCompletions();
    }, this);

    Rmenu_add_separator(editorMenu);

    Rid cursorBelowItem = Rmenu_add_item(editorMenu, "Multi-Cursor: Add Cursor Below");
    Rmenu_item_set_shortcut(cursorBelowItem, R_KEY_DOWN, R_MOD_CTRL | R_MOD_ALT);
    Rmenu_item_set_clicked_callback(cursorBelowItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->m_bridge->addCursorBelow();
    }, this);

    Rid cursorAboveItem = Rmenu_add_item(editorMenu, "Multi-Cursor: Add Cursor Above");
    Rmenu_item_set_shortcut(cursorAboveItem, R_KEY_UP, R_MOD_CTRL | R_MOD_ALT);
    Rmenu_item_set_clicked_callback(cursorAboveItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->m_bridge->addCursorAbove();
    }, this);

    Rid nextOccurrenceItem = Rmenu_add_item(editorMenu, "Multi-Cursor: Add Next Occurrence");
    Rmenu_item_set_shortcut(nextOccurrenceItem, R_KEY_D, R_MOD_CTRL | R_MOD_ALT);
    Rmenu_item_set_clicked_callback(nextOccurrenceItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->m_bridge->addNextOccurrence();
    }, this);

    Rid clearCursorsItem = Rmenu_add_item(editorMenu, "Multi-Cursor: Clear Extra Cursors");
    Rmenu_item_set_clicked_callback(clearCursorsItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->m_bridge->clearExtraCursors();
    }, this);

    Rmenu_add_separator(editorMenu);

    Rid duplicateLineItem = Rmenu_add_item(editorMenu, "Duplicate Line");
    Rmenu_item_set_shortcut(duplicateLineItem, R_KEY_D, R_MOD_CTRL | R_MOD_SHIFT);
    Rmenu_item_set_clicked_callback(duplicateLineItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->m_bridge->duplicateLine();
        static_cast<HelaApp*>(ud)->updateStatusBar();
    }, this);

    Rid deleteLineItem = Rmenu_add_item(editorMenu, "Delete Line");
    Rmenu_item_set_shortcut(deleteLineItem, R_KEY_K, R_MOD_CTRL | R_MOD_SHIFT);
    Rmenu_item_set_clicked_callback(deleteLineItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->m_bridge->deleteLine();
        static_cast<HelaApp*>(ud)->updateStatusBar();
    }, this);

    Rid moveUpItem = Rmenu_add_item(editorMenu, "Move Line Up");
    Rmenu_item_set_shortcut(moveUpItem, R_KEY_UP, R_MOD_ALT);
    Rmenu_item_set_clicked_callback(moveUpItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->m_bridge->moveLineUp();
    }, this);

    Rid moveDownItem = Rmenu_add_item(editorMenu, "Move Line Down");
    Rmenu_item_set_shortcut(moveDownItem, R_KEY_DOWN, R_MOD_ALT);
    Rmenu_item_set_clicked_callback(moveDownItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->m_bridge->moveLineDown();
    }, this);

    Rid commentItem = Rmenu_add_item(editorMenu, "Toggle Line Comment");
    Rmenu_item_set_shortcut(commentItem, R_KEY_SLASH, R_MOD_CTRL);
    Rmenu_item_set_clicked_callback(commentItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->m_bridge->toggleComment();
    }, this);

    Rid trimItem = Rmenu_add_item(editorMenu, "Trim Trailing Whitespace");
    Rmenu_item_set_clicked_callback(trimItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->m_bridge->trimTrailingWhitespace();
    }, this);

    Rmenu_add_separator(editorMenu);

    Rid zoomInItem = Rmenu_add_item(editorMenu, "Zoom In");
    Rmenu_item_set_shortcut(zoomInItem, R_KEY_EQUAL, R_MOD_CTRL);
    Rmenu_item_set_clicked_callback(zoomInItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->m_bridge->adjustFontSize(1);
        static_cast<HelaApp*>(ud)->updateStatusBar();
    }, this);

    Rid zoomOutItem = Rmenu_add_item(editorMenu, "Zoom Out");
    Rmenu_item_set_shortcut(zoomOutItem, R_KEY_MINUS, R_MOD_CTRL);
    Rmenu_item_set_clicked_callback(zoomOutItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->m_bridge->adjustFontSize(-1);
        static_cast<HelaApp*>(ud)->updateStatusBar();
    }, this);

    Rid zoomResetItem = Rmenu_add_item(editorMenu, "Reset Zoom");
    Rmenu_item_set_shortcut(zoomResetItem, R_KEY_0, R_MOD_CTRL);
    Rmenu_item_set_clicked_callback(zoomResetItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->m_bridge->resetFontSize();
        static_cast<HelaApp*>(ud)->updateStatusBar();
    }, this);

    // Help menu
    Rid helpMenu = Rmenu_add_menu(menuBar, "Help");
    Rid pantheonItem = Rmenu_add_item(helpMenu, "Pantheon...");
    Rmenu_item_set_clicked_callback(pantheonItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->openPantheon();
    }, this);

    Rid aboutItem = Rmenu_add_item(helpMenu, "About Hela");
    Rmenu_item_set_clicked_callback(aboutItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->openAbout();
    }, this);

    Rmenu_add_separator(helpMenu);
    Rid updateItem = Rmenu_add_item(helpMenu, "Check for Updates...");
    Rmenu_item_set_clicked_callback(updateItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->openUpdateDialog();
    }, this);
}

void HelaApp::openFileDialog() {
    RFileDialogDesc desc{};
    desc.parent = m_window;
    desc.title = "Open File in Hela";
    const std::string dirStr = m_workspaceDir.string();
    desc.directory = dirStr.c_str();
    if (const char* path = Rfile_dialog_open(&desc)) {
        openPath(path);
    }
}

void HelaApp::openPath(const std::filesystem::path& path) {
    if (!m_bridge || path.empty()) {
        return;
    }
    std::error_code ec;
    const std::filesystem::path absolute = std::filesystem::weakly_canonical(path, ec);
    const std::filesystem::path target = ec ? path : absolute;

    if (!std::filesystem::exists(target, ec) || std::filesystem::is_directory(target, ec)) {
        notifications().post(NotificationSeverity::Missing, "Editor",
                             "File not found: " + target.filename().string(), target.string());
        return;
    }
    if (!m_bridge->openFile(target)) {
        notifications().post(NotificationSeverity::Error, "Editor",
                             "Could not open " + target.filename().string(), target.string());
        return;
    }

    std::string languageId = "plaintext";
    if (m_extensions) {
        languageId = m_extensions->languageIdForPath(target);
        if (auto rule = m_extensions->languageForPath(target)) {
            // Only report a missing toolchain once the first compiler scan has
            // completed, so startup never raises false misses.
            if (m_extensions->compilersScanned() && !rule->compilers.empty() &&
                !rule->compilerAvailable) {
                const std::string display = rule->displayName.empty() ? rule->languageId
                                                                      : rule->displayName;
                notifications().post(
                    NotificationSeverity::Missing, "Extensions",
                    display + " compiler not found",
                    "Searched for " + joinItems(rule->compilers, ", ") +
                        ". Install one and rescan compilers; the language extension stays loaded but build support is unavailable.");
            }
        }
    }

    m_bridge->refreshActiveSyntax();
    openLanguageServerForActiveFile();
    m_lastSyncedDocGen = m_bridge->documentGeneration();
    m_lastObservedDocGen = m_lastSyncedDocGen;
    updateStatusBar();
    refreshProblems(true);
}

void HelaApp::openFolderDialog() {
    RFileDialogDesc desc{};
    desc.parent = m_window;
    desc.title = "Open Workspace Folder";
    const std::string dirStr = m_workspaceDir.string();
    desc.directory = dirStr.c_str();
    if (const char* path = Rfile_dialog_select_folder(&desc)) {
        setWorkspaceDirectory(path);
    }
}

void HelaApp::saveFile() {
    if (!m_bridge->saveCurrentFile()) {
        saveFileAsDialog();
    } else {
        updateStatusBar();
    }
}

void HelaApp::saveFileAsDialog() {
    RFileDialogDesc desc{};
    desc.parent = m_window;
    desc.title = "Save File As";
    const std::string dirStr = m_workspaceDir.string();
    desc.directory = dirStr.c_str();
    if (const char* path = Rfile_dialog_save(&desc)) {
        if (!m_bridge->saveCurrentFileAs(path)) {
            notifications().post(NotificationSeverity::Error, "Editor", "Save failed", path);
        } else {
            Rfile_browser_refresh(m_fileBrowser);
            updateStatusBar();
        }
    }
}

void HelaApp::toggleExplorer() {
    m_explorerVisible = !m_explorerVisible;
    if (m_mainSplitter) {
        m_mainSplitter->setVisible(kMainSidebarPane, m_explorerVisible);
    }
}

void HelaApp::toggleTerminal() {
    m_terminalVisible = !m_terminalVisible;
    if (m_rightSplitter) {
        m_rightSplitter->setVisible(kRightBottomPane, m_terminalVisible);
    }
    if (!m_terminalVisible || !m_terminalPane) {
        if (m_bridge) {
            Rwidget_focus(m_bridge->widget());
        }
        return;
    }
    if (m_terminal && Rtab_view_get_active(m_terminalPane) == kBottomTabTerminal) {
        Rwidget_focus(m_terminal->widget());
    } else if (m_bridge) {
        Rwidget_focus(m_bridge->widget());
    }
}

void HelaApp::showBottomTab(Rid content) {
    if (!m_terminalPane || content == R_INVALID_ID) {
        return;
    }
    if (!m_terminalVisible) {
        m_terminalVisible = true;
        if (m_rightSplitter) {
            m_rightSplitter->setVisible(kRightBottomPane, true);
        }
    }
    const int index = Rtab_view_find_tab(m_terminalPane, content);
    if (index >= 0) {
        Rtab_view_show_tab(m_terminalPane, content);
    }
}

void HelaApp::showProblemsPanel() {
    if (m_problemsPanel) {
        showBottomTab(m_problemsPanel->widget());
        refreshProblems(true);
    }
}

void HelaApp::showNotificationsPanel() {
    if (m_notificationsPanel) {
        showBottomTab(m_notificationsPanel->widget());
        notifications().markAllSeen();
        m_notificationsPanel->refresh();
        updateNotificationStatus();
    }
}

void HelaApp::showExtensionsPanel() {
    if (m_extensionsPanel) {
        showBottomTab(m_extensionsPanel->widget());
        m_extensionsPanel->refresh();
    }
}

void HelaApp::showExtensionsModal() {
    if (m_extensionsDialog) {
        m_extensionsDialog->open(m_window);
    }
}

void HelaApp::reloadExtensions() {
    if (m_extensions) {
        m_extensions->requestReload();
    }
}

void HelaApp::rescanCompilers() {
    if (m_extensions) {
        m_extensions->requestCompilerScan(true);
    }
}

void HelaApp::clearNotifications() {
    notifications().clear();
    if (m_notificationsPanel) {
        m_notificationsPanel->refresh();
    }
    updateNotificationStatus();
}

void HelaApp::toggleParticles() {
    if (m_particles) {
        m_particles->setEnabled(!m_particles->isEnabled());
    }
}

void HelaApp::cycleBackground() {
    m_backgroundMode = (m_backgroundMode + 1) % ui::kBackdropModeCount;
    m_config.backgroundMode = m_backgroundMode;
    applyBackgroundMode();
    if (m_backdrop) {
        notifications().post(
            NotificationSeverity::Info, "App Canvas",
            ui::backdropModeName(static_cast<ui::BackdropMode>(m_backgroundMode)),
            m_backdrop->statusSummary());
    }
    updateStatusBar();
}

void HelaApp::applyBackgroundMode() {
    if (!m_backdrop) {
        return;
    }
    int clamped = m_config.backgroundMode;
    if (clamped < 0) {
        clamped = 0;
    }
    if (clamped > ui::kBackdropModeCount - 1) {
        clamped = ui::kBackdropModeCount - 1;
    }
    m_backgroundMode = clamped;
    const auto mode = static_cast<ui::BackdropMode>(m_backgroundMode);
    m_backdrop->setMode(mode);

    // Particles: on for the classic Obsidian Veil and the Gilded Realm (flashier
    // gold/amber), off for the plain canvas and the cinematic loop.
    const bool particlesOn = (mode == ui::BackdropMode::ObsidianParticles ||
                              mode == ui::BackdropMode::Thematic);
    if (m_particles) {
        m_particles->setGilded(mode == ui::BackdropMode::Thematic);
        m_particles->setEnabled(particlesOn);
    }

    // Reveal the backdrop through the editor only when a video/still is actually showing;
    // keep the editor fully opaque for the classic obsidian moods so text stays crisp.
    const bool translucent = m_backdrop->mediaActive() &&
                             (mode == ui::BackdropMode::Cinematic ||
                              mode == ui::BackdropMode::Thematic);
    if (m_bridge) {
        m_bridge->setEditorBackdropAlpha(translucent ? 0.55f : 1.0f);
    }
    if (m_backdropButton != R_INVALID_ID) {
        Rwidget_set_tooltip(m_backdropButton, ui::backdropModeName(mode));
    }
}

void HelaApp::toggleEditorMode() {
    if (m_bridge) {
        m_bridge->toggleMode();
        updateStatusBar();
    }
}

void HelaApp::reloadPlugins() {
    const auto pluginDir = m_workspaceDir / "plugins";
    if (m_lua) {
        const size_t count = m_lua->loadDirectory(pluginDir);
        logger()->info("Lua plugins loaded from {}: {}", pluginDir.string(), count);
    }
    if (m_ravenScript) {
        m_ravenScript->loadFile(pluginDir / "ui.rvs");
    }
}

void HelaApp::openCommandPalette() {
    if (!m_palette) {
        return;
    }

    std::vector<ui::PaletteEntry> entries;
    entries.push_back({"Open File...", "File", "Ctrl+O", [this]() { openFileDialog(); }});
    entries.push_back({"Open Folder...", "File", "Ctrl+Shift+O", [this]() { openFolderDialog(); }});
    entries.push_back({"Save", "File", "Ctrl+S", [this]() { saveFile(); }});
    entries.push_back({"Save As...", "File", "Ctrl+Shift+S", [this]() { saveFileAsDialog(); }});
    entries.push_back({"Toggle File Explorer", "View", "Ctrl+B", [this]() { toggleExplorer(); }});
    entries.push_back({"Toggle Terminal", "View", "Ctrl+`", [this]() { toggleTerminal(); }});
    entries.push_back({"Toggle Helheim Particles", "View", "Ambient FX", [this]() { toggleParticles(); }});
    entries.push_back({"Cycle App-Canvas Backdrop", "View", "Obsidian / Cinematic / Gilded", [this]() { cycleBackground(); }});
    entries.push_back({"AI Chat: Show Panel", "View", "BYOK workspace assistant", [this]() { showAIChatPanel(); }});
    entries.push_back({"AI Chat: Provider Keys...", "Tools", "API keys and model discovery", [this]() { showAIProviderSettings(); }});
    entries.push_back({"Antigravity: Show Panel", "View", "Google Antigravity ACP client", [this]() { showAntigravityPanel(); }});
    entries.push_back({"Toggle Vim / Standard Mode", "Editor", "Switch keymap", [this]() { toggleEditorMode(); }});
    entries.push_back({"Find & Replace...", "Editor", "Ctrl+F", [this]() { openFindReplace(true); }});
    entries.push_back({"Go to Line...", "Editor", "Ctrl+G", [this]() { openGotoLine(); }});
    entries.push_back({"Mimir: Snippets & Completions...", "Editor", "Ctrl+Space", [this]() { openSnippetsAndCompletions(); }});
    entries.push_back({"Duplicate Line", "Editor", "Ctrl+Shift+D", [this]() { m_bridge->duplicateLine(); updateStatusBar(); }});
    entries.push_back({"Delete Line", "Editor", "Ctrl+Shift+K", [this]() { m_bridge->deleteLine(); updateStatusBar(); }});
    entries.push_back({"Move Line Up", "Editor", "Alt+Up", [this]() { m_bridge->moveLineUp(); }});
    entries.push_back({"Move Line Down", "Editor", "Alt+Down", [this]() { m_bridge->moveLineDown(); }});
    entries.push_back({"Toggle Line Comment", "Editor", "Ctrl+/", [this]() { m_bridge->toggleComment(); }});
    entries.push_back({"Trim Trailing Whitespace", "Editor", "Clean lines", [this]() { m_bridge->trimTrailingWhitespace(); }});
    entries.push_back({"Multi-Cursor: Add Cursor Below", "Editor", "Ctrl+Alt+Down", [this]() { m_bridge->addCursorBelow(); }});
    entries.push_back({"Multi-Cursor: Add Cursor Above", "Editor", "Ctrl+Alt+Up", [this]() { m_bridge->addCursorAbove(); }});
    entries.push_back({"Multi-Cursor: Add Next Occurrence", "Editor", "Ctrl+Alt+D", [this]() { m_bridge->addNextOccurrence(); }});
    entries.push_back({"Multi-Cursor: Clear Extra Cursors", "Editor", "Esc", [this]() { m_bridge->clearExtraCursors(); }});
    entries.push_back({"Zoom In", "Editor", "Ctrl+=", [this]() { m_bridge->adjustFontSize(1); updateStatusBar(); }});
    entries.push_back({"Zoom Out", "Editor", "Ctrl+-", [this]() { m_bridge->adjustFontSize(-1); updateStatusBar(); }});
    entries.push_back({"Reset Zoom", "Editor", "Ctrl+0", [this]() { m_bridge->resetFontSize(); updateStatusBar(); }});
    entries.push_back({"Reload Lua & Raven Scripts", "Plugins", "plugins/*.lua, ui.rvs", [this]() { reloadPlugins(); }});
    entries.push_back({"Continuity: Checkpoint Note Now", "Notes", "Flush snapshot + journal", [this]() { checkpointContinuity(); }});
    entries.push_back({"Continuity: Restore Recovered Note", "Notes", "Crash recovery", [this]() { restoreRecoveredNote(); }});
    entries.push_back({"Continuity: Undo Revision", "Notes", "Step back through the journal", [this]() { undoContinuityRevision(); }});
    entries.push_back({"Continuity: Redo Revision", "Notes", "Step forward through the journal", [this]() { redoContinuityRevision(); }});
    entries.push_back({"Problems: Show Panel", "View", "Diagnostics", [this]() { showProblemsPanel(); }});
    entries.push_back({"Notifications: Show Panel", "View", "Editor notification journal", [this]() { showNotificationsPanel(); }});
    entries.push_back({"Notifications: Clear All", "View", "Reset notification log", [this]() { clearNotifications(); }});
    entries.push_back({"Extensions: Show Manager", "Extensions", "Language support & conflicts", [this]() { showExtensionsPanel(); }});
    entries.push_back({"Extensions: Open Modal...", "Extensions", "Ctrl+Shift+E", [this]() { showExtensionsModal(); }});
    entries.push_back({"Extensions: Reload Manifests", "Extensions", "Scan workspace extensions/", [this]() { reloadExtensions(); }});
    entries.push_back({"Extensions: Rescan Compilers", "Extensions", "Detect toolchains", [this]() { rescanCompilers(); }});
    entries.push_back({"Pantheon of the Nine Realms", "Help", "Norse cosmology, realms & deities", [this]() { openPantheon(); }});
    entries.push_back({"About Hela", "Help", "Author, Links & MPL-2.0", [this]() { openAbout(); }});
    entries.push_back({"Check for Updates...", "Help", "Auto-updater: summon the newest release", [this]() { openUpdateDialog(); }});

    if (m_lua) {
        for (const auto& cmd : m_lua->commands()) {
            const std::string cmdName = cmd.name;
            entries.push_back({cmd.name, "Lua", cmd.detail, [this, cmdName]() {
                m_lua->invokeCommand(cmdName);
            }});
        }
    }

    // Index workspace files via live efsw-backed WorkspaceIndex
    for (const auto& item : m_workspaceIndex.query("", 250)) {
        const auto p = item.fullPath;
        entries.push_back({item.filename, "File", item.relativePath, [this, p]() {
            openPath(p);
        }});
    }

    m_palette->open(std::move(entries));
}

void HelaApp::openAbout() {
    ui::showAboutDialog(m_window);
}

void HelaApp::openUpdateDialog() {
    if (!m_updater || !m_updateDialog) {
        return;
    }
    if (!m_config.updateEnabled) {
        notifications().post(NotificationSeverity::Info, "Updater",
                             "Auto-update is disabled in hela.toml",
                             "Set [update] enabled = true to re-enable release checks.");
        return;
    }
    m_updateDialog->open(m_window);
    if (m_updater->snapshot().state == update::UpdateState::Idle) {
        m_updater->checkForUpdate();
    }
}

void HelaApp::openPantheon() {
    ui::showPantheonDialog(m_window);
}

void HelaApp::openFindReplace(bool replaceMode) {
    if (m_findReplace) {
        m_findReplace->open(m_window, replaceMode);
    }
}

void HelaApp::openGotoLine() {
    if (m_gotoLine) {
        m_gotoLine->open(m_window);
    }
}

void HelaApp::applyLanguageSupport() {
    if (!m_extensions || !m_bridge) {
        return;
    }
    std::vector<std::pair<std::string, std::string>> mappings;
    for (const auto& mapping : m_extensions->syntaxMappings()) {
        mappings.emplace_back(mapping.pattern, mapping.grammar);
    }
    m_bridge->applySyntaxMappings(mappings);
    m_lastSyntaxGen = m_extensions->generation();
}

void HelaApp::openLanguageServerForActiveFile() {
    if (!m_extensions || !m_bridge) {
        return;
    }
    const auto activePath = m_bridge->activeFilePath();
    if (activePath.empty()) {
        return;
    }
    const auto rule = m_extensions->languageForPath(activePath);
    if (!rule) {
        return;
    }
    const auto lspServers = m_extensions->lspServersForLanguage(rule->languageId);
    if (lspServers.empty()) {
        return;
    }
    std::vector<lsp::ServerCandidate> candidates;
    for (const auto& info : lspServers) {
        lsp::ServerCandidate candidate;
        candidate.id = info.id;
        candidate.name = info.name.empty() ? info.id : info.name;
        candidate.executable = info.available ? info.executable : std::string();
        candidate.args = info.args;
        candidates.push_back(std::move(candidate));
    }
    m_lsp.openDocument(activePath, rule->languageId, rule->lspLanguageId,
                       m_bridge->activeBufferText(), candidates, m_workspaceDir);
}

bool HelaApp::expandSnippetPrefixAtCursor() {
    if (!m_extensions || !m_bridge) {
        return false;
    }
    const auto activePath = m_bridge->activeFilePath();
    if (activePath.empty()) {
        return false;
    }
    const auto rule = m_extensions->languageForPath(activePath);
    if (!rule) {
        return false;
    }
    const std::string word = m_bridge->wordBeforeCursor();
    if (word.empty()) {
        return false;
    }
    ext::SnippetDefinition matched;
    bool found = false;
    for (const auto& def : m_extensions->snippetsForLanguage(rule->languageId)) {
        if (def.prefix == word) {
            matched = def;
            found = true;
            break;
        }
    }
    if (!found) {
        return false;
    }
    const auto offsetOpt = m_bridge->activeCursorByteOffset();
    if (!offsetOpt || *offsetOpt < word.size()) {
        return false;
    }
    const size_t offset = *offsetOpt;
    editor::SnippetContext context;
    context.filename = activePath.string();
    context.directory = m_workspaceDir.string();
    if (const char* clip = Rclipboard_get_text()) {
        context.clipboard = clip;
    }
    const auto expanded = editor::expandSnippet(matched.body, context);
    m_bridge->insertSnippetText(offset - word.size(), word.size(), expanded.text,
                                expanded.placement.cursorStart, expanded.placement.cursorEnd,
                                expanded.placement.hasSelection);
    updateStatusBar();
    return true;
}

void HelaApp::openSnippetsAndCompletions() {
    if (!m_completion || !m_bridge) {
        return;
    }
    const auto activePath = m_bridge->activeFilePath();
    const std::string languageId =
        (m_extensions && !activePath.empty()) ? m_extensions->languageIdForPath(activePath)
                                              : std::string("plaintext");
    const auto rule = (m_extensions && !activePath.empty())
                          ? m_extensions->languageForPath(activePath)
                          : std::nullopt;
    const std::string displayName =
        m_extensions ? m_extensions->languageDisplayName(languageId) : languageId;

    m_completionOffset = m_bridge->activeCursorByteOffset().value_or(0);
    const std::string word = m_bridge->wordBeforeCursor();
    m_completionWordLength = word.size();
    const auto lineCol = m_bridge->activeCursorLineColumn();
    m_completionLine = std::max(0, lineCol.first - 1);
    m_completionChar = std::max(0, lineCol.second - 1);
    m_completionLanguage = languageId;
    m_completionRequest = 0;

    std::vector<ui::CompletionEntry> entries;
    if (m_extensions) {
        for (const auto& def : m_extensions->snippetsForLanguage(languageId)) {
            ui::CompletionEntry entry;
            entry.label = def.prefix;
            entry.detail = def.title.empty() ? def.description : def.title;
            entry.insertText = def.body;
            entry.source = "SNIPPET";
            entry.languageId = def.languageId;
            entry.isSnippet = true;
            entries.push_back(std::move(entry));
        }
    }

    std::string lspNote = "Snippets only \xe2\x80\x94 no language server is configured for this language.";
    if (!activePath.empty() && !languageId.empty()) {
        const uint64_t requestId =
            m_lsp.requestCompletion(activePath, m_completionLine, m_completionChar);
        if (requestId != 0) {
            m_completionRequest = requestId;
            const std::string server = m_lsp.serverNameForLanguage(languageId);
            lspNote = "**LSP:** " + ui::mdEscape(server.empty() ? languageId : server) +
                      "  \xe2\x80\xa2  requesting completions...";
        } else if (rule && !rule->lspServers.empty()) {
            const std::string note = m_lsp.noteForLanguage(languageId);
            lspNote = note.empty() ? "**LSP:** no language server is running for this language."
                                   : "**LSP:** " + ui::mdEscape(note);
        }
    }

    m_completion->open(
        std::move(entries), displayName, lspNote, m_completionRequest,
        [this](const ui::CompletionEntry& entry) {
            if (!m_bridge) {
                return;
            }
            const std::string text = m_bridge->activeBufferText();
            size_t replaceStart = m_completionOffset >= m_completionWordLength
                                      ? m_completionOffset - m_completionWordLength
                                      : 0;
            size_t replaceLength = m_completionWordLength;
            if (!entry.isSnippet && entry.startLine >= 0 && entry.endLine >= 0) {
                const size_t start = lsp::LspManager::byteOffsetForPosition(
                    text, entry.startLine, entry.startCharacter);
                const size_t end = lsp::LspManager::byteOffsetForPosition(
                    text, entry.endLine, entry.endCharacter);
                replaceStart = std::min(start, text.size());
                replaceLength = end >= start ? std::min(end - start, text.size() - replaceStart) : 0;
            }
            editor::SnippetContext context;
            context.filename = m_bridge->activeFilePath().string();
            context.directory = m_workspaceDir.string();
            if (const char* clip = Rclipboard_get_text()) {
                context.clipboard = clip;
            }
            if (entry.isSnippet || entry.snippetFormat) {
                const auto expanded = editor::expandSnippet(entry.insertText, context);
                m_bridge->insertSnippetText(replaceStart, replaceLength, expanded.text,
                                            expanded.placement.cursorStart,
                                            expanded.placement.cursorEnd,
                                            expanded.placement.hasSelection);
            } else {
                m_bridge->insertSnippetText(replaceStart, replaceLength, entry.insertText,
                                            entry.insertText.size(), entry.insertText.size(), false);
            }
            updateStatusBar();
        });
}

bool HelaApp::handleGlobalShortcut(uint32_t key, uint32_t modifiers) {
    const bool ctrl = (modifiers & R_MOD_CTRL) != 0;
    const bool shift = (modifiers & R_MOD_SHIFT) != 0;
    const bool alt = (modifiers & R_MOD_ALT) != 0;
    if (!ctrl && !alt && !shift && key == R_KEY_TAB) {
        if (expandSnippetPrefixAtCursor()) {
            return true;
        }
    }
    if (ctrl && !alt && key == R_KEY_SPACE) {
        openSnippetsAndCompletions();
        return true;
    }
    if (ctrl && !alt && key == R_KEY_P) {
        openCommandPalette();
        return true;
    }
    if (ctrl && !alt && shift && key == R_KEY_E) {
        showExtensionsModal();
        return true;
    }
    if (ctrl && !alt && (key == R_KEY_F || key == R_KEY_H)) {
        openFindReplace(true);
        return true;
    }
    if (ctrl && !alt && key == R_KEY_G) {
        openGotoLine();
        return true;
    }
    if (ctrl && !alt && shift && key == R_KEY_O) {
        openFolderDialog();
        return true;
    }
    if (ctrl && !alt && !shift && key == R_KEY_O) {
        openFileDialog();
        return true;
    }
    if (ctrl && !alt && shift && key == R_KEY_S) {
        saveFileAsDialog();
        return true;
    }
    if (ctrl && !alt && !shift && key == R_KEY_S) {
        saveFile();
        return true;
    }
    if (ctrl && !alt && !shift && key == R_KEY_B) {
        toggleExplorer();
        return true;
    }
    if (ctrl && !alt && key == R_KEY_GRAVE) {
        toggleTerminal();
        return true;
    }
    if (ctrl && alt && key == R_KEY_DOWN) {
        m_bridge->addCursorBelow();
        return true;
    }
    if (ctrl && alt && key == R_KEY_UP) {
        m_bridge->addCursorAbove();
        return true;
    }
    if (ctrl && alt && key == R_KEY_D) {
        m_bridge->addNextOccurrence();
        return true;
    }
    if (ctrl && !alt && !shift && key == R_KEY_D) {
        if (!m_bridge->isVimMode()) {
            m_bridge->addNextOccurrence();
            return true;
        }
        return false;
    }
    if (ctrl && !alt && shift && key == R_KEY_D) {
        m_bridge->duplicateLine();
        updateStatusBar();
        return true;
    }
    if (ctrl && !alt && shift && key == R_KEY_K) {
        m_bridge->deleteLine();
        updateStatusBar();
        return true;
    }
    if (!ctrl && alt && key == R_KEY_UP) {
        m_bridge->moveLineUp();
        return true;
    }
    if (!ctrl && alt && key == R_KEY_DOWN) {
        m_bridge->moveLineDown();
        return true;
    }
    if (ctrl && !alt && key == R_KEY_SLASH) {
        m_bridge->toggleComment();
        return true;
    }
    if (ctrl && !alt && key == R_KEY_EQUAL) {
        m_bridge->adjustFontSize(1);
        updateStatusBar();
        return true;
    }
    if (ctrl && !alt && key == R_KEY_MINUS) {
        m_bridge->adjustFontSize(-1);
        updateStatusBar();
        return true;
    }
    if (ctrl && !alt && key == R_KEY_0) {
        m_bridge->resetFontSize();
        updateStatusBar();
        return true;
    }
    return false;
}

void HelaApp::setWorkspaceDirectory(const std::filesystem::path& dir) {
    if (dir.empty() || !std::filesystem::is_directory(dir)) {
        notifications().post(NotificationSeverity::Missing, "Workspace",
                             "Folder not found: " + dir.filename().string(), dir.string());
        return;
    }
    m_workspaceDir = dir;
    m_workspaceIndex.setRoot(m_workspaceDir);
    if (m_fileBrowser != R_INVALID_ID) {
        Rfile_browser_set_directory(m_fileBrowser, m_workspaceDir.string().c_str());
    }
    if (m_gitStudio) {
        m_gitStudio->setWorkspace(m_workspaceDir);
    }
    if (m_continuity) {
        m_continuity->setWorkspace(m_workspaceDir);
        m_lastContinuityGeneration = std::numeric_limits<uint64_t>::max();
        m_lastContinuityCaret.reset();
        if (m_continuityPanel) {
            m_continuityPanel->refresh();
        }
    }
    if (m_extensions) {
        m_extensions->init(m_config, m_workspaceDir);
    }
    if (m_aiChatPanel) {
        m_aiChatPanel->setWorkspace(m_workspaceDir);
    }
    if (m_antigravityPanel) {
        m_antigravityPanel->setWorkspace(m_workspaceDir);
    }
    m_lsp.shutdown();
    m_lastSyncedDocGen = std::numeric_limits<uint64_t>::max();
    m_lastObservedDocGen = std::numeric_limits<uint64_t>::max();
    updateStatusBar();
}

void HelaApp::updateStatusBar() {
    if (m_statusLabel == R_INVALID_ID || !m_bridge) {
        return;
    }
    std::string status = m_bridge->activeBufferSummary();
    const auto activePath = m_bridge->activeFilePath();
    const auto cursorPos = m_bridge->activeCursorLineColumn();
    status += "  |  Ln " + std::to_string(cursorPos.first) + ", Col " +
              std::to_string(cursorPos.second);
    status += "  |  zoom " + std::to_string(static_cast<int>(m_bridge->fontSize())) + "px";

    // Language id / grammar / compiler come from the extension manager rules.
    std::string grammar;
    std::string activeLanguageId;
    bool languageHasLsp = false;
    if (m_extensions && !activePath.empty()) {
        if (auto rule = m_extensions->languageForPath(activePath)) {
            grammar = rule->grammar;
            activeLanguageId = rule->languageId;
            languageHasLsp = !rule->lspServers.empty();
            status += "  |  " + (rule->displayName.empty() ? rule->languageId : rule->displayName);
            if (auto compiler = m_extensions->compilerForLanguage(rule->languageId)) {
                status += " · " + compiler->id +
                          (compiler->version.empty() ? std::string() : " " + compiler->version);
            } else if (!rule->compilers.empty() && m_extensions->compilersScanned()) {
                status += " · compiler: missing";
            }
            const size_t snippetCount = m_extensions->snippetsForLanguage(rule->languageId).size();
            if (snippetCount > 0) {
                status += " · snippets:" + std::to_string(snippetCount);
            }
        }
    }

    if (auto branch = m_git.currentBranch(m_workspaceDir)) {
        status += "  |  git:" + *branch;
        if (auto st = m_git.status(m_workspaceDir)) {
            if (st->modified > 0 || st->untracked > 0 || st->added > 0) {
                status += " (~" + std::to_string(st->modified) +
                          " +" + std::to_string(st->added) +
                          " ?" + std::to_string(st->untracked) + ")";
            }
        }
    }

    if (!activePath.empty()) {
        if (grammar == "cpp") {
            const std::string text = m_bridge->activeBufferText();
            if (m_treeSitter.parse(text)) {
                const auto folds = m_treeSitter.extractFoldRanges();
                status += "  |  AST folds:" + std::to_string(folds.size());
            }
        }
        if (!activeLanguageId.empty() && m_lsp.runningForLanguage(activeLanguageId)) {
            const std::string server = m_lsp.serverNameForLanguage(activeLanguageId);
            const auto diags = m_lsp.diagnosticsForPath(activePath);
            status += "  |  lsp:" + (server.empty() ? activeLanguageId : server) +
                      " diags:" + std::to_string(diags.size());
        } else if (languageHasLsp && m_extensions && m_extensions->compilersScanned()) {
            status += "  |  lsp: offline";
        }
    }

    status += "  |  files:" + std::to_string(m_workspaceIndex.fileCount());
    if (m_continuity) {
        const std::string continuitySummary = m_continuity->statusBarSummary();
        m_lastContinuityStatusBar = continuitySummary;
        if (!continuitySummary.empty()) {
            status += "  |  " + continuitySummary;
        }
    }
    status += "  |  " + m_workspaceDir.filename().string();
    Rlabel_set_text(m_statusLabel, status.c_str());
}

void HelaApp::updateNotificationStatus() {
    const NotificationCounts counts = notifications().counts();

    // Tint the bell by the worst severity present so the count is readable at a glance.
    if (m_notifyBell != R_INVALID_ID) {
        if (counts.crash + counts.error > 0) {
            Rwidget_set_color(m_notifyBell, R_COLOR_TEXT, 0.98f, 0.48f, 0.44f, 1.0f);
        } else if (counts.missing > 0) {
            Rwidget_set_color(m_notifyBell, R_COLOR_TEXT, 0.58f, 0.86f, 0.99f, 1.0f);
        } else if (counts.total > 0) {
            Rwidget_set_color(m_notifyBell, R_COLOR_TEXT, 0.98f, 0.80f, 0.42f, 1.0f);
        } else {
            Rwidget_set_color(m_notifyBell, R_COLOR_TEXT, ui::palette::kTextMuted.r,
                              ui::palette::kTextMuted.g, ui::palette::kTextMuted.b, 1.0f);
        }
    }

    if (m_notifyLabel == R_INVALID_ID) {
        return;
    }
    if (counts.total == 0) {
        Rlabel_set_text(m_notifyLabel, "");
        return;
    }
    std::string text;
    const auto append = [&text](size_t count, const char* label) {
        if (count == 0) {
            return;
        }
        if (!text.empty()) {
            text += " · ";
        }
        text += std::to_string(count) + " " + label;
    };
    append(counts.crash + counts.error, "errors");
    append(counts.missing, "missing");
    append(counts.warning, "warnings");
    if (text.empty()) {
        text = std::to_string(counts.info) + " notes";
    }
    if (counts.unseen > 0) {
        text += " (" + std::to_string(counts.unseen) + " unseen)";
    }
    Rlabel_set_text(m_notifyLabel, text.c_str());
    if (counts.crash + counts.error > 0) {
        Rlabel_set_color(m_notifyLabel, 0.98f, 0.48f, 0.44f, 1.0f);
    } else if (counts.missing > 0) {
        Rlabel_set_color(m_notifyLabel, 0.58f, 0.86f, 0.99f, 1.0f);
    } else {
        Rlabel_set_color(m_notifyLabel, 0.98f, 0.80f, 0.42f, 1.0f);
    }
}

void HelaApp::toggleNotificationCenter() {
    if (m_notifyPopup != R_INVALID_ID && Rpopup_is_open(m_notifyPopup)) {
        Rpopup_close(m_notifyPopup, 0);
        return;
    }
    ensureNotificationPopup();
    if (m_notifyPopup == R_INVALID_ID) {
        return;
    }
    notifications().markAllSeen();
    if (m_notifyPopupPanel) {
        m_notifyPopupPanel->refresh();
    }
    updateNotificationStatus();

    // Anchor the flyout above the bell, right-aligned to it; Raven nudges it back inside
    // the window when it would overflow.
    float bx = 0.0f;
    float by = 0.0f;
    float bw = 0.0f;
    float bh = 0.0f;
    Rwidget_get_rect(m_notifyBell, &bx, &by, &bw, &bh);
    const float popupWidth = 460.0f;
    const float popupHeight = 560.0f;
    const float x = bx + bw - popupWidth;
    const float y = by - popupHeight - 6.0f;
    Rpopup_open(m_window, m_notifyPopup, x, y, nullptr, nullptr);
}

void HelaApp::ensureNotificationPopup() {
    if (m_notifyPopup != R_INVALID_ID) {
        return;
    }
    Rid card = ui::makeRaisedCard(12.0f);
    Rwidget_set_size(card, 460.0f, 560.0f);
    m_notifyPopupPanel = std::make_unique<ui::NotificationsPanel>([this]() {
        updateNotificationStatus();
    });
    Rslot_set_fill(m_notifyPopupPanel->widget(), 1.0f);
    Rwidget_add_child(card, m_notifyPopupPanel->widget());
    m_notifyPopup = card;
}

void HelaApp::refreshProblems(bool force) {
    if (!m_problemsPanel || !m_bridge) {
        return;
    }
    if (force) {
        m_problemsPanel->invalidate();
    }
    const auto activePath = m_bridge->activeFilePath();
    std::string languageId;
    if (m_extensions && !activePath.empty()) {
        if (const auto rule = m_extensions->languageForPath(activePath)) {
            languageId = rule->languageId;
        }
    }
    const bool lspRunning = !languageId.empty() && m_lsp.runningForLanguage(languageId);
    std::string note;
    if (!lspRunning) {
        if (!languageId.empty()) {
            note = m_lsp.noteForLanguage(languageId);
        }
        if (note.empty()) {
            note = "no language server is running for this file";
        }
    }
    const std::string serverName =
        lspRunning ? m_lsp.serverNameForLanguage(languageId) : std::string();
    m_problemsPanel->refresh(m_lsp.diagnosticsForPath(activePath), activePath, lspRunning, note,
                             serverName);
}

void HelaApp::syncContinuity() {
    if (!m_continuity || !m_bridge) {
        return;
    }
    const uint64_t generation = m_bridge->documentGeneration();
    const std::optional<size_t> caret = m_bridge->activeCursorByteOffset();
    if (generation != m_lastContinuityGeneration || caret != m_lastContinuityCaret) {
        m_lastContinuityGeneration = generation;
        m_lastContinuityCaret = caret;
        m_continuity->sync(m_bridge->activeBufferName(), m_bridge->activeBufferText(),
                           m_bridge->activeCursorByteOffsets());
        if (m_continuityPanel) {
            m_continuityPanel->refresh();
        }
    }
    if (m_continuity->tick(ContinuityBridge::nowMs())) {
        // Interval checkpoint: the journal shrank and a fresh snapshot landed on disk.
        if (m_continuityPanel) {
            m_continuityPanel->refresh();
        }
    }
    // Keep the Raven status bar in lockstep with the journal (revision, pending recovery,
    // engine availability) instead of waiting for some other action to redraw it.
    if (m_continuity->statusBarSummary() != m_lastContinuityStatusBar) {
        updateStatusBar();
    }
}

void HelaApp::checkpointContinuity() {
    if (!m_continuity) {
        return;
    }
    if (m_continuity->checkpoint(ContinuityBridge::nowMs())) {
        const auto status = m_continuity->status();
        logger()->info("Continuity: checkpoint written for '{}' rev {}", status.noteName,
                       status.revision);
    }
    if (m_continuityPanel) {
        m_continuityPanel->refresh();
    }
    updateStatusBar();
}

void HelaApp::restoreRecoveredNote() {
    if (!m_continuity || !m_bridge) {
        return;
    }
    if (!m_continuity->hasPendingRecovery()) {
        logger()->info("Continuity: no recovered note pending");
        if (m_continuityPanel) {
            m_continuityPanel->refresh();
        }
        return;
    }
    const std::string note = m_continuity->pendingRecoveryNote();
    const std::string text = m_continuity->pendingRecoveryText();
    if (!m_continuity->acceptRecovery()) {
        return;
    }
    m_bridge->setActiveBufferText(text);
    m_lastContinuityGeneration = std::numeric_limits<uint64_t>::max();
    m_lastContinuityCaret.reset();
    logger()->info("Continuity: recovered note '{}' ({} bytes) restored into the editor",
                   note, text.size());
    updateStatusBar();
    if (m_continuityPanel) {
        m_continuityPanel->refresh();
    }
}

void HelaApp::undoContinuityRevision() {
    if (!m_continuity || !m_bridge) {
        return;
    }
    if (auto text = m_continuity->undoNote()) {
        m_bridge->setActiveBufferText(*text);
        m_lastContinuityGeneration = std::numeric_limits<uint64_t>::max();
        m_lastContinuityCaret.reset();
        updateStatusBar();
        if (m_continuityPanel) {
            m_continuityPanel->refresh();
        }
    }
}

void HelaApp::redoContinuityRevision() {
    if (!m_continuity || !m_bridge) {
        return;
    }
    if (auto text = m_continuity->redoNote()) {
        m_bridge->setActiveBufferText(*text);
        m_lastContinuityGeneration = std::numeric_limits<uint64_t>::max();
        m_lastContinuityCaret.reset();
        updateStatusBar();
        if (m_continuityPanel) {
            m_continuityPanel->refresh();
        }
    }
}

void HelaApp::onFrame(double deltaSeconds, void* userData) {
    auto* app = static_cast<HelaApp*>(userData);
    if (app && app->m_initialized) {
        app->frameTick(deltaSeconds);
    }
}

void HelaApp::onRavenError(RError code, RSeverity severity, const char* detail) {
    const char* name = Rerror_to_string(code);
    std::string title = std::string("Raven: ") + (name ? name : "error");
    const std::string body = detail ? detail : "";
    const bool isError = severity == R_SEVERITY_ERROR || severity == R_SEVERITY_FATAL;
    notifications().post(isError ? NotificationSeverity::Error : NotificationSeverity::Warning,
                         "Raven", std::move(title), body);
}

void HelaApp::onLeftTabChanged(Rid tabView, int index, void* userData) {
    auto* app = static_cast<HelaApp*>(userData);
    if (!app) {
        return;
    }
    const Rid content = Rtab_view_get_tab(tabView, index);
    if (app->m_continuityPanel && content == app->m_continuityPanel->widget()) {
        app->m_continuityPanel->refresh();
    } else if (app->m_gitStudio && content == app->m_gitStudio->widget()) {
        app->m_gitStudio->refresh();
    }
}

void HelaApp::onBottomTabChanged(Rid tabView, int index, void* userData) {
    auto* app = static_cast<HelaApp*>(userData);
    if (!app) {
        return;
    }
    const Rid content = Rtab_view_get_tab(tabView, index);
    if (app->m_notificationsPanel && content == app->m_notificationsPanel->widget()) {
        notifications().markAllSeen();
        app->m_notificationsPanel->refresh();
        app->updateNotificationStatus();
    } else if (app->m_problemsPanel && content == app->m_problemsPanel->widget()) {
        app->refreshProblems(true);
    } else if (app->m_extensionsPanel && content == app->m_extensionsPanel->widget()) {
        app->m_extensionsPanel->refresh();
    }
}

void HelaApp::frameTick(double /*deltaSeconds*/) {
    // Return keyboard focus to the editor whenever a modal closes.
    if (m_window != R_INVALID_ID && m_bridge) {
        const bool hasDialog = Rwindow_has_dialog(m_window) != 0;
        if (m_hadOpenDialog && !hasDialog) {
            Rwidget_focus(m_bridge->widget());
        }
        m_hadOpenDialog = hasDialog;
    }

    // Pane constraints are enforced before layout so a drag can never leave the
    // allowed +/-30% envelope, including while the OS resizes the window.
    if (m_mainSplitter) {
        m_mainSplitter->enforce();
    }
    if (m_rightSplitter) {
        m_rightSplitter->enforce();
    }

    if (m_particles) {
        m_particles->tick();
    }
    if (m_backdrop) {
        m_backdrop->tick();
    }
    if (m_bridge) {
        m_bridge->tick();
    }
    if (m_terminal && m_terminal->consumeDirty()) {
        Rwidget_invalidate(m_terminal->widget());
    }

    if (m_extensions) {
        m_extensions->drainUi();
        const uint64_t extensionGen = m_extensions->generation();
        if (extensionGen != m_lastExtensionGen) {
            m_lastExtensionGen = extensionGen;
            if (extensionGen != m_lastSyntaxGen) {
                applyLanguageSupport();
            }
            if (m_bridge && m_lastSyncedDocGen != std::numeric_limits<uint64_t>::max()) {
                openLanguageServerForActiveFile();
            }
            if (m_extensionsPanel) {
                m_extensionsPanel->refresh();
            }
            updateStatusBar();
        }
    }

    m_lsp.poll();
    if (m_bridge) {
        const uint64_t docGen = m_bridge->documentGeneration();
        const auto activePath = m_bridge->activeFilePath();
        if (docGen != m_lastObservedDocGen) {
            m_lastObservedDocGen = docGen;
            m_lspIdleFrames = 0;
        } else if (m_lspIdleFrames < 1000) {
            ++m_lspIdleFrames;
        }
        if (docGen != m_lastSyncedDocGen && m_lspIdleFrames >= 6 && !activePath.empty()) {
            m_lastSyncedDocGen = docGen;
            m_lsp.updateDocument(activePath, m_bridge->activeBufferText());
        }
    }

    const uint64_t notificationGen = notifications().generation();
    if (notificationGen != m_lastNotificationGen) {
        m_lastNotificationGen = notificationGen;
        if (m_notificationsPanel) {
            m_notificationsPanel->refresh();
        }
        if (m_notifyPopupPanel) {
            m_notifyPopupPanel->refresh();
        }
        updateNotificationStatus();
    }

    if (m_extensionsDialog) {
        m_extensionsDialog->tick();
    }
    if (m_aiChatPanel) {
        m_aiChatPanel->tick();
    }
    if (m_aiSettingsDialog) {
        m_aiSettingsDialog->tick();
    }
    if (m_antigravityPanel) {
        m_antigravityPanel->tick();
    }
    if (m_updateDialog) {
        m_updateDialog->tick();
    }

    ++m_frameCounter;
    if (m_frameCounter % 10 == 0 && m_bridge) {
        const auto pos = m_bridge->activeCursorLineColumn();
        const int zoom = static_cast<int>(m_bridge->fontSize());
        if (pos.first != m_lastStatusLine || pos.second != m_lastStatusColumn ||
            zoom != m_lastStatusFontStep) {
            m_lastStatusLine = pos.first;
            m_lastStatusColumn = pos.second;
            m_lastStatusFontStep = zoom;
            updateStatusBar();
        }
    }
    if (m_frameCounter % 20 == 0) {
        refreshProblems(false);
    }
}

int HelaApp::run() {
    if (!m_initialized) {
        return 1;
    }

    while (Rwait_frame(0.03)) {
        syncContinuity();
    }

    return 0;
}

void HelaApp::shutdown() {
    if (!m_initialized) {
        return;
    }

    Rset_frame_callback(nullptr, nullptr);
    m_lsp.shutdown();
    if (m_terminal) {
        m_terminal->stop();
    }
    m_updateDialog.reset();
    m_updater.reset();
    m_palette.reset();
    m_completion.reset();
    m_findReplace.reset();
    m_gotoLine.reset();
    m_extensionsDialog.reset();
    m_aiSettingsDialog.reset();
    m_antigravityPanel.reset();
    m_aiChatPanel.reset();
    m_notificationsPanel.reset();
    m_notifyPopupPanel.reset();
    if (m_notifyPopup != R_INVALID_ID) {
        if (Rpopup_is_open(m_notifyPopup)) {
            Rpopup_close(m_notifyPopup, 0);
        }
        Rwidget_destroy(m_notifyPopup);
        m_notifyPopup = R_INVALID_ID;
    }
    m_problemsPanel.reset();
    m_extensionsPanel.reset();
    m_continuityPanel.reset();
    m_gitStudio.reset();
    if (m_continuity) {
        m_continuity->shutdown();
        m_continuity.reset();
    }
    m_lastContinuityGeneration = std::numeric_limits<uint64_t>::max();
    m_ravenScript.reset();
    m_lua.reset();
    m_backdrop.reset();
    m_particles.reset();
    m_terminal.reset();
    m_bridge.reset();
    m_aiSettingsStore.reset();
    if (m_extensions) {
        m_extensions->shutdown();
        m_extensions.reset();
    }
    m_mainSplitter.reset();
    m_rightSplitter.reset();
    Rshutdown();
    m_initialized = false;
}

} // namespace hela
