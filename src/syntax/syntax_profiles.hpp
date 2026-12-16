#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace hela::syntax {

enum class SyntaxClass {
    Normal,
    Keyword,
    Type,
    Function,
    String,
    Number,
    Comment,
    Directive,
    Decorator,
    Tag,
    Attribute,
    Builtin,
    Punctuation,
    Bracket,
};

struct StringDelimiter {
    std::string open;
    std::string close;
    bool multiline = false;
    bool raw = false; // backslashes do not escape
};

struct SyntaxProfile {
    std::string id;
    std::string displayName;
    bool caseInsensitive = false;
    bool markup = false;
    bool css = false;
    bool json = false;
    bool flatKeys = false;
    bool markdown = false;
    bool nestedBlockComments = false;
    std::vector<std::string> lineComments;
    std::string blockCommentStart;
    std::string blockCommentEnd;
    std::string preprocessorPrefix;
    std::string decoratorPrefix;
    bool hashAttribute = false;
    std::vector<StringDelimiter> strings;
    std::vector<std::string> keywords;
    std::vector<std::string> types;
    std::vector<std::string> builtins;
};

struct SyntaxSpan {
    size_t start = 0;
    size_t end = 0;
    SyntaxClass cls = SyntaxClass::Normal;
};

/// Looks up a syntax profile by grammar id, including common aliases.
const SyntaxProfile* profileById(const std::string& id);
std::vector<std::string> profileIds();

/// Lexes source text into classified spans (comments, strings, keywords, etc.).
std::vector<SyntaxSpan> lexSource(const SyntaxProfile& profile, std::string_view source);

/// Best-effort line comment token for a file name/extension (used by Toggle Comment).
std::string lineCommentForFile(const std::string& filenameOrExtension);
std::string lineCommentForGrammar(const std::string& grammar);

} // namespace hela::syntax
