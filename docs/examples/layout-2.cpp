#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    auto& bar = app.add<lg::ios::Toolbar>();
    app.layout = [&](float w, float h) {
        bar.direction = app.rightToLeft
            ? lg::ios::LayoutDirection::RightToLeft
            : lg::ios::LayoutDirection::LeftToRight;
        bar.frame = {16, h - app.safeArea.bottom - 64, w - 32, 48};
    };
    return lg::runPlatformApp(app);
}
