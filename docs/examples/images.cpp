#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    const std::filesystem::path file = "cover.png";
    app.images.request(file);
    app.layer([&](const auto& c, auto& out, lg::Renderer&) {
        if (auto photo = app.images.request(file))
            out.drawImage(photo, {0, 0, c.vpW, c.vpH},
                {.layer = lg::ImageLayer::Backdrop, .scale = lg::ImageScale::Fill});
    });
    app.button("Listen", {24, 80, 148, 40}, [] {});
    return lg::runPlatformApp(app);
}
