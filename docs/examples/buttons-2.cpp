#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    auto& card = app.add<lg::InteractiveGlass>({24, 78, 310, 72});
    card.effect.radius = 22;
    card.effect.content = [](const auto& c, auto& out, lg::Rect r, lg::ControlState) {
        lg::putTextCmd(c, out, "Notifications", r.x + 18, r.center().y,
            16, lg::FontWeight::Medium, lg::themeFor(c).textPrimary);
    };
    app.add<lg::Switch>({252, 102, 0, 0});
    return lg::runPlatformApp(app);
}
