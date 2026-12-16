#pragma once

#include <string>
#include <vector>

namespace hela::ext::detail {

/// Catalog entry for a compiler, runtime, SDK, language server, linter or build tool.
struct ToolSpec {
    std::string id;
    std::string name;
    std::string language;
    std::vector<std::string> languages;
    std::vector<std::string> executables;
    std::vector<std::string> versionArgs;
    std::vector<std::string> fallbackGlobs;
    std::string kind = "compiler";
    std::vector<std::string> args;
};

const std::vector<ToolSpec>& toolCatalog();

} // namespace hela::ext::detail
