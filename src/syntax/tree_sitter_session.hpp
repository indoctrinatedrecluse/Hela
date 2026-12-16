#pragma once

#include <tree_sitter/api.h>

#include <string_view>

namespace hela::syntax {

/// RAII wrapper around a Tree-sitter parser and its latest syntax tree.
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

    const TSTree* tree() const { return m_tree; }
    bool hasLanguage() const { return m_parser != nullptr && ts_parser_language(m_parser) != nullptr; }

private:
    TSParser* m_parser = nullptr;
    TSTree* m_tree = nullptr;
};

} // namespace hela::syntax
