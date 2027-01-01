#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    auto& group = app.add<lg::ios::SegmentedControl>({20, 94, 304, 38});
    group.labels = {"Day", "Week", "Month"};
    group.setValue(1, false);
    group.onCommit = [&](int i) { app.setWindowTitle(group.labels.at(i)); };
    return lg::runPlatformApp(app);
}
