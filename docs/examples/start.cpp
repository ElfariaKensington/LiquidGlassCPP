#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    app.window.title = "Reading list";
    app.window.defaultWidth = 480;
    app.window.defaultHeight = 320;
    auto& save = app.button("Save", {40, 86, 126, 40}, [&] {
        app.setWindowTitle("Bookmark saved");
    });
    save.config.icon = "sf:bookmark";
    return lg::runPlatformApp(app);
}