#include "syntax/tree_sitter_session.hpp"

namespace hela::syntax {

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

} // namespace hela::syntax
