#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    app.defaultDragStretchStyle = lg::DragStretchStyle::Classic;
    auto& action = app.button("Try it", {32, 84, 148, 44}, [] {});
    action.dragStretchStyle = lg::DragStretchStyle::Liquid;
    return lg::runPlatformApp(app);
}
