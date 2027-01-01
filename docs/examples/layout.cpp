#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    auto& save = app.button("Save", {}, [] {});
    auto& enabled = app.add<lg::Switch>();
    app.layout = [&](float width, float height) {
        const float y = std::max(58.f, height - 68);
        save.frame = {std::max(16.f, width - 144), y, 112, 36};
        enabled.frame = {24, y + 6, 0, 0};
    };
    return lg::runPlatformApp(app);
}
