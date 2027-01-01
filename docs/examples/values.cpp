#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    auto& enabled = app.add<lg::Switch>({32, 72, 0, 0});
    auto& size = app.add<lg::Slider>({32, 120, 266, 32});
    auto& style = app.add<lg::SegmentedControl>({32, 174, 266, 36});
    enabled.setValue(true);
    size.setRange(10, 30, 1);
    size.setValue(16);
    style.labels = {"Small", "Medium", "Large"};
    style.setValue(1);
    enabled.onCommit = [&](bool on) {
        size.setEnabled(on);
        app.invalidate(size);
    };
    size.onChange = [&](float n) {
        app.setWindowTitle("Size " + std::to_string(int(n)));
    };
    style.onCommit = [&](int index) {
        size.setValue(12.f + index * 4);
        app.invalidate(size);
    };
    return lg::runPlatformApp(app);
}
