#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    auto& top = app.add<lg::ios::NavigationBar>();
    top.title = "Library";
    auto& field = app.add<lg::ios::SearchBar>();
    field.placeholder = "Search titles";
    app.layout = [&](float w, float h) {
        const auto s = app.safeArea;
        const float x = (app.rightToLeft ? s.trailing : s.leading) + 16;
        const float width = std::max(0.f, w - s.leading - s.trailing - 32);
        top.frame = {x, s.top + 4, width, 52};
        field.frame = {x, top.frame.bottom() + 8, width, 44};
        app.setVisible(field, field.frame.bottom() < h - s.bottom);
    };
    return lg::runPlatformApp(app);
}
