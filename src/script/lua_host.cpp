#include "script/lua_host.hpp"
#include "core/logger.hpp"

#include <algorithm>

namespace hela::script {

LuaHost::LuaHost() {
    m_lua.open_libraries(
        sol::lib::base,
        sol::lib::string,
        sol::lib::table,
        sol::lib::math,
        sol::lib::utf8);
    registerBindings();
}

void LuaHost::setEditorHooks(EditorApiHooks hooks) {
    m_hooks = std::move(hooks);
}

void LuaHost::registerBindings() {
    sol::table helaTbl = m_lua.create_named_table("hela");

    helaTbl.set_function("log", [](const std::string& msg) {
        logger()->info("[lua] {}", msg);
    });

    helaTbl.set_function("register_command", [this](const std::string& name,
                                                    const std::string& detail,
                                                    sol::protected_function fn) {
        auto it = std::find_if(m_commands.begin(), m_commands.end(),
                               [&](const LuaCommand& c) { return c.name == name; });
        if (it != m_commands.end()) {
            it->detail = detail;
            it->callback = std::move(fn);
        } else {
            m_commands.push_back(LuaCommand{name, detail, std::move(fn)});
        }
    });

    helaTbl.set_function("open_file", [this](const std::string& path) {
        if (m_hooks.openFile) {
            m_hooks.openFile(path);
        }
    });

    helaTbl.set_function("buffer_text", [this]() -> std::string {
        return m_hooks.getBufferText ? m_hooks.getBufferText() : std::string{};
    });

    helaTbl.set_function("set_buffer_text", [this](const std::string& text) {
        if (m_hooks.setBufferText) {
            m_hooks.setBufferText(text);
        }
    });

    helaTbl.set_function("mode", [this]() -> std::string {
        return m_hooks.getModeName ? m_hooks.getModeName() : std::string{"UNKNOWN"};
    });
}

bool LuaHost::runString(const std::string& code, const std::string& chunkName) {
    sol::protected_function_result result = m_lua.safe_script(code, sol::script_pass_on_error, chunkName);
    if (!result.valid()) {
        sol::error err = result;
        logger()->error("Lua error ({}): {}", chunkName, err.what());
        return false;
    }
    return true;
}

size_t LuaHost::loadDirectory(const std::filesystem::path& dir) {
    if (!std::filesystem::exists(dir) || !std::filesystem::is_directory(dir)) {
        return 0;
    }

    size_t loaded = 0;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file(ec) || entry.path().extension() != ".lua") {
            continue;
        }
        sol::protected_function_result res =
            m_lua.safe_script_file(entry.path().string(), sol::script_pass_on_error);
        if (res.valid()) {
            ++loaded;
            logger()->info("Loaded Lua plugin: {}", entry.path().filename().string());
        } else {
            sol::error err = res;
            logger()->error("Failed Lua plugin {}: {}", entry.path().string(), err.what());
        }
    }
    return loaded;
}

bool LuaHost::invokeCommand(const std::string& name) {
    auto it = std::find_if(m_commands.begin(), m_commands.end(),
                           [&](const LuaCommand& c) { return c.name == name; });
    if (it == m_commands.end() || !it->callback.valid()) {
        return false;
    }
    sol::protected_function_result res = it->callback();
    if (!res.valid()) {
        sol::error err = res;
        logger()->error("Lua command '{}' failed: {}", name, err.what());
        return false;
    }
    return true;
}

} // namespace hela::script
