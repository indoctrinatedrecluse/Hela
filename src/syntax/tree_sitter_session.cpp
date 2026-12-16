#include "syntax/tree_sitter_session.hpp"

#include <cstring>

namespace hela::syntax {

namespace {

bool isFoldableNodeType(const char* type) {
    return std::strcmp(type, "function_definition") == 0 ||
           std::strcmp(type, "class_specifier") == 0 ||
           std::strcmp(type, "struct_specifier") == 0 ||
           std::strcmp(type, "namespace_definition") == 0 ||
           std::strcmp(type, "compound_statement") == 0;
}

bool isBreadcrumbContainer(const char* type) {
    return std::strcmp(type, "namespace_definition") == 0 ||
           std::strcmp(type, "class_specifier") == 0 ||
           std::strcmp(type, "struct_specifier") == 0 ||
           std::strcmp(type, "function_definition") == 0;
}

std::string extractNodeName(TSNode node, std::string_view source) {
    const uint32_t childCount = ts_node_named_child_count(node);
    for (uint32_t i = 0; i < childCount; ++i) {
        TSNode child = ts_node_named_child(node, i);
        const char* ctype = ts_node_type(child);
        if (std::strcmp(ctype, "identifier") == 0 ||
            std::strcmp(ctype, "type_identifier") == 0 ||
            std::strcmp(ctype, "namespace_identifier") == 0 ||
            std::strcmp(ctype, "field_identifier") == 0) {
            const uint32_t s = ts_node_start_byte(child);
            const uint32_t e = ts_node_end_byte(child);
            if (e > s && e <= source.size()) {
                return std::string(source.substr(s, e - s));
            }
        }
        if (std::strcmp(ctype, "function_declarator") == 0 ||
            std::strcmp(ctype, "qualified_identifier") == 0) {
            std::string nested = extractNodeName(child, source);
            if (!nested.empty()) {
                return nested;
            }
        }
    }
    return {};
}

} // namespace

TreeSitterSession::TreeSitterSession()
    : m_parser(ts_parser_new()) {}

TreeSitterSession::~TreeSitterSession() {
    if (m_tree) {
        ts_tree_delete(m_tree);
        m_tree = nullptr;
    }
    if (m_parser) {
        ts_parser_delete(m_parser);
        m_parser = nullptr;
    }
}

bool TreeSitterSession::setLanguage(const TSLanguage* language) {
    if (!m_parser || !language) {
        return false;
    }
    return ts_parser_set_language(m_parser, language);
}

bool TreeSitterSession::parse(std::string_view source) {
    if (!m_parser || !ts_parser_language(m_parser)) {
        return false;
    }
    TSTree* nextTree = ts_parser_parse_string(
        m_parser,
        m_tree,
        source.data(),
        static_cast<uint32_t>(source.size()));
    if (!nextTree) {
        return false;
    }
    if (m_tree) {
        ts_tree_delete(m_tree);
    }
    m_tree = nextTree;
    return true;
}

std::vector<FoldRange> TreeSitterSession::extractFoldRanges() const {
    std::vector<FoldRange> folds;
    if (!m_tree) {
        return folds;
    }

    TSTreeCursor cursor = ts_tree_cursor_new(ts_tree_root_node(m_tree));
    bool reachedEnd = false;
    while (!reachedEnd) {
        TSNode node = ts_tree_cursor_current_node(&cursor);
        const char* type = ts_node_type(node);
        if (isFoldableNodeType(type)) {
            const uint32_t startLine = ts_node_start_point(node).row;
            const uint32_t endLine = ts_node_end_point(node).row;
            if (endLine > startLine) {
                folds.push_back({startLine, endLine});
            }
        }

        if (ts_tree_cursor_goto_first_child(&cursor)) {
            continue;
        }
        if (ts_tree_cursor_goto_next_sibling(&cursor)) {
            continue;
        }
        bool retracing = true;
        while (retracing) {
            if (!ts_tree_cursor_goto_parent(&cursor)) {
                retracing = false;
                reachedEnd = true;
            } else if (ts_tree_cursor_goto_next_sibling(&cursor)) {
                retracing = false;
            }
        }
    }
    ts_tree_cursor_delete(&cursor);
    return folds;
}

std::vector<std::string> TreeSitterSession::breadcrumbsAt(
    uint32_t row, uint32_t col, std::string_view source) const {
    std::vector<std::string> crumbs;
    if (!m_tree) {
        return crumbs;
    }

    TSPoint pt{row, col};
    TSNode node = ts_node_descendant_for_point_range(ts_tree_root_node(m_tree), pt, pt);
    std::vector<std::string> reversed;

    while (!ts_node_is_null(node)) {
        const char* type = ts_node_type(node);
        if (isBreadcrumbContainer(type)) {
            std::string name = extractNodeName(node, source);
            if (!name.empty()) {
                reversed.push_back(std::move(name));
            }
        }
        node = ts_node_parent(node);
    }

    crumbs.assign(reversed.rbegin(), reversed.rend());
    return crumbs;
}

std::vector<SyntaxToken> TreeSitterSession::tokensInRange(uint32_t startByte, uint32_t endByte) const {
    std::vector<SyntaxToken> tokens;
    if (!m_tree || endByte <= startByte) {
        return tokens;
    }

    TSTreeCursor cursor = ts_tree_cursor_new(ts_tree_root_node(m_tree));
    bool reachedEnd = false;
    while (!reachedEnd) {
        TSNode node = ts_tree_cursor_current_node(&cursor);
        const uint32_t ns = ts_node_start_byte(node);
        const uint32_t ne = ts_node_end_byte(node);

        if (ne > startByte && ns < endByte) {
            if (ts_node_named_child_count(node) == 0 && ts_node_is_named(node)) {
                tokens.push_back({ns, ne, ts_node_type(node)});
            }
            if (ts_tree_cursor_goto_first_child(&cursor)) {
                continue;
            }
        }

        if (ts_tree_cursor_goto_next_sibling(&cursor)) {
            continue;
        }
        bool retracing = true;
        while (retracing) {
            if (!ts_tree_cursor_goto_parent(&cursor)) {
                retracing = false;
                reachedEnd = true;
            } else if (ts_tree_cursor_goto_next_sibling(&cursor)) {
                retracing = false;
            }
        }
    }
    ts_tree_cursor_delete(&cursor);
    return tokens;
}

} // namespace hela::syntax
