#include "ai/provider_client.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <map>
#include <sstream>
#include <string_view>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#endif

namespace hela::ai {

namespace {

using json = nlohmann::json;

struct HttpResponse {
    unsigned status = 0;
    std::string body;
    std::string error;
};

std::string trimEndpoint(std::string endpoint) {
    while (!endpoint.empty() && endpoint.back() == '/') {
        endpoint.pop_back();
    }
    return endpoint;
}

std::string appendRoute(const std::string& endpoint, const std::string& route) {
    return trimEndpoint(endpoint) + route;
}

#ifdef _WIN32
std::wstring toWide(const std::string& input) {
    if (input.empty()) {
        return {};
    }
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, input.data(),
                                         static_cast<int>(input.size()), nullptr, 0);
    if (size <= 0) {
        return {};
    }
    std::wstring result(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, input.data(),
                        static_cast<int>(input.size()), result.data(), size);
    return result;
}

HttpResponse request(const std::string& url, const std::string& method,
                     const std::string& headers, const std::string& body,
                     const std::function<void(std::string_view)>& onChunk = {}) {
    HttpResponse response;
    const std::wstring wideUrl = toWide(url);
    if (wideUrl.empty()) {
        response.error = "The endpoint URL is invalid UTF-8.";
        return response;
    }

    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof(parts);
    parts.dwSchemeLength = static_cast<DWORD>(-1);
    parts.dwHostNameLength = static_cast<DWORD>(-1);
    parts.dwUrlPathLength = static_cast<DWORD>(-1);
    parts.dwExtraInfoLength = static_cast<DWORD>(-1);
    if (!WinHttpCrackUrl(wideUrl.c_str(), static_cast<DWORD>(wideUrl.size()), 0, &parts)) {
        response.error = "The endpoint URL could not be parsed.";
        return response;
    }
    const bool secure = parts.nScheme == INTERNET_SCHEME_HTTPS;
    const std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
    const std::wstring path(parts.lpszUrlPath, parts.dwUrlPathLength);
    const std::wstring extra(parts.lpszExtraInfo, parts.dwExtraInfoLength);
    const std::wstring requestTarget = path + extra;
    const bool localhost = _wcsicmp(host.c_str(), L"localhost") == 0 ||
                           _wcsicmp(host.c_str(), L"127.0.0.1") == 0 ||
                           _wcsicmp(host.c_str(), L"::1") == 0;
    if (!secure && !localhost) {
        response.error = "Only HTTPS endpoints are allowed, except for localhost services such as Ollama.";
        return response;
    }
    if (parts.nScheme != INTERNET_SCHEME_HTTPS && parts.nScheme != INTERNET_SCHEME_HTTP) {
        response.error = "Only HTTP(S) endpoints are supported.";
        return response;
    }

    HINTERNET session = WinHttpOpen(L"Hela/0.2.1", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) {
        response.error = "Could not initialize the Windows HTTP client.";
        return response;
    }
    WinHttpSetTimeouts(session, 10000, 10000, 30000, 30000);
    HINTERNET connection = WinHttpConnect(session, host.c_str(), parts.nPort, 0);
    if (!connection) {
        response.error = "Could not connect to the configured provider endpoint.";
        WinHttpCloseHandle(session);
        return response;
    }
    const std::wstring wideMethod = toWide(method);
    HINTERNET req = WinHttpOpenRequest(
        connection, wideMethod.c_str(), requestTarget.c_str(), nullptr,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
        secure ? WINHTTP_FLAG_SECURE : 0);
    if (!req) {
        response.error = "Could not create the provider HTTP request.";
        WinHttpCloseHandle(connection);
        WinHttpCloseHandle(session);
        return response;
    }

    const std::wstring wideHeaders = toWide(headers);
    const void* data = body.empty() ? WINHTTP_NO_REQUEST_DATA : body.data();
    const DWORD dataSize = static_cast<DWORD>(body.size());
    const BOOL sent = WinHttpSendRequest(
        req, wideHeaders.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : wideHeaders.c_str(),
        wideHeaders.empty() ? 0 : static_cast<DWORD>(wideHeaders.size()),
        const_cast<void*>(data), dataSize, dataSize, 0);
    if (!sent || !WinHttpReceiveResponse(req, nullptr)) {
        response.error = "The provider request failed (Windows error " +
                         std::to_string(GetLastError()) + ").";
    } else {
        DWORD status = 0;
        DWORD statusSize = sizeof(status);
        if (WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize,
                                WINHTTP_NO_HEADER_INDEX)) {
            response.status = status;
        }
        char buffer[8192];
        DWORD bytesRead = 0;
        constexpr size_t kMaxResponseBytes = 16 * 1024 * 1024;
        while (WinHttpReadData(req, buffer, sizeof(buffer), &bytesRead) && bytesRead > 0) {
            if (response.body.size() + bytesRead > kMaxResponseBytes) {
                response.error = "The provider response exceeded the 16 MiB safety limit.";
                break;
            }
            const std::string_view chunk(buffer, bytesRead);
            response.body.append(chunk);
            if (onChunk) {
                onChunk(chunk);
            }
        }
    }
    WinHttpCloseHandle(req);
    WinHttpCloseHandle(connection);
    WinHttpCloseHandle(session);
    return response;
}
#else
HttpResponse request(const std::string&, const std::string&, const std::string&,
                     const std::string&,
                     const std::function<void(std::string_view)>& = {}) {
    HttpResponse response;
    response.error = "AI provider HTTP requests are currently supported on Windows only.";
    return response;
}
#endif

