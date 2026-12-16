#include "ai/chat_store.hpp"

#include "core/logger.hpp"

#include <nlohmann/json.hpp>

#include <chrono>
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <random>
#include <sstream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace hela::ai {

namespace {

using json = nlohmann::json;

int64_t nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

std::string newId() {
    std::random_device device;
    std::mt19937_64 random(device());
    std::ostringstream result;
    result << std::hex << nowMs() << '-' << random();
    return result.str();
}

json toJson(const Chat& chat) {
    json messages = json::array();
    for (const auto& message : chat.messages) {
        messages.push_back({
            {"role", message.role},
            {"content", message.content},
            {"reasoning", message.reasoning},
            {"tool_calls", message.toolCalls},
            {"run_summary", message.runSummary},
            {"tool_call_id", message.toolCallId},
            {"tool_name", message.toolName},
            {"timestamp", message.timestamp},
            {"change_path", message.changePath},
            {"change_before", message.changeBefore},
            {"change_after", message.changeAfter},
            {"change_diff", message.changeDiff}
        });
    }
    return {
        {"version", 1},
        {"id", chat.id},
        {"title", chat.title},
        {"workspace", chat.workspace},
        {"updated_at", chat.updatedAt},
        {"archived", chat.archived},
        {"messages", std::move(messages)}
    };
}

Chat fromJson(const json& value) {
    Chat chat;
    chat.id = value.value("id", std::string());
    chat.title = value.value("title", std::string("New chat"));
    chat.workspace = value.value("workspace", std::string());
    chat.updatedAt = value.value("updated_at", int64_t(0));
    chat.archived = value.value("archived", false);
    if (const auto messages = value.find("messages"); messages != value.end() && messages->is_array()) {
        for (const auto& item : *messages) {
            Message message;
            message.role = item.value("role", std::string());
            message.content = item.value("content", std::string());
            message.reasoning = item.value("reasoning", std::string());
            message.toolCalls = item.value("tool_calls", json());
            message.runSummary = item.value("run_summary", std::vector<std::string>{});
            message.toolCallId = item.value("tool_call_id", std::string());
            message.toolName = item.value("tool_name", std::string());
            message.timestamp = item.value("timestamp", int64_t(0));
            message.changePath = item.value("change_path", std::string());
            message.changeBefore = item.value("change_before", std::string());
            message.changeAfter = item.value("change_after", std::string());
            message.changeDiff = item.value("change_diff", std::string());
            if (!message.role.empty()) {
                chat.messages.push_back(std::move(message));
            }
        }
    }
    boundHistory(chat);
    return chat;
}

} // namespace

ChatStore::ChatStore(std::filesystem::path dataRoot, std::string workspace,
                     std::string serviceName)
    : m_workspace(std::move(workspace))
    , m_serviceName(std::move(serviceName)) {
    m_directory = std::move(dataRoot) / m_serviceName / workspaceKey(m_workspace);
}

std::filesystem::path ChatStore::defaultDataRoot() {
#ifdef _WIN32
    if (const char* local = std::getenv("LOCALAPPDATA"); local && *local) {
        return std::filesystem::path(local) / "Hela";
    }
#endif
    if (const char* home = std::getenv("HOME"); home && *home) {
        return std::filesystem::path(home) / ".local" / "share" / "Hela";
    }
    return std::filesystem::temp_directory_path() / "Hela";
}

std::string ChatStore::workspaceKey(const std::string& workspace) {
    uint64_t hash = 14695981039346656037ull;
    for (const unsigned char byte : workspace) {
        hash ^= byte;
        hash *= 1099511628211ull;
    }
    std::ostringstream result;
    result << std::hex << std::setw(16) << std::setfill('0') << hash;
    return result.str();
}

Chat ChatStore::makeChat() const {
    Chat chat;
    chat.id = newId();
    chat.title = "New chat";
    chat.workspace = m_workspace;
    chat.updatedAt = nowMs();
    return chat;
}

std::filesystem::path ChatStore::chatPath(const std::string& id) const {
    return m_directory / (id + ".json");
}

