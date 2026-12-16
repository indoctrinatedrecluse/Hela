#pragma once

#include <string>
#include <vector>

namespace hela::ext {

/// A text snippet contributed by a language or framework extension.
/// `body` uses LSP/TextMate placeholder syntax: `${1:name}`, `$1`, `${1|a,b|}`, `$0`,
/// and variables such as `${TM_FILENAME}`, `${TM_FILENAME_BASE}`, `${CURRENT_YEAR}`.
struct SnippetDefinition {
    std::string languageId;
    std::string prefix;
    std::string title;
    std::string description;
    std::string body;
};

/// One framework detection marker. `path` is relative to the workspace root and
/// may contain `*` wildcards. When `contains` is non-empty the referenced file
/// must contain at least one of the tokens (case-insensitive).
struct DetectionRule {
    std::string path;
    std::vector<std::string> contains;
};

} // namespace hela::ext
