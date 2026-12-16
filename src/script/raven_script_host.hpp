#pragma once

#include <Raven.h>

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace hela::script {

struct RavenActionBinding {
    std::string name;
    std::function<void()> callback;
};

/// Integrates Raven's built-in statically-typed Raven Script (.rvs) engine
/// and binds Hela editor actions into Raven's global action registry.
class RavenScriptHost {
public:
    RavenScriptHost() = default;
    ~RavenScriptHost() = default;

    RavenScriptHost(const RavenScriptHost&) = delete;
    RavenScriptHost& operator=(const RavenScriptHost&) = delete;

    /// Configure Raven Script limits, logging/diagnostic callbacks, and bind actions.
    void init(std::vector<RavenActionBinding> actions);

    /// Load a `.rvs` script file into Raven's UI script runtime.
    bool loadFile(const std::filesystem::path& path);

private:
    std::vector<RavenActionBinding> m_actions;
};

} // namespace hela::script
