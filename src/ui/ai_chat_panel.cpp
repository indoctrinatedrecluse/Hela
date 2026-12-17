#include "ui/ai_chat_panel.hpp"

#include "ai/ai_settings.hpp"
#include "ai/chat_types.hpp"
#include "ui/ui_utils.hpp"

#include <algorithm>
#include <chrono>
#include <sstream>

namespace hela::ui {

namespace {

constexpr ai::Provider kProviders[] = {
    ai::Provider::OpenAI, ai::Provider::Gemini, ai::Provider::DeepSeek,
    ai::Provider::OpenRouter, ai::Provider::Anthropic, ai::Provider::Ollama,
    ai::Provider::OpenAICompatible
};

std::string joinLines(const std::vector<std::string>& lines) {
    std::ostringstream result;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (i != 0) {
            result << '\n';
        }
        result << lines[i];
    }
    return result.str();
}

std::string safeText(const char* text) {
    return text ? text : "";
}

} // namespace

AiChatPanel::AiChatPanel(ai::Settings& settings, ai::SettingsStore& settingsStore,
                         std::filesystem::path workspace, OpenDiff openDiff,
                         OpenSettings openSettings)
    : m_settings(settings)
    , m_settingsStore(settingsStore)
    , m_workspace(std::move(workspace))
    , m_openDiff(std::move(openDiff))
    , m_openSettings(std::move(openSettings)) {
    m_selectedProvider = ai::Provider::OpenAI;
    build();
    setWorkspace(m_workspace);
}

AiChatPanel::~AiChatPanel() {
    stopWorker();
}

void AiChatPanel::build() {
    m_root = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(m_root, 8.0f);
    Rwidget_set_class(m_root, "ai-chat-panel");

    Rid header = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(header, 6.0f);
    Rid title = makeStyledLabel("AI Chat", "section");
    Rslot_set_fill(title, 1.0f);
    Rslot_set_valign(title, R_VALIGN_CENTER);
    Rwidget_add_child(header, title);

    Rid newChat = makeIconButton("add", "New chat");
    Rbutton_set_clicked_callback(newChat, &AiChatPanel::onButtonClicked, this);
    m_bindings.push_back({newChat, Action::NewChat, 0, true});
    Rwidget_add_child(header, newChat);
    Rid history = makeIconButton("clock", "History");
    Rbutton_set_clicked_callback(history, &AiChatPanel::onButtonClicked, this);
    m_bindings.push_back({history, Action::History, 0, true});
    Rwidget_add_child(header, history);
    Rid settings = makeIconButton("settings", "Keys");
    Rbutton_set_clicked_callback(settings, &AiChatPanel::onButtonClicked, this);
    m_bindings.push_back({settings, Action::Settings, 0, true});
    Rwidget_add_child(header, settings);
    m_modeButton = Rbutton_create(m_settings.yoloMode ? "YOLO: On" : "YOLO: Off");
    Rbutton_set_style(m_modeButton, R_BUTTON_FLAT);
    Rbutton_set_clicked_callback(m_modeButton, &AiChatPanel::onButtonClicked, this);
    m_bindings.push_back({m_modeButton, Action::Mode, 0, true});
    Rwidget_add_child(header, m_modeButton);
    Rwidget_add_child(m_root, header);

    Rid pickers = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(pickers, 6.0f);
    m_provider = Rwidget_create(R_WIDGET_COMBO_BOX);
    for (const auto provider : kProviders) {
        Rcombo_box_add_item(m_provider, ai::providerName(provider));
    }
    Rcombo_box_set_changed_callback(m_provider, &AiChatPanel::onProviderChanged, this);
    Rslot_set_fill(m_provider, 0.7f);
    Rwidget_add_child(pickers, m_provider);
    m_model = Rwidget_create(R_WIDGET_COMBO_BOX);
    Rcombo_box_set_changed_callback(m_model, &AiChatPanel::onModelChanged, this);
    Rslot_set_fill(m_model, 1.3f);
    Rwidget_add_child(pickers, m_model);
    Rwidget_add_child(m_root, pickers);

    Rid scroll = Rwidget_create(R_WIDGET_SCROLL_BOX);
    configureHiddenScroll(scroll);
    Rslot_set_fill(scroll, 1.0f);
    m_messages = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(m_messages, 10.0f);
    Rwidget_add_child(scroll, m_messages);
    Rwidget_add_child(m_root, scroll);

    m_status = makeWrappedLabel("");
    Rlabel_set_color(m_status, palette::kTextMuted.r, palette::kTextMuted.g,
                     palette::kTextMuted.b, 1.0f);
    Rwidget_add_child(m_root, m_status);

    Rid inputCard = makeCard(8.0f, palette::kPanelRaised, palette::kBorderBright, 14.0f);
    Rid inputRow = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(inputRow, 8.0f);
    m_input = Rtext_editor_create("");
    Rtext_editor_set_placeholder(m_input, "Ask about this workspace...");
    Rtext_editor_set_word_wrap(m_input, R_TRUE);
    Rwidget_set_min_size(m_input, 0.0f, 76.0f);
    Rslot_set_fill(m_input, 1.0f);
    Rwidget_add_child(inputRow, m_input);
    Rid sendButton = makeIconButton("arrow-right", "Send");
    Rbutton_set_style(sendButton, R_BUTTON_PRIMARY);
    Rbutton_set_clicked_callback(sendButton, &AiChatPanel::onButtonClicked, this);
    m_bindings.push_back({sendButton, Action::Send, 0, true});
    Rslot_set_valign(sendButton, R_VALIGN_BOTTOM);
    Rwidget_add_child(inputRow, sendButton);
    Rwidget_add_child(inputCard, inputRow);
    Rwidget_add_child(m_root, inputCard);

    Rcombo_box_set_selected(m_provider, 0);
    rebuildModels();
}

