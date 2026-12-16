#include "app/hela_app.hpp"
#include "core/logger.hpp"

#include <cstdlib>
#include <exception>

int main() {
    // Last-resort crash record: std::terminate routes through the logger, whose
    // sink mirrors critical entries into the notification journal.
    std::set_terminate([]() {
        try {
            hela::logger()->critical("Fatal terminate: unhandled exception escaped the editor loop");
        } catch (...) {
        }
        std::abort();
    });

    try {
        hela::HelaApp app;
        if (!app.init()) {
            return 1;
        }
        return app.run();
    } catch (const std::exception& err) {
        hela::logger()->critical("Fatal error: {}", err.what());
        return 1;
    } catch (...) {
        hela::logger()->critical("Fatal unknown error (non-standard exception)");
        return 1;
    }
}
