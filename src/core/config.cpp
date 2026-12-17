#include "core/config.hpp"
#include "core/logger.hpp"

#include <toml++/toml.hpp>

#include <algorithm>
#include <fstream>
#include <sstream>

namespace hela {

HelaConfig HelaConfig::fromTomlString(const std::string& tomlText) {
    HelaConfig cfg;
    if (tomlText.empty()) {
        return cfg;
    }

    try {
        toml::table tbl = toml::parse(tomlText);

        if (auto win = tbl["window"].as_table()) {
            if (auto w = (*win)["width"].value<int64_t>()) {
                cfg.windowWidth = static_cast<int>(*w);
            }
            if (auto h = (*win)["height"].value<int64_t>()) {
                cfg.windowHeight = static_cast<int>(*h);
            }
        }

        if (auto ed = tbl["editor"].as_table()) {
            if (auto fs = (*ed)["font_size"].value<double>()) {
                cfg.fontSize = static_cast<float>(*fs);
            }
            if (auto tw = (*ed)["tab_width"].value<int64_t>()) {
                cfg.tabWidth = static_cast<int>(*tw);
            }
            if (auto vm = (*ed)["vim_mode"].value<bool>()) {
                cfg.vimMode = *vm;
            }
            if (auto th = (*ed)["theme"].value<std::string>()) {
                cfg.theme = *th;
            }
        }

        if (auto co = tbl["continuity"].as_table()) {
            if (auto en = (*co)["enabled"].value<bool>()) {
                cfg.continuityEnabled = *en;
            }
            if (auto ms = (*co)["checkpoint_interval_ms"].value<int64_t>()) {
                cfg.continuityCheckpointMs = static_cast<int>(std::max<int64_t>(100, *ms));
            }
            if (auto dir = (*co)["directory"].value<std::string>()) {
                cfg.continuityDirectory = *dir;
            }
        }

        if (auto ex = tbl["extensions"].as_table()) {
            if (auto en = (*ex)["enabled"].value<bool>()) {
                cfg.extensionsEnabled = *en;
            }
            if (auto dir = (*ex)["directory"].value<std::string>()) {
                cfg.extensionsDirectory = *dir;
            }
            if (auto scan = (*ex)["scan_compilers"].value<bool>()) {
                cfg.compilerScanEnabled = *scan;
            }
        }

        if (auto up = tbl["update"].as_table()) {
            if (auto en = (*up)["enabled"].value<bool>()) {
                cfg.updateEnabled = *en;
            }
            if (auto startup = (*up)["check_on_startup"].value<bool>()) {
                cfg.updateCheckOnStartup = *startup;
            }
            if (auto auto_dl = (*up)["auto_download"].value<bool>()) {
                cfg.updateAutoDownload = *auto_dl;
            }
        }

        if (auto bg = tbl["background"].as_table()) {
            if (auto m = (*bg)["mode"].value<int64_t>()) {
                cfg.backgroundMode = static_cast<int>(*m);
            }
            if (auto o = (*bg)["opacity"].value<double>()) {
                cfg.backgroundOpacity = static_cast<float>(*o);
            }
            if (auto v = (*bg)["video_path"].value<std::string>()) {
                cfg.backgroundVideoPath = *v;
            }
            if (auto s = (*bg)["still_path"].value<std::string>()) {
                cfg.backgroundStillPath = *s;
            }
        }
    } catch (const toml::parse_error& err) {
        logger()->warn("Failed to parse TOML config: {}", err.description());
    }

    return cfg;
}

HelaConfig HelaConfig::loadFromFile(const std::filesystem::path& path) {
    if (!std::filesystem::exists(path)) {
        return HelaConfig{};
    }

    std::ifstream in(path, std::ios::in | std::ios::binary);
    if (!in) {
        logger()->warn("Could not open config file: {}", path.string());
        return HelaConfig{};
    }

    std::ostringstream ss;
    ss << in.rdbuf();
    return fromTomlString(ss.str());
}

} // namespace hela