void AiChatPanel::setWorkspace(const std::filesystem::path& workspace) {
    if (m_workspace == workspace && m_store) {
        return;
    }
    stopWorker();
    {
        std::lock_guard<std::mutex> lock(m_eventsMutex);
        m_events.clear();
    }
    m_workspace = workspace;
    m_store = std::make_unique<ai::ChatStore>(
        ai::ChatStore::defaultDataRoot(), m_workspace.string(), "AIChat");
    std::string error;
    if (!m_store->load(error)) {
        showStatus(error);
    } else {
        showStatus(m_workspace.empty() ? "No workspace is open." : m_workspace.string(), true);
    }
    m_liveTools.clear();
    m_lastRunChanges.clear();
    m_streamingText.clear();
    m_streamingReasoning.clear();
    m_expandedReasoning.clear();
    m_expandedToolDetails.clear();
    m_expandedSummaries.clear();
    renderMessages();
}

void AiChatPanel::tick() {
    std::deque<UiEvent> events;
    {
        std::lock_guard<std::mutex> lock(m_eventsMutex);
        events.swap(m_events);
    }
    if (events.empty()) {
        return;
    }

    for (auto& event : events) {
        switch (event.type) {
        case UiEvent::Type::Delta:
            m_streamingText += event.text;
            m_streamingReasoning += event.reasoning;
            renderMessages();
            break;
        case UiEvent::Type::Tool:
            {
                const auto existing = std::find_if(
                    m_liveTools.rbegin(), m_liveTools.rend(),
                    [&event](const ToolDisplay& tool) {
                        return tool.name == event.tool.name &&
                               tool.arguments == event.tool.arguments &&
                               tool.output.empty();
                    });
                if (existing != m_liveTools.rend()) {
                    *existing = std::move(event.tool);
                } else {
                    m_liveTools.push_back(std::move(event.tool));
                }
            }
            renderMessages();
            break;
        case UiEvent::Type::Approval:
            {
                std::lock_guard<std::mutex> lock(m_approvalMutex);
                m_pendingApprovalId = event.approvalId;
                m_approvalResolved = false;
            }
            showStatus("Approval required: " + event.tool.name, false);
            {
                const auto existing = std::find_if(
                    m_liveTools.rbegin(), m_liveTools.rend(),
                    [&event](const ToolDisplay& tool) {
                        return tool.name == event.tool.name &&
                               tool.arguments == event.tool.arguments;
                    });
                if (existing != m_liveTools.rend()) {
                    *existing = std::move(event.tool);
                } else {
                    m_liveTools.push_back(std::move(event.tool));
                }
            }
            renderMessages();
            break;
        case UiEvent::Type::Done:
        case UiEvent::Type::Failed:
            if (m_store) {
                auto& chat = m_store->activeChat();
                for (auto& message : event.messages) {
                    chat.messages.push_back(std::move(message));
                }
                ai::boundHistory(chat);
                std::string error;
                if (!m_store->save(error)) {
                    showStatus(error);
                } else if (event.type == UiEvent::Type::Failed) {
                    showStatus(event.text);
                } else {
                    showStatus("Ready", true);
                }
            }
            m_lastRunChanges = std::move(event.changes);
            m_liveTools.clear();
            m_streamingText.clear();
            m_streamingReasoning.clear();
            m_streamingReasoningExpanded = false;
            m_working = false;
            renderMessages();
            break;
        }
    }
}

void AiChatPanel::onButtonClicked(Rid button, void* userData) {
    auto* self = static_cast<AiChatPanel*>(userData);
    if (!self) {
        return;
    }
    const auto found = std::find_if(
        self->m_bindings.begin(), self->m_bindings.end(),
        [button](const Binding& binding) { return binding.widget == button; });
    if (found != self->m_bindings.end()) {
        self->dispatch(found->action, found->index);
    }
}

void AiChatPanel::onProviderChanged(Rid /*combo*/, int index, void* userData) {
    auto* self = static_cast<AiChatPanel*>(userData);
    if (!self || index < 0 || index >= static_cast<int>(std::size(kProviders))) {
        return;
    }
    self->m_selectedProvider = kProviders[index];
    self->rebuildModels();
}

