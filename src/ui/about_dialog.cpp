#include "ui/about_dialog.hpp"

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

} // namespace

void showAboutDialog(Rid window) {
    if (window == R_INVALID_ID || Rwindow_has_dialog(window)) {
        return;
    }

    Rid border = Rwidget_create(R_WIDGET_BORDER);
    Rborder_set_background(border, 0.08f, 0.09f, 0.13f, 0.98f);
    Rborder_set_outline(border, 1.0f, 0.35f, 0.65f, 0.85f, 0.75f);
    Rborder_set_corner_radius(border, 8.0f, 8.0f, 8.0f, 8.0f);
    Rborder_set_padding(border, 20.0f, 20.0f, 20.0f, 20.0f);
    Rwidget_set_size(border, 580.0f, 480.0f);

    Rid vbox = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(vbox, 10.0f);
    Rwidget_add_child(border, vbox);

    Rwidget_add_child(vbox, Rlabel_create("HELA  —  Ruler of Helheim  (v0.1.0)"));
    Rwidget_add_child(vbox, Rlabel_create(
        "A Norse-mythos-themed, feature-heavy native text editor.\n"
        "Forged by uniting Zep (C++20 Editor Core), Raven (C11 / Vulkan GUI),\n"
        "and Continuity (crash-safe notes engine, C ABI v1)."));

    Rwidget_add_child(vbox, Rlabel_create("Crafted by: Abhishek Mitra (indoctrinatedrecluse)"));
    Rwidget_add_child(vbox, Rlabel_create("Contact: abmitra1999@gmail.com"));

    Rid linksRow = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(linksRow, 10.0f);
    Rwidget_add_child(vbox, linksRow);

    Rid githubBtn = Rbutton_create("GitHub: indoctrinatedrecluse");
    Rbutton_set_clicked_callback(githubBtn, &onOpenGithub, nullptr);
    Rwidget_add_child(linksRow, githubBtn);

    Rid portfolioBtn = Rbutton_create("Portfolio Website");
    Rbutton_set_clicked_callback(portfolioBtn, &onOpenPortfolio, nullptr);
    Rwidget_add_child(linksRow, portfolioBtn);

    // Minimizable MPL-2.0 License section
    Rid licenseExpander = Rwidget_create(R_WIDGET_EXPANDER);
    Rexpander_set_title(licenseExpander, "License: Mozilla Public License 2.0 (MPL-2.0)");
    Rexpander_set_expanded(licenseExpander, R_FALSE);
    Rslot_set_fill(licenseExpander, 1.0f);
    Rwidget_add_child(vbox, licenseExpander);

    Rid licenseScroll = Rwidget_create(R_WIDGET_SCROLL_BOX);
    Rwidget_set_size(licenseScroll, 530.0f, 180.0f);
    Rwidget_add_child(licenseExpander, licenseScroll);

    const std::string licenseText = loadLicenseSummary();
    Rid licenseInput = Rwidget_create(R_WIDGET_TEXT_INPUT);
    Rtext_input_set_read_only(licenseInput, R_TRUE);
    Rtext_input_set_text(licenseInput, licenseText.c_str());
    Rwidget_add_child(licenseScroll, licenseInput);

    Rid footerRow = Rwidget_create(R_WIDGET_HBOX);
    Rwidget_add_child(vbox, footerRow);
    Rid spacer = Rwidget_create(R_WIDGET_SPACER);
    Rslot_set_fill(spacer, 1.0f);
    Rwidget_add_child(footerRow, spacer);

    Rid closeBtn = Rbutton_create("Close");
    Rbutton_set_clicked_callback(closeBtn, &onCloseAbout, reinterpret_cast<void*>(static_cast<uintptr_t>(border)));
    Rwidget_add_child(footerRow, closeBtn);

    Rdialog_open(window, border, nullptr, nullptr);
}

} // namespace hela::ui
