#include "ui/pantheon_dialog.hpp"
#include "ui/deity_portrait.hpp"
#include "ui/pantheon_data.hpp"
#include "ui/ui_utils.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace hela::ui {

namespace {

using namespace hela::ui::pantheon;

void onClosePantheon(Rid /*button*/, void* userData) {
    Rid dialog = static_cast<Rid>(reinterpret_cast<uintptr_t>(userData));
    if (dialog != R_INVALID_ID) {
        Rdialog_close(dialog, 0);
    }
}

/// Adds the deity face sprites for a realm (up to `limit`), plus a "+N" pill.
void addRealmPortraits(Rid row, const Realm& realm, float size, size_t limit) {
    size_t added = 0;
    for (const auto& deityId : realm.deityIds) {
        if (added >= limit) {
            break;
        }
        if (const Deity* deity = findDeity(deityId)) {
            Rid portrait = makeDeityPortraitWidget(deity->portrait, size);
            Rslot_set_valign(portrait, R_VALIGN_CENTER);
            Rwidget_add_child(row, portrait);
            ++added;
        }
    }
    if (realm.deityIds.size() > added) {
        const std::string more = "+" + std::to_string(realm.deityIds.size() - added);
        Rid pill = makePill(more.c_str(), realm.accent, 11.0f);
        Rslot_set_valign(pill, R_VALIGN_CENTER);
        Rwidget_add_child(row, pill);
    }
}

Rid addRealmCard(Rid parent, const Realm& realm) {
    Rid card = makeCard(12.0f, palette::kPanelRaised, realm.accent, 10.0f, 0.42f);
    Rid box = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(box, 6.0f);
    Rwidget_add_child(card, box);
    Rwidget_add_child(parent, card);

    Rid top = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(top, 10.0f);
    Rwidget_add_child(box, top);

    Rid portraits = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(portraits, 4.0f);
    addRealmPortraits(portraits, realm, 46.0f, 4);
    Rslot_set_valign(portraits, R_VALIGN_CENTER);
    Rwidget_add_child(top, portraits);

    Rid titleBox = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(titleBox, 2.0f);
    Rslot_set_fill(titleBox, 1.0f);
    Rwidget_add_child(top, titleBox);

    Rid name = makeStyledLabel(realm.name.c_str(), "title");
    Rlabel_set_text_size(name, 17.0f);
    Rwidget_add_child(titleBox, name);
    const std::string subtitle = "*" + mdEscape(realm.ruler) + "*  \xe2\x80\xa2  rune **" +
                                 mdEscape(realm.runeName) + "**  \xe2\x80\xa2  " +
                                 mdEscape(realm.element);
    Rwidget_add_child(titleBox, makeMarkdownLabel(subtitle.c_str()));

    Rid desc = makeWrappedLabel(realm.description.c_str());
    Rlabel_set_color(desc, palette::kTextMuted.r, palette::kTextMuted.g,
                     palette::kTextMuted.b, 1.0f);
    Rwidget_add_child(box, desc);

    Rid pills = Rwidget_create(R_WIDGET_WRAP_BOX);
    Rpanel_set_spacing(pills, 4.0f);
    Rwidget_add_child(box, pills);
    Rwidget_add_child(pills, makePill(("element: " + realm.element).c_str(), realm.accent));
    Rwidget_add_child(pills, makePill(("rune: " + realm.runeName).c_str(), palette::kFrost));

    if (!realm.deityIds.empty()) {
        std::string names;
        for (const auto& id : realm.deityIds) {
            if (const Deity* deity = findDeity(id)) {
                if (!names.empty()) {
                    names += "  \xe2\x80\xa2  ";
                }
                names += mdEscape(deity->name);
            }
        }
        Rwidget_add_child(box, makeMarkdownLabel(("**Deities:** " + names).c_str()));
    }
    return card;
}

Rgb tribeColor(const std::string& tribe) {
    if (tribe == "Aesir") return palette::kGold;
    if (tribe == "Vanir") return palette::kSuccess;
    if (tribe == "Jotunn") return palette::kFrostDim;
    if (tribe == "Dwarf") return palette::kViolet;
    return palette::kEmber;
}

void addDeityCard(Rid parent, const Deity& deity) {
    Rid card = makeCard(12.0f, palette::kPanelRaised, deity.portrait.accent, 10.0f, 0.38f);
    Rwidget_set_size(card, 452.0f, -1.0f);
    Rid box = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(box, 6.0f);
    Rwidget_add_child(card, box);
    Rwidget_add_child(parent, card);

    Rid top = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(top, 10.0f);
    Rwidget_add_child(box, top);

    Rid portrait = makeDeityPortraitWidget(deity.portrait, 62.0f);
    Rslot_set_valign(portrait, R_VALIGN_TOP);
    Rwidget_add_child(top, portrait);

    Rid head = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(head, 3.0f);
    Rslot_set_fill(head, 1.0f);
    Rwidget_add_child(top, head);

    Rid name = makeStyledLabel(deity.name.c_str(), "title");
    Rlabel_set_text_size(name, 16.0f);
    Rwidget_add_child(head, name);
    Rwidget_add_child(head, makeStyledLabel(deity.epithet.c_str(), "muted"));

    Rid pills = Rwidget_create(R_WIDGET_WRAP_BOX);
    Rpanel_set_spacing(pills, 4.0f);
    Rwidget_add_child(head, pills);
    Rwidget_add_child(pills, makePill(deity.tribe.c_str(), tribeColor(deity.tribe)));
    if (const Realm* realm = findRealm(deity.realmId)) {
        Rwidget_add_child(pills, makePill(realm->name.c_str(), realm->accent));
    }

    Rwidget_add_child(box, makeMarkdownLabel(("**Domain:** " + mdEscape(deity.domain)).c_str()));
    Rid lore = makeWrappedLabel(deity.lore.c_str());
    Rlabel_set_color(lore, palette::kTextMuted.r, palette::kTextMuted.g,
                     palette::kTextMuted.b, 1.0f);
    Rwidget_add_child(box, lore);
}

std::vector<std::string> wrapLines(const std::string& text, Rid font, float size, float maxWidth,
                                   size_t maxLines) {
    std::vector<std::string> lines;
    std::string current;
    std::string word;
    auto flushWord = [&]() {
        if (word.empty()) {
            return;
        }
        const std::string candidate = current.empty() ? word : current + " " + word;
        float w = 0.0f;
        float h = 0.0f;
        Rfont_measure_text(font, size, candidate.c_str(), &w, &h);
        if (w > maxWidth && !current.empty()) {
            lines.push_back(current);
            current = word;
        } else {
            current = candidate;
        }
        word.clear();
    };
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == ' ' || c == '\n') {
            flushWord();
            if (c == '\n') {
                lines.push_back(current);
                current.clear();
            }
        } else {
            word += c;
        }
    }
    flushWord();
    if (!current.empty()) {
        lines.push_back(current);
    }
    if (lines.size() > maxLines) {
        lines.resize(maxLines);
        if (!lines.back().empty()) {
            lines.back() += "...";
        }
    }
    return lines;
}

