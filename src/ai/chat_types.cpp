#include "ai/chat_types.hpp"

#include <algorithm>
#include <cstddef>

namespace hela::ai {

namespace {

size_t messageSize(const Message& message) {
    size_t summarySize = 0;
    for (const auto& summary : message.runSummary) {
        summarySize += summary.size();
    }
    return message.role.size() + message.content.size() + message.reasoning.size() + summarySize +
           message.toolCalls.dump().size() + message.toolCallId.size() + message.toolName.size() +
           message.changePath.size() + message.changeBefore.size() + message.changeAfter.size() +
           message.changeDiff.size();
}

void trimOldestHalf(std::vector<Message>& messages) {
    if (messages.size() < 2) {
        return;
    }
    messages.erase(messages.begin(), messages.begin() +
                                      static_cast<std::ptrdiff_t>(messages.size() / 2));
}

} // namespace

void boundHistory(Chat& chat) {
    auto characterCount = [&chat]() {
        size_t count = 0;
        for (const auto& message : chat.messages) {
            count += messageSize(message);
        }
        return count;
    };

    while (chat.messages.size() > kMaxChatMessages ||
           characterCount() > kMaxChatCharacters) {
        const size_t oldSize = chat.messages.size();
        trimOldestHalf(chat.messages);
        if (chat.messages.size() == oldSize) {
            break;
        }
    }
}

std::vector<Message> contextWindow(const std::vector<Message>& messages) {
    std::vector<Message> context;
    size_t characters = 0;
    for (auto it = messages.rbegin(); it != messages.rend() &&
                                      context.size() < kContextMessages; ++it) {
        const size_t size = messageSize(*it);
        if (size > kContextCharacters) {
            continue;
        }
        if (!context.empty() && characters + size > kContextCharacters) {
            break;
        }
        context.push_back(*it);
        characters += size;
    }
    std::reverse(context.begin(), context.end());
    while (!context.empty() && context.front().role == "tool") {
        context.erase(context.begin());
    }
    return context;
}

const char* providerName(Provider provider) {
    switch (provider) {
    case Provider::OpenAI: return "OpenAI";
    case Provider::Gemini: return "Google AI Studio";
    case Provider::DeepSeek: return "DeepSeek";
    case Provider::OpenRouter: return "OpenRouter";
    case Provider::Anthropic: return "Anthropic Claude";
    case Provider::Ollama: return "Ollama";
    case Provider::OpenAICompatible: return "OpenAI-compatible";
    case Provider::Antigravity: return "Antigravity";
    }
    return "Unknown";
}

const char* defaultEndpoint(Provider provider) {
    switch (provider) {
    case Provider::OpenAI: return "https://api.openai.com/v1";
    case Provider::Gemini: return "https://generativelanguage.googleapis.com/v1beta";
    case Provider::DeepSeek: return "https://api.deepseek.com/v1";
    case Provider::OpenRouter: return "https://openrouter.ai/api/v1";
    case Provider::Anthropic: return "https://api.anthropic.com";
    case Provider::Ollama: return "http://localhost:11434/v1";
    case Provider::OpenAICompatible: return "https://api.openai.com/v1";
    case Provider::Antigravity: return "";
    }
    return "";
}

std::vector<Model> defaultModels(Provider provider) {
    switch (provider) {
    case Provider::OpenAI:
        return {{"gpt-4.1", "GPT-4.1"}, {"gpt-4.1-mini", "GPT-4.1 mini"},
                {"o4-mini", "o4-mini"}};
    case Provider::Gemini:
        return {{"gemini-2.5-pro", "Gemini 2.5 Pro"},
                {"gemini-2.5-flash", "Gemini 2.5 Flash"}};
    case Provider::DeepSeek:
        return {{"deepseek-chat", "DeepSeek Chat"},
                {"deepseek-reasoner", "DeepSeek Reasoner"}};
    case Provider::OpenRouter:
        return {{"openai/gpt-4.1", "OpenAI GPT-4.1"},
                {"google/gemini-2.5-flash", "Google Gemini 2.5 Flash"}};
    case Provider::Anthropic:
        return {{"claude-sonnet-4-5", "Claude Sonnet"},
                {"claude-haiku-4-5", "Claude Haiku"}};
    case Provider::Ollama:
        return {{"qwen3:8b", "Qwen 3 8B"}, {"llama3.3", "Llama 3.3"}};
    case Provider::OpenAICompatible:
        return {{"gpt-4.1", "GPT-4.1"}};
    case Provider::Antigravity:
        return {};
    }
    return {};
}

} // namespace hela::ai
