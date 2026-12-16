#include "ai/ai_settings.hpp"

#include "ai/chat_store.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wincrypt.h>
#endif

namespace hela::ai {

namespace {

using json = nlohmann::json;

constexpr Provider kProviders[] = {
    Provider::OpenAI, Provider::Gemini, Provider::DeepSeek, Provider::OpenRouter,
    Provider::Anthropic, Provider::Ollama, Provider::OpenAICompatible
};

std::string providerId(Provider provider) {
    switch (provider) {
    case Provider::OpenAI: return "openai";
    case Provider::Gemini: return "gemini";
    case Provider::DeepSeek: return "deepseek";
    case Provider::OpenRouter: return "openrouter";
    case Provider::Anthropic: return "anthropic";
    case Provider::Ollama: return "ollama";
    case Provider::OpenAICompatible: return "openai-compatible";
    case Provider::Antigravity: return "antigravity";
    }
    return "unknown";
}

bool parseProvider(const std::string& id, Provider& provider) {
    for (const Provider candidate : kProviders) {
        if (providerId(candidate) == id) {
            provider = candidate;
            return true;
        }
    }
    return false;
}

std::filesystem::path configPath(const std::string& root) {
    return std::filesystem::path(root) / "ai" / "settings.json";
}

std::filesystem::path secretsPath(const std::string& root) {
    return std::filesystem::path(root) / "ai" / "secrets.dpapi";
}

std::string encodeBase64(const std::vector<unsigned char>& bytes) {
    static constexpr char alphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((bytes.size() + 2) / 3) * 4);
    for (size_t i = 0; i < bytes.size(); i += 3) {
        const uint32_t a = bytes[i];
        const uint32_t b = i + 1 < bytes.size() ? bytes[i + 1] : 0;
        const uint32_t c = i + 2 < bytes.size() ? bytes[i + 2] : 0;
        const uint32_t value = (a << 16) | (b << 8) | c;
        out.push_back(alphabet[(value >> 18) & 63]);
        out.push_back(alphabet[(value >> 12) & 63]);
        out.push_back(i + 1 < bytes.size() ? alphabet[(value >> 6) & 63] : '=');
        out.push_back(i + 2 < bytes.size() ? alphabet[value & 63] : '=');
    }
    return out;
}

bool decodeBase64(const std::string& text, std::vector<unsigned char>& bytes) {
    if (text.size() % 4 != 0) {
        return false;
    }
    auto decode = [](char ch) -> int {
        static constexpr char chars[] =
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        const char* found = std::find(std::begin(chars), std::end(chars) - 1, ch);
        return found == std::end(chars) - 1 ? -1 : static_cast<int>(found - chars);
    };
    bytes.clear();
    for (size_t i = 0; i < text.size(); i += 4) {
        const int a = decode(text[i]);
        const int b = decode(text[i + 1]);
        const int c = text[i + 2] == '=' ? 0 : decode(text[i + 2]);
        const int d = text[i + 3] == '=' ? 0 : decode(text[i + 3]);
        if (a < 0 || b < 0 || c < 0 || d < 0 ||
            (text[i + 2] == '=' && text[i + 3] != '=')) {
            return false;
        }
        const uint32_t value = (uint32_t(a) << 18) | (uint32_t(b) << 12) |
                               (uint32_t(c) << 6) | uint32_t(d);
        bytes.push_back(static_cast<unsigned char>((value >> 16) & 0xff));
        if (text[i + 2] != '=') {
            bytes.push_back(static_cast<unsigned char>((value >> 8) & 0xff));
        }
        if (text[i + 3] != '=') {
            bytes.push_back(static_cast<unsigned char>(value & 0xff));
        }
    }
    return true;
}

bool protect(const std::string& plain, std::string& encoded, std::string& error) {
#ifdef _WIN32
    DATA_BLOB input{};
    input.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(plain.data()));
    input.cbData = static_cast<DWORD>(plain.size());
    DATA_BLOB output{};
    if (!CryptProtectData(&input, L"Hela AI provider credentials", nullptr, nullptr, nullptr,
                          CRYPTPROTECT_UI_FORBIDDEN, &output)) {
        error = "Windows could not encrypt provider keys (error " +
                std::to_string(GetLastError()) + ").";
        return false;
    }
    std::vector<unsigned char> bytes(output.pbData, output.pbData + output.cbData);
    LocalFree(output.pbData);
    encoded = encodeBase64(bytes);
    return true;
#else
    (void)plain;
    (void)encoded;
    error = "Secure provider-key storage is currently supported on Windows only.";
    return false;
#endif
}

bool unprotect(const std::string& encoded, std::string& plain, std::string& error) {
#ifdef _WIN32
    std::vector<unsigned char> encrypted;
    if (!decodeBase64(encoded, encrypted)) {
        error = "The encrypted provider-key store is corrupt.";
        return false;
    }
    DATA_BLOB input{};
    input.pbData = encrypted.data();
    input.cbData = static_cast<DWORD>(encrypted.size());
    DATA_BLOB output{};
    if (!CryptUnprotectData(&input, nullptr, nullptr, nullptr, nullptr,
                            CRYPTPROTECT_UI_FORBIDDEN, &output)) {
        error = "Windows could not decrypt provider keys (error " +
                std::to_string(GetLastError()) + ").";
        return false;
    }
    plain.assign(reinterpret_cast<const char*>(output.pbData), output.cbData);
    SecureZeroMemory(output.pbData, output.cbData);
    LocalFree(output.pbData);
    return true;
#else
    (void)encoded;
    (void)plain;
    error = "Secure provider-key storage is currently supported on Windows only.";
    return false;
#endif
}

