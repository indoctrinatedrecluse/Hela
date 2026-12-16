#include "editor/snippet_engine.hpp"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace hela::editor {

namespace {

std::string fileNameOnly(const std::string& path) {
    const size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

std::string fileBaseName(const std::string& path) {
    const std::string name = fileNameOnly(path);
    const size_t dot = name.find_last_of('.');
    return dot == std::string::npos || dot == 0 ? name : name.substr(0, dot);
}

std::string currentDatePart(const char* format) {
    std::time_t now = std::time(nullptr);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    char buffer[32] = {};
    std::strftime(buffer, sizeof(buffer), format, &local);
    return buffer;
}

std::string resolveVariable(const std::string& name, const SnippetContext& context) {
    if (name == "TM_FILENAME") {
        return fileNameOnly(context.filename);
    }
    if (name == "TM_FILENAME_BASE") {
        return fileBaseName(context.filename);
    }
    if (name == "TM_FILEPATH") {
        return context.filename;
    }
    if (name == "TM_DIRECTORY" || name == "CURSOR_DIRECTORY") {
        return context.directory;
    }
    if (name == "CURRENT_YEAR") {
        return currentDatePart("%Y");
    }
    if (name == "CURRENT_MONTH") {
        return currentDatePart("%m");
    }
    if (name == "CURRENT_DATE") {
        return currentDatePart("%d");
    }
    if (name == "CURRENT_YEAR_SHORT") {
        return currentDatePart("%y");
    }
    if (name == "CLIPBOARD") {
        return context.clipboard;
    }
    return {};
}

struct ExpansionState {
    std::string output;
    std::map<int, std::pair<size_t, size_t>> tabStops;
    std::optional<size_t> finalCursor;
};

void recordTabStop(ExpansionState& state, int number, size_t start, size_t end) {
    if (number <= 0) {
        if (!state.finalCursor) {
            state.finalCursor = start;
        }
        return;
    }
    if (state.tabStops.find(number) == state.tabStops.end()) {
        state.tabStops.emplace(number, std::make_pair(start, end));
    }
}

void parseSnippet(const std::string& body, size_t begin, size_t end, const SnippetContext& context,
                  ExpansionState& state) {
    size_t pos = begin;
    while (pos < end) {
        const char c = body[pos];
        if (c == '\\' && pos + 1 < end && body[pos + 1] == '$') {
            state.output.push_back('$');
            pos += 2;
            continue;
        }
        if (c != '$') {
            state.output.push_back(c);
            ++pos;
            continue;
        }
        // "$${" yields a literal '$' before a placeholder; bare "$$" stays "$$".
        if (pos + 1 < end && body[pos + 1] == '$') {
            state.output.push_back('$');
            ++pos;
            continue;
        }
        if (pos + 1 < end && body[pos + 1] == '{') {
            size_t p = pos + 2;
            int depth = 1;
            while (p < end && depth > 0) {
                if (body[p] == '\\' && p + 1 < end) {
                    p += 2;
                    continue;
                }
                if (body[p] == '{') {
                    ++depth;
                } else if (body[p] == '}') {
                    --depth;
                    if (depth == 0) {
                        break;
                    }
                }
                ++p;
            }
            if (p >= end || depth != 0) {
                state.output.append(body, pos, end - pos);
                pos = end;
                break;
            }
            const std::string content = body.substr(pos + 2, p - (pos + 2));
            const size_t close = p + 1;
            if (!content.empty() && std::isdigit(static_cast<unsigned char>(content[0])) != 0) {
                size_t digitsEnd = 0;
                while (digitsEnd < content.size() &&
                       std::isdigit(static_cast<unsigned char>(content[digitsEnd])) != 0) {
                    ++digitsEnd;
                }
                int number = 0;
                try {
                    number = std::stoi(content.substr(0, digitsEnd));
                } catch (...) {
                    number = 0;
                }
                const size_t start = state.output.size();
                if (digitsEnd < content.size() && content[digitsEnd] == ':') {
                    parseSnippet(content, digitsEnd + 1, content.size(), context, state);
                } else if (digitsEnd < content.size() && content[digitsEnd] == '|') {
                    std::string choices = content.substr(digitsEnd + 1);
                    if (!choices.empty() && choices.back() == '|') {
                        choices.pop_back();
                    }
                    const size_t comma = choices.find(',');
                    const std::string choice =
                        comma == std::string::npos ? choices : choices.substr(0, comma);
                    state.output += choice;
                }
                recordTabStop(state, number, start, state.output.size());
                pos = close;
                continue;
            }
            if (!content.empty() && (std::isalpha(static_cast<unsigned char>(content[0])) != 0 ||
                                     content[0] == '_')) {
                const std::string variable = resolveVariable(content, context);
                if (!variable.empty() || content == "CLIPBOARD") {
                    state.output += variable;
                    pos = close;
                    continue;
                }
            }
            state.output.append(body, pos, close - pos);
            pos = close;
            continue;
        }
        if (pos + 1 < end && std::isdigit(static_cast<unsigned char>(body[pos + 1])) != 0) {
            size_t p = pos + 1;
            while (p < end && std::isdigit(static_cast<unsigned char>(body[p])) != 0) {
                ++p;
            }
            int number = 0;
            try {
                number = std::stoi(body.substr(pos + 1, p - (pos + 1)));
            } catch (...) {
                number = 0;
            }
            recordTabStop(state, number, state.output.size(), state.output.size());
            pos = p;
            continue;
        }
        state.output.push_back('$');
        ++pos;
    }
}

} // namespace

ExpandedSnippet expandSnippet(std::string_view body, const SnippetContext& context) {
    ExpandedSnippet result;
    const std::string text(body);
    ExpansionState state;
    parseSnippet(text, 0, text.size(), context, state);
    result.text = std::move(state.output);

    // Prefer the lowest positive tab stop; fall back to $0 (or the end).
    if (!state.tabStops.empty()) {
        const auto first = state.tabStops.begin()->second;
        const size_t start = std::min(first.first, result.text.size());
        const size_t end = std::min(std::max(first.second, start), result.text.size());
        result.placement.cursorStart = start;
        result.placement.cursorEnd = end;
        result.placement.hasSelection = end > start;
    } else if (state.finalCursor) {
        const size_t caret = std::min(*state.finalCursor, result.text.size());
        result.placement.cursorStart = caret;
        result.placement.cursorEnd = caret;
    } else {
        result.placement.cursorStart = result.text.size();
        result.placement.cursorEnd = result.text.size();
    }
    return result;
}

} // namespace hela::editor