std::string authorizationHeaders(Provider provider, const std::string& apiKey,
                                 bool eventStream) {
    std::string headers = "Content-Type: application/json\r\n";
    if (eventStream) {
        headers += "Accept: text/event-stream\r\n";
    }
    if (provider == Provider::Gemini) {
        headers += "x-goog-api-key: " + apiKey + "\r\n";
    } else if (provider == Provider::Anthropic) {
        headers += "x-api-key: " + apiKey + "\r\n";
        headers += "anthropic-version: 2023-06-01\r\n";
    } else if (!apiKey.empty()) {
        headers += "Authorization: Bearer " + apiKey + "\r\n";
    }
    return headers;
}

json objectSchema(json properties, json required = json::array()) {
    json schema = {{"type", "object"}, {"properties", std::move(properties)}};
    if (!required.empty()) {
        schema["required"] = std::move(required);
    }
    return schema;
}

void addFunctionTool(json& tools, const std::string& name, const std::string& description,
                     json parameters) {
    tools.push_back({
        {"type", "function"},
        {"function", {
            {"name", name},
            {"description", description},
            {"parameters", std::move(parameters)}
        }}
    });
}

json toolsSchema() {
    json tools = json::array();
    addFunctionTool(tools, "list_files", "List files below a workspace-relative directory.",
                    objectSchema({{"path", {{"type", "string"}}}}));
    addFunctionTool(tools, "read_file", "Read a UTF-8 file inside the workspace.",
                    objectSchema({{"path", {{"type", "string"}}}}, {"path"}));
    addFunctionTool(tools, "search_workspace", "Search workspace source files for a literal phrase.",
                    objectSchema({{"query", {{"type", "string"}}},
                                  {"path", {{"type", "string"}}}}, {"query"}));
    addFunctionTool(tools, "write_file", "Write a UTF-8 file inside the workspace.",
                    objectSchema({{"path", {{"type", "string"}}},
                                  {"content", {{"type", "string"}}}}, {"path", "content"}));
    addFunctionTool(tools, "run_command",
                    "Run a shell command in the workspace. Requires approval unless YOLO mode is enabled.",
                    objectSchema({{"command", {{"type", "string"}}}}, {"command"}));
    addFunctionTool(tools, "web_search",
                    "Search the public web. Requires approval unless YOLO mode is enabled.",
                    objectSchema({{"query", {{"type", "string"}}}}, {"query"}));
    return tools;
}

