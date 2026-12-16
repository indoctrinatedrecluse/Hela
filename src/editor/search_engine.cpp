#include "editor/search_engine.hpp"

#include <algorithm>
#include <cctype>
#include <regex>

namespace hela::editor {

namespace {

bool isWordChar(unsigned char c) {
    return std::isalnum(c) != 0 || c == '_';
}

char lowerChar(char c) {
    return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
}

std::string toLower(const std::string& text) {
    std::string out = text;
    std::transform(out.begin(), out.end(), out.begin(), lowerChar);
    return out;
}

std::string buildPattern(const std::string& query, const SearchOptions& options) {
    std::string pattern = options.useRegex ? query : [&query]() {
        std::string escaped;
        escaped.reserve(query.size() * 2);
        for (const char c : query) {
            if (std::string("\\^$|()[]{}*+?.").find(c) != std::string::npos) {
                escaped += '\\';
            }
            escaped += c;
        }
        return escaped;
    }();
    if (options.wholeWord) {
        pattern = "\\b(?:" + pattern + ")\\b";
    }
    return pattern;
}

std::regex compilePattern(const std::string& query, const SearchOptions& options) {
    auto flags = std::regex_constants::ECMAScript | std::regex_constants::optimize;
    if (!options.caseSensitive) {
        flags |= std::regex_constants::icase;
    }
    return std::regex(buildPattern(query, options), flags);
}

} // namespace

bool validateRegex(const std::string& pattern, std::string* error) {
    try {
        std::regex compiled(pattern, std::regex_constants::ECMAScript);
        (void)compiled;
        return true;
    } catch (const std::regex_error& ex) {
        if (error) {
            *error = ex.what();
        }
        return false;
    }
}

std::string expandReplacement(const std::string& replacement, const std::string& matched,
                              const std::vector<std::string>& groups) {
    std::string out;
    out.reserve(replacement.size());
    for (size_t i = 0; i < replacement.size(); ++i) {
        const char c = replacement[i];
        if (c == '$' && i + 1 < replacement.size()) {
            const char next = replacement[i + 1];
            if (next == '&') {
                out += matched;
                ++i;
                continue;
            }
            if (next >= '1' && next <= '9') {
                const size_t index = static_cast<size_t>(next - '1');
                if (index < groups.size()) {
                    out += groups[index];
                }
                ++i;
                continue;
            }
            if (next == '$') {
                out += '$';
                ++i;
                continue;
            }
        }
        out += c;
    }
    return out;
}

std::vector<std::string> replacementStrings(const std::string& text, const std::string& query,
                                            const std::string& replacement,
                                            const SearchOptions& options) {
    std::vector<std::string> out;
    if (query.empty()) {
        return out;
    }
    if (options.useRegex) {
        try {
            const std::regex regex = compilePattern(query, options);
            auto begin = std::sregex_iterator(text.begin(), text.end(), regex);
            const auto end = std::sregex_iterator();
            for (auto it = begin; it != end; ++it) {
                const std::smatch& m = *it;
                if (m.length() <= 0) {
                    continue;
                }
                std::vector<std::string> groups;
                for (size_t g = 1; g < m.size(); ++g) {
                    groups.push_back(m[g].matched ? m[g].str() : std::string());
                }
                out.push_back(expandReplacement(replacement, m.str(), groups));
            }
        } catch (const std::regex_error&) {
            return {};
        }
        return out;
    }
    const auto matches = findMatches(text, query, options);
    out.assign(matches.size(), replacement);
    return out;
}

std::vector<SearchMatch> findMatches(const std::string& text, const std::string& query,
                                     const SearchOptions& options) {
    std::vector<SearchMatch> matches;
    if (query.empty() || text.empty()) {
        return matches;
    }

    if (options.useRegex) {
        try {
            const std::regex regex = compilePattern(query, options);
            auto begin = std::sregex_iterator(text.begin(), text.end(), regex);
            const auto end = std::sregex_iterator();
            for (auto it = begin; it != end; ++it) {
                const std::smatch& m = *it;
                if (m.length() <= 0) {
                    continue;
                }
                matches.push_back({static_cast<size_t>(m.position()),
                                   static_cast<size_t>(m.length())});
            }
        } catch (const std::regex_error&) {
            return {};
        }
        return matches;
    }

    const std::string haystack = options.caseSensitive ? text : toLower(text);
    const std::string needle = options.caseSensitive ? query : toLower(query);
    size_t pos = 0;
    while ((pos = haystack.find(needle, pos)) != std::string::npos) {
        bool ok = true;
        if (options.wholeWord) {
            if (pos > 0 && isWordChar(static_cast<unsigned char>(text[pos - 1]))) {
                ok = false;
            }
            const size_t after = pos + needle.size();
            if (after < text.size() && isWordChar(static_cast<unsigned char>(text[after]))) {
                ok = false;
            }
        }
        if (ok) {
            matches.push_back({pos, needle.size()});
        }
        pos += std::max<size_t>(1, needle.size());
    }
    return matches;
}

size_t replaceAll(std::string& text, const std::string& query, const std::string& replacement,
                  const SearchOptions& options, size_t* replaced) {
    if (replaced) {
        *replaced = 0;
    }
    if (query.empty()) {
        return 0;
    }

    if (options.useRegex) {
        std::regex regex;
        try {
            regex = compilePattern(query, options);
        } catch (const std::regex_error&) {
            return 0;
        }
        std::string out;
        out.reserve(text.size());
        size_t lastEnd = 0;
        size_t count = 0;
        auto begin = std::sregex_iterator(text.begin(), text.end(), regex);
        const auto end = std::sregex_iterator();
        for (auto it = begin; it != end; ++it) {
            const std::smatch& m = *it;
            if (m.length() <= 0) {
                continue;
            }
            const size_t pos = static_cast<size_t>(m.position());
            out.append(text, lastEnd, pos - lastEnd);
            std::vector<std::string> groups;
            for (size_t g = 1; g < m.size(); ++g) {
                groups.push_back(m[g].matched ? m[g].str() : std::string());
            }
            out += expandReplacement(replacement, m.str(), groups);
            lastEnd = pos + static_cast<size_t>(m.length());
            ++count;
        }
        out.append(text, lastEnd, std::string::npos);
        if (count > 0) {
            text = std::move(out);
        }
        if (replaced) {
            *replaced = count;
        }
        return count;
    }

    const auto matches = findMatches(text, query, options);
    if (matches.empty()) {
        return 0;
    }
    std::string out;
    out.reserve(text.size() + matches.size() * replacement.size());
    size_t cursor = 0;
    for (const auto& match : matches) {
        if (match.start < cursor) {
            continue;
        }
        out.append(text, cursor, match.start - cursor);
        out += replacement;
        cursor = match.start + match.length;
    }
    out.append(text, cursor, std::string::npos);
    text = std::move(out);
    if (replaced) {
        *replaced = matches.size();
    }
    return matches.size();
}

std::vector<size_t> lineStarts(const std::string& text) {
    std::vector<size_t> starts;
    starts.push_back(0);
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\n') {
            starts.push_back(i + 1);
        }
    }
    return starts;
}

size_t offsetForLineColumn(const std::string& text, int line, int column) {
    if (line < 1) {
        line = 1;
    }
    if (column < 1) {
        column = 1;
    }
    const auto starts = lineStarts(text);
    const size_t lineIndex = std::min(static_cast<size_t>(line - 1), starts.size() - 1);
    const size_t start = starts[lineIndex];
    size_t end = text.size();
    if (lineIndex + 1 < starts.size()) {
        end = starts[lineIndex + 1];
        if (end > start && text[end - 1] == '\n') {
            --end;
        }
        if (end > start && text[end - 1] == '\r') {
            --end;
        }
    }
    return std::min(start + static_cast<size_t>(column - 1), end);
}

void lineColumnForOffset(const std::string& text, size_t offset, int* line, int* column) {
    offset = std::min(offset, text.size());
    int ln = 1;
    size_t lineStart = 0;
    for (size_t i = 0; i < offset; ++i) {
        if (text[i] == '\n') {
            ++ln;
            lineStart = i + 1;
        }
    }
    if (line) {
        *line = ln;
    }
    if (column) {
        *column = static_cast<int>(offset - lineStart) + 1;
    }
}

} // namespace hela::editor