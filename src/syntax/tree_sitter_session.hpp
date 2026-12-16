#pragma once

#include <tree_sitter/api.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace hela::syntax {

struct FoldRange {
    uint32_t startLine = 0;
    uint32_t endLine = 0;
};

struct SyntaxToken {
    uint32_t startByte = 0;
    uint32_t endByte = 0;
    std::string kind;
};

/// RAII wrapper around a Tree-sitter parser and its latest syntax tree,
/// providing incremental parsing, fold ranges, breadcrumbs, and leaf tokens.
class TreeSitterSession {
public:
    TreeSitterSession();
    ~TreeSitterSession();

    TreeSitterSession(const TreeSitterSession&) = delete;
    TreeSitterSession& operator=(const TreeSitterSession&) = delete;

    /// Assign a compiled Tree-sitter grammar (e.g. tree_sitter_cpp()).
    bool setLanguage(const TSLanguage* language);

    /// Parse source text (incrementally when an existing tree is present).
    bool parse(std::string_view source);

    /// Extract foldable multi-line blocks (functions, classes, namespaces, compound blocks).
    std::vector<FoldRange> extractFoldRanges() const;

    /// Compute enclosing symbol breadcrumbs at (row, col) (0-based).
    std::vector<std::string> breadcrumbsAt(uint32_t row, uint32_t col, std::string_view source) const;

    /// Collect named syntax tokens overlapping [startByte, endByte).
    std::vector<SyntaxToken> tokensInRange(uint32_t startByte, uint32_t endByte) const;

    const TSTree* tree() const { return m_tree; }
    bool hasLanguage() const { return m_parser != nullptr && ts_parser_language(m_parser) != nullptr; }

private:
    TSParser* m_parser = nullptr;
    TSTree* m_tree = nullptr;
};

} // namespace hela::syntax
