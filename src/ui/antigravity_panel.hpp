#pragma once

#include "ai/ai_settings.hpp"
#include "ai/antigravity_acp.hpp"
#include "ai/chat_store.hpp"
#include "ai/tool_executor.hpp"

#include <Raven.h>

#include <atomic>
#include <chrono>
#include <deque>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace hela::ui {

class AntigravityPanel {
public:
    using OpenDiff = std::function<void(const std::string&, const std::string&)>;

    AntigravityPanel(ai::Settings& settings, std::filesystem::path workspace,
                     ai::SettingsStore& settingsStore, OpenDiff openDiff);
    ~AntigravityPanel();

    Rid widget() const { return m_root; }
    void setWindow(Rid window) { m_window = window; }
    void setWorkspace(const std::filesystem::path& workspace);
    void tick();

private:
    enum class Stage { Setup, Installing, Connecting, Login, Chat, Error };
    enum class Action {
        ChooseAdapter,
        InstallAdapter,
        Connect,
        RefreshLogin,
        Send,
        NewChat,
        History,
        CloseHistory,
        ToggleTurbo,
        ExpandTool,
        ToggleReasoning,
        ToggleSummary,
        OpenSingleDiff,
        OpenCombinedDiff,
        AllowPermission,
        DenyPermission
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

    struct Permission {
        ai::AntigravityAcpClient::Json id;
        ai::AntigravityAcpClient::Json params;
    };

    struct Event {
        enum class Type { Ready, Text, Thought, Update, Permission, Complete, Error, InstallComplete };
        Type type = Type::Text;
        std::string text;
        ai::AntigravityAcpClient::Json json;
        ai::AntigravityAcpClient::Json params;
        std::vector<std::string> arguments;
        bool success = false;
    };

    static void onButtonClicked(Rid button, void* userData);
    static void onHistoryClicked(Rid button, void* userData);
    static void onHistoryCloseClicked(Rid button, void* userData);
    void build();
    void renderSetup();
    void renderChat();
    void renderMessages();
    void dispatch(Action action, size_t index = 0);
    void chooseAdapter();
    void installAdapter();
    void connectAdapter(const std::string& executable);
    void refreshLogin();
    void send();
    void startNewChat();
    void openHistory();
    void closeHistory();
    void stopAdapter();
    void queueEvent(Event event);
    void showStatus(const std::string& text, bool success = false);
    void handleUpdate(const ai::AntigravityAcpClient::Json& update);
    void replyPermission(bool allow);
    std::string buildPrompt(const std::string& prompt) const;
    std::string summarizeUpdate(const ai::AntigravityAcpClient::Json& update) const;

    ai::Settings& m_settings;
    ai::SettingsStore& m_settingsStore;
    std::filesystem::path m_workspace;
    std::unique_ptr<ai::ChatStore> m_store;
    OpenDiff m_openDiff;
    Rid m_root = R_INVALID_ID;
    Rid m_window = R_INVALID_ID;
    Rid m_status = R_INVALID_ID;
    Rid m_messages = R_INVALID_ID;
    Rid m_input = R_INVALID_ID;
    Rid m_historyRoot = R_INVALID_ID;
    Rid m_historyContent = R_INVALID_ID;
    bool m_historyOpen = false;
    bool m_loginConfirmed = false;
    Stage m_stage = Stage::Setup;
    std::string m_adapterExecutable;
    std::string m_error;
    std::atomic<bool> m_working{false};
    std::atomic<bool> m_turbo{false};
    std::thread m_worker;
    std::mutex m_clientMutex;
    std::unique_ptr<ai::AntigravityAcpClient> m_client;
    std::mutex m_eventsMutex;
    std::deque<Event> m_events;
    std::deque<Binding> m_bindings;
    std::deque<HistoryBinding> m_historyBindings;
    std::deque<Permission> m_permissions;
    std::vector<ai::Message> m_runMessages;
    std::vector<ai::WriteChange> m_runChanges;
    std::vector<std::string> m_runSummary;
    std::vector<ai::AntigravityAcpClient::Json> m_toolUpdates;
    std::string m_streamingText;
    std::string m_streamingReasoning;
    bool m_reasoningExpanded = false;
    std::vector<bool> m_expandedTools;
    std::set<size_t> m_expandedMessageDetails;
    std::set<size_t> m_expandedReasoning;
    std::set<size_t> m_expandedSummaries;
    bool m_summaryExpanded = false;
    std::chrono::steady_clock::time_point m_connectStarted;
};

} // namespace hela::ui
