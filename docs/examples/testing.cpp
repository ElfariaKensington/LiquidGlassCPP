#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    auto& status = app.button("Starting", {32, 72, 146, 38}, [] {});
    app.wakeAfter(1.0, [&] {
        status.config.label = "Ready";
        app.invalidate(status);
    });
    return lg::runPlatformApp(app);
}