void AiChatPanel::onModelChanged(Rid combo, int index, void* userData) {
    auto* self = static_cast<AiChatPanel*>(userData);
    if (!self || index < 0 || index >= static_cast<int>(self->m_models.size())) {
        return;
    }
    auto& config = self->m_settings.providers[self->m_selectedProvider];
    config.model = self->m_models[static_cast<size_t>(index)].id;
    std::string error;
    if (!self->m_settingsStore.save(self->m_settings, error)) {
        self->showStatus(error);
    }
    (void)combo;
}

void AiChatPanel::onHistoryClicked(Rid button, void* userData) {
    auto* self = static_cast<AiChatPanel*>(userData);
    if (!self) {
        return;
    }
    const auto found = std::find_if(
        self->m_historyBindings.begin(), self->m_historyBindings.end(),
        [button](const HistoryBinding& binding) { return binding.widget == button; });
    if (found == self->m_historyBindings.end() || !self->m_store) {
        return;
    }
    std::string error;
    const bool succeeded = found->erase ? self->m_store->erase(found->id, error)
                                        : self->m_store->reopen(found->id, error);
    if (!succeeded) {
        self->showStatus(error);
        return;
    }
    self->closeHistory();
    self->renderMessages();
}

void AiChatPanel::onHistoryCloseClicked(Rid /*button*/, void* userData) {
    if (auto* self = static_cast<AiChatPanel*>(userData)) {
        self->closeHistory();
    }
}

void AiChatPanel::dispatch(Action action, size_t index) {
    switch (action) {
    case Action::Send:
        send();
        break;
    case Action::NewChat:
        startNewChat();
        break;
    case Action::History:
        openHistory();
        break;
    case Action::Settings:
        if (m_openSettings) {
            m_openSettings();
        }
        break;
    case Action::Mode:
        m_settings.yoloMode = !m_settings.yoloMode;
        Rbutton_set_text(m_modeButton, m_settings.yoloMode ? "YOLO: On" : "YOLO: Off");
        persist();
        break;
    case Action::ToggleReasoning:
        if (m_working.load() && m_store &&
            index == m_store->activeChat().messages.size()) {
            m_streamingReasoningExpanded = !m_streamingReasoningExpanded;
            renderMessages();
            break;
        }
        if (m_expandedReasoning.count(index)) {
            m_expandedReasoning.erase(index);
        } else {
            m_expandedReasoning.insert(index);
        }
        renderMessages();
        break;
    case Action::ToggleToolDetails:
        if (m_expandedToolDetails.count(index)) {
            m_expandedToolDetails.erase(index);
        } else {
            m_expandedToolDetails.insert(index);
        }
        renderMessages();
        break;
    case Action::ToggleSummary:
        if (m_expandedSummaries.count(index)) {
            m_expandedSummaries.erase(index);
        } else {
            m_expandedSummaries.insert(index);
        }
        renderMessages();
        break;
    case Action::OpenSingleDiff:
        if (m_store && m_openDiff) {
            const auto& messages = m_store->activeChat().messages;
            if (index < messages.size() && !messages[index].changeDiff.empty()) {
                m_openDiff("AI change: " + messages[index].changePath,
                           messages[index].changeDiff);
            }
        }
        break;
    case Action::OpenLiveDiff:
        if (index < m_liveTools.size() && m_liveTools[index].hasChange && m_openDiff) {
            const auto& change = m_liveTools[index].change;
            m_openDiff("AI change: " + change.path.generic_string(), change.diff);
        }
        break;
    case Action::OpenCombinedDiff:
        if (m_store && m_openDiff) {
            const auto& messages = m_store->activeChat().messages;
            if (index < messages.size()) {
                std::vector<ai::WriteChange> changes;
                for (size_t i = index; i > 0; --i) {
                    const auto& candidate = messages[i - 1];
                    if (candidate.role == "user") {
                        break;
                    }
                    if (candidate.role == "tool" && !candidate.changeDiff.empty()) {
                        changes.push_back({
                            candidate.changePath,
                            candidate.changeBefore,
                            candidate.changeAfter,
                            candidate.changeDiff
                        });
                    }
                }
                std::reverse(changes.begin(), changes.end());
                if (!changes.empty()) {
                    m_openDiff("AI changes review",
                               ai::ToolExecutor::combinedDiff(changes));
                } else {
                    showStatus("This run did not write any files.", true);
                }
            }
        }
        break;
    case Action::ApproveTool:
        resolveApproval(true);
        break;
    case Action::DenyTool:
        resolveApproval(false);
        break;
    case Action::Provider:
    case Action::Model:
        break;
    }
}

