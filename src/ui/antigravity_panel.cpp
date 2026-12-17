#include "ui/antigravity_panel.hpp"

#include "ai/chat_types.hpp"
#include "ui/ui_utils.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>
#include <sstream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winreg.h>
#endif

namespace hela::ui {

namespace {

std::string textOrEmpty(const char* text) {
    return text ? text : "";
}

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

std::string simpleDiff(const std::string& path, const std::string& before,
                       const std::string& after) {
    std::ostringstream diff;
    diff << "--- a/" << path << "\n+++ b/" << path << "\n";
    if (!before.empty()) {
        diff << "@@ -1 +1 @@\n";
        std::istringstream lines(before);
        std::string line;
        while (std::getline(lines, line)) {
            diff << '-' << line << '\n';
        }
    } else {
        diff << "@@ -0,0 +1 @@\n";
    }
    std::istringstream lines(after);
    std::string line;
    while (std::getline(lines, line)) {
        diff << '+' << line << '\n';
    }
    return diff.str();
}

#ifdef _WIN32

bool wideToUtf8(const std::wstring& source, std::string& result) {
    if (source.empty()) {
        result.clear();
        return true;
    }
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, source.data(),
                                         static_cast<int>(source.size()), nullptr, 0,
                                         nullptr, nullptr);
    if (size <= 0) {
        return false;
    }
    result.resize(static_cast<size_t>(size));
    return WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, source.data(),
                               static_cast<int>(source.size()), result.data(), size,
                               nullptr, nullptr) == size;
}

bool findAdapter(std::string& path) {
    for (const wchar_t* name : {L"agy-acp.cmd", L"agy-acp.exe", L"agy-acp.bat"}) {
        std::vector<wchar_t> buffer(32768);
        const DWORD length = SearchPathW(nullptr, name, nullptr,
                                         static_cast<DWORD>(buffer.size()), buffer.data(), nullptr);
        if (length > 0 && length < buffer.size()) {
            return wideToUtf8(std::wstring(buffer.data(), length), path);
        }
    }
    return false;
}

bool addUserPath(const std::wstring& directory, std::string& error) {
    auto containsPath = [&directory](const std::wstring& path) {
        size_t start = 0;
        while (start <= path.size()) {
            const size_t end = path.find(L';', start);
            const std::wstring part = path.substr(
                start, end == std::wstring::npos ? std::wstring::npos : end - start);
            if (CompareStringOrdinal(part.c_str(), -1, directory.c_str(), -1, TRUE) == CSTR_EQUAL) {
                return true;
            }
            if (end == std::wstring::npos) {
                break;
            }
            start = end + 1;
        }
        return false;
    };

    HKEY key = nullptr;
    const LSTATUS opened = RegCreateKeyExW(HKEY_CURRENT_USER, L"Environment", 0, nullptr, 0,
                                           KEY_QUERY_VALUE | KEY_SET_VALUE, nullptr, &key, nullptr);
    if (opened != ERROR_SUCCESS) {
        error = "Could not open the current-user environment settings (registry error " +
                std::to_string(opened) + ").";
        return false;
    }

    DWORD type = REG_EXPAND_SZ;
    DWORD bytes = 0;
    std::wstring userPath;
    if (RegQueryValueExW(key, L"Path", nullptr, &type, nullptr, &bytes) == ERROR_SUCCESS && bytes > 0) {
        std::vector<wchar_t> buffer(bytes / sizeof(wchar_t) + 1, L'\0');
        if (RegQueryValueExW(key, L"Path", nullptr, &type,
                             reinterpret_cast<BYTE*>(buffer.data()), &bytes) == ERROR_SUCCESS) {
            userPath.assign(buffer.data());
        }
    }
    if (!containsPath(userPath)) {
        if (!userPath.empty() && userPath.back() != L';') {
            userPath.push_back(L';');
        }
        userPath += directory;
        const LSTATUS written = RegSetValueExW(
            key, L"Path", 0, REG_EXPAND_SZ,
            reinterpret_cast<const BYTE*>(userPath.c_str()),
            static_cast<DWORD>((userPath.size() + 1) * sizeof(wchar_t)));
        if (written != ERROR_SUCCESS) {
            RegCloseKey(key);
            error = "Could not add the ACP adapter directory to your user PATH (registry error " +
                    std::to_string(written) + ").";
            return false;
        }
    }
    RegCloseKey(key);

    DWORD currentLength = GetEnvironmentVariableW(L"PATH", nullptr, 0);
    std::wstring currentPath(currentLength > 0 ? currentLength : 1, L'\0');
    if (currentLength > 0) {
        GetEnvironmentVariableW(L"PATH", currentPath.data(), currentLength);
        currentPath.resize(wcslen(currentPath.c_str()));
    } else {
        currentPath.clear();
    }
    if (!containsPath(currentPath)) {
        if (!currentPath.empty() && currentPath.back() != L';') {
            currentPath.push_back(L';');
        }
        currentPath += directory;
        if (!SetEnvironmentVariableW(L"PATH", currentPath.c_str())) {
            error = "The adapter was installed, but could not be added to this process's PATH.";
            return false;
        }
    }
    SendMessageTimeoutW(HWND_BROADCAST, WM_SETTINGCHANGE, 0,
                        reinterpret_cast<LPARAM>(L"Environment"),
                        SMTO_ABORTIFHUNG, 3000, nullptr);
    return true;
}

