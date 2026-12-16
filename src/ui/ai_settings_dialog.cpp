#include "ui/ai_settings_dialog.hpp"

#include "ai/ai_settings.hpp"
#include "ui/ui_utils.hpp"

#include <algorithm>
#include <iterator>

namespace hela::ui {

namespace {

const ai::Provider kProviders[] = {
    ai::Provider::OpenAI, ai::Provider::Gemini, ai::Provider::DeepSeek,
    ai::Provider::OpenRouter, ai::Provider::Anthropic, ai::Provider::Ollama,
    ai::Provider::OpenAICompatible
};

} // namespace

AiSettingsDialog::AiSettingsDialog(ai::Settings& settings, ai::SettingsStore& store,
                                   std::function<void()> modelsUpdated)
    : m_settings(settings)
    , m_store(store)
    , m_modelsUpdated(std::move(modelsUpdated)) {}

AiSettingsDialog::~AiSettingsDialog() {
    if (m_testThread.joinable()) {
        m_testThread.join();
    }
}

void AiSettingsDialog::open(Rid window) {
    if (m_open || window == R_INVALID_ID || Rwindow_has_dialog(window)) {
        return;
    }
    m_window = window;
    m_open = true;
    build();
    Rdialog_open(m_window, m_root, &AiSettingsDialog::onDialogClosed, this);
}

void AiSettingsDialog::build() {
    m_fieldsLoaded = false;
    Rid border = Rwidget_create(R_WIDGET_BORDER);
    Rborder_set_background(border, palette::kPanel.r, palette::kPanel.g,
                           palette::kPanel.b, 0.99f);
    Rborder_set_outline(border, 1.0f, palette::kGold.r, palette::kGold.g,
                        palette::kGold.b, 0.65f);
    Rborder_set_corner_radius(border, 14.0f, 14.0f, 14.0f, 14.0f);
    Rborder_set_padding(border, 18.0f, 16.0f, 18.0f, 16.0f);
    Rwidget_set_size(border, 760.0f, 520.0f);
    Rwidget_set_clipping(border, R_TRUE);
    m_root = border;

    Rid layout = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(layout, 10.0f);
    Rwidget_add_child(border, layout);

    Rid header = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(header, 8.0f);
    Rwidget_add_child(layout, header);
    Rid title = makeStyledLabel("AI Provider Keys", "title");
    Rslot_set_fill(title, 1.0f);
    Rwidget_add_child(header, title);
    Rid close = makeIconButton("close", "Close");
    Rbutton_set_style(close, R_BUTTON_FLAT);
    Rbutton_set_clicked_callback(close, &AiSettingsDialog::onCloseClicked, this);
    Rwidget_add_child(header, close);

    m_provider = Rwidget_create(R_WIDGET_COMBO_BOX);
    for (const auto provider : kProviders) {
        Rcombo_box_add_item(m_provider, ai::providerName(provider));
    }
    Rcombo_box_set_changed_callback(m_provider, &AiSettingsDialog::onProviderChanged, this);
    Rwidget_add_child(layout, m_provider);

    m_endpoint = Rwidget_create(R_WIDGET_TEXT_INPUT);
    Rtext_input_set_placeholder(m_endpoint, "Provider endpoint URL");
    Rwidget_add_child(layout, m_endpoint);

    Rid keyRow = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(keyRow, 6.0f);
    m_apiKey = Rwidget_create(R_WIDGET_TEXT_INPUT);
    Rtext_input_set_placeholder(m_apiKey, "API key (stored with Windows DPAPI)");
    Rtext_input_set_password(m_apiKey, R_TRUE);
    Rslot_set_fill(m_apiKey, 1.0f);
    Rwidget_add_child(keyRow, m_apiKey);
    m_revealButton = Rbutton_create("Reveal");
    Rbutton_set_clicked_callback(m_revealButton, &AiSettingsDialog::onRevealClicked, this);
    Rwidget_add_child(keyRow, m_revealButton);
    Rwidget_add_child(layout, keyRow);

    Rid note = makeWrappedLabel(
        "Keys are encrypted with Windows DPAPI under your account. A custom endpoint receives "
        "the key you enter. Ollama can run locally without a key.");
    Rlabel_set_color(note, palette::kTextMuted.r, palette::kTextMuted.g,
                     palette::kTextMuted.b, 1.0f);
    Rwidget_add_child(layout, note);

    m_status = makeWrappedLabel("");
    Rwidget_add_child(layout, m_status);

    Rid actions = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(actions, 8.0f);
    Rid spacer = Rwidget_create(R_WIDGET_SPACER);
    Rslot_set_fill(spacer, 1.0f);
    Rwidget_add_child(actions, spacer);
    Rid test = Rbutton_create("Test Connection / Load Models");
    Rbutton_set_clicked_callback(test, &AiSettingsDialog::onTestClicked, this);
    Rwidget_add_child(actions, test);
    Rid save = Rbutton_create("Save");
    Rbutton_set_style(save, R_BUTTON_PRIMARY);
    Rbutton_set_clicked_callback(save, &AiSettingsDialog::onSaveClicked, this);
    Rwidget_add_child(actions, save);
    Rwidget_add_child(layout, actions);

    m_selected = ai::Provider::OpenAI;
    Rcombo_box_set_selected(m_provider, 0);
    const auto& config = m_settings.providers[m_selected];
    const std::string endpoint = config.endpoint.empty()
                                     ? ai::defaultEndpoint(m_selected) : config.endpoint;
    Rtext_input_set_text(m_endpoint, endpoint.c_str());
    Rtext_input_set_text(m_apiKey, config.apiKey.c_str());
    m_fieldsLoaded = true;
}

void AiSettingsDialog::onProviderChanged(Rid /*combo*/, int index, void* userData) {
    auto* self = static_cast<AiSettingsDialog*>(userData);
    if (!self || index < 0 || index >= static_cast<int>(std::size(kProviders))) {
        return;
    }
    if (self->m_fieldsLoaded) {
        self->saveVisible();
    }
    self->m_selected = kProviders[index];
    self->m_revealed = false;
    Rtext_input_set_password(self->m_apiKey, R_TRUE);
    Rbutton_set_text(self->m_revealButton, "Reveal");
    const auto& config = self->m_settings.providers[self->m_selected];
    const std::string endpoint = config.endpoint.empty()
                                     ? ai::defaultEndpoint(self->m_selected) : config.endpoint;
    Rtext_input_set_text(self->m_endpoint, endpoint.c_str());
    Rtext_input_set_text(self->m_apiKey, config.apiKey.c_str());
}

void AiSettingsDialog::onRevealClicked(Rid /*button*/, void* userData) {
    auto* self = static_cast<AiSettingsDialog*>(userData);
    if (!self) {
        return;
    }
    self->m_revealed = !self->m_revealed;
    Rtext_input_set_password(self->m_apiKey, self->m_revealed ? R_FALSE : R_TRUE);
    Rbutton_set_text(self->m_revealButton, self->m_revealed ? "Hide" : "Reveal");
}

void AiSettingsDialog::onTestClicked(Rid /*button*/, void* userData) {
    if (auto* self = static_cast<AiSettingsDialog*>(userData)) {
        self->testConnection();
    }
}

void AiSettingsDialog::onSaveClicked(Rid /*button*/, void* userData) {
    auto* self = static_cast<AiSettingsDialog*>(userData);
    if (!self) {
        return;
    }
    self->saveVisible();
    std::string error;
    if (!self->m_store.save(self->m_settings, error)) {
        self->showStatus(error, false);
    } else {
        self->showStatus("Provider settings saved securely.", true);
    }
}

void AiSettingsDialog::onCloseClicked(Rid /*button*/, void* userData) {
    if (auto* self = static_cast<AiSettingsDialog*>(userData)) {
        self->close();
    }
}

void AiSettingsDialog::onDialogClosed(Rid /*dialog*/, int /*result*/, void* userData) {
    auto* self = static_cast<AiSettingsDialog*>(userData);
    if (!self) {
        return;
    }
    self->m_open = false;
    self->m_root = R_INVALID_ID;
    self->m_window = R_INVALID_ID;
    self->m_provider = R_INVALID_ID;
    self->m_endpoint = R_INVALID_ID;
    self->m_apiKey = R_INVALID_ID;
    self->m_status = R_INVALID_ID;
    self->m_revealButton = R_INVALID_ID;
}

void AiSettingsDialog::close() {
    if (m_open && m_root != R_INVALID_ID) {
        saveVisible();
        std::string error;
        if (!m_store.save(m_settings, error)) {
            showStatus(error, false);
            return;
        }
        Rdialog_close(m_root, 0);
    }
}

void AiSettingsDialog::saveVisible() {
    if (m_endpoint == R_INVALID_ID || m_apiKey == R_INVALID_ID) {
        return;
    }
    auto& config = m_settings.providers[m_selected];
    if (const char* endpoint = Rtext_input_get_text(m_endpoint)) {
        config.endpoint = endpoint;
    }
    if (const char* key = Rtext_input_get_text(m_apiKey)) {
        config.apiKey = key;
    }
}

void AiSettingsDialog::testConnection() {
    if (m_testing) {
        return;
    }
    saveVisible();
    std::string saveError;
    if (!m_store.save(m_settings, saveError)) {
        showStatus(saveError, false);
        return;
    }
    if (m_testThread.joinable()) {
        m_testThread.join();
    }
    const ai::Provider provider = m_selected;
    m_testProvider = provider;
    const auto config = m_settings.providers[provider];
    m_testing = true;
    Rwidget_set_enabled(m_provider, R_FALSE);
    showStatus("Connecting and querying available models...", false);
    m_testThread = std::thread([this, provider, config]() {
        std::vector<ai::Model> models;
        std::string error;
        const bool succeeded = ai::ProviderClient::listModels(
            provider, config.endpoint, config.apiKey, models, error);
        std::lock_guard<std::mutex> lock(m_resultMutex);
        m_testSucceeded = succeeded;
        m_testMessage = succeeded
                            ? "Connection succeeded. " + std::to_string(models.size()) +
                                  " models returned."
                            : error;
        m_models = std::move(models);
        m_resultReady = true;
    });
}

void AiSettingsDialog::showStatus(const std::string& text, bool success) {
    if (m_status == R_INVALID_ID) {
        return;
    }
    Rlabel_set_text(m_status, text.c_str());
    const auto color = success ? palette::kSuccess : palette::kWarning;
    Rlabel_set_color(m_status, color.r, color.g, color.b, 1.0f);
}

void AiSettingsDialog::tick() {
    bool ready = false;
    bool succeeded = false;
    std::string message;
    std::vector<ai::Model> models;
    {
        std::lock_guard<std::mutex> lock(m_resultMutex);
        if (m_resultReady) {
            ready = true;
            succeeded = m_testSucceeded;
            message = std::move(m_testMessage);
            models = std::move(m_models);
            m_resultReady = false;
        }
    }
    if (!ready) {
        return;
    }
    m_testing = false;
    if (m_testThread.joinable()) {
        m_testThread.join();
    }
    if (m_provider != R_INVALID_ID) {
        Rwidget_set_enabled(m_provider, R_TRUE);
    }
    if (succeeded) {
        auto& queried = m_settings.providers[m_testProvider].queriedModels;
        queried = std::move(models);
        std::string error;
        if (!m_store.save(m_settings, error)) {
            showStatus(error, false);
            return;
        }
        if (m_modelsUpdated) {
            m_modelsUpdated();
        }
    }
    showStatus(message, succeeded);
}

} // namespace hela::ui