bool writeAtomic(const std::filesystem::path& path, const std::string& content,
                 std::string& error) {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) {
        error = "Could not create AI settings directory: " + ec.message();
        return false;
    }
    const auto temp = path.string() + ".tmp";
    {
        std::ofstream output(temp, std::ios::binary | std::ios::trunc);
        if (!output) {
            error = "Could not write AI settings.";
            return false;
        }
        output.write(content.data(), static_cast<std::streamsize>(content.size()));
        if (!output) {
            error = "Could not finish writing AI settings.";
            return false;
        }
    }
    std::filesystem::rename(temp, path, ec);
    if (ec) {
#ifdef _WIN32
        if (MoveFileExW(std::filesystem::path(temp).c_str(), path.c_str(),
                        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            ec.clear();
        }
#endif
    }
    if (ec) {
        error = "Could not replace AI settings: " + ec.message();
        return false;
    }
    return true;
}

} // namespace

SettingsStore::SettingsStore(std::string appDataRoot)
    : m_root(std::move(appDataRoot)) {}

bool SettingsStore::load(Settings& settings, std::string& error) const {
    settings = Settings{};
    error.clear();

    const auto plainPath = configPath(m_root);
    try {
        if (std::filesystem::exists(plainPath)) {
            std::ifstream input(plainPath, std::ios::binary);
            json data;
            input >> data;
            settings.yoloMode = data.value("yolo_mode", false);
            settings.antigravityTurboMode = data.value("antigravity_turbo_mode", false);
            const auto providers = data.find("providers");
            if (providers != data.end() && providers->is_object()) {
                for (auto item = providers->begin(); item != providers->end(); ++item) {
                    Provider provider;
                    if (!parseProvider(item.key(), provider) || !item->is_object()) {
                        continue;
                    }
                    auto& target = settings.providers[provider];
                    target.endpoint = item->value("endpoint", std::string(defaultEndpoint(provider)));
                    target.model = item->value("model", std::string());
                    const auto models = item->find("queried_models");
                    if (models != item->end() && models->is_array()) {
                        for (const auto& model : *models) {
                            if (model.is_string()) {
                                const std::string id = model.get<std::string>();
                                target.queriedModels.push_back({id, id, true});
                            }
                        }
                    }
                }
            }
        }

        const auto keyPath = secretsPath(m_root);
        if (std::filesystem::exists(keyPath)) {
            std::ifstream input(keyPath, std::ios::binary);
            std::string encoded((std::istreambuf_iterator<char>(input)),
                                std::istreambuf_iterator<char>());
            std::string plaintext;
            if (!unprotect(encoded, plaintext, error)) {
                return false;
            }
            const json keys = json::parse(plaintext);
            for (auto item = keys.begin(); item != keys.end(); ++item) {
                Provider provider;
                if (parseProvider(item.key(), provider) && item->is_string()) {
                    settings.providers[provider].apiKey = item->get<std::string>();
                }
            }
        }
    } catch (const std::exception& exception) {
        error = std::string("Could not load AI settings: ") + exception.what();
        return false;
    }

    for (const Provider provider : kProviders) {
        auto& config = settings.providers[provider];
        if (config.endpoint.empty()) {
            config.endpoint = defaultEndpoint(provider);
        }
        if (config.model.empty()) {
            const auto models = defaultModels(provider);
            if (!models.empty()) {
                config.model = models.front().id;
            }
        }
    }
    return true;
}

bool SettingsStore::save(const Settings& settings, std::string& error) const {
    error.clear();
    json plain;
    plain["yolo_mode"] = settings.yoloMode;
    plain["antigravity_turbo_mode"] = settings.antigravityTurboMode;
    plain["providers"] = json::object();
    json secrets = json::object();
    for (const Provider provider : kProviders) {
        const auto found = settings.providers.find(provider);
        const ProviderSettings empty;
        const auto& config = found == settings.providers.end() ? empty : found->second;
        json models = json::array();
        for (const auto& model : config.queriedModels) {
            if (model.queried && !model.id.empty()) {
                models.push_back(model.id);
            }
        }
        plain["providers"][providerId(provider)] = {
            {"endpoint", config.endpoint.empty() ? defaultEndpoint(provider) : config.endpoint},
            {"model", config.model},
            {"queried_models", std::move(models)}
        };
        if (!config.apiKey.empty()) {
            secrets[providerId(provider)] = config.apiKey;
        }
    }
    if (!writeAtomic(configPath(m_root), plain.dump(2), error)) {
        return false;
    }
    std::string encrypted;
    if (!protect(secrets.dump(), encrypted, error)) {
        return false;
    }
    return writeAtomic(secretsPath(m_root), encrypted, error);
}

} // namespace hela::ai
