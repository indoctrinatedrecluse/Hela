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
    bool vimMode = false;
    std::string theme = "helheim-dark";

    // [continuity] crash-safe notes journal (Continuity engine bridge)
    bool continuityEnabled = true;
    int continuityCheckpointMs = 2000;
    std::string continuityDirectory = ".hela/continuity";

    // [extensions] language support extension manager + compiler detection
    bool extensionsEnabled = true;
    std::string extensionsDirectory = "extensions";
    bool compilerScanEnabled = true;

    // [update] built-in auto-updater (GitHub Releases feed + in-app installer)
    bool updateEnabled = true;
    bool updateCheckOnStartup = true;
    bool updateAutoDownload = false;

    // [background] app-canvas backdrop mood (see hela::ui::BackdropMode)
    //   0 Obsidian Veil + particles, 1 Obsidian Veil plain, 2 Cinematic video loop,
    //   3 Gilded Realm still + gold/amber particles
    int backgroundMode = 0;
    float backgroundOpacity = 0.35f;
    std::string backgroundVideoPath = "assets/backgrounds/helheim-loop.mp4";
    std::string backgroundStillPath = "assets/backgrounds/helheim-still.png";

    /// Parse configuration from a TOML string. Missing keys retain defaults.
    static HelaConfig fromTomlString(const std::string& tomlText);

    /// Load configuration from disk; returns defaults if the file does not exist.
    static HelaConfig loadFromFile(const std::filesystem::path& path);
};

} // namespace hela