void paintTimeline(Rid /*widget*/, RPainter* painter, float width, float height, void* /*userData*/) {
    if (!painter || width <= 0.0f || height <= 0.0f) {
        return;
    }
    const auto& events = timeline();
    if (events.empty()) {
        return;
    }
    Rdraw_push_clip_rect(painter, 0.0f, 0.0f, width, height);
    Rdraw_rect(painter, 0.0f, 0.0f, width, height, 10.0f,
               palette::kObsidian.r, palette::kObsidian.g, palette::kObsidian.b, 0.92f);
    Rdraw_rect_outline(painter, 0.0f, 0.0f, width, height, 10.0f, 1.0f,
                       palette::kBorder.r, palette::kBorder.g, palette::kBorder.b, 0.9f);

    Rid font = Rfont_get_default();
    const float rowH = 86.0f;
    const float railX = 34.0f;
    const float topY = 26.0f;

    for (size_t i = 0; i + 1 < events.size(); ++i) {
        const float y0 = topY + static_cast<float>(i) * rowH;
        const float y1 = topY + static_cast<float>(i + 1) * rowH;
        Rdraw_line(painter, railX, y0, railX, y1, 2.5f,
                   events[i].accent.r, events[i].accent.g, events[i].accent.b, 0.45f);
    }

    for (size_t i = 0; i < events.size(); ++i) {
        const TimelineEvent& ev = events[i];
        const float y = topY + static_cast<float>(i) * rowH;
        const float cardX = 62.0f;
        const float cardW = std::max(120.0f, width - cardX - 16.0f);

        Rdraw_rect(painter, cardX, y - 24.0f, cardW, rowH - 12.0f, 8.0f,
                   palette::kPanel.r, palette::kPanel.g, palette::kPanel.b, 0.85f);
        Rdraw_rect_outline(painter, cardX, y - 24.0f, cardW, rowH - 12.0f, 8.0f, 1.0f,
                           ev.accent.r, ev.accent.g, ev.accent.b, 0.3f);

        Rdraw_shadow(painter, railX - 7.0f, y - 7.0f, 14.0f, 14.0f, 7.0f, 10.0f,
                     ev.accent.r, ev.accent.g, ev.accent.b, 0.45f);
        Rdraw_circle(painter, railX, y, 8.0f, palette::kObsidian.r, palette::kObsidian.g,
                     palette::kObsidian.b, 1.0f);
        Rdraw_circle(painter, railX, y, 5.0f, ev.accent.r, ev.accent.g, ev.accent.b, 1.0f);

        Rdraw_text(painter, font, 11.0f, cardX + 12.0f, y - 17.0f, ev.age.c_str(),
                   ev.accent.r, ev.accent.g, ev.accent.b, 0.96f);
        Rdraw_text(painter, font, 15.0f, cardX + 12.0f, y - 3.0f, ev.title.c_str(),
                   palette::kText.r, palette::kText.g, palette::kText.b, 0.98f);
        const auto lines = wrapLines(ev.detail, font, 12.0f, cardW - 24.0f, 2);
        for (size_t k = 0; k < lines.size(); ++k) {
            Rdraw_text(painter, font, 12.0f, cardX + 12.0f,
                       y + 15.0f + static_cast<float>(k) * 15.0f, lines[k].c_str(),
                       palette::kTextMuted.r, palette::kTextMuted.g, palette::kTextMuted.b, 0.95f);
        }
    }
    Rdraw_pop_clip_rect(painter);
}