void AiChatPanel::send() {
    if (!m_store || m_working.load()) {
        return;
    }
    const std::string prompt = safeText(Rtext_editor_get_text(m_input));
    if (prompt.empty()) {
        showStatus("Enter a message before sending.");
        return;
    }
    if (prompt.size() > ai::kContextCharacters - 512) {
        showStatus("Messages are limited to 23,488 bytes to keep provider context bounded.");
        return;
    }
    auto config = m_settings.providers[m_selectedProvider];
    if (config.model.empty()) {
        showStatus("Select a model first.");
        return;
    }
    if (m_selectedProvider != ai::Provider::Ollama && config.apiKey.empty()) {
        showStatus("Add an API key in Provider Keys before sending.");
        return;
    }
    if (m_workspace.empty()) {
        showStatus("Open a workspace before using workspace tools.");
        return;
    }
    if (m_worker.joinable()) {
        m_worker.join();
    }

    ai::Message userMessage;
    userMessage.role = "user";
    userMessage.content = prompt;
    auto& chat = m_store->activeChat();
    if (chat.title == "New chat") {
        chat.title = prompt.substr(0, 64);
    }
    chat.messages.push_back(userMessage);
    ai::boundHistory(m_store->activeChat());
    std::string error;
    if (!m_store->save(error)) {
        showStatus(error);
        return;
    }
    Rtext_editor_set_text(m_input, "");
    m_streamingText.clear();
    m_streamingReasoning.clear();
    m_liveTools.clear();
    m_lastRunChanges.clear();
    m_working = true;
    showStatus("Thinking...", true);
    renderMessages();

    auto context = ai::contextWindow(m_store->activeChat().messages);
    context.insert(context.begin(), ai::Message{
        "system",
        "You are Hela's workspace-aware coding assistant. Use the supplied tools for workspace "
        "operations. File reads and writes are limited to the active workspace. Do not claim a "
        "change succeeded unless the tool confirms it. Explain relevant changes clearly.",
        {}, {}, {}, {}, {}, 0
    });
    if (config.endpoint.empty()) {
        config.endpoint = ai::defaultEndpoint(m_selectedProvider);
    }
    m_worker = std::thread(&AiChatPanel::worker, this, m_selectedProvider, std::move(config),
                           std::move(context), m_workspace, m_settings.yoloMode);
}

void AiChatPanel::startNewChat() {
    if (!m_store || m_working.load()) {
        return;
    }
    std::string error;
    if (!m_store->startNew(error)) {
        showStatus(error);
        return;
    }
    m_expandedReasoning.clear();
    m_expandedToolDetails.clear();
    m_expandedSummaries.clear();
    m_lastRunChanges.clear();
    renderMessages();
    showStatus("Started a new chat. The previous chat is archived.", true);
}

void AiChatPanel::openHistory() {
    if (m_historyOpen || !m_store || m_window == R_INVALID_ID || Rwindow_has_dialog(m_window)) {
        return;
    }
    Rid panel = makeCard(14.0f, palette::kPanel, palette::kBorderBright, 14.0f);
    Rwidget_set_size(panel, 620.0f, 520.0f);
    m_historyRoot = panel;
    m_historyOpen = true;

    Rid column = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(column, 8.0f);
    Rwidget_add_child(panel, column);
    Rid header = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(header, 8.0f);
    Rid title = makeStyledLabel("Archived AI Chats", "title");
    Rslot_set_fill(title, 1.0f);
    Rwidget_add_child(header, title);
    Rid close = Rbutton_create("Close");
    Rbutton_set_clicked_callback(close, &AiChatPanel::onHistoryCloseClicked, this);
    Rwidget_add_child(header, close);
    Rwidget_add_child(column, header);

    Rid scroll = Rwidget_create(R_WIDGET_SCROLL_BOX);
    configureHiddenScroll(scroll);
    Rslot_set_fill(scroll, 1.0f);
    m_historyContent = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(m_historyContent, 6.0f);
    Rwidget_add_child(scroll, m_historyContent);
    Rwidget_add_child(column, scroll);

    size_t archivedCount = 0;
    for (const auto& chat : m_store->chats()) {
        if (!chat.archived) {
            continue;
        }
        ++archivedCount;
        Rid row = Rwidget_create(R_WIDGET_HBOX);
        Rpanel_set_spacing(row, 6.0f);
        std::string labelText = chat.title.empty() ? "New chat" : chat.title;
        Rid open = Rbutton_create(labelText.c_str());
        Rbutton_set_style(open, R_BUTTON_FLAT);
        Rbutton_set_clicked_callback(open, &AiChatPanel::onHistoryClicked, this);
        m_historyBindings.push_back({open, false, chat.id});
        Rslot_set_fill(open, 1.0f);
        Rwidget_add_child(row, open);
        Rid remove = Rbutton_create("Delete");
        Rbutton_set_clicked_callback(remove, &AiChatPanel::onHistoryClicked, this);
        m_historyBindings.push_back({remove, true, chat.id});
        Rwidget_add_child(row, remove);
        Rwidget_add_child(m_historyContent, row);
    }
    if (archivedCount == 0) {
        Rwidget_add_child(m_historyContent, makeWrappedLabel("No archived chats yet."));
    }
    Rdialog_open(m_window, panel, [](Rid, int, void* data) {
        auto* self = static_cast<AiChatPanel*>(data);
        if (self) {
            self->m_historyOpen = false;
            self->m_historyRoot = R_INVALID_ID;
            self->m_historyContent = R_INVALID_ID;
            self->m_historyBindings.clear();
        }
    }, this);
}