json geminiSchema(json value) {
    if (value.is_object()) {
        for (auto it = value.begin(); it != value.end(); ++it) {
            if (it.key() == "type" && it->is_string()) {
                std::string type = it->get<std::string>();
                std::transform(type.begin(), type.end(), type.begin(),
                               [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });
                *it = type;
            } else {
                *it = geminiSchema(*it);
            }
        }
    } else if (value.is_array()) {
        for (auto& item : value) {
            item = geminiSchema(item);
        }
    }
    return value;
}

json geminiFunctionDeclarations(const json& openAiTools) {
    json declarations = json::array();
    for (const auto& tool : openAiTools) {
        const auto function = tool.value("function", json::object());
        declarations.push_back({
            {"name", function.value("name", std::string())},
            {"description", function.value("description", std::string())},
            {"parameters", geminiSchema(function.value("parameters", json::object()))}
        });
    }
    return declarations;
}

json anthropicTools(const json& openAiTools) {
    json tools = json::array();
    for (const auto& tool : openAiTools) {
        const auto function = tool.value("function", json::object());
        tools.push_back({
            {"name", function.value("name", std::string())},
            {"description", function.value("description", std::string())},
            {"input_schema", function.value("parameters", json::object())}
        });
    }
    return tools;
}

json openAiMessages(const std::vector<Message>& history) {
    json messages = json::array();
    for (const auto& message : history) {
        json item = {{"role", message.role}, {"content", message.content}};
        if (message.role == "assistant" && message.toolCalls.is_array() &&
            !message.toolCalls.empty()) {
            item["tool_calls"] = message.toolCalls;
        }
        if (message.role == "tool") {
            item["tool_call_id"] = message.toolCallId;
            item["name"] = message.toolName;
        }
        messages.push_back(std::move(item));
    }
    return messages;
}

bool parseModels(Provider provider, const json& value, std::vector<Model>& models,
                 std::string& error) {
    models.clear();
    const json* entries = nullptr;
    if (provider == Provider::Gemini) {
        entries = value.contains("models") ? &value["models"] : nullptr;
    } else if (provider == Provider::Ollama) {
        entries = value.contains("models") ? &value["models"] : nullptr;
    } else {
        entries = value.contains("data") ? &value["data"] : nullptr;
    }
    if (!entries || !entries->is_array()) {
        error = "The endpoint returned an unexpected model-list response.";
        return false;
    }
    for (const auto& entry : *entries) {
        std::string id;
        if (provider == Provider::Gemini) {
            id = entry.value("name", std::string());
            constexpr std::string_view prefix = "models/";
            if (id.rfind(prefix, 0) == 0) {
                id.erase(0, prefix.size());
            }
            const auto methods = entry.value("supportedGenerationMethods", json::array());
            if (methods.is_array() &&
                std::find(methods.begin(), methods.end(), "generateContent") == methods.end()) {
                continue;
            }
        } else if (provider == Provider::Ollama) {
            id = entry.value("name", std::string());
        } else {
            id = entry.value("id", std::string());
        }
        if (!id.empty()) {
            models.push_back({id, id, true});
        }
    }
    std::sort(models.begin(), models.end(),
              [](const Model& lhs, const Model& rhs) { return lhs.id < rhs.id; });
    return true;
}

std::string streamEventName(const std::string& line) {
    constexpr std::string_view prefix = "event:";
    if (line.rfind(prefix, 0) == 0) {
        return line.substr(prefix.size());
    }
    return {};
}

void consumeOpenAiEvent(const json& value, Completion& completion,
                        const ProviderClient::StreamCallback& callback,
                        std::map<int, ToolCall>& calls) {
    const auto choices = value.value("choices", json::array());
    if (!choices.is_array() || choices.empty()) {
        return;
    }
    const auto delta = choices[0].value("delta", json::object());
    std::string text = delta.value("content", std::string());
    std::string reasoning = delta.value("reasoning_content", std::string());
    if (reasoning.empty()) {
        reasoning = delta.value("reasoning", std::string());
    }
    completion.text += text;
    completion.reasoning += reasoning;
    if (callback && (!text.empty() || !reasoning.empty())) {
        callback(text, reasoning);
    }
    const auto toolDeltas = delta.value("tool_calls", json::array());
    for (const auto& toolDelta : toolDeltas) {
        const int index = toolDelta.value("index", 0);
        auto& call = calls[index];
        if (call.id.empty()) {
            call.id = toolDelta.value("id", std::string());
        }
        const auto function = toolDelta.value("function", json::object());
        call.name += function.value("name", std::string());
        const std::string arguments = function.value("arguments", std::string());
        if (!arguments.empty()) {
            const std::string accumulated = call.arguments.is_string()
                                                ? call.arguments.get<std::string>()
                                                : std::string();
            call.arguments = accumulated + arguments;
        }
    }
}

