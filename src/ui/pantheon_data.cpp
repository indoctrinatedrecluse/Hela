#include "ui/pantheon_data.hpp"

#include <algorithm>

namespace hela::ui::pantheon {

namespace {

constexpr Rgb kFair{0.88f, 0.72f, 0.58f};
constexpr Rgb kPale{0.92f, 0.84f, 0.78f};
constexpr Rgb kBronze{0.72f, 0.52f, 0.36f};
constexpr Rgb kGrey{0.62f, 0.62f, 0.66f};
constexpr Rgb kGoldHair{0.86f, 0.68f, 0.30f};
constexpr Rgb kRedHair{0.72f, 0.28f, 0.16f};
constexpr Rgb kDarkHair{0.18f, 0.14f, 0.13f};
constexpr Rgb kWhiteHair{0.86f, 0.88f, 0.92f};
constexpr Rgb kBrownHair{0.42f, 0.28f, 0.18f};
constexpr Rgb kEyeBlue{0.36f, 0.72f, 0.95f};
constexpr Rgb kEyeGold{0.95f, 0.78f, 0.32f};
constexpr Rgb kEyeGreen{0.42f, 0.78f, 0.48f};
constexpr Rgb kEyeGrey{0.66f, 0.74f, 0.82f};
constexpr Rgb kEyeEmber{1.0f, 0.46f, 0.18f};
constexpr Rgb kEyeFrost{0.58f, 0.88f, 1.0f};
constexpr Rgb kBackdropBlue{0.07f, 0.11f, 0.18f};
constexpr Rgb kBackdropGold{0.14f, 0.11f, 0.06f};
constexpr Rgb kBackdropFrost{0.06f, 0.12f, 0.17f};
constexpr Rgb kBackdropEmber{0.16f, 0.07f, 0.05f};
constexpr Rgb kBackdropViolet{0.10f, 0.07f, 0.16f};
constexpr Rgb kBackdropEarth{0.10f, 0.10f, 0.08f};

PortraitStyle makeStyle(Rgb skin, Rgb hair, Rgb eye, Rgb accent, Rgb backdrop,
                        PortraitHair hairStyle, PortraitHeadgear headgear,
                        PortraitBeard beard, int rune,
                        bool feminine = false, bool glowingEyes = false,
                        bool halfDead = false) {
    PortraitStyle st;
    st.skin = skin;
    st.hair = hair;
    st.eye = eye;
    st.accent = accent;
    st.backdrop = backdrop;
    st.hairStyle = hairStyle;
    st.headgear = headgear;
    st.beard = beard;
    st.rune = rune;
    st.feminine = feminine;
    st.glowingEyes = glowingEyes;
    st.halfDead = halfDead;
    return st;
}

std::vector<Realm> buildRealms() {
    std::vector<Realm> out;
    out.push_back({"asgard", "Asgard", "Odal / Ansuz", "Gold & starlight",
                   "Odin and Frigg",
                   "Home of the Aesir, raised beside Ida's plain. It holds Odin's hall "
                   "Valhalla, the golden hall of Gladsheim, and the bridge Bifrost. "
                   "Odin watches the Nine Realms from Hlidskjalf.",
                   palette::kGold,
                   {"odin", "frigg", "thor", "baldr", "hod", "hermod", "heimdall",
                    "tyr", "bragi", "idunn", "sif", "ullr", "loki"}});
    out.push_back({"alfheim", "Alfheim", "Ansuz", "Light & dawn",
                   "Freyr",
                   "Realm of the light elves (Ljosalfar), whom the Eddas call brighter "
                   "than the sun. Freyr received Alfheim as a tooth-gift when his first "
                   "tooth cut, and rules the elves as lord of peace and plenty.",
                   palette::kGoldBright,
                   {"freyr"}});
    out.push_back({"vanaheim", "Vanaheim", "Ingwaz", "Sea, wind & harvest",
                   "Njord, Freyr and Freyja",
                   "Home of the Vanir, the divine tribe of fertility, sea and wealth. "
                   "After the Aesir-Vanir War the Vanir sent Njord, Freyr and Freyja to "
                   "Asgard as hostages, while Hoenir and Mimir went to Vanaheim.",
                   palette::kSuccess,
                   {"njord", "freyr", "freyja"}});
    out.push_back({"midgard", "Midgard", "Jera", "Earth & humanity",
                   "Thor, protector of humankind",
                   "The middle enclosure, shaped from the flesh of the slain giant Ymir "
                   "and ringed by the ocean where Jormungandr coils. The rainbow bridge "
                   "Bifrost leads from Midgard up to Asgard.",
                   palette::kFrost,
                   {"thor"}});
    out.push_back({"jotunheim", "Jotunheim", "Thurisaz", "Stone, ice & storm",
                   "Thrym and the giant lords",
                   "Broad realm of the Jotnar beyond the mountains, holding Utgard and "
                   "Thrymheim. The well of Mimir lies here, and from Jotunheim come the "
                   "frost giants who oppose the gods.",
                   palette::kWarning,
                   {"thrym", "skadi", "mimir", "aegir", "ran"}});
    out.push_back({"svartalfheim", "Svartalfheim", "Eihwaz", "Iron, stone & shadow",
                   "Dvalin and the dwarven smiths",
                   "Realm of the dwarves and dark elves, deep beneath the earth. Its "
                   "forges made Mjolnir, Gungnir and Draupnir: the sons of Ivaldi, and "
                   "Brokkr with Sindri, were the master craftsmen praised in Skaldskaparmal.",
                   palette::kViolet,
                   {"dvalin"}});
    out.push_back({"niflheim", "Niflheim", "Isa", "Primordial ice & mist",
                   "No god reigns; Nidhogg gnaws the root below",
                   "The mist realm of ice, older than the gods. Its spring Hvergelmir "
                   "feeds eleven rivers; in Ginnungagap its ice met Muspelheim's fire. "
                   "Nidhogg the dragon drinks there and gnaws at Yggdrasil's root.",
                   palette::kFrostDim,
                   {"nidhogg"}});
    out.push_back({"muspelheim", "Muspelheim", "Kaunaz", "Primordial fire",
                   "Surtr",
                   "The fire realm in the south, guarded by Surtr who wields a flaming "
                   "sword. Sparks cast into Ginnungagap became the stars; at Ragnarok "
                   "the sons of Muspell ride out and Surtr burns the world tree.",
                   palette::kEmber,
                   {"surtr"}});
    out.push_back({"helheim", "Helheim", "Hagalaz", "Death, mist & the long cold",
                   "Hela",
                   "The deep realm under Yggdrasil's northern root, given to Hela. Here "
                   "come those who die of sickness or old age, while warriors go to "
                   "Valhalla. Its halls hold Eljudnir, the river Gjoll, the gate Nagrind "
                   "and the hound Garm; Nastrond is a shore woven of serpents.",
                   palette::kViolet,
                   {"hela"}});
    return out;
}

std::vector<Deity> buildDeities() {
    std::vector<Deity> out;
    out.push_back({"odin", "Odin", "All-Father, the Raven-God", "Aesir", "asgard",
                   "Wisdom, runes, war, poetry",
                   "Son of Borr and Bestla. He gave an eye for a draught from Mimir's "
                   "well and hung nine nights on Yggdrasil to learn the runes. His ravens "
                   "Huginn and Muninn fly over the worlds and his wolves Geri and Freki "
                   "follow him; at Ragnarok he is swallowed by Fenrir.",
                   makeStyle(kPale, kGrey, kEyeGold, palette::kGold, kBackdropGold,
                             PortraitHair::Long, PortraitHeadgear::Hood,
                             PortraitBeard::Forked, 3, false, true)});
    out.push_back({"frigg", "Frigg", "Queen of Asgard", "Aesir", "asgard",
                   "Marriage, prophecy, weaving",
                   "Wife of Odin and mother of Baldr. She knows the fates of all but "
                   "speaks them to none, spins the clouds from her distaff, and asked "
                   "every thing in creation to spare her son's life.",
                   makeStyle(kFair, kGoldHair, kEyeBlue, palette::kFrost, kBackdropBlue,
                             PortraitHair::Braided, PortraitHeadgear::Circlet,
                             PortraitBeard::None, 14, true)});
    out.push_back({"thor", "Thor", "Thunderer, Defender of Midgard", "Aesir", "asgard",
                   "Thunder, strength, protection",
                   "Son of Odin and Jord. With hammer Mjolnir, belt Megingjord and iron "
                   "gloves he guards gods and mortals from giants. At Ragnarok he slays "
                   "Jormungandr, yet falls to its venom.",
                   makeStyle(kFair, kRedHair, kEyeBlue, palette::kFrost, kBackdropBlue,
                             PortraitHair::Wild, PortraitHeadgear::Winged,
                             PortraitBeard::Short, 2)});
    out.push_back({"baldr", "Baldr", "The Bright, the Beautiful", "Aesir", "asgard",
                   "Light, beauty, hope",
                   "Son of Odin and Frigg, loved by all. Dreams foretold his death; "
                   "Frigg took oaths from every thing but the mistletoe. Loki guided blind "
                   "Hod to cast it, and Baldr went to Helheim until after Ragnarok.",
                   makeStyle(kPale, kGoldHair, kEyeGold, palette::kGoldBright, kBackdropGold,
                             PortraitHair::Short, PortraitHeadgear::Circlet,
                             PortraitBeard::None, 13, false, true)});
    out.push_back({"hod", "Hod", "The Blind God", "Aesir", "asgard",
                   "Darkness, fate",
                   "Son of Odin and Frigg. Blind from birth, he was tricked by Loki into "
                   "casting the mistletoe dart that killed his brother Baldr. Vali, son "
                   "of Odin, avenged Baldr's death.",
                   makeStyle(kPale, kDarkHair, kEyeGrey, palette::kFrostDim, kBackdropBlue,
                             PortraitHair::Short, PortraitHeadgear::Hood,
                             PortraitBeard::None, 9)});
    out.push_back({"hermod", "Hermod", "The Bold Messenger", "Aesir", "asgard",
                   "Messenger of the gods",
                   "Son of Odin. He rode Sleipnir for nine nights to Helheim to beg Hela "
                   "for Baldr's return. Hela set a condition: all things must weep for "
                   "Baldr; only Loki's refusal kept him among the dead.",
                   makeStyle(kFair, kBrownHair, kEyeBlue, palette::kGold, kBackdropBlue,
                             PortraitHair::Short, PortraitHeadgear::Circlet,
                             PortraitBeard::Short, 4)});
    out.push_back({"heimdall", "Heimdall", "Watchman of the Gods", "Aesir", "asgard",
                   "Sight, hearing, the horn Gjallarhorn",
                   "Born of nine mothers, he guards Bifrost and hears the grass grow and "
                   "the wool on sheep. At Ragnarok he sounds Gjallarhorn and slays Loki, "
                   "though he dies of his wounds.",
                   makeStyle(kFair, kWhiteHair, kEyeGold, palette::kGold, kBackdropBlue,
                             PortraitHair::Long, PortraitHeadgear::Helm,
                             PortraitBeard::Short, 0)});
    out.push_back({"tyr", "Tyr", "God of Law and Oaths", "Aesir", "asgard",
                   "Justice, courage, sacrifice",
                   "Son of Odin, boldest of the gods. To bind Fenrir he placed his right "
                   "hand in the wolf's jaws as surety of good faith and lost it. At "
                   "Ragnarok he kills Garm the hound.",
                   makeStyle(kBronze, kBrownHair, kEyeBlue, palette::kGold, kBackdropGold,
                             PortraitHair::Short, PortraitHeadgear::None,
                             PortraitBeard::Short, 1)});
    out.push_back({"bragi", "Bragi", "Skald of Asgard", "Aesir", "asgard",
                   "Poetry, eloquence",
                   "Son of Odin and the giantess Gunnlod. Runes are carved on his tongue; "
                   "he is the first skald and keeper of the mead of poetry, greeting "
                   "warriors in Valhalla with songs.",
                   makeStyle(kFair, kBrownHair, kEyeGreen, palette::kGold, kBackdropGold,
                             PortraitHair::Long, PortraitHeadgear::Circlet,
                             PortraitBeard::Long, 3)});
    out.push_back({"idunn", "Idunn", "Keeper of the Apples", "Aesir", "asgard",
                   "Youth, healing",
                   "Wife of Bragi and keeper of the golden apples that keep the gods "
                   "young. The giant Thjazi abducted her, and Loki, borrowing Freyja's "
                   "falcon cloak, flew her home as a nut.",
                   makeStyle(kFair, kRedHair, kEyeGreen, palette::kSuccess, kBackdropEarth,
                             PortraitHair::Braided, PortraitHeadgear::Circlet,
                             PortraitBeard::None, 14, true)});
    out.push_back({"sif", "Sif", "Earth's Radiance", "Aesir", "asgard",
                   "Harvest, fidelity, golden hair",
                   "Wife of Thor and mother of Modi and Thrud. Loki sheared her golden "
                   "hair as a prank; the dwarves forged her new hair of living gold, "
                   "alongside Mjolnir and Gungnir.",
                   makeStyle(kFair, kGoldHair, kEyeBlue, palette::kGold, kBackdropGold,
                             PortraitHair::Long, PortraitHeadgear::Circlet,
                             PortraitBeard::None, 10, true)});
    out.push_back({"ullr", "Ullr", "Lord of the Hunt", "Aesir", "asgard",
                   "Archery, skiing, winter",
                   "Son of Sif and stepson of Thor. He glides on snowshoes and skis, "
                   "shoots with the bow, and is called upon in oaths of single combat. "
                   "His hall Ydalir lies in the yew valley.",
                   makeStyle(kPale, kWhiteHair, kEyeGrey, palette::kFrost, kBackdropFrost,
                             PortraitHair::Hooded, PortraitHeadgear::Hood,
                             PortraitBeard::Short, 11)});
    out.push_back({"loki", "Loki", "Trickster, Father of Monsters", "Aesir", "asgard",
                   "Mischief, change, cunning",
                   "Son of the giant Farbauti and Laufey, blood-brother of Odin. Shape-"
                   "shifter and weaver of schemes; with Angrboda he fathered Hel, Fenrir "
                   "and Jormungandr. Bound with his son's entrails until Ragnarok for "
                   "orchestrating Baldr's death.",
                   makeStyle(kPale, kRedHair, kEyeEmber, palette::kEmber, kBackdropEmber,
                             PortraitHair::Wild, PortraitHeadgear::None,
                             PortraitBeard::None, 5, false, true)});
    out.push_back({"njord", "Njord", "Lord of the Sea", "Vanir", "vanaheim",
                   "Sea, wind, wealth",
                   "Vanir hostage given to the Aesir after the Aesir-Vanir War, father of "
                   "Freyr and Freyja. He calms sea and flame, grants wealth to those who "
                   "honour him, and rules his hall Noatun by the shore. His marriage to "
                   "Skadi foundered on where they should live.",
                   makeStyle(kBronze, kGrey, kEyeBlue, palette::kFrost, kBackdropFrost,
                             PortraitHair::Short, PortraitHeadgear::Circlet,
                             PortraitBeard::Long, 11)});
    out.push_back({"freyr", "Freyr", "Lord of Prosperity", "Vanir", "alfheim",
                   "Peace, fertility, kingship",
                   "Son of Njord. He received Alfheim as a tooth-gift and rules the light "
                   "elves. Owner of the ship Skidbladnir and the golden boar "
                   "Gullinbursti, he once gave up his sword for love of the giantess Gerd; "
                   "at Ragnarok he falls to Surtr.",
                   makeStyle(kFair, kGoldHair, kEyeGreen, palette::kGoldBright, kBackdropGold,
                             PortraitHair::Short, PortraitHeadgear::Circlet,
                             PortraitBeard::Short, 10)});
    out.push_back({"freyja", "Freyja", "Lady of the Slain", "Vanir", "vanaheim",
                   "Love, battle, seidr, gold",
                   "Daughter of Njord and twin sister of Freyr. Her hall Folkvangr takes "
                   "half the slain; her necklace Brisingamen was won from four dwarves. "
                   "She rides a chariot drawn by cats and weeps tears of red gold. She "
                   "taught seidr to the Aesir.",
                   makeStyle(kFair, kGoldHair, kEyeGreen, palette::kGold, kBackdropGold,
                             PortraitHair::Braided, PortraitHeadgear::Circlet,
                             PortraitBeard::None, 6, true)});
    out.push_back({"skadi", "Skadi", "Lady of the Mountains", "Jotunn", "jotunheim",
                   "Winter, hunting, ski",
                   "Daughter of the giant Thjazi. She came to Asgard seeking vengeance "
                   "and was allowed to choose a husband by his feet, choosing Njord. "
                   "Their marriage failed; she set a serpent above bound Loki's face.",
                   makeStyle(kPale, kDarkHair, kEyeFrost, palette::kFrost, kBackdropFrost,
                             PortraitHair::Braided, PortraitHeadgear::Circlet,
                             PortraitBeard::None, 9, true)});
    out.push_back({"mimir", "Mimir", "Keeper of the Well", "Aesir", "jotunheim",
                   "Wisdom, counsel",
                   "The wise being whose well lies in Jotunheim; Odin traded an eye for "
                   "a draught from it. During the Aesir-Vanir peace he was sent to the "
                   "Vanir as a hostage, beheaded, and Odin bore his head back to Asgard "
                   "to consult its counsel.",
                   makeStyle(kPale, kWhiteHair, kEyeGrey, palette::kGold, kBackdropGold,
                             PortraitHair::Bald, PortraitHeadgear::None,
                             PortraitBeard::Long, 3)});
    out.push_back({"hoenir", "Hoenir", "The Silent Companion", "Aesir", "vanaheim",
                   "Silence, sense, prophecy",
                   "Son of Borr and brother of Odin; he gave mind and sense to Ask and "
                   "Embla. After the Aesir-Vanir War he went to Vanaheim as a hostage "
                   "with Mimir. At Ragnarok he survives to tell the new age's tale.",
                   makeStyle(kFair, kBrownHair, kEyeBlue, palette::kGold, kBackdropBlue,
                             PortraitHair::Long, PortraitHeadgear::Circlet,
                             PortraitBeard::Short, 15)});
    out.push_back({"aegir", "Aegir", "Lord of the Deep", "Jotunn", "jotunheim",
                   "Ocean, hospitality, brewing",
                   "Sea-giant and generous host who brews ale for the gods in his hall "
                   "on Hlesey. His nine daughters are the waves, and he is honoured by "
                   "seafarers as a power of the deep.",
                   makeStyle(Rgb{0.52f, 0.68f, 0.72f}, Rgb{0.16f, 0.42f, 0.48f}, kEyeFrost,
                             palette::kFrost, kBackdropFrost, PortraitHair::Long,
                             PortraitHeadgear::Crown, PortraitBeard::Long, 13)});
    out.push_back({"ran", "Ran", "The Drowned Goddess", "Jotunn", "jotunheim",
                   "The sea's toll, nets, gold",
                   "Wife of Aegir and mother of the nine wave maidens. She casts her net "
                   "over sailors and drags them down to her hall beneath the sea; gold "
                   "is called the fire of Ran.",
                   makeStyle(Rgb{0.66f, 0.82f, 0.86f}, Rgb{0.20f, 0.48f, 0.55f}, kEyeFrost,
                             palette::kFrost, kBackdropFrost, PortraitHair::Long,
                             PortraitHeadgear::Circlet, PortraitBeard::None, 0, true)});
    out.push_back({"surtr", "Surtr", "The Black One", "Jotunn", "muspelheim",
                   "Fire, destruction, Ragnarok",
                   "Ruler of Muspelheim who wields a flaming sword brighter than the sun. "
                   "When his fire met Niflheim's ice in Ginnungagap, the meltwater gave "
                   "birth to Ymir. At Ragnarok he defeats Freyr and sets the world ablaze.",
                   makeStyle(Rgb{0.32f, 0.26f, 0.26f}, Rgb{0.10f, 0.08f, 0.08f}, kEyeEmber,
                             palette::kEmber, kBackdropEmber, PortraitHair::Wild,
                             PortraitHeadgear::Horned, PortraitBeard::Forked, 5, false, true)});
    out.push_back({"thrym", "Thrym", "Lord of the Frost Giants", "Jotunn", "jotunheim",
                   "Frost, strength, Thrymheim",
                   "King of the frost giants. He stole Mjolnir and demanded Freyja as "
                   "bride to return it; Thor came disguised as the bride and recovered his "
                   "hammer, slaying Thrym and his kin.",
                   makeStyle(Rgb{0.62f, 0.76f, 0.86f}, kWhiteHair, kEyeFrost, palette::kFrost,
                             kBackdropFrost, PortraitHair::Wild, PortraitHeadgear::Horned,
                             PortraitBeard::Forked, 2)});
    out.push_back({"dvalin", "Dvalin", "Lord of the Dwarves", "Dwarf", "svartalfheim",
                   "Craft, runes, stone",
                   "A great dwarf craftsman named among the lords of the dwarves. From "
                   "the forges of Svartalfheim came the gods' treasures; dwarves live in "
                   "stone halls and turn to stone if sunlight reaches them.",
                   makeStyle(kBronze, kGrey, kEyeGold, palette::kViolet, kBackdropViolet,
                             PortraitHair::Long, PortraitHeadgear::Hood,
                             PortraitBeard::Long, 15)});
    out.push_back({"nidhogg", "Nidhogg", "The Corpse-Gnawer", "Primordial", "niflheim",
                   "Entropy, roots, serpents",
                   "A dragon gnawing at Yggdrasil's root in Niflheim and drinking from "
                   "Hvergelmir. It carries corpses of the dead on its wings over Nastrond, "
                   "and the Völuspá says it survives Ragnarok.",
                   makeStyle(Rgb{0.36f, 0.44f, 0.40f}, Rgb{0.14f, 0.20f, 0.17f}, kEyeEmber,
                             palette::kSuccess, kBackdropEarth, PortraitHair::Wild,
                             PortraitHeadgear::Horned, PortraitBeard::None, 8, false, true)});
    out.push_back({"hela", "Hela", "Queen of Helheim", "Aesir", "helheim",
                   "Death, decay, dominion of the dead",
                   "Daughter of Loki and Angrboda, sister of Fenrir and Jormungandr. "
                   "Because the gods feared what her line would bring, Odin cast her down "
                   "to rule Helheim and all who die of sickness or age. Gylfaginning "
                   "describes her as half a living woman and half corpse-blue, with a "
                   "dour face; her hall is Eljudnir, her gates Nagrind, and Garm guards "
                   "the way. She holds Baldr until Ragnarok.",
                   makeStyle(kPale, Rgb{0.12f, 0.10f, 0.14f}, kEyeGold, palette::kViolet,
                             kBackdropViolet, PortraitHair::Hooded,
                             PortraitHeadgear::Antlers, PortraitBeard::None, 8,
                             true, true, true)});
    return out;
}

} // namespace

const std::vector<Realm>& realms() {
    static const std::vector<Realm> value = buildRealms();
    return value;
}

const std::vector<Deity>& deities() {
    static const std::vector<Deity> value = buildDeities();
    return value;
}

const std::vector<TimelineEvent>& timeline() {
    static const std::vector<TimelineEvent> value = {
        {"Before the ages", "Ginnungagap",
         "The yawning void lay between the ice of Niflheim and the fire of Muspelheim; "
         "sparks thrown into the mist became the stars.",
         palette::kFrost},
        {"The first beings", "Ymir and Audumbla",
         "In the meltwater the primal giant Ymir and the cow Audumbla emerged; Audumbla "
         "licked Buri free from the salt ice over three days.",
         palette::kFrostDim},
        {"Sons of Borr", "The world is shaped",
         "Odin, Vili and Ve slew Ymir and made Midgard from his flesh and bones; his "
         "blood drowned all the frost giants except Bergelmir and his wife.",
         palette::kGold},
        {"The World Ash", "Yggdrasil and the Nine Realms",
         "The ash Yggdrasil binds the worlds: Asgard, Alfheim, Vanaheim, Midgard, "
         "Jotunheim, Svartalfheim, Niflheim, Muspelheim and Helheim beneath its roots.",
         palette::kSuccess},
        {"The divine war", "Aesir and Vanir",
         "The two tribes fought and then exchanged hostages: Njord, Freyr and Freyja "
         "went to Asgard; Hoenir and Mimir went to Vanaheim.",
         palette::kFrost},
        {"The golden age", "Asgard and the dwarven forges",
         "The Aesir raised Asgard and Valhalla; dwarves forged Mjolnir, Gungnir and "
         "Draupnir beneath the mountains of Svartalfheim.",
         palette::kGoldBright},
        {"The first sorrow", "The death of Baldr",
         "Loki guided blind Hod to cast mistletoe at Baldr. Hermod rode Sleipnir to "
         "Helheim, but Hela required all things to weep, and Loki refused.",
         palette::kViolet},
        {"The end and rebirth", "Ragnarok",
         "Fenrir breaks free, Surtr burns the world tree, gods and giants fall. The "
         "earth rises green from the sea, and a new age begins under surviving gods.",
         palette::kEmber}};
    return value;
}

const Realm* findRealm(const std::string& id) {
    for (const auto& realm : realms()) {
        if (realm.id == id) {
            return &realm;
        }
    }
    return nullptr;
}

const Deity* findDeity(const std::string& id) {
    for (const auto& deity : deities()) {
        if (deity.id == id) {
            return &deity;
        }
    }
    return nullptr;
}

const char* sourcesMarkdown() {
    return "### Sources of this repository\n\n"
           "The lore is retold from the medieval Norse corpus: the **Poetic Edda** "
           "(especially **Voluspa**, **Grimnismal**, **Vafthrudnismal**, **Baldrs draumar**, "
           "**Lokasenna** and **Hyndluljod**) and the **Prose Edda** of Snorri Sturluson "
           "(**Gylfaginning**, **Skaldskaparmal** and **Hattatal**), with additional "
           "context drawn from skaldic verse and saga tradition.\n\n"
           "Names are rendered in plain ASCII for consistent typography; the original "
           "Old Norse forms carry diacritics (e.g. *Hel*, *Hela*, *Helheimr*, *Yggdrasill*, "
           "*Nidhogg*, *Thrymr*).\n\n"
           "> Hela rules Helheim, the ninth realm; her father is Loki, her mother "
           "Angrboda, and her siblings are Fenrir and Jormungandr.";
}

} // namespace hela::ui::pantheon