bool installAdapterPackage(const std::filesystem::path& prefix, std::string& error) {
    std::error_code ec;
    std::filesystem::create_directories(prefix, ec);
    if (ec) {
        error = "Could not create the Antigravity adapter directory: " + ec.message();
        return false;
    }

    std::vector<wchar_t> npmBuffer(32768);
    DWORD npmLength = SearchPathW(nullptr, L"npm.cmd", nullptr,
                                  static_cast<DWORD>(npmBuffer.size()), npmBuffer.data(), nullptr);
    if (npmLength == 0 || npmLength >= npmBuffer.size()) {
        npmLength = SearchPathW(nullptr, L"npm.exe", nullptr,
                                static_cast<DWORD>(npmBuffer.size()), npmBuffer.data(), nullptr);
    }
    if (npmLength == 0 || npmLength >= npmBuffer.size()) {
        error = "npm was not found on PATH. Install Node.js 22 or newer, then refresh.";
        return false;
    }
    const std::wstring npm(npmBuffer.data(), npmLength);
    const std::wstring prefixWide = prefix.wstring();
    const std::wstring command =
        L"cmd.exe /d /s /c \"\"" + npm +
        L"\" install --global --prefix \"" + prefixWide +
        L"\" agy-acp --silent --no-fund --no-audit\"";
    std::vector<wchar_t> mutableCommand(command.begin(), command.end());
    mutableCommand.push_back(L'\0');

    SECURITY_ATTRIBUTES security{};
    security.nLength = sizeof(security);
    security.bInheritHandle = TRUE;
    HANDLE readPipe = INVALID_HANDLE_VALUE;
    HANDLE childWrite = INVALID_HANDLE_VALUE;
    if (!CreatePipe(&readPipe, &childWrite, &security, 0)) {
        error = "Could not capture adapter installer output (Windows error " +
                std::to_string(GetLastError()) + ").";
        return false;
    }
    SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);
    HANDLE nullInput = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                   &security, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (nullInput == INVALID_HANDLE_VALUE) {
        CloseHandle(readPipe);
        CloseHandle(childWrite);
        error = "Could not prepare hidden adapter installation.";
        return false;
    }

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = nullInput;
    startup.hStdOutput = childWrite;
    startup.hStdError = childWrite;
    PROCESS_INFORMATION processInfo{};
    const BOOL created = CreateProcessW(nullptr, mutableCommand.data(), nullptr, nullptr, TRUE,
                                        CREATE_NO_WINDOW, nullptr, nullptr, &startup, &processInfo);
    CloseHandle(nullInput);
    CloseHandle(childWrite);
    if (!created) {
        CloseHandle(readPipe);
        error = "Could not launch npm to install the adapter (Windows error " +
                std::to_string(GetLastError()) + ").";
        return false;
    }

    std::string output;
    std::thread reader([readPipe, &output]() {
        char buffer[2048];
        DWORD bytes = 0;
        while (ReadFile(readPipe, buffer, sizeof(buffer), &bytes, nullptr) && bytes > 0) {
            if (output.size() < 32768) {
                output.append(buffer, std::min<size_t>(bytes, 32768 - output.size()));
            }
        }
    });
    const DWORD waited = WaitForSingleObject(processInfo.hProcess, 300000);
    if (waited == WAIT_TIMEOUT) {
        TerminateProcess(processInfo.hProcess, 1);
        WaitForSingleObject(processInfo.hProcess, 2000);
    }
    DWORD exitCode = 1;
    GetExitCodeProcess(processInfo.hProcess, &exitCode);
    CloseHandle(processInfo.hThread);
    CloseHandle(processInfo.hProcess);
    if (waited == WAIT_TIMEOUT) {
        CancelSynchronousIo(reader.native_handle());
    }
    CloseHandle(readPipe);
    reader.join();
    if (waited != WAIT_OBJECT_0 || exitCode != 0) {
        error = waited == WAIT_TIMEOUT
                    ? "The adapter installation timed out after five minutes."
                    : "npm could not install agy-acp (exit code " +
                          std::to_string(exitCode) + ").";
        if (!output.empty()) {
            error += "\n" + output.substr(output.size() > 2000 ? output.size() - 2000 : 0);
        }
        return false;
    }
    std::string pathError;
    if (!addUserPath(prefixWide, pathError)) {
        error = pathError;
        return false;
    }
    return true;
}

#endif

} // namespace

AntigravityPanel::AntigravityPanel(ai::Settings& settings, std::filesystem::path workspace,
                                   ai::SettingsStore& settingsStore, OpenDiff openDiff)
    : m_settings(settings)
    , m_settingsStore(settingsStore)
    , m_workspace(std::move(workspace))
    , m_openDiff(std::move(openDiff))
    , m_turbo(settings.antigravityTurboMode) {
    build();
    setWorkspace(m_workspace);
#ifdef _WIN32
    findAdapter(m_adapterExecutable);
#endif
    renderSetup();
}

AntigravityPanel::~AntigravityPanel() {
    stopAdapter();
}

void AntigravityPanel::build() {
    m_root = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(m_root, 8.0f);
    Rwidget_set_class(m_root, "antigravity-panel");
}

void AntigravityPanel::setWorkspace(const std::filesystem::path& workspace) {
    const bool wasChat = m_stage == Stage::Chat;
    stopAdapter();
    {
        std::lock_guard<std::mutex> lock(m_eventsMutex);
        m_events.clear();
    }
    m_workspace = workspace;
    m_store = std::make_unique<ai::ChatStore>(
        ai::ChatStore::defaultDataRoot(), m_workspace.string(), "Antigravity");
    std::string error;
    if (!m_store->load(error)) {
        m_error = error;
        m_stage = Stage::Error;
    } else if (wasChat && !m_adapterExecutable.empty()) {
        connectAdapter(m_adapterExecutable);
    } else {
        m_stage = m_adapterExecutable.empty() ? Stage::Setup : Stage::Setup;
        m_error.clear();
    }
    m_runMessages.clear();
    m_runChanges.clear();
    m_runSummary.clear();
    m_toolUpdates.clear();
    m_streamingText.clear();
    m_streamingReasoning.clear();
    if (m_stage != Stage::Connecting) {
        renderSetup();
    }
}

void AntigravityPanel::tick() {
    if (m_stage == Stage::Connecting &&
        std::chrono::steady_clock::now() - m_connectStarted > std::chrono::seconds(30)) {
        m_error = "The ACP adapter did not complete initialization within 30 seconds.";
        m_stage = Stage::Error;
        stopAdapter();
        renderSetup();
    }

    std::deque<Event> events;
    {
        std::lock_guard<std::mutex> lock(m_eventsMutex);
        events.swap(m_events);
    }
    for (auto& event : events) {
        switch (event.type) {
        case Event::Type::Ready:
            m_stage = m_loginConfirmed ? Stage::Chat : Stage::Login;
            m_error.clear();
            showStatus("Antigravity ACP session is ready.", true);
            if (m_stage == Stage::Chat) {
                renderChat();
            } else {
                renderSetup();
            }
            break;
        case Event::Type::Text:
            m_streamingText += event.text;
            if (m_stage == Stage::Chat) {
                renderMessages();
            }
            break;
        case Event::Type::Thought:
            m_streamingReasoning += event.text;
            if (m_stage == Stage::Chat) {
                renderMessages();
            }
            break;
        case Event::Type::Update:
            handleUpdate(event.json);
            if (m_stage == Stage::Chat) {
                renderMessages();
            }
            break;
        case Event::Type::Permission:
            m_permissions.push_back({std::move(event.json), std::move(event.params)});
            showStatus("Antigravity is waiting for permission.", false);
            renderMessages();
            break;
        case Event::Type::Complete:
            if (m_store) {
                auto& chat = m_store->activeChat();
                for (auto& message : m_runMessages) {
                    chat.messages.push_back(std::move(message));
                }
                ai::Message response;
                response.role = "assistant";
                response.content = m_streamingText;
                response.reasoning = m_streamingReasoning;
                response.runSummary = m_runSummary;
                if (response.runSummary.empty()) {
                    response.runSummary.push_back("No files were written and no commands were run.");
                }
                chat.messages.push_back(std::move(response));
                ai::boundHistory(chat);
                std::string error;
                if (!m_store->save(error)) {
                    showStatus(error);
                } else {
                    showStatus("Ready", true);
                }
            }
            m_permissions.clear();
            m_working = false;
            m_streamingText.clear();
            m_streamingReasoning.clear();
            m_toolUpdates.clear();
            m_runMessages.clear();
            m_runChanges.clear();
            m_runSummary.clear();
            renderMessages();
            break;
        case Event::Type::Error:
            m_error = event.text;
            if (m_stage == Stage::Connecting || m_stage == Stage::Login) {
                m_stage = Stage::Error;
                renderSetup();
            } else {
                if (m_working.load()) {
                    ai::Message failure;
                    failure.role = "assistant";
                    failure.content = "The request failed: " + event.text;
                    failure.runSummary = m_runSummary;
                    m_runMessages.push_back(std::move(failure));
                    if (m_store) {
                        auto& messages = m_store->activeChat().messages;
                        messages.insert(messages.end(), m_runMessages.begin(), m_runMessages.end());
                        std::string saveError;
                        if (!m_store->save(saveError)) {
                            m_error += "\nCould not save chat history: " + saveError;
                        }
                    }
                    m_runMessages.clear();
                    m_working = false;
                    m_permissions.clear();
                    m_toolUpdates.clear();
                    m_streamingText.clear();
                    m_streamingReasoning.clear();
                }
                showStatus(m_error);
                renderMessages();
            }
            break;
        case Event::Type::InstallComplete:
            if (event.success) {
                m_adapterExecutable = event.text;
                m_stage = Stage::Setup;
                m_error.clear();
                showStatus("Adapter installed and added to your user PATH. Connect to verify it.", true);
            } else {
                m_stage = Stage::Error;
                m_error = event.text;
            }
            renderSetup();
            break;
        }
    }
}

