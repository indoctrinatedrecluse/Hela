#include "ui/update_dialog.hpp"

#include "core/version.hpp"
#include "ui/ui_utils.hpp"

#include <string>

namespace hela::ui {

UpdateDialog::UpdateDialog(update::UpdateService& service) : m_service(service) {}

void UpdateDialog::close() {
    if (m_dialog != R_INVALID_ID) {
        Rdialog_close(m_dialog, 0);
        m_dialog = R_INVALID_ID;
    }
    m_lastState = update::UpdateState::Idle;
    m_lastProgress = -1.0f;
    m_lastNotes.clear();
}

void UpdateDialog::open(Rid window) {
    if (window != R_INVALID_ID) {
        m_window = window;
    }
    if (m_window == R_INVALID_ID || m_dialog != R_INVALID_ID) {
        return;
    }

    Rid border = Rwidget_create(R_WIDGET_BORDER);
    Rborder_set_background(border, palette::kPanel.r, palette::kPanel.g, palette::kPanel.b, 0.98f);
    Rborder_set_outline(border, 1.0f, palette::kGold.r, palette::kGold.g, palette::kGold.b, 0.7f);
    Rborder_set_corner_radius(border, 14.0f, 14.0f, 14.0f, 14.0f);
    Rborder_set_padding(border, 22.0f, 20.0f, 22.0f, 20.0f);
    Rborder_set_shadow(border, 28.0f, 0.0f, 10.0f);
    Rwidget_set_size(border, 600.0f, 460.0f);
    Rwidget_set_clipping(border, R_TRUE);
    m_dialog = border;

    Rid vbox = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(vbox, 12.0f);
    Rwidget_add_child(border, vbox);

    Rid hero = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(hero, 14.0f);
    Rwidget_add_child(vbox, hero);

    Rid emblem = makeIcon("refresh-cw", 40.0f);
    Rslot_set_valign(emblem, R_VALIGN_CENTER);
    Rwidget_add_child(hero, emblem);

    Rid heroText = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(heroText, 3.0f);
    Rslot_set_fill(heroText, 1.0f);
    Rwidget_add_child(hero, heroText);
    Rwidget_add_child(heroText, makeStyledLabel("RITE OF RENEWAL", "hero"));
    Rwidget_add_child(heroText, makeMarkdownLabel(
        "**Auto-updater**  \xe2\x80\xa2  Summon the newest Hela from the release feed"));

    m_versionLabel = makeMarkdownLabel(
        ("**Current:** `" + std::string(appVersion()) + "`  \xe2\x80\xa2  **Latest:** checking...").c_str());
    Rwidget_add_child(vbox, m_versionLabel);

    m_statusLabel = makeStyledLabel("Idle. Consult the feed to begin.", "muted");
    Rwidget_add_child(vbox, m_statusLabel);

    m_progress = Rwidget_create(R_WIDGET_PROGRESSBAR);
    Rwidget_set_size(m_progress, 540.0f, 12.0f);
    Rprogress_bar_set_value(m_progress, 0.0f);
    Rwidget_add_child(vbox, m_progress);

    Rid notesCard = makeCard(12.0f, palette::kPanelRaised, palette::kBorder, 10.0f, 0.8f);
    Rslot_set_fill(notesCard, 1.0f);
    Rwidget_add_child(vbox, notesCard);
    Rid notesVBox = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(notesVBox, 6.0f);
    Rwidget_add_child(notesCard, notesVBox);
    Rwidget_add_child(notesVBox, makeSectionHeader("scroll-text", "Release Notes"));
    Rid notesScroll = Rwidget_create(R_WIDGET_SCROLL_BOX);
    Rslot_set_fill(notesScroll, 1.0f);
    configureHiddenScroll(notesScroll);
    Rwidget_add_child(notesVBox, notesScroll);
    m_notes = makeMarkdownLabel("_Nothing summoned yet._");
    Rwidget_add_child(notesScroll, m_notes);

    Rid footerRow = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(footerRow, 8.0f);
    Rwidget_add_child(vbox, footerRow);

    Rid checkBtn = makeIconButton("search", "Check for Updates");
    Rbutton_set_clicked_callback(checkBtn, [](Rid, void* ud) {
        static_cast<UpdateDialog*>(ud)->m_service.checkForUpdate();
    }, this);
    Rwidget_add_child(footerRow, checkBtn);

    m_downloadBtn = makeIconButton("download", "Download");
    Rbutton_set_clicked_callback(m_downloadBtn, [](Rid, void* ud) {
        static_cast<UpdateDialog*>(ud)->m_service.downloadUpdate();
    }, this);
    Rwidget_add_child(footerRow, m_downloadBtn);

    m_installBtn = makeIconButton("zap", "Install & Relaunch");
    Rbutton_set_style(m_installBtn, R_BUTTON_PRIMARY);
    Rbutton_set_clicked_callback(m_installBtn, [](Rid, void* ud) {
        auto* self = static_cast<UpdateDialog*>(ud);
        if (self->m_service.launchInstaller()) {
            if (self->m_window != R_INVALID_ID) {
                Rwindow_close(self->m_window);
            }
        }
    }, this);
    Rwidget_add_child(footerRow, m_installBtn);

    Rid spacer = makeWrappedLabel("");
    Rslot_set_fill(spacer, 1.0f);
    Rwidget_add_child(footerRow, spacer);

    Rid closeBtn = makeIconButton("close", "Close");
    Rbutton_set_clicked_callback(closeBtn, [](Rid, void* ud) {
        static_cast<UpdateDialog*>(ud)->close();
    }, this);
    Rwidget_add_child(footerRow, closeBtn);

    Rdialog_open(m_window, border, nullptr, nullptr);
    refresh(m_service.snapshot());
}

void UpdateDialog::tick() {
    if (m_dialog == R_INVALID_ID) {
        return;
    }
    refresh(m_service.snapshot());
}

void UpdateDialog::refresh(const update::UpdateSnapshot& snapshot) {
    if (m_dialog == R_INVALID_ID) {
        return;
    }
    if (snapshot.state != m_lastState || !snapshot.message.empty()) {
        Rlabel_set_text(m_statusLabel, snapshot.message.c_str());
    }
    if (snapshot.state != m_lastState) {
        std::string latest = snapshot.info.version.empty() ? std::string("unknown")
                                                           : snapshot.info.version;
        const std::string text =
            "**Current:** `" + std::string(appVersion()) + "`  \xe2\x80\xa2  **Latest:** `" +
            latest + "`";
        Rlabel_set_text(m_versionLabel, text.c_str());
    }
    if (snapshot.info.notes != m_lastNotes) {
        m_lastNotes = snapshot.info.notes;
        const std::string notes = snapshot.info.notes.empty() ? std::string("_No notes published._")
                                                              : snapshot.info.notes;
        Rlabel_set_text(m_notes, notes.c_str());
    }
    if (snapshot.progress != m_lastProgress) {
        m_lastProgress = snapshot.progress;
        Rprogress_bar_set_value(m_progress, snapshot.progress);
    }
    m_lastState = snapshot.state;
}

} // namespace hela::ui
