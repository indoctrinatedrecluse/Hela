#pragma once

#include <filesystem>
#include <string>

namespace hela {

/// Editor configuration loaded from TOML (with sensible defaults).
struct HelaConfig {
    int windowWidth = 1280;
    int windowHeight = 800;
    float fontSize = 16.0f;
    int tabWidth = 4;
    bool vimMode = true;
    std::string theme = "helheim-dark";

    /// Parse configuration from a TOML string. Missing keys retain defaults.
    static HelaConfig fromTomlString(const std::string& tomlText);

    /// Load configuration from disk; returns defaults if the file does not exist.
    static HelaConfig loadFromFile(const std::filesystem::path& path);
};

} // namespace hela
