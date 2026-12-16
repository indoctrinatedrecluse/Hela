#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace hela::search {

struct SearchMatch {
    std::filesystem::path file;
    int line = 0; // 1-based
    std::string preview;
};

/// Project-wide regex/text search across workspace files (skips .git/build/third_party).
std::vector<SearchMatch> searchProject(const std::filesystem::path& root,
                                       const std::string& pattern,
                                       bool useRegex = true,
                                       size_t maxResults = 100);

} // namespace hela::search