void onTimelineMeasure(Rid /*widget*/, float* width, float* height, void* /*userData*/) {
    if (width) {
        *width = 760.0f;
    }
    if (height) {
        *height = static_cast<float>(timeline().size()) * 86.0f + 34.0f;
    }
}

Rid makeTimelineWidget() {
    Rid widget = Rwidget_create(R_WIDGET_CUSTOM);
    Rcustom_set_paint_callback(widget, &paintTimeline, nullptr);
    Rcustom_set_measure_callback(widget, &onTimelineMeasure, nullptr);
    return widget;
}

Rid addTabContent(Rid tabView, const char* title) {
    Rid scroll = Rwidget_create(R_WIDGET_SCROLL_BOX);
    Rslot_set_fill(scroll, 1.0f);
    configureHiddenScroll(scroll);
    Rid page = Rwidget_create(R_WIDGET_VBOX);
    Rwidget_set_clipping(page, R_TRUE);
    Rpanel_set_spacing(page, 10.0f);
    Rwidget_add_child(scroll, page);
    Rtab_view_add_tab(tabView, title, scroll);
    return page;
}

void buildHelheimTab(Rid page) {
    const Deity* hela = findDeity("hela");
    const Realm* helheim = findRealm("helheim");

    Rid hero = makeRaisedCard(14.0f);
    Rid heroRow = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(heroRow, 14.0f);
    Rwidget_add_child(hero, heroRow);
    Rwidget_add_child(page, hero);

    if (hela != nullptr) {
        Rid portrait = makeDeityPortraitWidget(hela->portrait, 148.0f);
        Rslot_set_valign(portrait, R_VALIGN_TOP);
        Rwidget_add_child(heroRow, portrait);
    }

    Rid heroText = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(heroText, 5.0f);
    Rslot_set_fill(heroText, 1.0f);
    Rwidget_add_child(heroRow, heroText);

    Rwidget_add_child(heroText, makeStyledLabel("QUEEN OF HELHEIM", "eyebrow"));
    Rid heroName = makeStyledLabel("Hela", "hero");
    Rwidget_add_child(heroText, heroName);
    Rwidget_add_child(heroText, makeMarkdownLabel(
        "*Half living, half corpse-blue; ruler of the ninth realm and keeper of those "
        "who die of sickness and old age.*"));
    if (hela != nullptr) {
        Rwidget_add_child(heroText, makeSelectableMarkdownLabel(hela->lore.c_str()));
    }

    Rid helaPills = Rwidget_create(R_WIDGET_WRAP_BOX);
    Rpanel_set_spacing(helaPills, 4.0f);
    Rwidget_add_child(heroText, helaPills);
    Rwidget_add_child(helaPills, makePill("daughter of Loki", palette::kEmber));
    Rwidget_add_child(helaPills, makePill("mother: Angrboda", palette::kFrostDim));
    Rwidget_add_child(helaPills, makePill("siblings: Fenrir & Jormungandr", palette::kViolet));
    Rwidget_add_child(helaPills, makePill("hall: Eljudnir", palette::kGold));
    Rwidget_add_child(helaPills, makePill("hound: Garm", palette::kDanger));
    Rwidget_add_child(helaPills, makePill("rune: Hagalaz", palette::kFrost));

    if (helheim != nullptr) {
        Rwidget_add_child(page, makeSectionHeader("list", "Helheim, the Ninth Realm"));
        addRealmCard(page, *helheim);
    }

    Rid details = makeCard(12.0f, palette::kPanel, palette::kViolet, 10.0f, 0.35f);
    Rwidget_add_child(page, details);
    Rwidget_add_child(details, makeSelectableMarkdownLabel(
        "### Domain and symbols\n\n"
        "- **Eljudnir** (Sleet-Cold) is Hela's hall in Helheim; her plate is named "
        "*Hunger* and her knife *Famine*.\n"
        "- **Nagrind** are the gates of her enclosure, and the river **Gjoll** runs "
        "beside them past the bridge Gjallarbru.\n"
        "- **Garm** barks before the cave Gnipahellir; at Ragnarok Tyr and Garm slay "
        "one another.\n"
        "- **Nastrond** (Corpse-Shore) is a hall woven of serpents in which oath-breakers "
        "and murderers wade through venom.\n"
        "- In *Gylfaginning* 34 Hela is given dominion over all who die of illness or age, "
        "while warriors chosen by Odin go to Valhalla. *Baldrs draumar* and *Voluspa* "
        "show her realm and the dead who dwell there.\n\n"
        "### Hela and this editor\n\n"
        "Hela is the patron of this editor because she is a **keeper of records**: she "
        "guards the ledger of the dead as **Continuity** guards the ledger of your notes. "
        "The Helheim theme, the frost-and-ember ambient particles and the Hagalaz emblem "
        "all draw on her realm: ice from Niflheim, fire from Muspelheim, and the quiet "
        "gold of a crown worn in the dark."));
}

