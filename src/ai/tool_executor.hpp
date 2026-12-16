#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace hela::ai {

struct WriteChange {
    std::filesystem::path path;
    std::string before;
    std::string after;
    std::string diff;
};

struct ToolResult {
    std::string output;
    std::string summary;
    bool success = true;
    bool wroteFile = false;
    WriteChange change;
};

class ToolExecutor {
public:
    static ToolResult execute(const std::string& name, const nlohmann::json& arguments,
                              const std::filesystem::path& workspace);
    static std::string combinedDiff(const std::vector<WriteChange>& changes);
    static std::vector<std::string> commandLine(const std::string& command);
};

} // namespace hela::ai