void AiChatPanel::closeHistory() {
    if (m_historyOpen && m_historyRoot != R_INVALID_ID) {
        Rdialog_close(m_historyRoot, 0);
    }
    m_historyOpen = false;
    m_historyRoot = R_INVALID_ID;
    m_historyContent = R_INVALID_ID;
    m_historyBindings.clear();
}

void AiChatPanel::renderMessages() {
    if (m_messages == R_INVALID_ID) {
        return;
    }
    Rwidget_clear_children(m_messages);
    m_bindings.erase(std::remove_if(m_bindings.begin(), m_bindings.end(),
                                    [](const Binding& binding) {
                                        return !binding.persistent;
                                    }),
                     m_bindings.end());
    if (m_store) {
        const auto& messages = m_store->activeChat().messages;
        for (size_t i = 0; i < messages.size(); ++i) {
            const auto& message = messages[i];
            const bool isUser = message.role == "user";
            const bool isTool = message.role == "tool";
            const Rgb fill = isUser ? palette::kFrost : (isTool ? palette::kPanelRaised : palette::kPanel);
            const Rgb outline = isUser ? palette::kFrost : palette::kBorderBright;
            Rid card = makeCard(11.0f, fill, outline, 14.0f, 0.6f);
            Rid column = Rwidget_create(R_WIDGET_VBOX);
            Rpanel_set_spacing(column, 6.0f);
            Rwidget_add_child(card, column);

            std::string role = isUser ? "You" : (isTool ? "Tool result: " + message.toolName : "Hela AI");
            Rid roleLabel = makeStyledLabel(role.c_str(), "eyebrow");
            Rwidget_add_child(column, roleLabel);

            if (!message.reasoning.empty()) {
                Rid toggle = Rbutton_create(
                    m_expandedReasoning.count(i) ? "Reasoning  ▾" : "Reasoning  ▸");
                Rbutton_set_style(toggle, R_BUTTON_FLAT);
                Rbutton_set_clicked_callback(toggle, &AiChatPanel::onButtonClicked, this);
                m_bindings.push_back({toggle, Action::ToggleReasoning, i});
                Rwidget_add_child(column, toggle);
                if (m_expandedReasoning.count(i)) {
                    Rid reasoning = makeCard(9.0f, palette::kPanelRaised, palette::kBorder, 10.0f);
                    Rid text = makeSelectableMarkdownLabel(message.reasoning.c_str());
                    Rwidget_add_child(reasoning, text);
                    Rwidget_add_child(column, reasoning);
                }
            }

            const bool toolHasDetails = isTool || (message.toolCalls.is_array() && !message.toolCalls.empty());
            if (isTool && !message.content.empty()) {
                Rid toggle = Rbutton_create(
                    m_expandedToolDetails.count(i) ? "Tool details  ▾" : "Tool details  ▸");
                Rbutton_set_style(toggle, R_BUTTON_FLAT);
                Rbutton_set_clicked_callback(toggle, &AiChatPanel::onButtonClicked, this);
                m_bindings.push_back({toggle, Action::ToggleToolDetails, i});
                Rwidget_add_child(column, toggle);
                if (m_expandedToolDetails.count(i)) {
                    Rid details = makeCard(9.0f, palette::kPanelRaised, palette::kBorder, 10.0f);
                    Rid content = makeSelectableMarkdownLabel(message.content.c_str());
                    Rwidget_add_child(details, content);
                    Rwidget_add_child(column, details);
                }
            } else if (!message.content.empty()) {
                Rid content = makeSelectableMarkdownLabel(message.content.c_str());
                Rwidget_add_child(column, content);
            }
            if (!isTool && toolHasDetails) {
                Rid toggle = Rbutton_create(
                    m_expandedToolDetails.count(i) ? "Tool calls  ▾" : "Tool calls  ▸");
                Rbutton_set_style(toggle, R_BUTTON_FLAT);
                Rbutton_set_clicked_callback(toggle, &AiChatPanel::onButtonClicked, this);
                m_bindings.push_back({toggle, Action::ToggleToolDetails, i});
                Rwidget_add_child(column, toggle);
                if (m_expandedToolDetails.count(i)) {
                    Rid details = makeCard(9.0f, palette::kPanelRaised, palette::kBorder, 10.0f);
                    for (const auto& call : message.toolCalls) {
                        const std::string text = call.dump(2);
                        Rwidget_add_child(details, makeSelectableMarkdownLabel(
                            ("```json\n" + text + "\n```").c_str()));
                    }
                    Rwidget_add_child(column, details);
                }
            }
            if (!message.changeDiff.empty()) {
                Rid openDiff = Rbutton_create(("Open diff: " + message.changePath).c_str());
                Rbutton_set_clicked_callback(openDiff, &AiChatPanel::onButtonClicked, this);
                m_bindings.push_back({openDiff, Action::OpenSingleDiff, i});
                Rwidget_add_child(column, openDiff);
            }
            if (!message.runSummary.empty()) {
                Rid summaryToggle = Rbutton_create(
                    m_expandedSummaries.count(i) ? "Writes and commands  ▾" :
                                                   "Writes and commands  ▸");
                Rbutton_set_style(summaryToggle, R_BUTTON_FLAT);
                Rbutton_set_clicked_callback(summaryToggle, &AiChatPanel::onButtonClicked, this);
                m_bindings.push_back({summaryToggle, Action::ToggleSummary, i});
                Rwidget_add_child(column, summaryToggle);
                if (m_expandedSummaries.count(i)) {
                    Rid summary = makeCard(9.0f, palette::kPanelRaised, palette::kBorder, 10.0f);
                    Rwidget_add_child(summary, makeWrappedLabel(
                        joinLines(message.runSummary).c_str()));
                    Rid review = Rbutton_create("Review changes");
                    Rbutton_set_clicked_callback(review, &AiChatPanel::onButtonClicked, this);
                    m_bindings.push_back({review, Action::OpenCombinedDiff, i});
                    Rwidget_add_child(summary, review);
                    Rwidget_add_child(column, summary);
                }
            }
            Rwidget_add_child(m_messages, card);
        }
    }

    const size_t messageCount = m_store ? m_store->activeChat().messages.size() : 0;
    if (m_working.load()) {
        Rid card = makeRaisedCard(11.0f);
        Rid column = Rwidget_create(R_WIDGET_VBOX);
        Rpanel_set_spacing(column, 6.0f);
        Rwidget_add_child(card, column);
        if (!m_streamingReasoning.empty()) {
            Rid toggle = Rbutton_create(
                m_streamingReasoningExpanded ? "Reasoning  ▾" : "Reasoning  ▸");
            Rbutton_set_style(toggle, R_BUTTON_FLAT);
            Rbutton_set_clicked_callback(toggle, &AiChatPanel::onButtonClicked, this);
            m_bindings.push_back({toggle, Action::ToggleReasoning, messageCount});
            Rwidget_add_child(column, toggle);
            if (m_streamingReasoningExpanded) {
                Rwidget_add_child(column, makeSelectableMarkdownLabel(m_streamingReasoning.c_str()));
            }
        }
        if (!m_streamingText.empty()) {
            Rid response = makeSelectableMarkdownLabel(m_streamingText.c_str());
            Rwidget_add_child(column, response);
        }
        if (m_streamingText.empty() && m_streamingReasoning.empty()) {
            Rwidget_add_child(column, makeWrappedLabel("Thinking..."));
        }
        Rwidget_add_child(m_messages, card);
    }

    for (size_t i = 0; i < m_liveTools.size(); ++i) {
        const auto& tool = m_liveTools[i];
        const size_t bindingIndex = messageCount + i;
        Rid card = makeCard(10.0f, palette::kPanelRaised, palette::kBorder, 12.0f);
        Rid column = Rwidget_create(R_WIDGET_VBOX);
        Rpanel_set_spacing(column, 5.0f);
        Rwidget_add_child(card, column);
        std::string header = (tool.success ? "Tool: " : "Tool error: ") + tool.name;
        if (tool.id != 0 && tool.id == m_pendingApprovalId) {
            header = "Approval needed: " + tool.name;
        }
        Rid toggle = Rbutton_create(
            m_expandedToolDetails.count(bindingIndex) ? (header + "  ▾").c_str()
                                                       : (header + "  ▸").c_str());
        Rbutton_set_style(toggle, R_BUTTON_FLAT);
        Rbutton_set_clicked_callback(toggle, &AiChatPanel::onButtonClicked, this);
        m_bindings.push_back({toggle, Action::ToggleToolDetails, bindingIndex});
        Rwidget_add_child(column, toggle);
        if (m_expandedToolDetails.count(bindingIndex)) {
            if (!tool.arguments.empty()) {
                Rwidget_add_child(column, makeSelectableMarkdownLabel(
                    ("```json\n" + tool.arguments + "\n```").c_str()));
            }
            if (!tool.output.empty()) {
                Rwidget_add_child(column, makeSelectableMarkdownLabel(tool.output.c_str()));
            }
            if (tool.hasChange) {
                Rid openDiff = Rbutton_create(
                    ("Open diff: " + tool.change.path.generic_string()).c_str());
                Rbutton_set_clicked_callback(openDiff, &AiChatPanel::onButtonClicked, this);
                m_bindings.push_back({openDiff, Action::OpenLiveDiff, i});
                Rwidget_add_child(column, openDiff);
            }
        }
        if (tool.id != 0 && tool.id == m_pendingApprovalId) {
            Rid actions = Rwidget_create(R_WIDGET_HBOX);
            Rpanel_set_spacing(actions, 6.0f);
            Rid approve = Rbutton_create("Allow once");
            Rbutton_set_style(approve, R_BUTTON_PRIMARY);
            Rbutton_set_clicked_callback(approve, &AiChatPanel::onButtonClicked, this);
            m_bindings.push_back({approve, Action::ApproveTool, i});
            Rwidget_add_child(actions, approve);
            Rid deny = Rbutton_create("Deny");
            Rbutton_set_clicked_callback(deny, &AiChatPanel::onButtonClicked, this);
            m_bindings.push_back({deny, Action::DenyTool, i});
            Rwidget_add_child(actions, deny);
            Rwidget_add_child(column, actions);
        }
        Rwidget_add_child(m_messages, card);
    }

    if (m_working.load() && !m_streamingText.empty()) {
        m_streamingReasoningExpanded = m_expandedReasoning.count(messageCount) != 0;
    }
}

