#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    int saved = 0;
    auto& label = app.layer([&](const auto& c, auto& out, lg::Renderer&) {
        lg::putTextCmd(c, out, std::to_string(saved) + " saved",
            32, 76, 17, lg::FontWeight::Medium, lg::themeFor(c).textPrimary);
    });
    app.button("Save one", {32, 104, 144, 38}, [&] {
        ++saved;
        app.invalidate(label);
    });
    return lg::runPlatformApp(app);
}