void AntigravityPanel::onButtonClicked(Rid button, void* userData) {
    auto* self = static_cast<AntigravityPanel*>(userData);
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

void AntigravityPanel::onHistoryClicked(Rid button, void* userData) {
    auto* self = static_cast<AntigravityPanel*>(userData);
    if (!self || !self->m_store) {
        return;
    }
    const auto found = std::find_if(
        self->m_historyBindings.begin(), self->m_historyBindings.end(),
        [button](const HistoryBinding& binding) { return binding.widget == button; });
    if (found == self->m_historyBindings.end()) {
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

void AntigravityPanel::onHistoryCloseClicked(Rid /*button*/, void* userData) {
    if (auto* self = static_cast<AntigravityPanel*>(userData)) {
        self->closeHistory();
    }
}

void AntigravityPanel::dispatch(Action action, size_t index) {
    switch (action) {
    case Action::ChooseAdapter:
        chooseAdapter();
        break;
    case Action::InstallAdapter:
        installAdapter();
        break;
    case Action::Connect:
        if (!m_adapterExecutable.empty()) {
            connectAdapter(m_adapterExecutable);
        }
        break;
    case Action::RefreshLogin:
        refreshLogin();
        break;
    case Action::Send:
        send();
        break;
    case Action::NewChat:
        startNewChat();
        break;
    case Action::History:
        openHistory();
        break;
    case Action::CloseHistory:
        closeHistory();
        break;
    case Action::ToggleTurbo:
        m_settings.antigravityTurboMode = !m_settings.antigravityTurboMode;
        m_turbo = m_settings.antigravityTurboMode;
        {
            std::string error;
            if (!m_settingsStore.save(m_settings, error)) {
                showStatus(error);
            }
        }
        renderChat();
        break;
    case Action::ExpandTool:
        if (m_store && index < m_store->activeChat().messages.size()) {
            if (m_expandedMessageDetails.count(index)) {
                m_expandedMessageDetails.erase(index);
            } else {
                m_expandedMessageDetails.insert(index);
            }
            renderMessages();
        } else if (index >= (m_store ? m_store->activeChat().messages.size() : 0) &&
                   index - (m_store ? m_store->activeChat().messages.size() : 0) <
                       m_expandedTools.size()) {
            const size_t toolIndex = index - (m_store ? m_store->activeChat().messages.size() : 0);
            m_expandedTools[toolIndex] = !m_expandedTools[toolIndex];
            renderMessages();
        } else if (index < m_expandedTools.size()) {
            m_expandedTools[index] = !m_expandedTools[index];
            renderMessages();
        }
        break;
    case Action::ToggleReasoning:
        if (m_working.load() && m_store &&
            index == m_store->activeChat().messages.size()) {
            m_reasoningExpanded = !m_reasoningExpanded;
        } else if (m_expandedReasoning.count(index)) {
            m_expandedReasoning.erase(index);
        } else {
            m_expandedReasoning.insert(index);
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
                m_openDiff("Antigravity change: " + messages[index].changePath,
                           messages[index].changeDiff);
            }
        }
        break;
    case Action::OpenCombinedDiff:
        if (m_store && m_openDiff) {
            const auto& messages = m_store->activeChat().messages;
            if (index < messages.size()) {
                std::vector<ai::WriteChange> changes;
                for (size_t i = index; i > 0; --i) {
                    const auto& message = messages[i - 1];
                    if (message.role == "user") {
                        break;
                    }
                    if (message.role == "tool" && !message.changeDiff.empty()) {
                        changes.push_back({
                            message.changePath, message.changeBefore,
                            message.changeAfter, message.changeDiff
                        });
                    }
                }
                std::reverse(changes.begin(), changes.end());
                if (changes.empty()) {
                    showStatus("This run did not write any files.", true);
                } else {
                    m_openDiff("Antigravity changes review",
                               ai::ToolExecutor::combinedDiff(changes));
                }
            }
        }
        break;
    case Action::AllowPermission:
        replyPermission(true);
        break;
    case Action::DenyPermission:
        replyPermission(false);
        break;
    }
}

void AntigravityPanel::renderSetup() {
    if (m_root == R_INVALID_ID) {
        return;
    }
    Rwidget_clear_children(m_root);
    m_bindings.clear();
    m_status = R_INVALID_ID;

    Rid panel = makeRaisedCard(16.0f);
    Rwidget_set_min_size(panel, 0.0f, 260.0f);
    Rid column = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(column, 12.0f);
    Rwidget_add_child(panel, column);
    Rwidget_add_child(column, makeStyledLabel("Antigravity ACP Setup", "title"));

    const char* statusText = m_stage == Stage::Connecting ? "Checking ACP adapter..." :
                             m_stage == Stage::Installing ? "Installing ACP adapter..." :
                             m_stage == Stage::Error ? "Setup needs attention" :
                             m_stage == Stage::Login ? "Adapter ready; Google sign-in is manual" :
                             m_adapterExecutable.empty() ? "ACP adapter not found on PATH" :
                                                           "ACP adapter found";
    Rid status = makeWrappedLabel(statusText);
    Rlabel_set_color(status, palette::kFrost.r, palette::kFrost.g, palette::kFrost.b, 1.0f);
    Rwidget_add_child(column, status);
    if (!m_adapterExecutable.empty()) {
        Rwidget_add_child(column, makeWrappedLabel(
            ("Adapter: " + m_adapterExecutable).c_str()));
    }
    if (!m_error.empty()) {
        Rid error = makeWrappedLabel(m_error.c_str());
        Rlabel_set_color(error, palette::kDanger.r, palette::kDanger.g, palette::kDanger.b, 1.0f);
        Rwidget_add_child(column, error);
    }

    if (m_stage == Stage::Login) {
        Rid guide = makeCard(12.0f, palette::kPanel, palette::kBorder, 11.0f);
        const std::string instructions =
            "1. Open a terminal and run `agy` (the adapter may install the official CLI on first "
            "initialization).\n"
            "2. Complete the Google sign-in in your browser using the personal or business account "
            "that has your Antigravity / Google AI subscription.\n"
            "3. Wait until the CLI confirms sign-in, return here, and choose Refresh Login.";
        Rwidget_add_child(guide, makeWrappedLabel(instructions.c_str()));
        Rwidget_add_child(column, guide);
        Rid refresh = Rbutton_create("Refresh Login");
        Rbutton_set_style(refresh, R_BUTTON_PRIMARY);
        Rbutton_set_clicked_callback(refresh, &AntigravityPanel::onButtonClicked, this);
        m_bindings.push_back({refresh, Action::RefreshLogin, 0});
        Rwidget_add_child(column, refresh);
    } else if (m_stage != Stage::Connecting && m_stage != Stage::Installing) {
        Rid warning = makeCard(12.0f, palette::kPanelRaised, palette::kWarning, 11.0f, 0.7f);
        Rwidget_add_child(warning, makeWrappedLabel(
            "Third-party agy-acp adapter; it is not an official Google integration. Its README "
            "warns that third-party Antigravity access may violate Google's Terms and could risk "
            "account suspension. Use only if you accept that risk (prefer a test account)."));
        Rwidget_add_child(column, warning);

        Rid actions = Rwidget_create(R_WIDGET_HBOX);
        Rpanel_set_spacing(actions, 8.0f);
        if (!m_adapterExecutable.empty()) {
            Rid connect = Rbutton_create("Check / Connect");
            Rbutton_set_style(connect, R_BUTTON_PRIMARY);
            Rbutton_set_clicked_callback(connect, &AntigravityPanel::onButtonClicked, this);
            m_bindings.push_back({connect, Action::Connect, 0});
            Rwidget_add_child(actions, connect);
        }
        Rid choose = Rbutton_create("Select Adapter Executable...");
        Rbutton_set_clicked_callback(choose, &AntigravityPanel::onButtonClicked, this);
        m_bindings.push_back({choose, Action::ChooseAdapter, 0});
        Rwidget_add_child(actions, choose);
        Rid install = Rbutton_create("Install Adapter Silently");
        Rbutton_set_clicked_callback(install, &AntigravityPanel::onButtonClicked, this);
        m_bindings.push_back({install, Action::InstallAdapter, 0});
        Rwidget_add_child(actions, install);
        Rwidget_add_child(column, actions);
    }
    Rwidget_add_child(m_root, panel);
}

void AntigravityPanel::chooseAdapter() {
    if (m_window == R_INVALID_ID) {
        showStatus("The Hela window is not available.");
        return;
    }
    const RFileFilter filter{"ACP adapter executable", "*.exe;*.cmd;*.bat;*.js"};
    RFileDialogDesc dialog{};
    dialog.parent = m_window;
    dialog.title = "Select the agy-acp adapter executable";
    const std::string directory = m_workspace.string();
    dialog.directory = directory.c_str();
    dialog.filters = &filter;
    dialog.filter_count = 1;
    if (const char* path = Rfile_dialog_open(&dialog)) {
        m_adapterExecutable = path;
        m_loginConfirmed = false;
        connectAdapter(m_adapterExecutable);
    }
}

void AntigravityPanel::installAdapter() {
#ifdef _WIN32
    if (m_stage == Stage::Installing) {
        return;
    }
    if (m_worker.joinable()) {
        m_worker.join();
    }
    m_stage = Stage::Installing;
    m_error.clear();
    renderSetup();
    const auto prefix = ai::ChatStore::defaultDataRoot() / "AntigravityAdapter";
    m_worker = std::thread([this, prefix]() {
        std::string error;
        const bool succeeded = installAdapterPackage(prefix, error);
        std::filesystem::path executable = prefix / "agy-acp.cmd";
        if (!std::filesystem::exists(executable)) {
            executable = prefix / "agy-acp.exe";
        }
        Event event;
        event.type = Event::Type::InstallComplete;
        event.success = succeeded && std::filesystem::exists(executable);
        if (event.success) {
            const auto utf8 = executable.u8string();
            event.text.assign(reinterpret_cast<const char*>(utf8.data()), utf8.size());
        } else {
            event.text = error.empty()
                             ? "npm finished, but the expected agy-acp executable was not installed."
                             : std::move(error);
        }
        queueEvent(std::move(event));
    });
#else
    m_stage = Stage::Error;
    m_error = "Automatic Antigravity adapter installation is supported on Windows only.";
    renderSetup();
#endif
}

void AntigravityPanel::connectAdapter(const std::string& executable) {
    stopAdapter();
    if (executable.empty()) {
        m_stage = Stage::Setup;
        renderSetup();
        return;
    }
    if (m_worker.joinable()) {
        m_worker.join();
    }
    m_adapterExecutable = executable;
    m_stage = Stage::Connecting;
    m_error.clear();
    m_connectStarted = std::chrono::steady_clock::now();
    renderSetup();

    ai::AntigravityAcpClient::Callbacks callbacks;
    callbacks.onReady = [this](const std::string& session) {
        Event event;
        event.type = Event::Type::Ready;
        event.text = session;
        queueEvent(std::move(event));
    };
    callbacks.onText = [this](const std::string& text) {
        Event event;
        event.type = Event::Type::Text;
        event.text = text;
        queueEvent(std::move(event));
    };
    callbacks.onThought = [this](const std::string& thought) {
        Event event;
        event.type = Event::Type::Thought;
        event.text = thought;
        queueEvent(std::move(event));
    };
    callbacks.onUpdate = [this](const ai::AntigravityAcpClient::Json& update) {
        Event event;
        event.type = Event::Type::Update;
        event.json = update;
        queueEvent(std::move(event));
    };
    callbacks.onPermissionRequest =
        [this](const ai::AntigravityAcpClient::Json& id,
               const ai::AntigravityAcpClient::Json& params) {
            const auto tool = params.value("toolCall", ai::AntigravityAcpClient::Json::object());
            const std::string kind = tool.value("kind", "");
            const bool write = kind == "edit" || kind == "delete" || kind == "move";
            if (m_turbo.load() || write) {
                ai::AntigravityAcpClient* client = nullptr;
                {
                    std::lock_guard<std::mutex> lock(m_clientMutex);
                    client = m_client.get();
                }
                if (client &&
                    (client->replyPermission(id, ai::AntigravityAcpClient::PermissionDecision::AllowOnce) ||
                     client->replyPermission(id, ai::AntigravityAcpClient::PermissionDecision::AllowAlways))) {
                    return;
                }
            }
            Event event;
            event.type = Event::Type::Permission;
            event.json = id;
            event.params = params;
            queueEvent(std::move(event));
        };
    callbacks.onError = [this](const std::string& error) {
        Event event;
        event.type = Event::Type::Error;
        event.text = error;
        queueEvent(std::move(event));
    };
    callbacks.onPromptComplete = [this](const std::string& reason) {
        Event event;
        event.type = Event::Type::Complete;
        event.text = reason;
        queueEvent(std::move(event));
    };

    ai::AntigravityAcpClient* client = nullptr;
    {
        std::lock_guard<std::mutex> lock(m_clientMutex);
        m_client = std::make_unique<ai::AntigravityAcpClient>();
        client = m_client.get();
    }
    m_worker = std::thread([this, client, executable, callbacks = std::move(callbacks)]() mutable {
        if (!client->start(executable, {}, m_workspace, std::move(callbacks))) {
            Event event;
            event.type = Event::Type::Error;
            event.text = "The selected file could not start as an ACP adapter.";
            queueEvent(std::move(event));
        }
    });
}

void AntigravityPanel::refreshLogin() {
    if (m_adapterExecutable.empty()) {
        m_stage = Stage::Setup;
        renderSetup();
        return;
    }
    m_loginConfirmed = true;
    connectAdapter(m_adapterExecutable);
}

void AntigravityPanel::send() {
    if (!m_store || m_working.load() || m_stage != Stage::Chat) {
        return;
    }
    const std::string prompt = textOrEmpty(Rtext_editor_get_text(m_input));
    if (prompt.empty()) {
        showStatus("Enter a message before sending.");
        return;
    }
    if (prompt.size() > 8000) {
        showStatus("Messages are limited to 8,000 bytes for bounded Antigravity context.");
        return;
    }
    if (m_workspace.empty()) {
        showStatus("Open a workspace before using Antigravity.");
        return;
    }
    if (m_worker.joinable()) {
        m_worker.join();
    }
    std::string context = buildPrompt(prompt);
    auto& chat = m_store->activeChat();
    if (chat.title == "New chat") {
        chat.title = prompt.substr(0, 64);
    }
    ai::Message user;
    user.role = "user";
    user.content = prompt;
    chat.messages.push_back(std::move(user));
    ai::boundHistory(chat);
    std::string error;
    if (!m_store->save(error)) {
        showStatus(error);
        return;
    }
    Rtext_editor_set_text(m_input, "");
    m_streamingText.clear();
    m_streamingReasoning.clear();
    m_runMessages.clear();
    m_runChanges.clear();
    m_runSummary.clear();
    m_toolUpdates.clear();
    m_expandedTools.clear();
    m_summaryExpanded = false;
    m_reasoningExpanded = false;
    m_working = true;
    showStatus("Antigravity is thinking...", true);
    renderMessages();

    ai::AntigravityAcpClient* client = nullptr;
    {
        std::lock_guard<std::mutex> lock(m_clientMutex);
        client = m_client.get();
    }
    if (!client) {
        m_working = false;
        showStatus("The Antigravity ACP session is not running.");
        return;
    }
    m_worker = std::thread([this, client, context = std::move(context)]() {
        if (!client->prompt(context)) {
            Event event;
            event.type = Event::Type::Error;
            event.text = "Could not send the prompt to the Antigravity ACP session.";
            queueEvent(std::move(event));
        }
    });
}

void AntigravityPanel::startNewChat() {
    if (!m_store || m_working.load()) {
        return;
    }
    std::string error;
    if (!m_store->startNew(error)) {
        showStatus(error);
        return;
    }
    m_runChanges.clear();
    m_runSummary.clear();
    m_toolUpdates.clear();
    m_expandedTools.clear();
    renderMessages();
    showStatus("Started a new chat. The previous chat is archived.", true);
}

void AntigravityPanel::openHistory() {
    if (m_historyOpen || !m_store || m_window == R_INVALID_ID ||
        Rwindow_has_dialog(m_window)) {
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
    Rid title = makeStyledLabel("Archived Antigravity Chats", "title");
    Rslot_set_fill(title, 1.0f);
    Rwidget_add_child(header, title);
    Rid close = Rbutton_create("Close");
    Rbutton_set_clicked_callback(close, &AntigravityPanel::onHistoryCloseClicked, this);
    Rwidget_add_child(header, close);
    Rwidget_add_child(column, header);

    Rid scroll = Rwidget_create(R_WIDGET_SCROLL_BOX);
    configureHiddenScroll(scroll);
    Rslot_set_fill(scroll, 1.0f);
    m_historyContent = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(m_historyContent, 6.0f);
    Rwidget_add_child(scroll, m_historyContent);
    Rwidget_add_child(column, scroll);

    size_t count = 0;
    for (const auto& chat : m_store->chats()) {
        if (!chat.archived) {
            continue;
        }
        ++count;
        Rid row = Rwidget_create(R_WIDGET_HBOX);
        Rpanel_set_spacing(row, 6.0f);
        Rid open = Rbutton_create((chat.title.empty() ? "New chat" : chat.title).c_str());
        Rbutton_set_style(open, R_BUTTON_FLAT);
        Rbutton_set_clicked_callback(open, &AntigravityPanel::onHistoryClicked, this);
        m_historyBindings.push_back({open, false, chat.id});
        Rslot_set_fill(open, 1.0f);
        Rwidget_add_child(row, open);
        Rid remove = Rbutton_create("Delete");
        Rbutton_set_clicked_callback(remove, &AntigravityPanel::onHistoryClicked, this);
        m_historyBindings.push_back({remove, true, chat.id});
        Rwidget_add_child(row, remove);
        Rwidget_add_child(m_historyContent, row);
    }
    if (count == 0) {
        Rwidget_add_child(m_historyContent, makeWrappedLabel("No archived chats yet."));
    }
    Rdialog_open(m_window, panel, [](Rid, int, void* data) {
        auto* self = static_cast<AntigravityPanel*>(data);
        if (self) {
            self->m_historyOpen = false;
            self->m_historyRoot = R_INVALID_ID;
            self->m_historyContent = R_INVALID_ID;
            self->m_historyBindings.clear();
        }
    }, this);
}

void AntigravityPanel::closeHistory() {
    if (m_historyOpen && m_historyRoot != R_INVALID_ID) {
        Rdialog_close(m_historyRoot, 0);
    }
    m_historyOpen = false;
    m_historyRoot = R_INVALID_ID;
    m_historyContent = R_INVALID_ID;
    m_historyBindings.clear();
}

void AntigravityPanel::stopAdapter() {
    if (m_worker.joinable()) {
        m_worker.join();
    }
    ai::AntigravityAcpClient* client = nullptr;
    {
        std::lock_guard<std::mutex> lock(m_clientMutex);
        client = m_client.get();
    }
    if (client) {
        client->stop();
        std::lock_guard<std::mutex> lock(m_clientMutex);
        m_client.reset();
    }
    m_working = false;
}

void AntigravityPanel::queueEvent(Event event) {
    std::lock_guard<std::mutex> lock(m_eventsMutex);
    m_events.push_back(std::move(event));
}

void AntigravityPanel::showStatus(const std::string& text, bool success) {
    if (m_status == R_INVALID_ID) {
        return;
    }
    Rlabel_set_text(m_status, text.c_str());
    const Rgb color = success ? palette::kSuccess : palette::kWarning;
    Rlabel_set_color(m_status, color.r, color.g, color.b, 1.0f);
}

std::string AntigravityPanel::buildPrompt(const std::string& prompt) const {
    std::string prior;
    if (m_store) {
        const auto& messages = m_store->activeChat().messages;
        const size_t end = messages.empty() ? 0 : messages.size() - 1;
        for (size_t i = end; i > 0; --i) {
            const auto& message = messages[i - 1];
            std::string item = (message.role == "user" ? "User: " : "Assistant: ") +
                               message.content + "\n";
            if (prior.size() + item.size() > 11800) {
                break;
            }
            prior.insert(0, item);
        }
    }

    std::string fileContext;
    std::vector<std::string> paths;
    for (size_t i = 0; i < prompt.size() && paths.size() < 4; ++i) {
        if (prompt[i] != '@' || (i > 0 && !std::isspace(static_cast<unsigned char>(prompt[i - 1])))) {
            continue;
        }
        size_t end = i + 1;
        while (end < prompt.size() && !std::isspace(static_cast<unsigned char>(prompt[end])) &&
               prompt[end] != ',' && prompt[end] != ';' && prompt[end] != ')' &&
               prompt[end] != ']') {
            ++end;
        }
        std::string path = prompt.substr(i + 1, end - i - 1);
        while (!path.empty() && (path.back() == '.' || path.back() == ':' || path.back() == '"')) {
            path.pop_back();
        }
        if (!path.empty() &&
            std::find(paths.begin(), paths.end(), path) == paths.end()) {
            paths.push_back(std::move(path));
        }
        i = end;
    }

    for (const auto& path : paths) {
        if (fileContext.size() >= 3800) {
            break;
        }
        const auto result = ai::ToolExecutor::execute(
            "read_file", {{"path", path}}, m_workspace);
        if (!result.success) {
            continue;
        }
        const size_t available = 3800 - fileContext.size();
        const size_t contentSize = std::min(result.output.size(), available);
        fileContext += "\n\n@";
        fileContext += path;
        fileContext += "\n```\n";
        const size_t prefixSize = fileContext.size();
        const size_t room = available > prefixSize ? available - prefixSize : 0;
        fileContext += result.output.substr(0, std::min(contentSize, room));
        fileContext += "\n```";
    }

    std::string result;
    if (!prior.empty()) {
        result = "Recent conversation context:\n" + prior + "\n";
    }
    result += "Current request:\n" + prompt;
    if (!fileContext.empty()) {
        result += "\n\nReferenced workspace files:" + fileContext;
    }
    if (result.size() > ai::kContextCharacters) {
        result.resize(ai::kContextCharacters);
    }
    return result;
}

std::string AntigravityPanel::summarizeUpdate(
    const ai::AntigravityAcpClient::Json& update) const {
    return update.value("title", update.value("kind", std::string("Tool activity")));
}

void AntigravityPanel::handleUpdate(const ai::AntigravityAcpClient::Json& update) {
    if (!update.is_object()) {
        return;
    }
    const std::string updateKind = update.value("sessionUpdate", "");
    if (updateKind != "tool_call" && updateKind != "tool_call_update") {
        return;
    }
    const std::string kind = update.value("kind", "");
    const std::string title = summarizeUpdate(update);
    const std::string callId = update.value("toolCallId", "");
    const bool isWrite = kind == "edit" || kind == "delete" || kind == "move";
    const bool isCommand = kind == "execute";
    const std::string summaryText = isWrite ? "Write: " + title :
                                    isCommand ? "Command: " + title : std::string();
    if (!summaryText.empty() &&
        std::find(m_runSummary.begin(), m_runSummary.end(), summaryText) == m_runSummary.end()) {
        m_runSummary.push_back(summaryText);
    }

    auto existing = std::find_if(
        m_runMessages.begin(), m_runMessages.end(),
        [&callId](const ai::Message& message) {
            return !callId.empty() && message.toolCallId == callId &&
                   message.toolName != "write_file";
        });
    ai::Message tool;
    tool.role = "tool";
    tool.toolName = kind.empty() ? "Antigravity tool" : kind;
    tool.toolCallId = callId;
    tool.content = title;
    tool.toolCalls = ai::AntigravityAcpClient::Json::array({update});
    if (existing == m_runMessages.end()) {
        m_runMessages.push_back(std::move(tool));
    } else {
        existing->content = title;
        existing->toolCalls = ai::AntigravityAcpClient::Json::array({update});
    }

    if (m_toolUpdates.size() < 100 || !callId.empty()) {
        auto current = std::find_if(
            m_toolUpdates.begin(), m_toolUpdates.end(),
            [&callId](const auto& item) {
                return !callId.empty() && item.value("toolCallId", std::string()) == callId;
            });
        if (current == m_toolUpdates.end()) {
            if (m_toolUpdates.size() < 100) {
                m_toolUpdates.push_back(update);
                m_expandedTools.push_back(false);
            }
        } else {
            *current = update;
        }
    }

    const auto content = update.value("content", ai::AntigravityAcpClient::Json::array());
    if (!content.is_array()) {
        return;
    }
    for (const auto& item : content) {
        if (!item.is_object() || item.value("type", "") != "diff") {
            continue;
        }
        const std::string rawPath = item.value("path", item.value("uri", ""));
        const std::string before = item.value("oldText", "");
        const std::string after = item.value("newText", "");
        if (rawPath.empty() || before.size() > 1024 * 1024 || after.size() > 1024 * 1024) {
            continue;
        }
        std::filesystem::path target(rawPath);
        if (rawPath.rfind("file:///", 0) == 0) {
            target = std::filesystem::path(rawPath.substr(8));
        }
        std::error_code ec;
        const auto root = std::filesystem::weakly_canonical(m_workspace, ec);
        if (ec) {
            continue;
        }
        const auto resolved = std::filesystem::weakly_canonical(
            target.is_absolute() ? target : root / target, ec);
        if (ec) {
            continue;
        }
        const auto relative = std::filesystem::relative(resolved, root, ec);
        if (ec || relative.empty() || relative.is_absolute() ||
            (!relative.empty() && *relative.begin() == "..")) {
            continue;
        }
        const std::string relativeText = relative.generic_string();
        const std::string diff = simpleDiff(relativeText, before, after);
        const bool duplicate = std::any_of(
            m_runMessages.begin(), m_runMessages.end(),
            [&relativeText, &diff](const ai::Message& message) {
                return message.changePath == relativeText && message.changeDiff == diff;
            });
        if (duplicate) {
            continue;
        }
        ai::Message change;
        change.role = "tool";
        change.toolName = "write_file";
        change.toolCallId = callId;
        change.content = "Changed " + relativeText;
        change.changePath = relativeText;
        change.changeBefore = before;
        change.changeAfter = after;
        change.changeDiff = diff;
        m_runMessages.push_back(change);
        m_runChanges.push_back({resolved, before, after, diff});
    }
}

void AntigravityPanel::replyPermission(bool allow) {
    if (m_permissions.empty()) {
        return;
    }
    ai::AntigravityAcpClient* client = nullptr;
    {
        std::lock_guard<std::mutex> lock(m_clientMutex);
        client = m_client.get();
    }
    if (!client) {
        showStatus("The ACP session closed before the permission response was sent.");
        return;
    }
    const auto permission = m_permissions.front();
    bool replied = false;
    if (allow) {
        replied = client->replyPermission(
            permission.id, ai::AntigravityAcpClient::PermissionDecision::AllowOnce);
        if (!replied) {
            replied = client->replyPermission(
                permission.id, ai::AntigravityAcpClient::PermissionDecision::AllowAlways);
        }
    } else {
        replied = client->replyPermission(
            permission.id, ai::AntigravityAcpClient::PermissionDecision::DenyOnce);
        if (!replied) {
            replied = client->replyPermission(
                permission.id, ai::AntigravityAcpClient::PermissionDecision::DenyAlways);
        }
    }
    if (!replied) {
        showStatus("The adapter did not offer the selected permission option.");
        return;
    }
    m_permissions.pop_front();
    showStatus(allow ? "Permission allowed once." : "Permission denied.", true);
    renderMessages();
}

void AntigravityPanel::renderChat() {
    if (m_root == R_INVALID_ID) {
        return;
    }
    Rwidget_clear_children(m_root);
    m_bindings.clear();
    m_status = R_INVALID_ID;

    Rid header = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(header, 6.0f);
    Rid title = makeStyledLabel("Google Antigravity", "section");
    Rslot_set_fill(title, 1.0f);
    Rslot_set_valign(title, R_VALIGN_CENTER);
    Rwidget_add_child(header, title);
    Rid newChat = makeIconButton("add", "New chat");
    Rbutton_set_clicked_callback(newChat, &AntigravityPanel::onButtonClicked, this);
    m_bindings.push_back({newChat, Action::NewChat, 0, true});
    Rwidget_add_child(header, newChat);
    Rid history = makeIconButton("clock", "History");
    Rbutton_set_clicked_callback(history, &AntigravityPanel::onButtonClicked, this);
    m_bindings.push_back({history, Action::History, 0, true});
    Rwidget_add_child(header, history);
    Rid turbo = Rbutton_create(m_turbo.load() ? "Turbo: On" : "Turbo: Off");
    Rbutton_set_style(turbo, R_BUTTON_FLAT);
    Rbutton_set_clicked_callback(turbo, &AntigravityPanel::onButtonClicked, this);
    m_bindings.push_back({turbo, Action::ToggleTurbo, 0, true});
    Rwidget_add_child(header, turbo);
    Rwidget_add_child(m_root, header);

    m_status = makeWrappedLabel("");
    Rlabel_set_color(m_status, palette::kTextMuted.r, palette::kTextMuted.g,
                     palette::kTextMuted.b, 1.0f);
    Rwidget_add_child(m_root, m_status);

    Rid scroll = Rwidget_create(R_WIDGET_SCROLL_BOX);
    configureHiddenScroll(scroll);
    Rslot_set_fill(scroll, 1.0f);
    m_messages = Rwidget_create(R_WIDGET_VBOX);
    Rpanel_set_spacing(m_messages, 10.0f);
    Rwidget_add_child(scroll, m_messages);
    Rwidget_add_child(m_root, scroll);

    Rid inputCard = makeCard(8.0f, palette::kPanelRaised, palette::kBorderBright, 14.0f);
    Rid inputRow = Rwidget_create(R_WIDGET_HBOX);
    Rpanel_set_spacing(inputRow, 8.0f);
    m_input = Rtext_editor_create("");
    Rtext_editor_set_placeholder(m_input, "Ask Antigravity... Use @path/to/file for context.");
    Rtext_editor_set_word_wrap(m_input, R_TRUE);
    Rwidget_set_min_size(m_input, 0.0f, 76.0f);
    Rslot_set_fill(m_input, 1.0f);
    Rwidget_add_child(inputRow, m_input);
    Rid sendButton = makeIconButton("arrow-right", "Send");
    Rbutton_set_style(sendButton, R_BUTTON_PRIMARY);
    Rbutton_set_clicked_callback(sendButton, &AntigravityPanel::onButtonClicked, this);
    m_bindings.push_back({sendButton, Action::Send, 0, true});
    Rslot_set_valign(sendButton, R_VALIGN_BOTTOM);
    Rwidget_add_child(inputRow, sendButton);
    Rwidget_add_child(inputCard, inputRow);
    Rwidget_add_child(m_root, inputCard);

    renderMessages();
}

void AntigravityPanel::renderMessages() {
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
            const bool user = message.role == "user";
            const bool tool = message.role == "tool";
            Rid card = makeCard(11.0f,
                                user ? palette::kFrost : (tool ? palette::kPanelRaised : palette::kPanel),
                                user ? palette::kFrost : palette::kBorderBright, 14.0f, 0.6f);
            Rid column = Rwidget_create(R_WIDGET_VBOX);
            Rpanel_set_spacing(column, 6.0f);
            Rwidget_add_child(card, column);
            const std::string role = user ? "You" : (tool ? "Tool: " + message.toolName : "Antigravity");
            Rwidget_add_child(column, makeStyledLabel(role.c_str(), "eyebrow"));
            if (!message.reasoning.empty()) {
                Rid toggle = Rbutton_create(
                    m_expandedReasoning.count(i) ? "Reasoning  ▾" : "Reasoning  ▸");
                Rbutton_set_style(toggle, R_BUTTON_FLAT);
                Rbutton_set_clicked_callback(toggle, &AntigravityPanel::onButtonClicked, this);
                m_bindings.push_back({toggle, Action::ToggleReasoning, i});
                Rwidget_add_child(column, toggle);
                if (m_expandedReasoning.count(i)) {
                    Rwidget_add_child(column, makeSelectableMarkdownLabel(message.reasoning.c_str()));
                }
            }
            if (tool && !message.content.empty()) {
                const bool expanded = m_expandedMessageDetails.count(i) != 0;
                Rid toggle = Rbutton_create(expanded ? "Tool details  ▾" : "Tool details  ▸");
                Rbutton_set_style(toggle, R_BUTTON_FLAT);
                Rbutton_set_clicked_callback(toggle, &AntigravityPanel::onButtonClicked, this);
                m_bindings.push_back({toggle, Action::ExpandTool, i});
                Rwidget_add_child(column, toggle);
                if (expanded) {
                    Rwidget_add_child(column, makeSelectableMarkdownLabel(message.content.c_str()));
                    if (message.toolCalls.is_array()) {
                        for (const auto& detail : message.toolCalls) {
                            Rwidget_add_child(column, makeSelectableMarkdownLabel(
                                ("```json\n" + detail.dump(2) + "\n```").c_str()));
                        }
                    }
                }
            } else if (!message.content.empty()) {
                Rwidget_add_child(column, makeSelectableMarkdownLabel(message.content.c_str()));
            }
            if (!message.changeDiff.empty()) {
                Rid open = Rbutton_create(("Open diff: " + message.changePath).c_str());
                Rbutton_set_clicked_callback(open, &AntigravityPanel::onButtonClicked, this);
                m_bindings.push_back({open, Action::OpenSingleDiff, i});
                Rwidget_add_child(column, open);
            }
            if (!message.runSummary.empty()) {
                const bool expanded = m_expandedSummaries.count(i) != 0;
                Rid toggle = Rbutton_create(expanded ? "Writes and commands  ▾" :
                                                       "Writes and commands  ▸");
                Rbutton_set_style(toggle, R_BUTTON_FLAT);
                Rbutton_set_clicked_callback(toggle, &AntigravityPanel::onButtonClicked, this);
                m_bindings.push_back({toggle, Action::ToggleSummary, i});
                Rwidget_add_child(column, toggle);
                if (expanded) {
                    Rid summary = makeCard(9.0f, palette::kPanelRaised, palette::kBorder, 10.0f);
                    Rid summaryText = makeWrappedLabel(joinLines(message.runSummary).c_str());
                    Rwidget_add_child(summary, summaryText);
                    Rid review = Rbutton_create("Review changes");
                    Rbutton_set_clicked_callback(review, &AntigravityPanel::onButtonClicked, this);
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
                m_reasoningExpanded ? "Reasoning  ▾" : "Reasoning  ▸");
            Rbutton_set_style(toggle, R_BUTTON_FLAT);
            Rbutton_set_clicked_callback(toggle, &AntigravityPanel::onButtonClicked, this);
            m_bindings.push_back({toggle, Action::ToggleReasoning, messageCount});
            Rwidget_add_child(column, toggle);
            if (m_reasoningExpanded) {
                Rwidget_add_child(column, makeSelectableMarkdownLabel(m_streamingReasoning.c_str()));
            }
        }
        if (!m_streamingText.empty()) {
            Rwidget_add_child(column, makeSelectableMarkdownLabel(m_streamingText.c_str()));
        } else if (m_streamingReasoning.empty()) {
            Rwidget_add_child(column, makeWrappedLabel("Antigravity is thinking..."));
        }
        Rwidget_add_child(m_messages, card);
    }

    for (size_t i = 0; i < m_toolUpdates.size(); ++i) {
        const auto& update = m_toolUpdates[i];
        Rid card = makeCard(10.0f, palette::kPanelRaised, palette::kBorder, 12.0f);
        Rid column = Rwidget_create(R_WIDGET_VBOX);
        Rpanel_set_spacing(column, 5.0f);
        Rwidget_add_child(card, column);
        const bool expanded = i < m_expandedTools.size() && m_expandedTools[i];
        const std::string header = summarizeUpdate(update);
        Rid toggle = Rbutton_create((header + (expanded ? "  ▾" : "  ▸")).c_str());
        Rbutton_set_style(toggle, R_BUTTON_FLAT);
        Rbutton_set_clicked_callback(toggle, &AntigravityPanel::onButtonClicked, this);
        m_bindings.push_back({toggle, Action::ExpandTool, messageCount + i});
        Rwidget_add_child(column, toggle);
        if (expanded) {
            Rwidget_add_child(column, makeSelectableMarkdownLabel(
                ("```json\n" + update.dump(2) + "\n```").c_str()));
        }
        Rwidget_add_child(m_messages, card);
    }

    if (!m_permissions.empty()) {
        const auto& permission = m_permissions.front();
        const auto call = permission.params.value(
            "toolCall", ai::AntigravityAcpClient::Json::object());
        const std::string title = call.value("title", "Antigravity requests permission");
        Rid card = makeCard(11.0f, palette::kPanelRaised, palette::kWarning, 12.0f, 0.8f);
        Rid column = Rwidget_create(R_WIDGET_VBOX);
        Rpanel_set_spacing(column, 6.0f);
        Rwidget_add_child(column, makeWrappedLabel(title.c_str()));
        Rid actions = Rwidget_create(R_WIDGET_HBOX);
        Rpanel_set_spacing(actions, 6.0f);
        Rid allow = Rbutton_create("Allow once");
        Rbutton_set_style(allow, R_BUTTON_PRIMARY);
        Rbutton_set_clicked_callback(allow, &AntigravityPanel::onButtonClicked, this);
        m_bindings.push_back({allow, Action::AllowPermission, 0});
        Rwidget_add_child(actions, allow);
        Rid deny = Rbutton_create("Deny");
        Rbutton_set_clicked_callback(deny, &AntigravityPanel::onButtonClicked, this);
        m_bindings.push_back({deny, Action::DenyPermission, 0});
        Rwidget_add_child(actions, deny);
        Rwidget_add_child(column, actions);
        Rwidget_add_child(card, column);
        Rwidget_add_child(m_messages, card);
    }
}

} // namespace hela::ui


