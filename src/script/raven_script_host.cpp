#include "script/raven_script_host.hpp"
#include "core/logger.hpp"

namespace hela::script {

namespace {

void onRavenScriptLog(const char* message, void* /*userData*/) {
    if (message) {
        logger()->info("[raven-script] {}", message);
    }
}

void onRavenScriptDiag(RSeverity /*severity*/, const char* code, const char* file,
                       int line, int column, const char* text, void* /*userData*/) {
    logger()->warn("[raven-script] {} {} ({}:{}): {}",
                   code ? code : "RS", file ? file : "", line, column, text ? text : "");
}

void onActionInvoked(Rid /*sender*/, const char* /*action*/, void* userData) {
    auto* fn = static_cast<std::function<void()>*>(userData);
    if (fn && *fn) {
        (*fn)();
    }
}

} // namespace

void RavenScriptHost::init(std::vector<RavenActionBinding> actions) {
    m_actions = std::move(actions);

    Rscript_set_log_callback(&onRavenScriptLog, nullptr);
    Rscript_set_diagnostic_callback(&onRavenScriptDiag, nullptr);
    Rscript_set_limits(10'000'000, 200, 64ull * 1024ull * 1024ull);

    for (auto& binding : m_actions) {
        Raction_bind(binding.name.c_str(), &onActionInvoked, &binding.callback);
    }
}

bool RavenScriptHost::loadFile(const std::filesystem::path& path) {
    if (!std::filesystem::exists(path)) {
        return false;
    }
    const int ok = Rscript_load_file(path.string().c_str());
    if (!ok) {
        logger()->warn("Failed to load Raven Script: {}", path.string());
        return false;
    }
    logger()->info("Loaded Raven Script: {}", path.filename().string());
    return true;
}

} // namespace hela::script
