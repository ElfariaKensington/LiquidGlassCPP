#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    auto& save = app.add<lg::ios::Button>();
    save.configuration = lg::ios::ButtonConfiguration::prominentGlass();
    save.configuration.image = "sf:bookmark";
    save.configuration.title = "Save";
    bool saved = false;
    save.config.onClick = [&] {
        saved = !saved;
        save.configuration.title = saved ? "Saved" : "Save";
        app.invalidate(save);
    };
    app.layout = [&](float w, float h) {
        save.frame = {20, h - app.safeArea.bottom - 72, w - 40, 52};
    };
    return lg::runPlatformApp(app);
}