#pragma once

#include <sol/sol.hpp>

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace hela::script {

struct LuaCommand {
    std::string name;
    std::string detail;
    sol::protected_function callback;
};

struct EditorApiHooks {
    std::function<void(const std::string&)> openFile;
    std::function<std::string()> getBufferText;
    std::function<void(const std::string&)> setBufferText;
    std::function<std::string()> getModeName;
};

/// Lua 5.4 + sol2 scripting/plugin host for Hela editor automation and custom commands.
class LuaHost {
public:
    LuaHost();
    ~LuaHost() = default;

    LuaHost(const LuaHost&) = delete;
    LuaHost& operator=(const LuaHost&) = delete;

    void setEditorHooks(EditorApiHooks hooks);

    /// Execute a Lua chunk; returns false and logs error on syntax/runtime failure.
    bool runString(const std::string& code, const std::string& chunkName = "inline");

    /// Load all `*.lua` plugins inside `dir` (no-op if `dir` does not exist).
    size_t loadDirectory(const std::filesystem::path& dir);

    /// Execute a registered Lua command by name.
    bool invokeCommand(const std::string& name);

    const std::vector<LuaCommand>& commands() const { return m_commands; }

private:
    void registerBindings();

    sol::state m_lua;
    EditorApiHooks m_hooks;
    std::vector<LuaCommand> m_commands;
};

} // namespace hela::script
