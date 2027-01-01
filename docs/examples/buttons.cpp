#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    auto& share = app.add<lg::ios::Button>({24, 88, 190, 52});
    share.configuration = lg::ios::ButtonConfiguration::glass();
    share.configuration.title = "Share";
    share.configuration.image = "sf:square.and.arrow.up";
    share.configuration.imagePadding = 8;
    share.config.onClick = [&] { app.setWindowTitle("Share requested"); };
    return lg::runPlatformApp(app);
}
