#include "search/project_search.hpp"

#include <fstream>
#include <regex>

namespace hela::search {

std::vector<SearchMatch> searchProject(const std::filesystem::path& root,
                                       const std::string& pattern,
                                       bool useRegex,
                                       size_t maxResults) {
    std::vector<SearchMatch> results;
    if (pattern.empty() || !std::filesystem::exists(root)) {
        return results;
    }

    std::regex re;
    if (useRegex) {
        try {
            re = std::regex(pattern, std::regex_constants::ECMAScript | std::regex_constants::icase);
        } catch (const std::regex_error&) {
            useRegex = false;
        }
    }

    std::error_code ec;
    for (auto it = std::filesystem::recursive_directory_iterator(
             root, std::filesystem::directory_options::skip_permission_denied, ec);
         it != std::filesystem::recursive_directory_iterator() && results.size() < maxResults;
         it.increment(ec)) {
        const auto& p = it->path();
        if (it->is_directory(ec)) {
            const std::string name = p.filename().string();
            if (name == ".git" || name == "build" || name == "third_party" || name == "node_modules") {
                it.disable_recursion_pending();
            }
            continue;
        }
        if (!it->is_regular_file(ec) || std::filesystem::file_size(p, ec) > 2 * 1024 * 1024) {
            continue;
        }

        std::ifstream in(p, std::ios::in | std::ios::binary);
        if (!in) {
            continue;
        }

        std::string line;
        int lineNum = 0;
        while (std::getline(in, line) && results.size() < maxResults) {
            ++lineNum;
            const bool matched = useRegex ? std::regex_search(line, re)
                                          : (line.find(pattern) != std::string::npos);
            if (matched) {
                if (line.size() > 140) {
                    line.resize(140);
                }
                results.push_back({p, lineNum, line});
            }
        }
    }

    return results;
}

} // namespace hela::search
