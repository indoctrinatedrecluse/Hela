#pragma once

#include <nlohmann/json.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace hela::ai {

enum class Provider {
    OpenAI,
    Gemini,
    DeepSeek,
    OpenRouter,
    Anthropic,
    Ollama,
    OpenAICompatible,
    Antigravity
};

struct Model {
    std::string id;
    std::string label;
    bool queried = false;
};

struct Message {
    std::string role;
    std::string content;
    std::string reasoning;
    nlohmann::json toolCalls;
    std::vector<std::string> runSummary;
    std::string toolCallId;
    std::string toolName;
    int64_t timestamp = 0;
    std::string changePath;
    std::string changeBefore;
    std::string changeAfter;
    std::string changeDiff;
};

struct Chat {
    std::string id;
    std::string title;
    std::string workspace;
    int64_t updatedAt = 0;
    bool archived = false;
    std::vector<Message> messages;
};

inline constexpr size_t kMaxChatMessages = 80;
inline constexpr size_t kMaxChatCharacters = 60000;
inline constexpr size_t kContextMessages = 20;
inline constexpr size_t kContextCharacters = 24000;

void boundHistory(Chat& chat);
std::vector<Message> contextWindow(const std::vector<Message>& messages);
const char* providerName(Provider provider);
const char* defaultEndpoint(Provider provider);
std::vector<Model> defaultModels(Provider provider);

} // namespace hela::ai
