#pragma once

#include "ai/chat_types.hpp"

#include <functional>
#include <string>
#include <vector>

namespace hela::ai {

struct ToolCall {
    std::string id;
    std::string name;
    nlohmann::json arguments;
};

struct Completion {
    std::string text;
    std::string reasoning;
    std::vector<ToolCall> toolCalls;
};

class ProviderClient {
public:
    using StreamCallback = std::function<void(const std::string& textDelta,
                                              const std::string& reasoningDelta)>;

    static bool listModels(Provider provider, const std::string& endpoint,
                           const std::string& apiKey, std::vector<Model>& models,
                           std::string& error);
    static bool complete(Provider provider, const std::string& endpoint,
                         const std::string& apiKey, const std::string& model,
                         const std::vector<Message>& history, Completion& completion,
                         std::string& error, StreamCallback onStream = {});
};

} // namespace hela::ai