void buildRealmsTab(Rid page) {
    Rwidget_add_child(page, makeMarkdownLabel(
        "# The Nine Realms\n\n"
        "Norse cosmology arranges the worlds around the ash **Yggdrasil**. Three roots "
        "reach to Asgard, to Jotunheim, and to Niflheim; beneath the northern root lies "
        "**Helheim**. The realms are not a simple ladder but a web of peoples, gods and "
        "powers bound by the World Tree."));

    Rid chartCard = makeCard(12.0f, palette::kObsidian, palette::kBorder, 10.0f, 0.85f);
    Rwidget_add_child(page, chartCard);
    Rwidget_add_child(chartCard, makeMarkdownLabel(
        "```mermaid\n"
        "flowchart TD\n"
        "  Y[\"Yggdrasil — the World Ash\"]\n"
        "  Y --> A[\"Asgard — Aesir\"]\n"
        "  Y --> B[\"Alfheim — light elves\"]\n"
        "  Y --> C[\"Vanaheim — Vanir\"]\n"
        "  Y --> D[\"Midgard — humanity\"]\n"
        "  Y --> E[\"Jotunheim — giants\"]\n"
        "  Y --> F[\"Svartalfheim — dwarves\"]\n"
        "  Y --> G[\"Niflheim — primordial ice\"]\n"
        "  Y --> H[\"Muspelheim — primordial fire\"]\n"
        "  Y --> I[\"Helheim — Hela's dead\"]\n"
        "```"));

    for (const auto& realm : realms()) {
        addRealmCard(page, realm);
    }
}

