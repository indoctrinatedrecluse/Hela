#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace hela::editor {

/// Options controlling buffer / project search and replacement.
struct SearchOptions {
    bool caseSensitive = false;
    bool wholeWord = false;
    bool useRegex = false;
    bool wrap = true;
};

/// A byte range in the searched text.
struct SearchMatch {
    size_t start = 0;
    size_t length = 0;
};

/// Finds every match of `query` in `text`. Invalid regular expressions return no matches.
std::vector<SearchMatch> findMatches(const std::string& text, const std::string& query,
                                     const SearchOptions& options);

/// Replaces every match in `text` in place. Returns the replacement count and, when
/// `replaced` is non-null, stores it there. Regex replacements support `$1`..`$9` and `$&`.
size_t replaceAll(std::string& text, const std::string& query, const std::string& replacement,
                  const SearchOptions& options, size_t* replaced = nullptr);

/// Expands `$1`..`$9` and `$&` in a regex replacement template for one match.
std::string expandReplacement(const std::string& replacement, const std::string& matched,
                              const std::vector<std::string>& groups);

/// Computes the replacement string for each match of `query` in `text` (in match order).
/// Literal searches return the replacement verbatim; regex searches expand capture groups.
std::vector<std::string> replacementStrings(const std::string& text, const std::string& query,
                                            const std::string& replacement,
                                            const SearchOptions& options);

/// Validates a regular expression pattern. Returns false and fills `error` when invalid.
bool validateRegex(const std::string& pattern, std::string* error = nullptr);

/// Splits text into line start offsets (index 0 is always line 1).
std::vector<size_t> lineStarts(const std::string& text);

/// Converts a 1-based line and column to a byte offset clamped to the text.
size_t offsetForLineColumn(const std::string& text, int line, int column);

/// Converts a byte offset to 1-based line and column.
void lineColumnForOffset(const std::string& text, size_t offset, int* line, int* column);

} // namespace hela::editor