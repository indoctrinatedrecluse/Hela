#pragma once

#include "ai/ai_settings.hpp"
#include "ai/chat_store.hpp"
#include "ai/provider_client.hpp"
#include "ai/tool_executor.hpp"

#include <Raven.h>

#include <atomic>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <functional>
#include <iterator>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace hela::ai {
class SettingsStore;
}

namespace hela::ui {

class AiChatPanel {
public:
    using OpenDiff = std::function<void(const std::string&, const std::string&)>;
    using OpenSettings = std::function<void()>;

    AiChatPanel(ai::Settings& settings, ai::SettingsStore& settingsStore,
                std::filesystem::path workspace, OpenDiff openDiff,
                OpenSettings openSettings);
    ~AiChatPanel();

    Rid widget() const { return m_root; }
    void setWindow(Rid window) { m_window = window; }
    void setWorkspace(const std::filesystem::path& workspace);
    void refreshModels() { rebuildModels(); }
    void tick();

private:
    enum class Action {
        ToggleReasoning,
        ToggleToolDetails,
        ToggleSummary,
        OpenSingleDiff,
        OpenLiveDiff,
        OpenCombinedDiff,
        ApproveTool,
        DenyTool,
        Send,
        NewChat,
        History,
        Settings,
        Mode,
        Provider,
        Model
    };

    struct Binding {
        Rid widget = R_INVALID_ID;
        Action action = Action::Send;
        size_t index = 0;
        bool persistent = false;
    };

    struct HistoryBinding {
        Rid widget = R_INVALID_ID;
        bool erase = false;
        std::string id;
    };

    struct ToolDisplay {
        std::string name;
        std::string arguments;
        std::string output;
        bool success = true;
        uint64_t id = 0;
        bool hasChange = false;
        ai::WriteChange change;
    };

    struct UiEvent {
        enum class Type { Delta, Tool, Approval, Done, Failed };
        Type type = Type::Delta;
        std::string text;
        std::string reasoning;
        ToolDisplay tool;
        std::vector<ai::Message> messages;
        std::vector<std::string> summary;
        std::vector<ai::WriteChange> changes;
        uint64_t approvalId = 0;
    };

    static void onButtonClicked(Rid button, void* userData);
    static void onProviderChanged(Rid combo, int index, void* userData);
    static void onModelChanged(Rid combo, int index, void* userData);
    static void onHistoryClicked(Rid button, void* userData);
    static void onHistoryCloseClicked(Rid button, void* userData);

    void build();
    void dispatch(Action action, size_t index = 0);
    void send();
    void startNewChat();
    void openHistory();
    void closeHistory();
    void renderMessages();
    void rebuildModels();
    void persist();
    void stopWorker();
    void worker(ai::Provider provider, ai::ProviderSettings providerSettings,
                std::vector<ai::Message> context, std::filesystem::path workspace, bool yolo);
    void queueEvent(UiEvent event);
    void resolveApproval(bool accepted);
    void showStatus(const std::string& text, bool success = false);
    std::string modelLabel(const ai::Model& model) const;

    ai::Settings& m_settings;
    ai::SettingsStore& m_settingsStore;
    std::filesystem::path m_workspace;
    std::unique_ptr<ai::ChatStore> m_store;
    OpenDiff m_openDiff;
    OpenSettings m_openSettings;
    Rid m_root = R_INVALID_ID;
    Rid m_messages = R_INVALID_ID;
    Rid m_input = R_INVALID_ID;
    Rid m_status = R_INVALID_ID;
    Rid m_window = R_INVALID_ID;
    Rid m_provider = R_INVALID_ID;
    Rid m_model = R_INVALID_ID;
    Rid m_modeButton = R_INVALID_ID;
    Rid m_historyRoot = R_INVALID_ID;
    Rid m_historyContent = R_INVALID_ID;
    bool m_historyOpen = false;
    ai::Provider m_selectedProvider = ai::Provider::OpenAI;
    std::vector<ai::Model> m_models;
    std::deque<Binding> m_bindings;
    std::deque<HistoryBinding> m_historyBindings;
    std::set<size_t> m_expandedReasoning;
    std::set<size_t> m_expandedToolDetails;
    std::set<size_t> m_expandedSummaries;
    std::vector<ToolDisplay> m_liveTools;
    std::vector<ai::WriteChange> m_lastRunChanges;
    std::string m_streamingText;
    std::string m_streamingReasoning;
    bool m_streamingReasoningExpanded = false;
    std::atomic<bool> m_working{false};
    std::atomic<bool> m_stopRequested{false};
    std::thread m_worker;
    mutable std::mutex m_eventsMutex;
    std::deque<UiEvent> m_events;
    std::mutex m_approvalMutex;
    std::condition_variable m_approvalChanged;
    uint64_t m_pendingApprovalId = 0;
    bool m_approvalResolved = false;
    bool m_approvalAccepted = false;
};

} // namespace hela::ui
