#pragma once

#include "ui/deity_portrait.hpp"

#include <string>
#include <vector>

namespace hela::ui::pantheon {

/// A deity / mythic figure of the Norse cosmology with portrait styling.
struct Deity {
    std::string id;
    std::string name;
    std::string epithet;
    std::string tribe;    // Aesir, Vanir, Jotunn, Dwarf, Primordial
    std::string realmId;  // primary realm id
    std::string domain;
    std::string lore;
    PortraitStyle portrait;
};

/// One of the Nine Realms of the Norse cosmos.
struct Realm {
    std::string id;
    std::string name;
    std::string runeName;
    std::string element;
    std::string ruler;
    std::string description;
    Rgb accent{0.914f, 0.706f, 0.298f};
    std::vector<std::string> deityIds;
};

/// One event on the cosmological timeline.
struct TimelineEvent {
    std::string age;
    std::string title;
    std::string detail;
    Rgb accent{0.914f, 0.706f, 0.298f};
};

const std::vector<Realm>& realms();
const std::vector<Deity>& deities();
const std::vector<TimelineEvent>& timeline();

const Realm* findRealm(const std::string& id);
const Deity* findDeity(const std::string& id);

/// Markdown glossary of the Poetic & Prose Edda sources used by the repository.
const char* sourcesMarkdown();

} // namespace hela::ui::pantheon