void AiChatPanel::rebuildModels() {
    if (m_model == R_INVALID_ID) {
        return;
    }
    m_models = ai::defaultModels(m_selectedProvider);
    const auto& config = m_settings.providers[m_selectedProvider];
    for (const auto& queried : config.queriedModels) {
        if (std::none_of(m_models.begin(), m_models.end(), [&queried](const ai::Model& model) {
                return model.id == queried.id;
            })) {
            m_models.push_back(queried);
        }
    }
    Rcombo_box_clear_items(m_model);
    int selected = -1;
    for (size_t i = 0; i < m_models.size(); ++i) {
        const auto& model = m_models[i];
        const std::string label = modelLabel(model);
        Rcombo_box_add_item(m_model, label.c_str());
        if (model.id == config.model) {
            selected = static_cast<int>(i);
        }
    }
    if (selected < 0 && !m_models.empty()) {
        selected = 0;
        m_settings.providers[m_selectedProvider].model = m_models.front().id;
        std::string error;
        if (!m_settingsStore.save(m_settings, error)) {
            showStatus(error);
        }
    }
    Rcombo_box_set_selected(m_model, selected);
}

std::string AiChatPanel::modelLabel(const ai::Model& model) const {
    return model.queried ? "[queried] " + model.label : model.label;
}

