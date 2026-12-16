#include "app/hela_app.hpp"
#include "bridge/continuity_bridge.hpp"
#include "bridge/zep_raven_bridge.hpp"
#include "core/logger.hpp"
#include "script/lua_host.hpp"
#include "script/raven_script_host.hpp"
#include "search/project_search.hpp"
#include "terminal/terminal_widget.hpp"
#include "ui/about_dialog.hpp"
#include "ui/command_palette.hpp"
#include "ui/continuity_panel.hpp"
#include "ui/git_studio_panel.hpp"
#include "ui/particle_overlay.hpp"

#include <Raven.h>

#include <filesystem>
#include <vector>

extern "C" const TSLanguage* tree_sitter_cpp();

namespace hela {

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

    Rinit(R_BACKEND_VULKAN);

    m_window = Rwindow_create(
        "HELA — Ruler of Helheim", m_config.windowWidth, m_config.windowHeight, R_WINDOW_DEFAULT);
    Rwindow_set_icon(m_window, nullptr, 0, 0);

    // Root overlay: layer 0 = IDE shell, layer 1 = ambient Helheim particle canvas
    Rid rootOverlay = Rwidget_create(R_WIDGET_OVERLAY);
    Rid rootVBox = Rwidget_create(R_WIDGET_VBOX);
    Rwidget_add_child(rootOverlay, rootVBox);

    buildMenuBar(rootVBox);

    // Outer horizontal splitter: [Left File Explorer] | [Center Editor + Bottom Terminal]
    Rid mainSplitter = Rwidget_create(R_WIDGET_SPLITTER);
    Rsplitter_set_orientation(mainSplitter, R_HORIZONTAL);
    Rsplitter_set_min_pane_size(mainSplitter, 180.0f);
    Rslot_set_fill(mainSplitter, 1.0f);
    Rwidget_add_child(rootVBox, mainSplitter);

    // Left pane: Tabbed Yggdrasil File Explorer + Helheim Git Studio
    m_explorerPane = Rwidget_create(R_WIDGET_TAB_VIEW);
    Rwidget_set_size(m_explorerPane, 290.0f, -1.0f);
    Rwidget_add_child(mainSplitter, m_explorerPane);

    Rid explorerTab = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(explorerTab, 6.0f);
    Rtab_view_add_tab(m_explorerPane, "Explorer", explorerTab);

    Rid explorerHeader = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(explorerHeader, 6.0f);
    Rwidget_add_child(explorerTab, explorerHeader);

    Rid explorerTitle = Rlabel_create("Yggdrasil Explorer");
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
            auto* app = static_cast<HelaApp*>(ud);
            app->m_bridge->openFile(path);
            app->updateStatusBar();
        }
    }, this);
    Rwidget_add_child(explorerTab, m_fileBrowser);

    m_gitStudio = std::make_unique<ui::GitStudioPanel>(
        m_git,
        [this](const std::filesystem::path& path) {
            m_bridge->openFile(path);
            updateStatusBar();
        },
        [this]() { updateStatusBar(); });
    m_gitStudio->setWorkspace(m_workspaceDir);
    Rtab_view_add_tab(m_explorerPane, "Git Studio", m_gitStudio->widget());

    // Right vertical splitter: [Zep Editor Canvas] / [ConPTY Terminal]
    Rid rightSplitter = Rwidget_create(R_WIDGET_SPLITTER);
    Rsplitter_set_orientation(rightSplitter, R_VERTICAL);
    Rsplitter_set_min_pane_size(rightSplitter, 120.0f);
    Rslot_set_fill(rightSplitter, 1.0f);
    Rwidget_add_child(mainSplitter, rightSplitter);

    m_bridge = std::make_unique<ZepRavenBridge>(m_window, m_config);
    Rslot_set_fill(m_bridge->widget(), 1.0f);
    Rwidget_add_child(rightSplitter, m_bridge->widget());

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

    m_terminalPane = Rwidget_create(R_WIDGET_VBOX);
    Rwidget_set_size(m_terminalPane, -1.0f, 220.0f);
    Rwidget_add_child(rightSplitter, m_terminalPane);

    Rid termHeader = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(termHeader, 8.0f);
    Rwidget_add_child(m_terminalPane, termHeader);
    Rid termTitle = Rlabel_create("Helheim Terminal (ConPTY)");
    Rslot_set_fill(termTitle, 1.0f);
    Rwidget_add_child(termHeader, termTitle);

    m_terminal = std::make_unique<terminal::TerminalWidget>();
    Rslot_set_fill(m_terminal->widget(), 1.0f);
    Rwidget_add_child(m_terminalPane, m_terminal->widget());
    m_terminal->start(m_workspaceDir.string());

    // Bottom status bar
    Rid statusBar = Rwidget_create(R_WIDGET_BORDER);
    Rborder_set_background(statusBar, 0.06f, 0.08f, 0.11f, 1.0f);
    Rborder_set_padding(statusBar, 10.0f, 4.0f, 10.0f, 4.0f);
    Rwidget_add_child(rootVBox, statusBar);

    m_statusLabel = Rlabel_create("Helheim Ready");
    Rwidget_add_child(statusBar, m_statusLabel);

    // Ambient particle overlay across the entire app canvas
    m_particles = std::make_unique<ui::ParticleOverlay>();
    Rwidget_add_child(rootOverlay, m_particles->widget());

    m_palette = std::make_unique<ui::CommandPalette>(m_window);
    m_workspaceIndex.setRoot(m_workspaceDir);
    m_treeSitter.setLanguage(tree_sitter_cpp());
    m_lsp.start("clangd", m_workspaceDir);

    // Scripting hosts: Lua 5.4 + sol2 (editor plugins) and Raven Script (UI actions)
    m_lua = std::make_unique<script::LuaHost>();
    m_lua->setEditorHooks({
        [this](const std::string& p) {
            m_bridge->openFile(p);
            updateStatusBar();
        },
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
    });
    reloadPlugins();

    Rwindow_set_content(m_window, rootOverlay);
    Rwidget_focus(m_bridge->widget());
    syncContinuity();
    updateStatusBar();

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
        m_bridge->openFile(path);
        updateStatusBar();
    }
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
        m_bridge->saveCurrentFileAs(path);
        Rfile_browser_refresh(m_fileBrowser);
        updateStatusBar();
    }
}

