#include "search/fuzzy_matcher.hpp"

#include <cctype>

namespace hela::search {

namespace {
char toLowerAscii(char c) {
    return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
}
} // namespace

std::optional<int> fuzzyScore(std::string_view query, std::string_view candidate) {
    if (query.empty()) {
        return 0;
    }

    int score = 0;
    size_t qi = 0;
    bool prevMatched = false;

    for (size_t ci = 0; ci < candidate.size() && qi < query.size(); ++ci) {
        const char qc = toLowerAscii(query[qi]);
        const char cc = toLowerAscii(candidate[ci]);
        if (qc == cc) {
            score += 10;
            if (prevMatched) {
                score += 15; // consecutive character bonus
            }
            if (ci == 0 || candidate[ci - 1] == '/' || candidate[ci - 1] == '\\' ||
                candidate[ci - 1] == '_' || candidate[ci - 1] == '-') {
                score += 20; // word/path boundary bonus
            }
            if (query[qi] == candidate[ci]) {
                score += 2; // exact case bonus
            }
            prevMatched = true;
            ++qi;
        } else {
            prevMatched = false;
            score -= 1;
        }
    }

    if (qi != query.size()) {
        return std::nullopt;
    }
    return score;
}

} // namespace hela::search