void buildLineageTab(Rid page) {
    Rwidget_add_child(page, makeMarkdownLabel(
        "# The Aesir and the Vanir\n\n"
        "The Norse gods belong to two divine tribes. The **Aesir** are the gods of "
        "Asgard: Odin, Frigg, Thor, Baldr, Tyr, Heimdall, Bragi and their kin, concerned "
        "with sovereignty, war, law and wisdom. The **Vanir** are the older powers of "
        "sea, fertility and wealth: Njord, Freyr and Freyja.\n\n"
        "The two tribes fought the **Aesir-Vanir War**, the first war in the world. "
        "It ended in a truce and an exchange of hostages: **Njord, Freyr and Freyja** "
        "went to live in Asgard, while **Hoenir and Mimir** went to Vanaheim. The Vanir "
        "are thus joined to the Aesir by oath and marriage, and both stand against the "
        "Jotnar at Ragnarok."));

    Rwidget_add_child(page, makeSectionHeader("share", "Divine Genealogy"));
    Rid chartCard = makeCard(12.0f, palette::kObsidian, palette::kBorder, 10.0f, 0.85f);
    Rwidget_add_child(page, chartCard);
    Rwidget_add_child(chartCard, makeMarkdownLabel(
        "```mermaid\n"
        "flowchart TD\n"
        "  Buri[\"Buri\"] --> Borr[\"Borr\"]\n"
        "  Borr --- Bestla[\"Bestla — giantess\"]\n"
        "  Borr --> Odin[\"Odin\"]\n"
        "  Borr --> Vili[\"Vili\"]\n"
        "  Borr --> Ve[\"Ve\"]\n"
        "  Odin --- Frigg[\"Frigg\"]\n"
        "  Odin --- Jord[\"Jord — earth\"]\n"
        "  Odin --> Baldr[\"Baldr\"]\n"
        "  Odin --> Hod[\"Hod\"]\n"
        "  Odin --> Hermod[\"Hermod\"]\n"
        "  Odin --> Vidar[\"Vidar\"]\n"
        "  Odin --> Tyr[\"Tyr\"]\n"
        "  Frigg --> Baldr\n"
        "  Frigg --> Hod\n"
        "  Jord --> Thor[\"Thor\"]\n"
        "  Odin --> Thor\n"
        "  Thor --- Sif[\"Sif\"]\n"
        "  Thor --> Ullr[\"Ullr — stepson\"]\n"
        "  Njord[\"Njord\"] --> Freyr[\"Freyr\"]\n"
        "  Njord --> Freyja[\"Freyja\"]\n"
        "  Njord --- Skadi[\"Skadi — giantess\"]\n"
        "  Loki[\"Loki — blood-brother of Odin\"] --- Angrboda[\"Angrboda\"]\n"
        "  Loki --> Hel[\"Hela\"]\n"
        "  Loki --> Fenrir[\"Fenrir\"]\n"
        "  Loki --> Jormungandr[\"Jormungandr\"]\n"
        "  Angrboda --> Hel\n"
        "  Angrboda --> Fenrir\n"
        "  Angrboda --> Jormungandr\n"
        "```"));

    Rwidget_add_child(page, makeSectionHeader("clock", "Cosmological Timeline"));
    Rwidget_add_child(page, makeTimelineWidget());

    Rid tableCard = makeCard(12.0f, palette::kPanel, palette::kBorder, 10.0f, 0.85f);
    Rwidget_add_child(page, tableCard);
    Rwidget_add_child(tableCard, makeSelectableMarkdownLabel(
        "### Houses at a glance\n\n"
        "| Line | Aesir | Vanir |\n"
        "|------|-------|-------|\n"
        "| Sovereigns | Odin, Frigg | Njord |\n"
        "| Warrior / sky | Thor, Tyr, Heimdall | Freyr |\n"
        "| Wisdom / poetry | Mimir, Bragi, Hoenir | — |\n"
        "| Love / fertility | Idunn, Sif | Freyja |\n"
        "| Bound to giants | Skadi (by marriage to Njord) | — |\n\n"
        "**Loki** is a Jotunn by birth (son of Farbauti and Laufey) who became Odin's "
        "blood-brother and lived among the Aesir. His children with Angrboda — Fenrir, "
        "Jormungandr and **Hela** — were raised outside Asgard; Hela was given Helheim "
        "to rule, and her realm became the resting place of the ordinary dead."));
}

