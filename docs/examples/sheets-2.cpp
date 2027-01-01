#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    auto& info = app.add<lg::ios::Button>({20, 92, 124, 46});
    info.configuration.title = "Info";
    auto& pop = app.add<lg::ios::Popover>();
    pop.preferredContentSize = {260, 170};
    app.layout = [&](float w, float h) {
        pop.frame = {0, 0, w, h};
        pop.sourceView = info.bounds();
        pop.safeArea = app.safeArea;
    };
    info.config.onClick = [&] { pop.present(); app.invalidate(pop); };
    return lg::runPlatformApp(app);
}
