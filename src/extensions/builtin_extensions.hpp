#pragma once

#include "extensions/extension_manager.hpp"

#include <string>
#include <utility>
#include <vector>

namespace hela::ext::builtin {

/// Built-in language support packs (syntax profiles, LSP servers, compilers, snippets).
std::vector<ExtensionManifest> builtinLanguageManifests();
/// Built-in framework / technology packs (project detection, snippets, toolchains).
std::vector<ExtensionManifest> builtinFrameworkManifests();

inline LanguageRule language(const std::string& id, const std::string& display,
                             std::vector<std::string> extensions,
                             std::vector<std::string> filenames,
                             const std::string& grammar,
                             std::vector<std::string> compilers,
                             std::vector<std::string> tools,
                             std::vector<std::string> lspServers = {}) {
    LanguageRule rule;
    rule.languageId = id;
    rule.displayName = display;
    rule.aliases = {display};
    rule.extensions = std::move(extensions);
    rule.filenames = std::move(filenames);
    rule.grammar = grammar;
    rule.lspLanguageId = id;
    rule.compilers = std::move(compilers);
    rule.tools = std::move(tools);
    rule.lspServers = std::move(lspServers);
    return rule;
}

inline SnippetDefinition snippet(const std::string& languageId, const std::string& prefix,
                                 const std::string& title, const std::string& body,
                                 const std::string& description = {}) {
    SnippetDefinition def;
    def.languageId = languageId;
    def.prefix = prefix;
    def.title = title;
    def.body = body;
    def.description = description;
    return def;
}

inline DetectionRule detect(const std::string& path, std::vector<std::string> contains = {}) {
    DetectionRule rule;
    rule.path = path;
    rule.contains = std::move(contains);
    return rule;
}

inline ExtensionManifest manifest(const std::string& id, const std::string& name,
                                  const std::string& category, const std::string& description,
                                  int priority, std::vector<LanguageRule> languages = {},
                                  std::vector<SnippetDefinition> snippets = {},
                                  std::vector<DetectionRule> detections = {}) {
    ExtensionManifest result;
    result.id = id;
    result.name = name;
    result.version = "1.0.0";
    result.description = description;
    result.author = "Hela";
    result.category = category;
    result.builtin = true;
    result.enabled = true;
    result.priority = priority;
    result.languages = std::move(languages);
    result.snippets = std::move(snippets);
    result.detections = std::move(detections);
    return result;
}

} // namespace hela::ext::builtin