void consumeGeminiEvent(const json& value, Completion& completion,
                        const ProviderClient::StreamCallback& callback) {
    const auto candidates = value.value("candidates", json::array());
    if (!candidates.is_array() || candidates.empty()) {
        return;
    }
    const auto content = candidates[0].value("content", json::object());
    const auto parts = content.value("parts", json::array());
    if (!parts.is_array()) {
        return;
    }
    for (const auto& part : parts) {
        const std::string text = part.value("text", std::string());
        if (part.value("thought", false)) {
            completion.reasoning += text;
            if (callback && !text.empty()) {
                callback({}, text);
            }
        } else if (!text.empty()) {
            completion.text += text;
            if (callback) {
                callback(text, {});
            }
        }
        if (part.contains("functionCall")) {
            const auto call = part["functionCall"];
            completion.toolCalls.push_back({
                call.value("id", std::string()),
                call.value("name", std::string()),
                call.value("args", json::object())
            });
        }
    }
}

void consumeAnthropicEvent(const std::string& event, const json& value,
                           Completion& completion,
                           const ProviderClient::StreamCallback& callback,
                           std::map<int, ToolCall>& calls) {
    if (event == "content_block_start") {
        const int index = value.value("index", 0);
        const auto block = value.value("content_block", json::object());
        if (block.value("type", std::string()) == "tool_use") {
            calls[index] = ToolCall{block.value("id", std::string()),
                                    block.value("name", std::string()), std::string()};
        }
    } else if (event == "content_block_delta") {
        const int index = value.value("index", 0);
        const auto delta = value.value("delta", json::object());
        const std::string type = delta.value("type", std::string());
        if (type == "text_delta" || type == "thinking_delta") {
            const std::string text = delta.value(type == "text_delta" ? "text" : "thinking",
                                                 std::string());
            if (type == "text_delta") {
                completion.text += text;
                if (callback && !text.empty()) callback(text, {});
            } else {
                completion.reasoning += text;
                if (callback && !text.empty()) callback({}, text);
            }
        } else if (type == "input_json_delta") {
            const std::string partial = delta.value("partial_json", std::string());
            const std::string accumulated = calls[index].arguments.is_string()
                                                ? calls[index].arguments.get<std::string>()
                                                : std::string();
            calls[index].arguments = accumulated + partial;
        }
    }
}

} // namespace

bool ProviderClient::listModels(Provider provider, const std::string& endpoint,
                                const std::string& apiKey, std::vector<Model>& models,
                                std::string& error) {
    std::string url;
    switch (provider) {
    case Provider::Gemini:
        url = appendRoute(endpoint, "/models?pageSize=1000");
        break;
    case Provider::Anthropic:
        url = appendRoute(endpoint, "/v1/models?limit=1000");
        break;
    case Provider::Ollama:
        {
            std::string base = trimEndpoint(endpoint);
            if (base.size() >= 3 && base.compare(base.size() - 3, 3, "/v1") == 0) {
                base.erase(base.size() - 3);
            }
            url = appendRoute(base, "/api/tags");
        }
        break;
    case Provider::OpenAI:
    case Provider::DeepSeek:
    case Provider::OpenRouter:
    case Provider::OpenAICompatible:
        url = appendRoute(endpoint, "/models");
        break;
    case Provider::Antigravity:
        error = "Antigravity models are provided by the ACP adapter.";
        return false;
    }
    const auto response = request(url, "GET", authorizationHeaders(provider, apiKey, false), {});
    if (!response.error.empty()) {
        error = response.error;
        return false;
    }
    if (response.status < 200 || response.status >= 300) {
        error = "The provider returned HTTP " + std::to_string(response.status) + ".";
        return false;
    }
    try {
        return parseModels(provider, json::parse(response.body), models, error);
    } catch (const std::exception& exception) {
        error = std::string("Could not parse the provider model list: ") + exception.what();
        return false;
    }
}

