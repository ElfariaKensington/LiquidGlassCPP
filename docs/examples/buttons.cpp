#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    auto& pin = app.button("Pin", {32, 80, 132, 40}, [] {});
    pin.config.icon = "sf:bookmark";
    bool pinned = false;
    pin.config.onClick = [&] {
        pinned = !pinned;
        pin.config.label = pinned ? "Unpin" : "Pin";
        app.invalidate(pin);
    };
    return lg::runPlatformApp(app);
}
