#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    auto& enabled = app.add<lg::ios::Switch>({24, 92, 64, 28});
    auto& gain = app.add<lg::ios::Slider>({24, 152, 266, 44});
    enabled.setOn(true, false);
    gain.setRange(0, 100, 5);
    gain.setValue(50, false);
    enabled.onCommit = [&](bool on) {
        gain.setEnabled(on);
        app.invalidate(gain);
    };
    return lg::runPlatformApp(app);
}