void buildDeitiesTab(Rid page) {
    Rwidget_add_child(page, makeMarkdownLabel(
        "# The Deities\n\n"
        "Face medallions and brief accounts of the gods, giants and other powers of the "
        "Norse cosmos. Select any text to copy it into your notes."));
    Rid grid = Rwidget_create(R_WIDGET_WRAP_BOX);
    Rpanel_set_spacing(grid, 8.0f);
    Rwidget_add_child(page, grid);
    for (const auto& deity : deities()) {
        addDeityCard(grid, deity);
    }
}

void buildLoreTab(Rid page) {
    Rwidget_add_child(page, makeSelectableMarkdownLabel(
        "# Cosmology and Runes\n\n"
        "### The making of the world\n\n"
        "In the beginning was **Ginnungagap**, the yawning void. To the north lay "
        "**Niflheim**, the realm of ice and mist; to the south **Muspelheim**, the realm "
        "of fire. Where they met, the ice melted and dripped: from those drops came "
        "**Ymir**, the first giant, and **Audumbla**, the cow whose licking freed "
        "**Buri** from the salt ice.\n\n"
        "Buri's son **Borr** married the giantess **Bestla**, and their sons **Odin, "
        "Vili and Ve** killed Ymir. They made the earth from his flesh, the mountains "
        "from his bones, the sea from his blood and the sky from his skull, held up by "
        "four dwarves. The first humans, **Ask and Embla**, were carved from logs and "
        "given life by Odin, Hoenir and Lodur.\n\n"
        "### Yggdrasil\n\n"
        "The world ash **Yggdrasil** has three roots: one in Asgard, one in Jotunheim "
        "near Mimir's well, and one in Niflheim over Hvergelmir. An eagle sits in its "
        "branches, the squirrel **Ratatoskr** carries insults up and down its trunk, "
        "and **Nidhogg** gnaws at its root. Four stags feed on its leaves.\n\n"
        "### Ragnarok\n\n"
        "The end is foretold: Fenrir breaks his chains, Jormungandr rises from the sea, "
        "Surtr rides out of Muspelheim, and Loki steers a ship of the dead from Helheim. "
        "Odin falls to Fenrir, Thor kills the serpent and dies from its venom, and "
        "Surtr burns the world. Afterward the earth rises green from the sea; Baldr "
        "and Hod return from Helheim, and a new age begins.\n\n"
        "### The Elder Futhark\n\n"
        "| Rune | Meaning |\n"
        "|------|---------|\n"
        "| Fehu | Wealth, cattle |\n"
        "| Uruz | Aurochs, strength |\n"
        "| Thurisaz | Thorn, giant |\n"
        "| Ansuz | Odin, breath, word |\n"
        "| Raidho | Ride, journey |\n"
        "| Kaunaz | Torch, fire |\n"
        "| Gebo | Gift, exchange |\n"
        "| Wunjo | Joy, harmony |\n"
        "| Hagalaz | Hail, disruption |\n"
        "| Isa | Ice, stillness |\n"
        "| Jera | Year, harvest |\n"
        "| Eihwaz | Yew, endurance |\n"
        "| Perthro | Mystery, fate |\n"
        "| Algiz | Protection, elm |\n"
        "| Sowilo | Sun, victory |\n"
        "| Tiwaz | Tyr, justice |\n"
        "| Berkana | Birch, growth |\n"
        "| Ehwaz | Horse, trust |\n"
        "| Mannaz | Humanity |\n"
        "| Laguz | Water, flow |\n"
        "| Ingwaz | Freyr, seed |\n"
        "| Dagaz | Day, awakening |\n"
        "| Othala | Ancestral land |"));

    Rid sourcesCard = makeCard(12.0f, palette::kPanelRaised, palette::kGold, 10.0f, 0.35f);
    Rwidget_add_child(page, sourcesCard);
    Rwidget_add_child(sourcesCard, makeSelectableMarkdownLabel(sourcesMarkdown()));
}

} // namespace

