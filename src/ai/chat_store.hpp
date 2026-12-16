#pragma once

#include "ai/chat_types.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace hela::ai {

class ChatStore {
public:
    ChatStore(std::filesystem::path dataRoot, std::string workspace, std::string serviceName);

    bool load(std::string& error);
    Chat& activeChat();
    const Chat& activeChat() const;
    const std::vector<Chat>& chats() const { return m_chats; }

    bool startNew(std::string& error);
    bool reopen(const std::string& id, std::string& error);
    bool erase(const std::string& id, std::string& error);
    bool save(std::string& error) const;

    static std::filesystem::path defaultDataRoot();
    static std::string workspaceKey(const std::string& workspace);

private:
    Chat makeChat() const;
    std::filesystem::path chatPath(const std::string& id) const;
    bool saveChat(const Chat& chat, std::string& error) const;

    std::filesystem::path m_directory;
    std::string m_workspace;
    std::string m_serviceName;
    std::vector<Chat> m_chats;
    std::string m_activeId;
};

} // namespace hela::ai