void HelaApp::toggleExplorer() {
    m_explorerVisible = !m_explorerVisible;
    Rwidget_set_visibility(m_explorerPane, m_explorerVisible ? R_VISIBLE : R_COLLAPSED);
}

void HelaApp::toggleTerminal() {
    m_terminalVisible = !m_terminalVisible;
    Rwidget_set_visibility(m_terminalPane, m_terminalVisible ? R_VISIBLE : R_COLLAPSED);
    if (m_terminalVisible && m_terminal) {
        Rwidget_focus(m_terminal->widget());
    } else if (m_bridge) {
        Rwidget_focus(m_bridge->widget());
    }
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
            m_bridge->openFile(p);
            if (m_lsp.isRunning()) {
                m_lsp.didOpen(lsp::LspClient::pathToUri(p), "cpp", m_bridge->activeBufferText());
            }
            updateStatusBar();
        }});
    }

    m_palette->open(std::move(entries));
}

void HelaApp::openAbout() {
    ui::showAboutDialog(m_window);
}

void HelaApp::setWorkspaceDirectory(const std::filesystem::path& dir) {
    if (dir.empty() || !std::filesystem::is_directory(dir)) {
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
    updateStatusBar();
}

void HelaApp::updateStatusBar() {
    if (m_statusLabel == R_INVALID_ID || !m_bridge) {
        return;
    }
    std::string status = m_bridge->activeBufferSummary();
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

    const auto activePath = m_bridge->activeFilePath();
    if (!activePath.empty() && (activePath.extension() == ".cpp" || activePath.extension() == ".hpp" ||
                                activePath.extension() == ".h" || activePath.extension() == ".c")) {
        const std::string text = m_bridge->activeBufferText();
        if (m_treeSitter.parse(text)) {
            const auto folds = m_treeSitter.extractFoldRanges();
            status += "  |  AST folds:" + std::to_string(folds.size());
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

int HelaApp::run() {
    if (!m_initialized) {
        return 1;
    }

    while (Rwait_frame(0.03)) {
        if (m_bridge) {
            m_bridge->tick();
        }
        syncContinuity();
        if (m_terminal && m_terminal->consumeDirty()) {
            Rwidget_invalidate(m_terminal->widget());
        }
        if (m_particles) {
            m_particles->tick();
        }
    }

    return 0;
}

void HelaApp::shutdown() {
    if (!m_initialized) {
        return;
    }

    m_lsp.stop();
    if (m_terminal) {
        m_terminal->stop();
    }
    m_palette.reset();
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
    Rshutdown();
    m_initialized = false;
}

} // namespace hela
