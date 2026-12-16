#pragma once

#include "ai/chat_types.hpp"

#include <map>
#include <string>
#include <vector>

namespace hela::ai {

struct ProviderSettings {
    std::string apiKey;
    std::string endpoint;
    std::string model;
    std::vector<Model> queriedModels;
};

struct Settings {
    std::map<Provider, ProviderSettings> providers;
    bool yoloMode = false;
    bool antigravityTurboMode = false;
};

class SettingsStore {
public:
    explicit SettingsStore(std::string appDataRoot);

    bool load(Settings& settings, std::string& error) const;
    bool save(const Settings& settings, std::string& error) const;

private:
    std::string m_root;
};

} // namespace hela::ai
