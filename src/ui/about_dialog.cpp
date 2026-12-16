#include "ui/about_dialog.hpp"
#include "ui/ui_utils.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace hela::ui {

namespace {

void onOpenGithub(Rid /*button*/, void* /*userData*/) {
    Ropen_url("https://github.com/indoctrinatedrecluse/");
}

void onOpenPortfolio(Rid /*button*/, void* /*userData*/) {
    Ropen_url("https://portfolio-flutter-78bcf.web.app/");
}

void onCloseAbout(Rid /*button*/, void* userData) {
    Rid dialog = static_cast<Rid>(reinterpret_cast<uintptr_t>(userData));
    if (dialog != R_INVALID_ID) {
        Rdialog_close(dialog, 0);
    }
}

std::string loadLicenseSummary() {
    const std::filesystem::path licensePath = std::filesystem::current_path() / "LICENSE";
    if (std::filesystem::exists(licensePath)) {
        std::ifstream in(licensePath, std::ios::in | std::ios::binary);
        if (in) {
            std::ostringstream ss;
            ss << in.rdbuf();
            std::string full = ss.str();
            if (full.size() > 2400) {
                full.resize(2400);
                full += "\n...\n(See full LICENSE file in repository root)";
            }
            return full;
        }
    }
    return "Copyright (c) 2026 Abhishek Mitra (indoctrinatedrecluse) <abmitra1999@gmail.com>\n\n"
           "Licensed under the Mozilla Public License Version 2.0 (MPL-2.0).\n"
           "Full text: https://www.mozilla.org/en-US/MPL/2.0/";
}

void onEmblemPaint(Rid /*widget*/, RPainter* painter, float width, float height, void* /*userData*/) {
    if (!painter || width <= 0.0f || height <= 0.0f) {
        return;
    }
    const float cx = width * 0.5f;
    const float cy = height * 0.5f;
    const float r = std::min(width, height) * 0.44f;

    Rdraw_shadow(painter, cx - r, cy - r, 2.0f * r, 2.0f * r, r, 12.0f,
                 palette::kGold.r, palette::kGold.g, palette::kGold.b, 0.35f);
    Rdraw_circle(painter, cx, cy, r, palette::kPanelRaised.r, palette::kPanelRaised.g,
                 palette::kPanelRaised.b, 1.0f);
    Rdraw_rect_outline(painter, cx - r, cy - r, 2.0f * r, 2.0f * r, r, 2.0f,
                       palette::kGold.r, palette::kGold.g, palette::kGold.b, 0.9f);
    Rdraw_circle(painter, cx, cy, r * 0.72f, palette::kObsidian.r, palette::kObsidian.g,
                 palette::kObsidian.b, 0.9f);

    const float runeH = r * 0.72f;
    const float runeW = r * 0.34f;
    Rdraw_line(painter, cx - runeW, cy - runeH, cx - runeW, cy + runeH, 2.2f,
               palette::kFrost.r, palette::kFrost.g, palette::kFrost.b, 0.95f);
    Rdraw_line(painter, cx + runeW, cy - runeH, cx + runeW, cy + runeH, 2.2f,
               palette::kFrost.r, palette::kFrost.g, palette::kFrost.b, 0.95f);
    Rdraw_line(painter, cx - runeW, cy - runeH, cx + runeW, cy + runeH, 2.2f,
               palette::kGoldBright.r, palette::kGoldBright.g, palette::kGoldBright.b, 0.95f);
}

} // namespace

