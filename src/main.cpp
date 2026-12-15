#include "app/hela_app.hpp"

int main() {
    hela::HelaApp app;
    if (!app.init()) {
        return 1;
    }
    return app.run();
}
