#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace hela::editor {

/// Context variables available while expanding a snippet.
struct SnippetContext {
    std::string filename;  // active file name (may be a path)
    std::string directory; // active workspace directory
    std::string clipboard;
};

struct SnippetPlacement {
    size_t cursorStart = 0; // byte offset in the expanded text
    size_t cursorEnd = 0;   // selection end (same as cursorStart for a caret)
    bool hasSelection = false;
};

struct ExpandedSnippet {
    std::string text;
    SnippetPlacement placement;
};

/// Expands TextMate/LSP-style snippet syntax:
/// `${1:default}`, `$1`, `${1|a,b|}`, `$0`, `${TM_FILENAME}`, `${TM_FILENAME_BASE}`,
/// `${TM_DIRECTORY}`, `${CURRENT_YEAR}`, `${CURRENT_MONTH}`, `${CURRENT_DATE}` and
/// `${CLIPBOARD}`. `$$` before a placeholder yields a literal `$`.
ExpandedSnippet expandSnippet(std::string_view body, const SnippetContext& context);

} // namespace hela::editor