void showAboutDialog(Rid window) {
    if (window == R_INVALID_ID || Rwindow_has_dialog(window)) {
        return;
    }

    Rid border = Rwidget_create(R_WIDGET_BORDER);
    Rborder_set_background(border, palette::kPanel.r, palette::kPanel.g, palette::kPanel.b, 0.98f);
    Rborder_set_outline(border, 1.0f, palette::kGold.r, palette::kGold.g, palette::kGold.b, 0.7f);
    Rborder_set_corner_radius(border, 14.0f, 14.0f, 14.0f, 14.0f);
    Rborder_set_padding(border, 22.0f, 20.0f, 22.0f, 20.0f);
    Rborder_set_shadow(border, 28.0f, 0.0f, 10.0f);
    Rwidget_set_size(border, 640.0f, 520.0f);
    Rwidget_set_clipping(border, R_TRUE);

    Rid vbox = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(vbox, 12.0f);
    Rwidget_add_child(border, vbox);

    Rid hero = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(hero, 14.0f);
    Rwidget_add_child(vbox, hero);

    Rid emblem = Rwidget_create(R_WIDGET_CUSTOM);
    Rcustom_set_paint_callback(emblem, &onEmblemPaint, nullptr);
    Rwidget_set_size(emblem, 64.0f, 64.0f);
    Rwidget_add_child(hero, emblem);

    Rid heroText = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(heroText, 3.0f);
    Rslot_set_fill(heroText, 1.0f);
    Rwidget_add_child(hero, heroText);

    Rwidget_add_child(heroText, makeStyledLabel("HELA", "hero"));
    Rwidget_add_child(heroText, makeMarkdownLabel(
        "**Ruler of Helheim**  \xe2\x80\xa2  `Version 0.1.2`  \xe2\x80\xa2  Norse-mythos native editor"));
    Rwidget_add_child(heroText, makeStyledLabel(
        "Forged from Zep (C++20 core), Raven (C11 / Vulkan UI), and Continuity (crash-safe notes).", "muted"));

    Rid features = makeCard(12.0f, palette::kPanelRaised, palette::kBorder, 10.0f, 0.8f);
    Rwidget_add_child(vbox, features);
    Rwidget_add_child(features, makeMarkdownLabel(
        "**Editor core:** Vim & Standard modes, multi-cursor editing, find & replace, go-to-line, syntax highlighting\n\n"
        "**Tooling:** Language extensions, compiler detection, LSP diagnostics, integrated ConPTY terminal, Git studio\n\n"
        "**Polish:** Command palette, crash-safe Continuity journal, notification center, Helheim ambient particles"));
    Rid authorRow = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(authorRow, 8.0f);
    Rwidget_add_child(vbox, authorRow);
    Rid userIcon = makeIcon("user", 15.0f);
    Rslot_set_valign(userIcon, R_VALIGN_CENTER);
    Rwidget_add_child(authorRow, userIcon);
    Rwidget_add_child(authorRow, makeMarkdownLabel(
        "Crafted by **Abhishek Mitra** (`indoctrinatedrecluse`)  \xe2\x80\xa2  `abmitra1999@gmail.com`"));

    Rid linksRow = Rwidget_create(R_WIDGET_WRAP_BOX);
    Rpanel_set_spacing(linksRow, 8.0f);
    Rwidget_add_child(vbox, linksRow);

    Rid githubBtn = makeIconButton("link", "GitHub: indoctrinatedrecluse");
    Rbutton_set_clicked_callback(githubBtn, &onOpenGithub, nullptr);
    Rwidget_add_child(linksRow, githubBtn);

    Rid portfolioBtn = makeIconButton("external-link", "Portfolio Website");
    Rbutton_set_clicked_callback(portfolioBtn, &onOpenPortfolio, nullptr);
    Rwidget_add_child(linksRow, portfolioBtn);

    Rid licenseExpander = Rwidget_create(R_WIDGET_EXPANDER);
    Rexpander_set_title(licenseExpander, "License: Mozilla Public License 2.0 (MPL-2.0)");
    Rexpander_set_expanded(licenseExpander, R_FALSE);
    Rslot_set_fill(licenseExpander, 1.0f);
    Rwidget_add_child(vbox, licenseExpander);

    Rid licenseScroll = Rwidget_create(R_WIDGET_SCROLL_BOX);
    Rwidget_set_size(licenseScroll, 530.0f, 160.0f);
    configureHiddenScroll(licenseScroll);
    Rwidget_add_child(licenseExpander, licenseScroll);

    const std::string licenseText = loadLicenseSummary();
    Rid licenseInput = Rwidget_create(R_WIDGET_TEXT_INPUT);
    Rtext_input_set_read_only(licenseInput, R_TRUE);
    Rtext_input_set_text(licenseInput, licenseText.c_str());
    Rwidget_add_child(licenseScroll, licenseInput);

    Rid footerRow = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(footerRow, 8.0f);
    Rwidget_add_child(vbox, footerRow);
    Rid footerNote = makeStyledLabel(
        "Hela watches the roots of Yggdrasil so your work survives Ragnar\xc3\xb6k.", "dim");
    Rslot_set_fill(footerNote, 1.0f);
    Rslot_set_valign(footerNote, R_VALIGN_CENTER);
    Rwidget_add_child(footerRow, footerNote);

    Rid closeBtn = makeIconButton("close", "Close");
    Rbutton_set_style(closeBtn, R_BUTTON_PRIMARY);
    Rbutton_set_clicked_callback(closeBtn, &onCloseAbout,
                                 reinterpret_cast<void*>(static_cast<uintptr_t>(border)));
    Rwidget_add_child(footerRow, closeBtn);

    Rdialog_open(window, border, nullptr, nullptr);
}

} // namespace hela::ui