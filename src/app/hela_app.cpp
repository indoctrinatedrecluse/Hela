#include "app/hela_app.hpp"
#include "bridge/continuity_bridge.hpp"
#include "bridge/zep_raven_bridge.hpp"
#include "core/logger.hpp"
#include "core/notifications.hpp"
#include "extensions/compiler_detector.hpp"
#include "extensions/extension_manager.hpp"
#include "script/lua_host.hpp"
#include "script/raven_script_host.hpp"
#include "search/project_search.hpp"
#include "terminal/terminal_widget.hpp"
#include "ui/about_dialog.hpp"
#include "ui/command_palette.hpp"
#include "ui/continuity_panel.hpp"
#include "ui/extensions_panel.hpp"
#include "ui/git_studio_panel.hpp"
#include "ui/notifications_panel.hpp"
#include "ui/pane_splitter.hpp"
#include "ui/particle_overlay.hpp"
#include "ui/problems_panel.hpp"
#include "ui/ui_utils.hpp"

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

    Rerror_set_callback(&HelaApp::onRavenError);
    Rinit(R_BACKEND_VULKAN);

    m_window = Rwindow_create(
        "HELA — Ruler of Helheim", m_config.windowWidth, m_config.windowHeight, R_WINDOW_DEFAULT);
    Rwindow_set_icon(m_window, nullptr, 0, 0);

    // Root overlay: layer 0 = IDE shell, layer 1 = ambient Helheim particle canvas
    Rid rootOverlay = Rwidget_create(R_WIDGET_OVERLAY);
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

    Rid explorerHeader = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(explorerHeader, 6.0f);
    Rwidget_add_child(explorerTab, explorerHeader);

    Rid explorerTitle = ui::makeWrappedLabel("Yggdrasil Explorer");
    Rslot_set_fill(explorerTitle, 1.0f);
    Rwidget_add_child(explorerHeader, explorerTitle);

    Rid folderBtn = Rbutton_create("Folder...");
    Rbutton_set_clicked_callback(folderBtn, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->openFolderDialog();
    }, this);
    Rwidget_add_child(explorerHeader, folderBtn);

    m_fileBrowser = Rfile_browser_create();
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

    Rtab_view_add_tab(m_explorerPane, "Continuity", m_continuityPanel->widget());

    // Bottom pane: tabbed Terminal / Problems / Notifications / Extensions
    m_terminalPane = Rwidget_create(R_WIDGET_TAB_VIEW);
    Rwidget_set_clipping(m_terminalPane, R_TRUE);

    m_terminalTab = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(m_terminalTab, 4.0f);
    Rtab_view_add_tab(m_terminalPane, "Terminal", m_terminalTab);

    Rid termHeader = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(termHeader, 8.0f);
    Rwidget_add_child(m_terminalTab, termHeader);
    Rid termTitle = ui::makeWrappedLabel("Helheim Terminal (ConPTY)");
    Rslot_set_fill(termTitle, 1.0f);
    Rwidget_add_child(termHeader, termTitle);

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
    Rborder_set_background(statusBar, 0.06f, 0.08f, 0.11f, 1.0f);
    Rborder_set_padding(statusBar, 10.0f, 4.0f, 10.0f, 4.0f);
    Rwidget_add_child(rootVBox, statusBar);

    Rid statusRow = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(statusRow, 10.0f);
    Rwidget_set_clipping(statusRow, R_TRUE);
    Rwidget_add_child(statusBar, statusRow);

    m_statusLabel = Rlabel_create("Helheim Ready");
    Rslot_set_fill(m_statusLabel, 1.0f);
    Rwidget_add_child(statusRow, m_statusLabel);

    m_notifyLabel = Rlabel_create("");
    Rlabel_set_color(m_notifyLabel, 0.98f, 0.80f, 0.42f, 1.0f);
    Rwidget_add_child(statusRow, m_notifyLabel);

    // Ambient particle overlay across the entire app canvas
    m_particles = std::make_unique<ui::ParticleOverlay>();
    Rwidget_add_child(rootOverlay, m_particles->widget());

    m_palette = std::make_unique<ui::CommandPalette>(m_window);
    m_workspaceIndex.setRoot(m_workspaceDir);
    m_treeSitter.setLanguage(tree_sitter_cpp());

    // Language server: only spawn when clangd is available; otherwise record a miss
    const std::string clangdPath = ext::CompilerDetector::findOnPath("clangd");
    if (!clangdPath.empty()) {
        if (!m_lsp.start(clangdPath, m_workspaceDir)) {
            m_lspToolNote = "clangd failed to start (" + clangdPath + ")";
            notifications().post(NotificationSeverity::Warning, "LSP",
                                 "clangd could not be started", clangdPath);
        }
    } else {
        m_lspToolNote = "clangd not found (install LLVM/clangd and restart Hela)";
        notifications().post(NotificationSeverity::Missing, "LSP", "clangd not found",
                             "C/C++ diagnostics are disabled: clangd is not on PATH or in the LLVM install directory.");
    }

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
        {"hela.open_palette", [this]() { openCommandPalette(); }},
        {"hela.continuity_checkpoint", [this]() { checkpointContinuity(); }},
        {"hela.continuity_restore", [this]() { restoreRecoveredNote(); }},
        {"hela.extensions_reload", [this]() { reloadExtensions(); }},
        {"hela.extensions_scan", [this]() { rescanCompilers(); }},
        {"hela.notifications_clear", [this]() { clearNotifications(); }},
        {"hela.show_problems", [this]() { showProblemsPanel(); }},
        {"hela.show_notifications", [this]() { showNotificationsPanel(); }},
        {"hela.show_extensions", [this]() { showExtensionsPanel(); }},
    });
    reloadPlugins();

    Rwindow_set_content(m_window, rootOverlay);
    Rwidget_focus(m_bridge->widget());
    Rset_frame_callback(&HelaApp::onFrame, this);
    syncContinuity();
    updateStatusBar();
    updateNotificationStatus();
    refreshProblems(true);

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

    // Help menu
    Rid helpMenu = Rmenu_add_menu(menuBar, "Help");
    Rid aboutItem = Rmenu_add_item(helpMenu, "About Hela");
    Rmenu_item_set_clicked_callback(aboutItem, [](Rid, void* ud) {
        static_cast<HelaApp*>(ud)->openAbout();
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

    if (m_lsp.isRunning()) {
        m_lsp.didOpen(lsp::LspClient::pathToUri(target), languageId, m_bridge->activeBufferText());
    }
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
    entries.push_back({"Toggle Vim / Standard Mode", "Editor", "Switch keymap", [this]() { toggleEditorMode(); }});
    entries.push_back({"Reload Lua & Raven Scripts", "Plugins", "plugins/*.lua, ui.rvs", [this]() { reloadPlugins(); }});
    entries.push_back({"Continuity: Checkpoint Note Now", "Notes", "Flush snapshot + journal", [this]() { checkpointContinuity(); }});
    entries.push_back({"Continuity: Restore Recovered Note", "Notes", "Crash recovery", [this]() { restoreRecoveredNote(); }});
    entries.push_back({"Problems: Show Panel", "View", "Diagnostics", [this]() { showProblemsPanel(); }});
    entries.push_back({"Notifications: Show Panel", "View", "Editor notification journal", [this]() { showNotificationsPanel(); }});
    entries.push_back({"Notifications: Clear All", "View", "Reset notification log", [this]() { clearNotifications(); }});
    entries.push_back({"Extensions: Show Manager", "Extensions", "Language support & conflicts", [this]() { showExtensionsPanel(); }});
    entries.push_back({"Extensions: Reload Manifests", "Extensions", "Scan workspace extensions/", [this]() { reloadExtensions(); }});
    entries.push_back({"Extensions: Rescan Compilers", "Extensions", "Detect toolchains", [this]() { rescanCompilers(); }});
    entries.push_back({"About Hela", "Help", "Author, Links & MPL-2.0", [this]() { openAbout(); }});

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
    updateStatusBar();
}

void HelaApp::updateStatusBar() {
    if (m_statusLabel == R_INVALID_ID || !m_bridge) {
        return;
    }
    std::string status = m_bridge->activeBufferSummary();
    const auto activePath = m_bridge->activeFilePath();

    // Language id / grammar / compiler come from the extension manager rules.
    std::string grammar;
    if (m_extensions && !activePath.empty()) {
        if (auto rule = m_extensions->languageForPath(activePath)) {
            grammar = rule->grammar;
            status += "  |  " + (rule->displayName.empty() ? rule->languageId : rule->displayName);
            if (auto compiler = m_extensions->compilerForLanguage(rule->languageId)) {
                status += " · " + compiler->id +
                          (compiler->version.empty() ? std::string() : " " + compiler->version);
            } else if (!rule->compilers.empty() && m_extensions->compilersScanned()) {
                status += " · compiler: missing";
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
        if (m_lsp.isRunning()) {
            const auto diags = m_lsp.diagnosticsForUri(lsp::LspClient::pathToUri(activePath));
            status += "  |  LSP diags:" + std::to_string(diags.size());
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
    if (m_notifyLabel == R_INVALID_ID) {
        return;
    }
    const NotificationCounts counts = notifications().counts();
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

void HelaApp::refreshProblems(bool force) {
    if (!m_problemsPanel || !m_bridge) {
        return;
    }
    if (force) {
        m_problemsPanel->invalidate();
    }
    m_problemsPanel->refresh(m_lsp, m_bridge->activeFilePath(), m_lsp.isRunning(), m_lspToolNote);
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
        m_continuity->sync(m_bridge->activeBufferName(), m_bridge->activeBufferText(), caret);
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
            if (m_extensionsPanel) {
                m_extensionsPanel->refresh();
            }
            updateStatusBar();
        }
    }

    const uint64_t notificationGen = notifications().generation();
    if (notificationGen != m_lastNotificationGen) {
        m_lastNotificationGen = notificationGen;
        if (m_notificationsPanel) {
            m_notificationsPanel->refresh();
        }
        updateNotificationStatus();
    }

    ++m_frameCounter;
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
    m_lsp.stop();
    if (m_terminal) {
        m_terminal->stop();
    }
    m_palette.reset();
    m_notificationsPanel.reset();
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
    m_particles.reset();
    m_terminal.reset();
    m_bridge.reset();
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