bool ProviderClient::complete(Provider provider, const std::string& endpoint,
                              const std::string& apiKey, const std::string& model,
                              const std::vector<Message>& history, Completion& completion,
                              std::string& error, StreamCallback onStream) {
    completion = Completion{};
    error.clear();
    json payload;
    std::string url;
    bool anthropic = false;
    bool gemini = false;

    if (provider == Provider::Gemini) {
        gemini = true;
        url = appendRoute(endpoint, "/models/" + model + ":streamGenerateContent?alt=sse");
        json contents = json::array();
        json systemText;
        for (const auto& message : history) {
            if (message.role == "system") {
                systemText = message.content;
                continue;
            }
            json parts = json::array();
            if (!message.content.empty()) {
                parts.push_back({{"text", message.content}});
            }
            if (message.role == "assistant" && message.toolCalls.is_array()) {
                for (const auto& tool : message.toolCalls) {
                    if (tool.contains("function")) {
                        const auto fn = tool["function"];
                        json args = fn.value("arguments", json::object());
                        if (args.is_string()) {
                            try { args = json::parse(args.get<std::string>()); } catch (...) { args = json::object(); }
                        }
                        parts.push_back({{"functionCall", {{"name", fn.value("name", "")},
                                                           {"args", args}}}});
                    }
                }
            }
            if (message.role == "tool") {
                parts.push_back({{"functionResponse", {
                    {"name", message.toolName},
                    {"response", {{"result", message.content}}}
                }}});
            }
            if (!parts.empty()) {
                contents.push_back({
                    {"role", message.role == "assistant" ? "model" : "user"},
                    {"parts", std::move(parts)}
                });
            }
        }
        payload = {
            {"contents", std::move(contents)},
            {"tools", json::array({{
                {"functionDeclarations", geminiFunctionDeclarations(toolsSchema())}
            }})}
        };
        if (!systemText.is_null()) {
            payload["systemInstruction"] = {{"parts", json::array({{{"text", systemText}}})}};
        }
    } else if (provider == Provider::Anthropic) {
        anthropic = true;
        url = appendRoute(endpoint, "/v1/messages");
        json messages = json::array();
        std::string system;
        for (const auto& message : history) {
            if (message.role == "system") {
                system += message.content + "\n";
                continue;
            }
            json content = json::array();
            if (!message.content.empty()) {
                content.push_back({{"type", "text"}, {"text", message.content}});
            }
            if (message.role == "assistant" && message.toolCalls.is_array()) {
                for (const auto& tool : message.toolCalls) {
                    const auto fn = tool.value("function", json::object());
                    json input = fn.value("arguments", json::object());
                    if (input.is_string()) {
                        try { input = json::parse(input.get<std::string>()); } catch (...) { input = json::object(); }
                    }
                    content.push_back({{"type", "tool_use"}, {"id", tool.value("id", "")},
                                       {"name", fn.value("name", "")}, {"input", input}});
                }
            }
            if (message.role == "tool") {
                content.push_back({{"type", "tool_result"}, {"tool_use_id", message.toolCallId},
                                   {"content", message.content}});
            }
            if (!content.empty()) {
                messages.push_back({{"role", message.role == "assistant" ? "assistant" : "user"},
                                    {"content", std::move(content)}});
            }
        }
        payload = {{"model", model}, {"max_tokens", 4096}, {"stream", true},
                   {"messages", std::move(messages)},
                   {"tools", anthropicTools(toolsSchema())}};
        if (!system.empty()) {
            payload["system"] = system;
        }
    } else {
        url = appendRoute(endpoint, "/chat/completions");
        payload = {{"model", model}, {"messages", openAiMessages(history)},
                   {"stream", true}, {"tools", toolsSchema()},
                   {"tool_choice", "auto"}, {"max_tokens", 4096}};
    }

    const std::string headers = authorizationHeaders(provider, apiKey, true);
    std::string pending;
    std::string currentEvent;
    std::map<int, ToolCall> openAiCalls;
    std::map<int, ToolCall> anthropicCalls;
    auto handleLine = [&](std::string line) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty()) {
            return;
        }
        if (anthropic && line.rfind("event:", 0) == 0) {
            currentEvent = streamEventName(line);
            return;
        }
        std::string data;
        if (line.rfind("data:", 0) == 0) {
            data = line.substr(5);
            while (!data.empty() && data.front() == ' ') data.erase(data.begin());
        } else if (provider == Provider::Ollama) {
            data = line;
        } else {
            return;
        }
        if (data.empty() || data == "[DONE]") {
            return;
        }
        try {
            const json event = json::parse(data);
            if (gemini) {
                consumeGeminiEvent(event, completion, onStream);
            } else if (anthropic) {
                consumeAnthropicEvent(currentEvent, event, completion, onStream, anthropicCalls);
            } else {
                consumeOpenAiEvent(event, completion, onStream, openAiCalls);
            }
        } catch (const std::exception&) {
            // Some providers emit a final non-JSON keepalive; it is not user content.
        }
    };
    auto onChunk = [&](std::string_view chunk) {
        pending.append(chunk.data(), chunk.size());
        size_t newline = 0;
        while ((newline = pending.find('\n')) != std::string::npos) {
            std::string line = pending.substr(0, newline);
            pending.erase(0, newline + 1);
            handleLine(std::move(line));
        }
    };
    const auto response = request(url, "POST", headers, payload.dump(), onChunk);
    if (!pending.empty()) {
        handleLine(std::move(pending));
    }
    if (!response.error.empty()) {
        error = response.error;
        return false;
    }
    if (response.status < 200 || response.status >= 300) {
        error = "The provider returned HTTP " + std::to_string(response.status) + ".";
        try {
            const auto body = json::parse(response.body);
            if (body.contains("error")) {
                const auto detail = body["error"];
                error += " " + (detail.is_string() ? detail.get<std::string>()
                                                     : detail.value("message", std::string()));
            }
        } catch (const std::exception&) {
        }
        return false;
    }
    for (auto& [index, call] : openAiCalls) {
        (void)index;
        if (!call.arguments.is_object()) {
            try {
                call.arguments = json::parse(call.arguments.get<std::string>());
            } catch (const std::exception&) {
                error = "The model returned invalid arguments for a tool call.";
                return false;
            }
        }
        completion.toolCalls.push_back(std::move(call));
    }
    for (auto& [index, call] : anthropicCalls) {
        (void)index;
        if (call.arguments.is_string()) {
            try {
                call.arguments = json::parse(call.arguments.get<std::string>());
            } catch (const std::exception&) {
                error = "The model returned invalid arguments for a tool call.";
                return false;
            }
        }
        completion.toolCalls.push_back(std::move(call));
    }

    if (completion.text.empty() && completion.reasoning.empty() &&
        completion.toolCalls.empty() && !response.body.empty()) {
        try {
            const json final = json::parse(response.body);
            if (anthropic) {
                for (const auto& block : final.value("content", json::array())) {
                    if (block.value("type", std::string()) == "text") {
                        completion.text += block.value("text", std::string());
                    }
                }
            } else if (gemini) {
                consumeGeminiEvent(final, completion, onStream);
            } else {
                const auto choices = final.value("choices", json::array());
                if (!choices.empty()) {
                    const auto message = choices[0].value("message", json::object());
                    completion.text = message.value("content", std::string());
                    completion.reasoning = message.value("reasoning_content", std::string());
                    const auto toolCalls = message.value("tool_calls", json::array());
                    for (const auto& tool : toolCalls) {
                        const auto fn = tool.value("function", json::object());
                        completion.toolCalls.push_back({tool.value("id", ""),
                            fn.value("name", ""), fn.value("arguments", json::object())});
                    }
                }
            }
        } catch (const std::exception&) {
        }
    }
    return true;
}

} // namespace hela::ai