void showPantheonDialog(Rid window) {
    if (window == R_INVALID_ID || Rwindow_has_dialog(window)) {
        return;
    }

    Rid border = Rwidget_create(R_WIDGET_BORDER);
    Rborder_set_background(border, palette::kPanel.r, palette::kPanel.g, palette::kPanel.b, 0.985f);
    Rborder_set_outline(border, 1.0f, palette::kGold.r, palette::kGold.g, palette::kGold.b, 0.7f);
    Rborder_set_corner_radius(border, 14.0f, 14.0f, 14.0f, 14.0f);
    Rborder_set_padding(border, 16.0f, 14.0f, 16.0f, 14.0f);
    Rborder_set_shadow(border, 30.0f, 0.0f, 10.0f);
    Rwidget_set_size(border, 1000.0f, 640.0f);
    Rwidget_set_clipping(border, R_TRUE);

    Rid vbox = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(vbox, 10.0f);
    Rwidget_add_child(border, vbox);

    Rid header = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(header, 10.0f);
    Rwidget_add_child(vbox, header);

    if (const Deity* hela = findDeity("hela")) {
        Rid portrait = makeDeityPortraitWidget(hela->portrait, 48.0f);
        Rslot_set_valign(portrait, R_VALIGN_CENTER);
        Rwidget_add_child(header, portrait);
    }

    Rid titleBox = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(titleBox, 1.0f);
    Rslot_set_fill(titleBox, 1.0f);
    Rwidget_add_child(header, titleBox);
    Rid title = makeStyledLabel("Pantheon of the Nine Realms", "title");
    Rlabel_set_text_size(title, 21.0f);
    Rwidget_add_child(titleBox, title);
    Rwidget_add_child(titleBox, makeMarkdownLabel(
        "A repository of Norse cosmology centered on **Hela** and **Helheim**  \xe2\x80\xa2  "
        "nine realms, their rulers, and the Aesir and Vanir"));

    Rid closeBtn = makeIconButton("close", "Close");
    Rbutton_set_style(closeBtn, R_BUTTON_FLAT);
    Rbutton_set_clicked_callback(closeBtn, &onClosePantheon,
                                 reinterpret_cast<void*>(static_cast<uintptr_t>(border)));
    Rslot_set_valign(closeBtn, R_VALIGN_CENTER);
    Rwidget_add_child(header, closeBtn);

    Rid tabs = Rwidget_create(R_WIDGET_TAB_VIEW);
    Rslot_set_fill(tabs, 1.0f);
    Rwidget_set_clipping(tabs, R_TRUE);
    Rwidget_add_child(vbox, tabs);

    buildHelheimTab(addTabContent(tabs, "Hela & Helheim"));
    buildRealmsTab(addTabContent(tabs, "Nine Realms"));
    buildLineageTab(addTabContent(tabs, "Aesir & Vanir"));
    buildDeitiesTab(addTabContent(tabs, "Deities"));
    buildLoreTab(addTabContent(tabs, "Lore & Sources"));

    Rid footer = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(footer, 8.0f);
    Rwidget_add_child(vbox, footer);

    Rid footerNote = makeStyledLabel(
        "Drawn from the Poetic Edda and Snorri Sturluson's Prose Edda  \xc2\xb7  "
        "Hela keeps the ledger of the dead; Continuity keeps the ledger of your notes.",
        "dim");
    Rslot_set_fill(footerNote, 1.0f);
    Rslot_set_valign(footerNote, R_VALIGN_CENTER);
    Rwidget_add_child(footer, footerNote);

    Rid closeFooter = makeIconButton("close", "Close");
    Rbutton_set_style(closeFooter, R_BUTTON_PRIMARY);
    Rbutton_set_clicked_callback(closeFooter, &onClosePantheon,
                                 reinterpret_cast<void*>(static_cast<uintptr_t>(border)));
    Rwidget_add_child(footer, closeFooter);

    Rdialog_open(window, border, nullptr, nullptr);
}

} // namespace hela::ui