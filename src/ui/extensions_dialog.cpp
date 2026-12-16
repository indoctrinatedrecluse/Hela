#include "ui/extensions_dialog.hpp"
#include "ui/ui_utils.hpp"

#include <string>
#include <utility>
#include <vector>

namespace hela::ui {

namespace {

std::string joinList(const std::vector<std::string>& items, const std::string& separator) {
    std::string out;
    for (size_t i = 0; i < items.size(); ++i) {
        if (i > 0) {
            out += separator;
        }
        out += items[i];
    }
    return out;
}

void addTag(Rid wrapBox, const std::string& text, Rgb color) {
    Rwidget_add_child(wrapBox, makePill(text.c_str(), color));
}

} // namespace

ExtensionsDialog::ExtensionsDialog(ext::ExtensionManager& manager)
    : m_manager(manager) {}

void ExtensionsDialog::open(Rid window) {
    if (m_open || window == R_INVALID_ID || Rwindow_has_dialog(window)) {
        return;
    }
    m_window = window;
    m_open = true;
    m_renderedGeneration = UINT64_MAX;
    m_toggles.clear();

    Rid border = Rwidget_create(R_WIDGET_BORDER);
    Rborder_set_background(border, palette::kPanel.r, palette::kPanel.g, palette::kPanel.b, 0.985f);
    Rborder_set_outline(border, 1.0f, palette::kGold.r, palette::kGold.g, palette::kGold.b, 0.65f);
    Rborder_set_corner_radius(border, 14.0f, 14.0f, 14.0f, 14.0f);
    Rborder_set_padding(border, 18.0f, 16.0f, 18.0f, 16.0f);
    Rborder_set_shadow(border, 28.0f, 0.0f, 10.0f);
    Rwidget_set_size(border, 860.0f, 600.0f);
    Rwidget_set_clipping(border, R_TRUE);
    m_root = border;

    Rid vbox = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(vbox, 10.0f);
    Rwidget_add_child(border, vbox);

    Rid header = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(header, 9.0f);
    Rwidget_add_child(vbox, header);

    Rid icon = makeIcon("settings", 22.0f);
    Rslot_set_valign(icon, R_VALIGN_CENTER);
    Rwidget_add_child(header, icon);

    Rid titleBox = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(titleBox, 1.0f);
    Rslot_set_fill(titleBox, 1.0f);
    Rwidget_add_child(header, titleBox);
    Rwidget_add_child(titleBox, makeStyledLabel("Extensions", "title"));
    Rwidget_add_child(titleBox, makeStyledLabel(
        "Language packs, toolchains and conflict resolution for the Helheim workspace", "subtitle"));

    Rid closeBtn = makeIconButton("close", "Close");
    Rbutton_set_style(closeBtn, R_BUTTON_FLAT);
    Rbutton_set_clicked_callback(closeBtn, &ExtensionsDialog::onCloseClicked, this);
    Rwidget_add_child(header, closeBtn);

    Rid toolbar = Rwidget_create(R_WIDGET_WRAP_BOX);
    Rpanel_set_spacing(toolbar, 6.0f);
    Rwidget_add_child(vbox, toolbar);

    Rid reloadBtn = makeIconButton("refresh", "Reload Manifests");
    Rbutton_set_clicked_callback(reloadBtn, &ExtensionsDialog::onReloadClicked, this);
    Rwidget_add_child(toolbar, reloadBtn);

    Rid scanBtn = makeIconButton("search", "Rescan Compilers");
    Rbutton_set_clicked_callback(scanBtn, &ExtensionsDialog::onScanClicked, this);
    Rwidget_add_child(toolbar, scanBtn);

    m_summaryLabel = makeMarkdownLabel("Loading extensions...");
    Rwidget_add_child(vbox, m_summaryLabel);

    Rid scroll = Rwidget_create(R_WIDGET_SCROLL_BOX);
    Rslot_set_fill(scroll, 1.0f);
    configureHiddenScroll(scroll);
    Rwidget_add_child(vbox, scroll);

    m_content = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(m_content, 8.0f);
    Rwidget_set_clipping(m_content, R_TRUE);
    Rwidget_add_child(scroll, m_content);

    Rid footer = makeStyledLabel(
        "Changes apply immediately. Workspace manifests live under extensions/ and .hela/extensions/.", "dim");
    Rwidget_add_child(vbox, footer);

    rebuild();
    Rdialog_open(m_window, m_root, &ExtensionsDialog::onDialogClosed, this);
}

void ExtensionsDialog::onToggle(Rid checkbox, int checked, void* userData) {
    auto* self = static_cast<ExtensionsDialog*>(userData);
    for (const auto& binding : self->m_toggles) {
        if (binding.checkbox == checkbox) {
            self->m_manager.setExtensionEnabled(binding.extensionId, checked != 0);
            break;
        }
    }
}

void ExtensionsDialog::onReloadClicked(Rid /*button*/, void* userData) {
    if (auto* self = static_cast<ExtensionsDialog*>(userData)) {
        self->m_manager.requestReload();
    }
}

void ExtensionsDialog::onScanClicked(Rid /*button*/, void* userData) {
    if (auto* self = static_cast<ExtensionsDialog*>(userData)) {
        self->m_manager.requestCompilerScan(true);
    }
}

void ExtensionsDialog::onCloseClicked(Rid /*button*/, void* userData) {
    if (auto* self = static_cast<ExtensionsDialog*>(userData)) {
        self->close();
    }
}

void ExtensionsDialog::onDialogClosed(Rid /*dialog*/, int /*result*/, void* userData) {
    if (auto* self = static_cast<ExtensionsDialog*>(userData)) {
        self->m_open = false;
        self->m_window = R_INVALID_ID;
        self->m_root = R_INVALID_ID;
        self->m_content = R_INVALID_ID;
        self->m_summaryLabel = R_INVALID_ID;
        self->m_toggles.clear();
    }
}

void ExtensionsDialog::close() {
    if (m_open && m_root != R_INVALID_ID) {
        Rdialog_close(m_root, 0);
    }
}

void ExtensionsDialog::tick() {
    if (!m_open || m_content == R_INVALID_ID) {
        return;
    }
    if (m_manager.generation() != m_renderedGeneration) {
        rebuild();
    }
}

void ExtensionsDialog::rebuild() {
    if (m_content == R_INVALID_ID) {
        return;
    }
    m_renderedGeneration = m_manager.generation();
    m_toggles.clear();
    Rwidget_clear_children(m_content);

    const auto extensions = m_manager.extensions();
    const auto conflicts = m_manager.conflicts();
    const auto compilers = m_manager.compilers();

    size_t activeCount = 0;
    size_t detectedFrameworks = 0;
    for (const auto& ext : extensions) {
        if (ext.active) {
            ++activeCount;
        }
        if (!ext.manifest.detections.empty() && ext.detected && ext.manifest.enabled) {
            ++detectedFrameworks;
        }
    }
    size_t compilerCount = 0;
    for (const auto& compiler : compilers) {
        if (compiler.available) {
            ++compilerCount;
        }
    }

    std::string summary = "**" + std::to_string(activeCount) + "** active of **" +
                          std::to_string(extensions.size()) + "** extensions  \xe2\x80\xa2  **" +
                          std::to_string(compilerCount) + "** of **" +
                          std::to_string(compilers.size()) + "** tools detected  \xe2\x80\xa2  **" +
                          std::to_string(m_manager.allSnippets().size()) + "** snippets";
    if (detectedFrameworks > 0) {
        summary += "  \xe2\x80\xa2  **" + std::to_string(detectedFrameworks) + "** project packs";
    }
    if (!conflicts.empty()) {
        summary += "  \xe2\x80\xa2  **" + std::to_string(conflicts.size()) + "** conflicts resolved";
    }
    Rlabel_set_text(m_summaryLabel, summary.c_str());

    if (!conflicts.empty()) {
        Rid conflictsCard = makeCard(12.0f, palette::kPanelRaised, palette::kWarning, 10.0f, 0.55f);
        Rid conflictsBox = Rwidget_create(R_WIDGET_VBOX);
        Rpanel_set_spacing(conflictsBox, 6.0f);
        Rwidget_add_child(conflictsCard, conflictsBox);
        Rwidget_add_child(m_content, conflictsCard);

        Rwidget_add_child(conflictsBox, makeSectionHeader("warning", "Resolved Conflicts"));
        for (const auto& record : conflicts) {
            const std::string head = "**[" + mdEscape(record.scope) + "]** " + mdEscape(record.subject);
            Rwidget_add_child(conflictsBox, makeMarkdownLabel(head.c_str()));
            Rwidget_add_child(conflictsBox, makeStyledLabel(record.resolution.c_str(), "muted"));
        }
    }

    if (extensions.empty()) {
        Rid emptyCard = makeCard(12.0f);
        Rwidget_add_child(emptyCard, makeMarkdownLabel(
            "No extensions loaded.\n\nAdd JSON manifests under the workspace `extensions/` directory "
            "or `.hela/extensions/`."));
        Rwidget_add_child(m_content, emptyCard);
    }

    for (const auto& status : extensions) {
        const ext::ExtensionManifest& manifest = status.manifest;
        const bool enabled = manifest.enabled;

        Rid card = makeCard(12.0f,
                            enabled ? palette::kPanelRaised : Rgb{0.05f, 0.07f, 0.10f},
                            enabled ? palette::kBorderBright : palette::kBorder,
                            10.0f,
                            enabled ? 0.65f : 0.75f);
        Rid box = Rwidget_create(R_WIDGET_VBOX);
        Rpanel_set_spacing(box, 6.0f);
        Rwidget_add_child(card, box);
        Rwidget_add_child(m_content, card);

        Rid titleRow = Rwidget_create(R_WIDGET_HBOX);
        Rpanel_set_spacing(titleRow, 8.0f);
        Rwidget_add_child(box, titleRow);

        const std::string titleMd = "**" + mdEscape(manifest.name) + "**  `v" +
                                    mdEscape(manifest.version) + "`";
        Rid nameLabel = makeMarkdownLabel(titleMd.c_str());
        Rslot_set_fill(nameLabel, 1.0f);
        Rslot_set_valign(nameLabel, R_VALIGN_CENTER);
        Rwidget_add_child(titleRow, nameLabel);

        Rid sourcePill = makePill(manifest.builtin ? "BUILT-IN" : "WORKSPACE",
                                  manifest.builtin ? palette::kGold : palette::kFrost);
        Rslot_set_valign(sourcePill, R_VALIGN_CENTER);
        Rwidget_add_child(titleRow, sourcePill);

        std::string stateText = "DISABLED";
        Rgb stateColor = palette::kTextDim;
        if (!enabled) {
            stateText = "DISABLED";
        } else if (!status.detected) {
            stateText = "NOT DETECTED";
            stateColor = palette::kTextMuted;
        } else if (!status.missingCompilers.empty()) {
            stateText = "MISSING COMPILER";
            stateColor = palette::kWarning;
        } else if (!status.missingTools.empty()) {
            stateText = "MISSING TOOLS";
            stateColor = palette::kWarning;
        } else {
            stateText = "ACTIVE";
            stateColor = palette::kSuccess;
        }
        Rid categoryPill = makePill(manifest.category.c_str(), palette::kTextMuted);
        Rslot_set_valign(categoryPill, R_VALIGN_CENTER);
        Rwidget_add_child(titleRow, categoryPill);

        Rid statePill = makePill(stateText.c_str(), stateColor);
        Rslot_set_valign(statePill, R_VALIGN_CENTER);
        Rwidget_add_child(titleRow, statePill);

        Rid toggle = Rcheckbox_create("");
        Rcheckbox_set_style(toggle, R_CHECKBOX_SWITCH);
        Rcheckbox_set_checked(toggle, enabled ? R_TRUE : R_FALSE);
        Rslot_set_valign(toggle, R_VALIGN_CENTER);
        Rcheckbox_set_changed_callback(toggle, &ExtensionsDialog::onToggle, this);
        Rwidget_add_child(titleRow, toggle);
        m_toggles.push_back(ToggleBinding{toggle, manifest.id});

        if (!manifest.description.empty()) {
            Rid desc = makeWrappedLabel(manifest.description.c_str());
            Rlabel_set_color(desc, palette::kTextMuted.r, palette::kTextMuted.g,
                             palette::kTextMuted.b, 1.0f);
            Rwidget_add_child(box, desc);
        }

        Rid tags = Rwidget_create(R_WIDGET_WRAP_BOX);
        Rpanel_set_spacing(tags, 4.0f);
        Rwidget_add_child(box, tags);

        for (const auto& rule : manifest.languages) {
            const std::string lang = rule.displayName.empty() ? rule.languageId : rule.displayName;
            if (lang.empty()) {
                continue;
            }
            addTag(tags, lang, palette::kFrost);
            if (!rule.grammar.empty()) {
                addTag(tags, "syntax: " + rule.grammar, palette::kViolet);
            }
            for (const auto& compilerId : rule.compilers) {
                if (rule.compilerAvailable) {
                    addTag(tags, "toolchain: " + compilerId, palette::kSuccess);
                } else if (!compilerId.empty()) {
                    addTag(tags, "missing: " + compilerId, palette::kDanger);
                }
            }
            for (const auto& tool : rule.tools) {
                addTag(tags, "tool: " + tool, palette::kViolet);
            }
            for (const auto& server : rule.lspServers) {
                addTag(tags, "lsp: " + server, palette::kFrost);
            }
        }
        for (const auto& server : status.missingLspServers) {
            addTag(tags, "missing lsp: " + server, palette::kDanger);
        }
        if (!manifest.snippets.empty()) {
            addTag(tags, std::to_string(manifest.snippets.size()) + " snippets", palette::kGold);
        }
        if (!status.detectedPaths.empty()) {
            addTag(tags, "detected: " + status.detectedPaths.front(), palette::kSuccess);
        }
        if (!manifest.author.empty()) {
            addTag(tags, manifest.author, palette::kTextMuted);
        }

        std::string detail = "`" + mdEscape(manifest.id) + "`";
        if (!status.status.empty()) {
            detail += "  \xe2\x80\xa2  " + mdEscape(status.status);
        }
        if (!status.availableCompilers.empty()) {
            detail += "  \n**Compilers:** " + mdEscape(joinList(status.availableCompilers, "  \xe2\x80\xa2  "));
        }
        if (!status.missingCompilers.empty()) {
            detail += "  \n**Missing compilers:** " + mdEscape(joinList(status.missingCompilers, ", "));
        }
        if (!status.availableLspServers.empty()) {
            detail += "  \n**Language servers:** " +
                      mdEscape(joinList(status.availableLspServers, "  \xe2\x80\xa2  "));
        }
        if (!status.missingLspServers.empty()) {
            detail += "  \n**Missing language servers:** " +
                      mdEscape(joinList(status.missingLspServers, ", "));
        }
        if (!status.missingTools.empty()) {
            detail += "  \n**Tools not found:** " + mdEscape(joinList(status.missingTools, ", "));
        }
        if (!status.detectedPaths.empty()) {
            detail += "  \n**Detected project files:** " +
                      mdEscape(joinList(status.detectedPaths, ", "));
        }
        if (!manifest.builtin && !manifest.directory.empty()) {
            detail += "  \n`" + mdEscape(manifest.directory.string()) + "`";
        }
        Rwidget_add_child(box, makeMarkdownLabel(detail.c_str()));
    }

    Rwidget_add_child(m_content, makeSectionHeader("check-circle", "Compiler Detection"));
    if (compilers.empty()) {
        Rwidget_add_child(m_content, makeMarkdownLabel("`No compiler scan has completed yet.`"));
    }
    for (const auto& info : compilers) {
        Rid rowCard = makeCard(9.0f,
                               palette::kPanel,
                               info.available ? palette::kSuccess : palette::kBorder,
                               8.0f,
                               info.available ? 0.45f : 0.75f);
        Rid rowBox = Rwidget_create(R_WIDGET_VBOX);
        Rpanel_set_spacing(rowBox, 3.0f);
        Rwidget_add_child(rowCard, rowBox);
        Rwidget_add_child(m_content, rowCard);

        Rid top = Rwidget_create(R_WIDGET_HBOX);
        Rpanel_set_spacing(top, 6.0f);
        Rwidget_add_child(rowBox, top);

        std::string title = "**" + mdEscape(info.name) + "**";
        if (info.available && !info.version.empty()) {
            title += "  `" + mdEscape(info.version) + "`";
        }
        if (!info.kind.empty()) {
            title += "  `" + mdEscape(info.kind) + "`";
        }
        Rid nameLabel = makeMarkdownLabel(title.c_str());
        Rslot_set_fill(nameLabel, 1.0f);
        Rwidget_add_child(top, nameLabel);

        Rid pill = makePill(info.available ? "READY" : "NOT FOUND",
                            info.available ? palette::kSuccess : palette::kDanger);
        Rwidget_add_child(top, pill);

        if (info.available) {
            const std::string path = "`" + mdEscape(info.executable) + "`  \xe2\x80\xa2  " +
                                      mdEscape(info.source);
            Rwidget_add_child(rowBox, makeMarkdownLabel(path.c_str()));
        } else {
            Rwidget_add_child(rowBox, makeStyledLabel("Not installed or not on PATH.", "dim"));
        }
    }
}

} // namespace hela::ui