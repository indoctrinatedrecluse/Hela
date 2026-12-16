#include "ui/extensions_panel.hpp"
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

} // namespace

ExtensionsPanel::ExtensionsPanel(ext::ExtensionManager& manager)
    : m_manager(manager) {
    m_root = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(m_root, 6.0f);
    Rwidget_set_clipping(m_root, R_TRUE);

    Rid header = Rwidget_create(R_WIDGET_WRAP_BOX);
    Rpanel_set_spacing(header, 6.0f);
    Rwidget_add_child(m_root, header);

    Rid title = makeWrappedLabel("Extensions & Toolchains");
    Rwidget_add_child(header, title);

    Rid reloadBtn = Rbutton_create("Reload");
    Rbutton_set_clicked_callback(reloadBtn, &ExtensionsPanel::onReloadClicked, this);
    Rwidget_add_child(header, reloadBtn);

    Rid scanBtn = Rbutton_create("Scan Compilers");
    Rbutton_set_clicked_callback(scanBtn, &ExtensionsPanel::onScanClicked, this);
    Rwidget_add_child(header, scanBtn);

    m_summaryLabel = makeWrappedLabel("Scanning compilers...");
    Rwidget_add_child(m_root, m_summaryLabel);

    m_scroll = Rwidget_create(R_WIDGET_SCROLL_BOX);
    Rslot_set_fill(m_scroll, 1.0f);
    configureHiddenScroll(m_scroll);
    Rwidget_add_child(m_root, m_scroll);

    m_content = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(m_content, 6.0f);
    Rwidget_set_clipping(m_content, R_TRUE);
    Rwidget_add_child(m_scroll, m_content);

    refresh();
}

void ExtensionsPanel::onReloadClicked(Rid /*button*/, void* userData) {
    auto* self = static_cast<ExtensionsPanel*>(userData);
    self->m_manager.requestReload();
}

void ExtensionsPanel::onScanClicked(Rid /*button*/, void* userData) {
    auto* self = static_cast<ExtensionsPanel*>(userData);
    self->m_manager.requestCompilerScan(true);
}

void ExtensionsPanel::onToggle(Rid checkbox, int checked, void* userData) {
    auto* self = static_cast<ExtensionsPanel*>(userData);
    for (const auto& binding : self->m_toggles) {
        if (binding.checkbox == checkbox) {
            self->m_manager.setExtensionEnabled(binding.extensionId, checked != 0);
            break;
        }
    }
}

void ExtensionsPanel::refresh() {
    const uint64_t generation = m_manager.generation();
    if (generation == m_renderedGeneration) {
        return;
    }
    m_renderedGeneration = generation;
    m_toggles.clear();
    Rwidget_clear_children(m_content);

    const std::string summary = m_manager.statusSummary();
    Rlabel_set_text(m_summaryLabel, summary.empty() ? "Extensions unavailable" : summary.c_str());

    // Conflicts
    const auto conflicts = m_manager.conflicts();
    Rwidget_add_child(m_content, makeWrappedLabel(conflicts.empty() ? "Conflicts: none" : "Conflicts resolved:"));
    for (const auto& record : conflicts) {
        const std::string text = "[" + record.scope + "] " + record.subject + " — " + record.resolution;
        Rid label = makeWrappedLabel(text.c_str());
        Rlabel_set_color(label, 0.98f, 0.80f, 0.42f, 1.0f);
        Rwidget_add_child(m_content, label);
    }

    // Extensions
    Rwidget_add_child(m_content, makeWrappedLabel("Language support extensions:"));
    const auto extensions = m_manager.extensions();
    if (extensions.empty()) {
        Rwidget_add_child(m_content, makeWrappedLabel(
            "No extensions loaded. Add JSON manifests under the workspace extensions/ directory."));
    }
    for (const auto& status : extensions) {
        std::string title = status.manifest.name + " v" + status.manifest.version;
        if (status.manifest.builtin) {
            title += " [built-in]";
        }
        Rid row = Rwidget_create(R_WIDGET_HBOX);
        Rpanel_set_spacing(row, 6.0f);
        Rwidget_add_child(m_content, row);

        Rid checkbox = Rcheckbox_create("");
        Rslot_set_valign(checkbox, R_VALIGN_TOP);
        Rcheckbox_set_checked(checkbox, status.manifest.enabled ? R_TRUE : R_FALSE);
        Rcheckbox_set_changed_callback(checkbox, &ExtensionsPanel::onToggle, this);
        Rwidget_add_child(row, checkbox);
        m_toggles.push_back(ToggleBinding{checkbox, status.manifest.id});

        Rid titleLabel = makeWrappedLabel(title.c_str());
        Rslot_set_fill(titleLabel, 1.0f);
        Rwidget_add_child(row, titleLabel);

        std::string detail = "status: " + status.status + "\nid: " + status.manifest.id;
        if (!status.manifest.description.empty()) {
            detail += " · " + status.manifest.description;
        }
        std::string languages;
        for (const auto& rule : status.manifest.languages) {
            if (!languages.empty()) {
                languages += ", ";
            }
            languages += rule.displayName.empty() ? rule.languageId : rule.displayName;
            if (!rule.grammar.empty()) {
                languages += " [grammar:" + rule.grammar + "]";
            }
        }
        if (!languages.empty()) {
            detail += "\nlanguages: " + languages;
        }
        if (!status.availableCompilers.empty()) {
            detail += "\ncompilers: " + joinList(status.availableCompilers, "; ");
        }
        if (!status.missingCompilers.empty()) {
            detail += "\nmissing compilers: " + joinList(status.missingCompilers, ", ");
        }
        if (!status.missingTools.empty()) {
            detail += "\ntools not found: " + joinList(status.missingTools, ", ");
        }
        if (!status.manifest.builtin && !status.manifest.directory.empty()) {
            detail += "\nsource: " + status.manifest.directory.string();
        }
        Rid detailLabel = makeWrappedLabel(detail.c_str());
        Rlabel_set_color(detailLabel, 0.70f, 0.78f, 0.88f, 1.0f);
        Rwidget_add_child(m_content, detailLabel);
    }

    // Compiler detection results
    Rwidget_add_child(m_content, makeWrappedLabel("Compiler detection:"));
    const auto compilers = m_manager.compilers();
    if (compilers.empty()) {
        Rwidget_add_child(m_content, makeWrappedLabel("No compiler scan has completed yet."));
    }
    for (const auto& info : compilers) {
        std::string text = info.name;
        if (info.available) {
            if (!info.version.empty()) {
                text += " " + info.version;
            }
            text += " — " + info.executable + " [" + info.source + "]";
        } else {
            text += " — not found";
        }
        Rid label = makeWrappedLabel(text.c_str());
        if (info.available) {
            Rlabel_set_color(label, 0.62f, 0.90f, 0.70f, 1.0f);
        } else {
            Rlabel_set_color(label, 0.92f, 0.62f, 0.52f, 1.0f);
        }
        Rwidget_add_child(m_content, label);
    }
}

} // namespace hela::ui

