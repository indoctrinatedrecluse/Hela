#include "syntax/syntax_profiles.hpp"

#include <algorithm>
#include <cctype>
#include <string>

namespace hela::syntax {

namespace {

bool startsWith(std::string_view source, size_t pos, const std::string& token) {
    if (token.empty() || pos + token.size() > source.size()) {
        return false;
    }
    return source.compare(pos, token.size(), token) == 0;
}

bool startsWithCi(std::string_view source, size_t pos, const std::string& token, bool ci) {
    if (token.empty() || pos + token.size() > source.size()) {
        return false;
    }
    for (size_t i = 0; i < token.size(); ++i) {
        const unsigned char a = static_cast<unsigned char>(source[pos + i]);
        const unsigned char b = static_cast<unsigned char>(token[i]);
        if (ci ? std::tolower(a) != std::tolower(b) : a != b) {
            return false;
        }
    }
    return true;
}

void emitSpan(std::vector<SyntaxSpan>& spans, size_t start, size_t end, SyntaxClass cls) {
    if (end <= start || cls == SyntaxClass::Normal) {
        return;
    }
    if (!spans.empty() && spans.back().end == start && spans.back().cls == cls) {
        spans.back().end = end;
        return;
    }
    spans.push_back(SyntaxSpan{start, end, cls});
}

bool isDigit(char c) {
    return std::isdigit(static_cast<unsigned char>(c)) != 0;
}

bool isAlpha(char c) {
    return std::isalpha(static_cast<unsigned char>(c)) != 0;
}

bool isIdentStart(char c) {
    return isAlpha(c) || c == '_' || c == '$';
}

bool isIdentChar(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '$';
}

bool isHexDigit(char c) {
    return std::isxdigit(static_cast<unsigned char>(c)) != 0;
}

std::vector<SyntaxSpan> lexMarkdown(std::string_view source) {
    std::vector<SyntaxSpan> spans;
    size_t lineStart = 0;
    bool inFence = false;
    while (lineStart <= source.size()) {
        size_t lineEnd = source.find('\n', lineStart);
        if (lineEnd == std::string_view::npos) {
            lineEnd = source.size();
        }
        size_t first = lineStart;
        while (first < lineEnd && (source[first] == ' ' || source[first] == '\t')) {
            ++first;
        }
        if (first + 3 <= lineEnd &&
            (source.compare(first, 3, "```") == 0 || source.compare(first, 3, "~~~") == 0)) {
            emitSpan(spans, lineStart, lineEnd, SyntaxClass::Directive);
            inFence = !inFence;
        } else if (inFence) {
            emitSpan(spans, lineStart, lineEnd, SyntaxClass::String);
        } else if (first < lineEnd && source[first] == '#') {
            emitSpan(spans, first, lineEnd, SyntaxClass::Keyword);
        } else {
            if (first < lineEnd && (source[first] == '-' || source[first] == '*' || source[first] == '+') &&
                first + 1 < lineEnd && source[first + 1] == ' ') {
                emitSpan(spans, first, first + 1, SyntaxClass::Punctuation);
            }
            size_t p = lineStart;
            while (p < lineEnd) {
                if (source[p] == '`') {
                    const size_t close = source.find('`', p + 1);
                    const size_t end = (close == std::string_view::npos || close > lineEnd) ? lineEnd : close + 1;
                    emitSpan(spans, p, end, SyntaxClass::String);
                    p = end;
                    continue;
                }
                if (source[p] == '[') {
                    const size_t closeBracket = source.find(']', p + 1);
                    if (closeBracket != std::string_view::npos && closeBracket < lineEnd) {
                        emitSpan(spans, p, closeBracket + 1, SyntaxClass::Function);
                        if (closeBracket + 1 < lineEnd && source[closeBracket + 1] == '(') {
                            const size_t closeParen = source.find(')', closeBracket + 2);
                            const size_t end = (closeParen == std::string_view::npos || closeParen > lineEnd)
                                                   ? lineEnd
                                                   : closeParen + 1;
                            emitSpan(spans, closeBracket + 1, end, SyntaxClass::String);
                            p = end;
                        } else {
                            p = closeBracket + 1;
                        }
                        continue;
                    }
                }
                if (source[p] == '*' && p + 1 < lineEnd && source[p + 1] == '*') {
                    const size_t close = source.find("**", p + 2);
                    if (close != std::string_view::npos && close < lineEnd) {
                        emitSpan(spans, p, close + 2, SyntaxClass::Keyword);
                        p = close + 2;
                        continue;
                    }
                }
                ++p;
            }
        }
        if (lineEnd >= source.size()) {
            break;
        }
        lineStart = lineEnd + 1;
    }
    return spans;
}

} // namespace

std::vector<SyntaxSpan> lexSource(const SyntaxProfile& profile, std::string_view source) {
    if (profile.markdown) {
        return lexMarkdown(source);
    }
    std::vector<SyntaxSpan> spans;
    const size_t n = source.size();
    if (n == 0) {
        return spans;
    }
    const bool ci = profile.caseInsensitive;
    size_t pos = 0;
    bool lineStart = true;
    while (pos < n) {
        const char c = source[pos];
        if (c == '\r') {
            ++pos;
            continue;
        }
        if (c == '\n') {
            ++pos;
            lineStart = true;
            continue;
        }
        if (c == ' ' || c == '\t') {
            ++pos;
            continue;
        }

        // Block comments (including HTML <!-- -->).
        if (!profile.blockCommentStart.empty() && startsWith(source, pos, profile.blockCommentStart)) {
            const size_t start = pos;
            size_t p = pos + profile.blockCommentStart.size();
            int depth = 1;
            while (p < n && depth > 0) {
                if (profile.nestedBlockComments && startsWith(source, p, profile.blockCommentStart)) {
                    ++depth;
                    p += profile.blockCommentStart.size();
                } else if (startsWith(source, p, profile.blockCommentEnd)) {
                    --depth;
                    p += profile.blockCommentEnd.size();
                } else {
                    ++p;
                }
            }
            emitSpan(spans, start, p, SyntaxClass::Comment);
            lineStart = p > start && source[p - 1] == '\n';
            pos = p;
            continue;
        }

        // Line comments.
        bool lineCommentHit = false;
        for (const auto& token : profile.lineComments) {
            if (token.empty() || !startsWithCi(source, pos, token, ci)) {
                continue;
            }
            if (isAlpha(token[0])) {
                const size_t after = pos + token.size();
                if (after < n && isIdentChar(source[after])) {
                    continue;
                }
            }
            size_t end = source.find('\n', pos);
            if (end == std::string_view::npos) {
                end = n;
            }
            if (end > pos + token.size()) {
                emitSpan(spans, pos, end, SyntaxClass::Comment);
            }
            pos = end;
            lineStart = false;
            lineCommentHit = true;
            break;
        }
        if (lineCommentHit) {
            continue;
        }

        // Preprocessor directives (C/C#, C#, etc.).
        if (!profile.preprocessorPrefix.empty() && lineStart &&
            startsWithCi(source, pos, profile.preprocessorPrefix, ci)) {
            size_t end = source.find('\n', pos);
            if (end == std::string_view::npos) {
                end = n;
            }
            emitSpan(spans, pos, end, SyntaxClass::Directive);
            pos = end;
            lineStart = false;
            continue;
        }

        // Rust attributes: #[...] / #![...].
        if (profile.hashAttribute && c == '#' && pos + 1 < n &&
            (source[pos + 1] == '[' ||
             (source[pos + 1] == '!' && pos + 2 < n && source[pos + 2] == '['))) {
            const size_t start = pos;
            size_t p = pos + 1;
            if (source[p] == '!') {
                ++p;
            }
            int brackets = 0;
            while (p < n) {
                if (source[p] == '[') {
                    ++brackets;
                } else if (source[p] == ']') {
                    --brackets;
                    if (brackets <= 0) {
                        ++p;
                        break;
                    }
                } else if (source[p] == '\n' && brackets <= 0) {
                    break;
                }
                ++p;
            }
            emitSpan(spans, start, p, SyntaxClass::Decorator);
            lineStart = p > start && source[p - 1] == '\n';
            pos = p;
            continue;
        }

        // Decorators / annotations / CSS at-rules / Razor directives.
        if (!profile.decoratorPrefix.empty() && startsWith(source, pos, profile.decoratorPrefix)) {
            const size_t start = pos;
            size_t p = pos + profile.decoratorPrefix.size();
            if (p < n && isIdentStart(source[p])) {
                while (p < n && (isIdentChar(source[p]) || source[p] == '.')) {
                    ++p;
                }
                emitSpan(spans, start, p, SyntaxClass::Decorator);
                pos = p;
                lineStart = false;
                continue;
            }
        }

        // Markup / HTML-like tag scanning.
        if (profile.markup && c == '<' && pos + 1 < n) {
            const char next = source[pos + 1];
            if (isAlpha(next) || next == '/' || next == '!' || next == '?') {
                const size_t tagStart = pos;
                emitSpan(spans, pos, pos + 1, SyntaxClass::Bracket);
                size_t p = pos + 1;
                char marker = 0;
                if (p < n && (source[p] == '/' || source[p] == '!' || source[p] == '?')) {
                    marker = source[p];
                    emitSpan(spans, p, p + 1, SyntaxClass::Bracket);
                    ++p;
                }
                if (marker == '!' || marker == '?') {
                    size_t end = source.find('>', p);
                    end = (end == std::string_view::npos) ? n : end + 1;
                    emitSpan(spans, tagStart, end, SyntaxClass::Directive);
                    lineStart = end > tagStart && source[end - 1] == '\n';
                    pos = end;
                    continue;
                }
                const size_t nameStart = p;
                while (p < n && (std::isalnum(static_cast<unsigned char>(source[p])) != 0 ||
                                 source[p] == '-' || source[p] == '_' || source[p] == ':' ||
                                 source[p] == '.')) {
                    ++p;
                }
                emitSpan(spans, nameStart, p, SyntaxClass::Tag);
                while (p < n && source[p] != '>') {
                    if (source[p] == '\n' || source[p] == ' ' || source[p] == '\t') {
                        ++p;
                        continue;
                    }
                    if (source[p] == '"' || source[p] == '\'') {
                        const char q = source[p];
                        const size_t valueStart = p;
                        ++p;
                        while (p < n && source[p] != q && source[p] != '\n') {
                            if (source[p] == '\\' && p + 1 < n) {
                                ++p;
                            }
                            ++p;
                        }
                        if (p < n && source[p] == q) {
                            ++p;
                        }
                        emitSpan(spans, valueStart, p, SyntaxClass::String);
                        continue;
                    }
                    if (isIdentStart(source[p])) {
                        const size_t attrStart = p;
                        while (p < n && (isIdentChar(source[p]) || source[p] == '-' || source[p] == ':' ||
                                         source[p] == '.' || source[p] == '@')) {
                            ++p;
                        }
                        emitSpan(spans, attrStart, p, SyntaxClass::Attribute);
                        continue;
                    }
                    emitSpan(spans, p, p + 1, SyntaxClass::Punctuation);
                    ++p;
                }
                if (p < n && source[p] == '>') {
                    emitSpan(spans, p, p + 1, SyntaxClass::Bracket);
                    ++p;
                }
                pos = p;
                lineStart = false;
                continue;
            }
        }

        // Strings: pick the longest matching delimiter first (handles """ vs ").
        const StringDelimiter* delimiter = nullptr;
        for (const auto& candidate : profile.strings) {
            if (!candidate.open.empty() && startsWith(source, pos, candidate.open) &&
                (!delimiter || candidate.open.size() > delimiter->open.size())) {
                delimiter = &candidate;
            }
        }
        if (delimiter) {
            const size_t start = pos;
            size_t p = pos + delimiter->open.size();
            bool closed = false;
            bool sawNewline = false;
            while (p < n) {
                if (!delimiter->raw && source[p] == '\\' && p + 1 < n) {
                    p += 2;
                    continue;
                }
                if (startsWith(source, p, delimiter->close)) {
                    p += delimiter->close.size();
                    closed = true;
                    break;
                }
                if (source[p] == '\n') {
                    if (!delimiter->multiline) {
                        break;
                    }
                    sawNewline = true;
                }
                ++p;
            }
            SyntaxClass cls = SyntaxClass::String;
            if (profile.json && closed) {
                size_t look = p;
                while (look < n && (source[look] == ' ' || source[look] == '\t')) {
                    ++look;
                }
                if (look < n && source[look] == ':') {
                    cls = SyntaxClass::Attribute;
                }
            }
            emitSpan(spans, start, p, cls);
            pos = p;
            lineStart = sawNewline && p > start && source[p - 1] == '\n';
            continue;
        }

        // CSS hex colours.
        if (profile.css && c == '#' && pos + 1 < n && isHexDigit(source[pos + 1])) {
            const size_t start = pos;
            size_t p = pos + 1;
            while (p < n && isHexDigit(source[p])) {
                ++p;
            }
            emitSpan(spans, start, p, SyntaxClass::Number);
            pos = p;
            lineStart = false;
            continue;
        }

        // Numbers.
        if (isDigit(c) || (c == '.' && pos + 1 < n && isDigit(source[pos + 1]))) {
            const size_t start = pos;
            size_t p = pos;
            if (c == '0' && p + 1 < n && (source[p + 1] == 'x' || source[p + 1] == 'X')) {
                p += 2;
                while (p < n && (isHexDigit(source[p]) || source[p] == '_')) {
                    ++p;
                }
            } else if (c == '0' && p + 1 < n && (source[p + 1] == 'b' || source[p + 1] == 'B')) {
                p += 2;
                while (p < n && (source[p] == '0' || source[p] == '1' || source[p] == '_')) {
                    ++p;
                }
            } else {
                while (p < n && (isDigit(source[p]) || source[p] == '_')) {
                    ++p;
                }
                if (p + 1 < n && source[p] == '.' && isDigit(source[p + 1])) {
                    ++p;
                    while (p < n && (isDigit(source[p]) || source[p] == '_')) {
                        ++p;
                    }
                }
                if (p < n && (source[p] == 'e' || source[p] == 'E')) {
                    size_t exp = p + 1;
                    if (exp < n && (source[exp] == '+' || source[exp] == '-')) {
                        ++exp;
                    }
                    if (exp < n && isDigit(source[exp])) {
                        p = exp;
                        while (p < n && isDigit(source[p])) {
                            ++p;
                        }
                    }
                }
                if (p < n && (source[p] == 'u' || source[p] == 'U' || source[p] == 'l' ||
                              source[p] == 'L' || source[p] == 'f' || source[p] == 'F' ||
                              source[p] == 'd' || source[p] == 'D')) {
                    ++p;
                }
            }
            emitSpan(spans, start, p, SyntaxClass::Number);
            pos = p;
            lineStart = false;
            continue;
        }

        // Identifiers, keywords, types, builtins and function calls.
        if (isIdentStart(c)) {
            const size_t start = pos;
            size_t p = pos + 1;
            while (p < n && isIdentChar(source[p])) {
                ++p;
            }
            const std::string token(source.substr(start, p - start));
            std::string lookup = token;
            if (ci) {
                std::transform(lookup.begin(), lookup.end(), lookup.begin(),
                               [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
            }

            const auto contains = [](const std::vector<std::string>& list, const std::string& value) {
                return std::find(list.begin(), list.end(), value) != list.end();
            };
            SyntaxClass cls = SyntaxClass::Normal;
            if (contains(profile.keywords, lookup)) {
                cls = SyntaxClass::Keyword;
            } else if (contains(profile.types, lookup)) {
                cls = SyntaxClass::Type;
            } else if (contains(profile.builtins, lookup)) {
                cls = SyntaxClass::Builtin;
            } else {
                size_t look = p;
                while (look < n && (source[look] == ' ' || source[look] == '\t')) {
                    ++look;
                }
                if (profile.flatKeys && look < n && source[look] == ':' &&
                    !(look + 1 < n && source[look + 1] == ':')) {
                    cls = SyntaxClass::Attribute;
                } else if (look < n && source[look] == '(' && !profile.markup) {
                    cls = SyntaxClass::Function;
                } else if ((profile.id == "shell" || profile.id == "powershell") && token[0] == '$') {
                    cls = SyntaxClass::Builtin;
                }
            }
            emitSpan(spans, start, p, cls);
            pos = p;
            lineStart = false;
            continue;
        }

        // Brackets and punctuation.
        if (c == '(' || c == ')' || c == '[' || c == ']' || c == '{' || c == '}') {
            emitSpan(spans, pos, pos + 1, SyntaxClass::Bracket);
            ++pos;
            lineStart = false;
            continue;
        }
        if (std::ispunct(static_cast<unsigned char>(c)) != 0) {
            emitSpan(spans, pos, pos + 1, SyntaxClass::Punctuation);
        }
        ++pos;
        lineStart = false;
    }
    return spans;
}


std::string lineCommentForFile(const std::string& filenameOrExtension) {
    std::string name = filenameOrExtension;
    const size_t slash = name.find_last_of("/\\");
    if (slash != std::string::npos) {
        name = name.substr(slash + 1);
    }
    std::transform(name.begin(), name.end(), name.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (name == "dockerfile" || name == "containerfile" || name == "cmakelists.txt" ||
        name == "makefile" || name == "gnumakefile" || name == "gemfile" || name == "rakefile") {
        return "#";
    }
    std::string ext = name;
    if (const size_t dot = name.find_last_of('.'); dot != std::string::npos) {
        ext = name.substr(dot + 1);
    }
    static const char* const hashExts[] = {
        "py", "pyw", "pyi", "rb", "rake", "sh", "bash", "zsh", "yaml", "yml", "toml", "tf", "tfvars",
        "hcl", "nix", "ex", "exs", "ps1", "psm1", "r", "jl", "pl", "pm", "cr", "gd", "nim", "conf",
        "cmake", "mk", "rscript", "rmd", "perl"};
    for (const char* item : hashExts) {
        if (ext == item) {
            return "#";
        }
    }
    static const char* const dashExts[] = {"sql", "lua", "hs", "lhs"};
    for (const char* item : dashExts) {
        if (ext == item) {
            return "--";
        }
    }
    if (ext == "clj" || ext == "cljs" || ext == "cljc" || ext == "edn") {
        return ";";
    }
    if (ext == "erl" || ext == "hrl") {
        return "%";
    }
    if (ext == "f90" || ext == "f95" || ext == "f03" || ext == "f" || ext == "for") {
        return "!";
    }
    if (ext == "cob" || ext == "cbl" || ext == "cpy") {
        return "*";
    }
    if (ext == "vb") {
        return "'";
    }
    if (ext == "bat" || ext == "cmd") {
        return "REM";
    }
    return "//";
}

} // namespace hela::syntax