bool ChatStore::load(std::string& error) {
    error.clear();
    m_chats.clear();
    m_activeId.clear();
    std::error_code ec;
    std::filesystem::create_directories(m_directory, ec);
    if (ec) {
        error = "Could not create chat history directory: " + ec.message();
        return false;
    }

    for (const auto& entry : std::filesystem::directory_iterator(m_directory, ec)) {
        if (ec) {
            error = "Could not read chat history directory: " + ec.message();
            return false;
        }
        if (!entry.is_regular_file() || entry.path().extension() != ".json" ||
            entry.path().filename() == "active.json") {
            continue;
        }
        try {
            std::ifstream input(entry.path(), std::ios::binary);
            if (!input) {
                logger()->warn("AI history: could not read {}", entry.path().string());
                continue;
            }
            json value;
            input >> value;
            Chat chat = fromJson(value);
            if (!chat.id.empty() && chat.workspace == m_workspace) {
                m_chats.push_back(std::move(chat));
            }
        } catch (const std::exception& exception) {
            logger()->warn("AI history: ignoring invalid chat file {}: {}",
                           entry.path().string(), exception.what());
        }
    }
    if (ec) {
        error = "Could not enumerate chat history: " + ec.message();
        return false;
    }

    const auto activePath = m_directory / "active.json";
    try {
        if (std::filesystem::exists(activePath)) {
            std::ifstream input(activePath, std::ios::binary);
            json active;
            input >> active;
            m_activeId = active.value("active_id", std::string());
        }
    } catch (const std::exception& exception) {
        logger()->warn("AI history: ignoring invalid active-chat index: {}", exception.what());
    }

    if (m_activeId.empty() ||
        std::none_of(m_chats.begin(), m_chats.end(),
                     [this](const Chat& chat) { return chat.id == m_activeId; })) {
        if (m_chats.empty()) {
            m_chats.push_back(makeChat());
            m_activeId = m_chats.back().id;
        } else {
            m_activeId = std::max_element(
                m_chats.begin(), m_chats.end(),
                [](const Chat& lhs, const Chat& rhs) { return lhs.updatedAt < rhs.updatedAt; })
                             ->id;
        }
    }
    activeChat().archived = false;
    return save(error);
}

Chat& ChatStore::activeChat() {
    auto found = std::find_if(m_chats.begin(), m_chats.end(),
                              [this](const Chat& chat) { return chat.id == m_activeId; });
    if (found == m_chats.end()) {
        m_chats.push_back(makeChat());
        m_activeId = m_chats.back().id;
        return m_chats.back();
    }
    return *found;
}

const Chat& ChatStore::activeChat() const {
    for (const auto& chat : m_chats) {
        if (chat.id == m_activeId) {
            return chat;
        }
    }
    static const Chat empty;
    return empty;
}

bool ChatStore::startNew(std::string& error) {
    activeChat().archived = true;
    activeChat().updatedAt = nowMs();
    if (!saveChat(activeChat(), error)) {
        return false;
    }
    m_chats.push_back(makeChat());
    m_activeId = m_chats.back().id;
    return save(error);
}

bool ChatStore::reopen(const std::string& id, std::string& error) {
    const auto found = std::find_if(m_chats.begin(), m_chats.end(),
                                    [&id](const Chat& chat) { return chat.id == id; });
    if (found == m_chats.end()) {
        error = "The selected chat is no longer available.";
        return false;
    }
    for (auto& chat : m_chats) {
        if (chat.id == m_activeId) {
            chat.archived = true;
        }
    }
    found->archived = false;
    found->updatedAt = nowMs();
    m_activeId = found->id;
    return save(error);
}

bool ChatStore::erase(const std::string& id, std::string& error) {
    const auto found = std::find_if(m_chats.begin(), m_chats.end(),
                                    [&id](const Chat& chat) { return chat.id == id; });
    if (found == m_chats.end()) {
        error = "The selected chat is no longer available.";
        return false;
    }
    if (id == m_activeId) {
        error = "Start or reopen another chat before deleting the active chat.";
        return false;
    }
    std::error_code ec;
    std::filesystem::remove(chatPath(id), ec);
    if (ec) {
        error = "Could not delete chat history: " + ec.message();
        return false;
    }
    m_chats.erase(found);
    return save(error);
}

bool ChatStore::saveChat(const Chat& chat, std::string& error) const {
    std::error_code ec;
    std::filesystem::create_directories(m_directory, ec);
    if (ec) {
        error = "Could not create chat history directory: " + ec.message();
        return false;
    }
    const auto destination = chatPath(chat.id);
    const auto temporary = destination.string() + ".tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) {
            error = "Could not write chat history file.";
            return false;
        }
        output << toJson(chat).dump(2);
        if (!output) {
            error = "Could not finish writing chat history file.";
            return false;
        }
    }
    std::filesystem::rename(temporary, destination, ec);
    if (ec) {
#ifdef _WIN32
        if (MoveFileExW(std::filesystem::path(temporary).c_str(), destination.c_str(),
                        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            ec.clear();
        }
#endif
    }
    if (ec) {
        error = "Could not replace chat history file: " + ec.message();
        return false;
    }
    return true;
}

bool ChatStore::save(std::string& error) const {
    error.clear();
    for (const auto& chat : m_chats) {
        if (!saveChat(chat, error)) {
            return false;
        }
    }
    const auto destination = m_directory / "active.json";
    const auto temporary = destination.string() + ".tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) {
            error = "Could not write the active-chat index.";
            return false;
        }
        output << json({{"active_id", m_activeId}}).dump();
    }
    std::error_code ec;
    std::filesystem::rename(temporary, destination, ec);
    if (ec) {
#ifdef _WIN32
        if (MoveFileExW(std::filesystem::path(temporary).c_str(), destination.c_str(),
                        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            ec.clear();
        }
#endif
    }
    if (ec) {
        error = "Could not save the active-chat index: " + ec.message();
        return false;
    }
    return true;
}

} // namespace hela::ai