void AiChatPanel::persist() {
    std::string error;
    if (!m_settingsStore.save(m_settings, error)) {
        showStatus(error);
    }
}

void AiChatPanel::stopWorker() {
    if (!m_worker.joinable()) {
        m_working = false;
        return;
    }
    m_stopRequested = true;
    {
        std::lock_guard<std::mutex> lock(m_approvalMutex);
        m_approvalResolved = true;
        m_approvalAccepted = false;
    }
    m_approvalChanged.notify_all();
    m_worker.join();
    m_stopRequested = false;
    m_working = false;
}

void AiChatPanel::worker(ai::Provider provider, ai::ProviderSettings providerSettings,
                         std::vector<ai::Message> context,
                         std::filesystem::path workspace, bool yolo) {
    std::vector<ai::Message> added;
    std::vector<std::string> summary;
    std::vector<ai::WriteChange> changes;
    constexpr size_t kMaxToolRounds = 8;

    for (size_t round = 0; round < kMaxToolRounds && !m_stopRequested.load(); ++round) {
        ai::Completion completion;
        std::string error;
        const bool succeeded = ai::ProviderClient::complete(
            provider, providerSettings.endpoint, providerSettings.apiKey,
            providerSettings.model, context, completion, error,
            [this](const std::string& text, const std::string& reasoning) {
                UiEvent event;
                event.type = UiEvent::Type::Delta;
                event.text = text;
                event.reasoning = reasoning;
                queueEvent(std::move(event));
            });
        if (!succeeded) {
            UiEvent event;
            event.type = UiEvent::Type::Failed;
            event.text = error;
            ai::Message failure;
            failure.role = "assistant";
            failure.content = "The request failed: " + error;
            added.push_back(std::move(failure));
            event.messages = std::move(added);
            event.changes = std::move(changes);
            queueEvent(std::move(event));
            return;
        }

        ai::Message assistant;
        assistant.role = "assistant";
        assistant.content = completion.text;
        assistant.reasoning = completion.reasoning;
        if (!completion.toolCalls.empty()) {
            assistant.toolCalls = nlohmann::json::array();
            for (const auto& call : completion.toolCalls) {
                assistant.toolCalls.push_back({
                    {"id", call.id},
                    {"type", "function"},
                    {"function", {
                        {"name", call.name},
                        {"arguments", call.arguments.is_string()
                                          ? call.arguments.get<std::string>()
                                          : call.arguments.dump()}
                    }}
                });
            }
            added.push_back(assistant);
            context.push_back(std::move(assistant));
        } else {
            assistant.runSummary = summary;
            if (assistant.runSummary.empty()) {
                assistant.runSummary.push_back("No files were written and no commands were run.");
            }
            added.push_back(std::move(assistant));
            UiEvent event;
            event.type = UiEvent::Type::Done;
            event.messages = std::move(added);
            event.summary = std::move(summary);
            event.changes = std::move(changes);
            queueEvent(std::move(event));
            return;
        }

        std::vector<bool> completedCalls(completion.toolCalls.size(), false);
        for (size_t callIndex = 0; callIndex < completion.toolCalls.size(); ++callIndex) {
            const auto& call = completion.toolCalls[callIndex];
            if (m_stopRequested.load()) {
                break;
            }
            ToolDisplay display;
            display.name = call.name;
            display.arguments = call.arguments.dump(2);
            UiEvent started;
            started.type = UiEvent::Type::Tool;
            started.tool = display;
            queueEvent(std::move(started));

            const bool needsApproval = !yolo &&
                (call.name == "run_command" || call.name == "web_search");
            if (needsApproval) {
                const uint64_t approvalId = static_cast<uint64_t>(
                    std::chrono::steady_clock::now().time_since_epoch().count());
                display.id = approvalId;
                UiEvent approval;
                approval.type = UiEvent::Type::Approval;
                approval.tool = display;
                approval.approvalId = approvalId;
                {
                    std::lock_guard<std::mutex> lock(m_approvalMutex);
                    m_approvalResolved = false;
                }
                queueEvent(std::move(approval));
                std::unique_lock<std::mutex> lock(m_approvalMutex);
                m_approvalChanged.wait(lock, [this]() {
                    return m_approvalResolved || m_stopRequested.load();
                });
                if (m_stopRequested.load() || !m_approvalAccepted) {
                    ai::Message result;
                    result.role = "tool";
                    result.toolCallId = call.id;
                    result.toolName = call.name;
                    result.content = m_stopRequested.load()
                                         ? "The operation was cancelled."
                                         : "The user denied this operation.";
                    added.push_back(result);
                    context.push_back(std::move(result));
                    completedCalls[callIndex] = true;
                    display.success = false;
                    display.output = "The user denied this operation.";
                    UiEvent denied;
                    denied.type = UiEvent::Type::Tool;
                    denied.tool = std::move(display);
                    queueEvent(std::move(denied));
                    if (m_stopRequested.load()) {
                        break;
                    }
                    continue;
                }
            }

            ai::ToolResult result;
            if (!call.arguments.is_object()) {
                result.success = false;
                result.output = "Invalid tool arguments: an object was required.";
            } else {
                result = ai::ToolExecutor::execute(call.name, call.arguments, workspace);
            }
            ai::Message toolMessage;
            toolMessage.role = "tool";
            toolMessage.toolCallId = call.id;
            toolMessage.toolName = call.name;
            toolMessage.content = result.output;
            display.success = result.success;
            display.output = result.output;
            if (result.wroteFile) {
                toolMessage.changePath = result.change.path.generic_string();
                toolMessage.changeBefore = result.change.before;
                toolMessage.changeAfter = result.change.after;
                toolMessage.changeDiff = result.change.diff;
                display.change = result.change;
                display.hasChange = true;
                changes.push_back(result.change);
                summary.push_back("Wrote " + result.change.path.generic_string());
            } else if (call.name == "run_command" && !result.summary.empty()) {
                summary.push_back("Ran command: " + call.arguments.value("command", std::string()));
            }
            added.push_back(toolMessage);
            context.push_back(std::move(toolMessage));
            completedCalls[callIndex] = true;
            UiEvent finished;
            finished.type = UiEvent::Type::Tool;
            finished.tool = std::move(display);
            queueEvent(std::move(finished));
        }
        if (m_stopRequested.load()) {
            for (size_t i = 0; i < completion.toolCalls.size(); ++i) {
                if (completedCalls[i]) {
                    continue;
                }
                ai::Message cancelled;
                cancelled.role = "tool";
                cancelled.toolCallId = completion.toolCalls[i].id;
                cancelled.toolName = completion.toolCalls[i].name;
                cancelled.content = "The operation was cancelled before it ran.";
                added.push_back(std::move(cancelled));
            }
            UiEvent event;
            event.type = UiEvent::Type::Failed;
            event.text = "The request was cancelled.";
            event.messages = std::move(added);
            event.changes = std::move(changes);
            queueEvent(std::move(event));
            return;
        }
    }

    ai::Message limit;
    limit.role = "assistant";
    limit.content = "I stopped after reaching the tool-call limit. Review the results above and send a follow-up if needed.";
    limit.runSummary = summary;
    if (limit.runSummary.empty()) {
        limit.runSummary.push_back("No files were written and no commands were run.");
    }
    added.push_back(std::move(limit));
    UiEvent event;
    event.type = UiEvent::Type::Done;
    event.messages = std::move(added);
    event.summary = std::move(summary);
    event.changes = std::move(changes);
    queueEvent(std::move(event));
}

void AiChatPanel::queueEvent(UiEvent event) {
    std::lock_guard<std::mutex> lock(m_eventsMutex);
    m_events.push_back(std::move(event));
}

void AiChatPanel::resolveApproval(bool accepted) {
    m_pendingApprovalId = 0;
    {
        std::lock_guard<std::mutex> lock(m_approvalMutex);
        m_approvalAccepted = accepted;
        m_approvalResolved = true;
    }
    m_approvalChanged.notify_all();
}

void AiChatPanel::showStatus(const std::string& text, bool success) {
    if (m_status == R_INVALID_ID) {
        return;
    }
    Rlabel_set_text(m_status, text.c_str());
    const Rgb color = success ? palette::kSuccess : palette::kWarning;
    Rlabel_set_color(m_status, color.r, color.g, color.b, 1.0f);
}

} // namespace hela::ui
