#pragma once

#include "ai/ai_settings.hpp"
#include "ai/provider_client.hpp"

#include <Raven.h>

#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <functional>

namespace hela::ai {
class SettingsStore;
}

namespace hela::ui {

class AiSettingsDialog {
public:
    AiSettingsDialog(ai::Settings& settings, ai::SettingsStore& store,
                     std::function<void()> modelsUpdated = {});
    ~AiSettingsDialog();

    void open(Rid window);
    void close();
    void tick();

private:
    static void onProviderChanged(Rid combo, int index, void* userData);
    static void onRevealClicked(Rid button, void* userData);
    static void onTestClicked(Rid button, void* userData);
    static void onSaveClicked(Rid button, void* userData);
    static void onCloseClicked(Rid button, void* userData);
    static void onDialogClosed(Rid dialog, int result, void* userData);

    void build();
    void saveVisible();
    void testConnection();
    void showStatus(const std::string& text, bool success);

    ai::Settings& m_settings;
    ai::SettingsStore& m_store;
    Rid m_window = R_INVALID_ID;
    Rid m_root = R_INVALID_ID;
    Rid m_provider = R_INVALID_ID;
    Rid m_endpoint = R_INVALID_ID;
    Rid m_apiKey = R_INVALID_ID;
    Rid m_status = R_INVALID_ID;
    Rid m_revealButton = R_INVALID_ID;
    bool m_revealed = false;
    bool m_fieldsLoaded = false;
    bool m_open = false;
    bool m_testing = false;
    ai::Provider m_selected = ai::Provider::OpenAI;
    std::thread m_testThread;
    std::mutex m_resultMutex;
    bool m_resultReady = false;
    bool m_testSucceeded = false;
    std::string m_testMessage;
    std::vector<ai::Model> m_models;
    std::function<void()> m_modelsUpdated;
    ai::Provider m_testProvider = ai::Provider::OpenAI;
};

} // namespace hela::ui
