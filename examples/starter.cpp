// Small event-driven application. Register components once, before opening
// the window. A user action invalidates only the dependent label.
#include "glass_app.hpp"

int main(int argc, char** argv) {
    lg::GlassApp app;
    app.window.title = "Reading list";
    app.window.defaultWidth = 520;
    app.window.defaultHeight = 300;
    app.window.minWidth = 390;
    app.window.minHeight = 260;
    app.window.showsApplicationMenuBar = false;

    const std::filesystem::path artwork = argc > 1 ? argv[1] : "";
    if (!artwork.empty()) app.images.request(artwork); // Preload without blocking.
    int saved = 0;
    auto& label = app.layer([&](const auto& c, auto& out, lg::Renderer& renderer) {
        if (!artwork.empty()) {
            if (auto image = app.images.request(artwork))
                out.drawImage(image, {0, 0, c.vpW, c.vpH},
                              {.layer=lg::ImageLayer::Backdrop, .scale=lg::ImageScale::Fill});
        }
        const auto title = renderer.fitText("Reading list", c.vpW - 180, 21, lg::FontWeight::Semibold);
        lg::putTextCmd(c, out, title, 36, 83, 21, lg::FontWeight::Semibold, lg::themeFor(c).textPrimary);
        lg::putTextCmd(c, out, std::to_string(saved) + " saved", c.vpW - 36, 83, 14,
                       lg::FontWeight::Regular, lg::themeFor(c).textSecondary, 2);
    });
    // The entire padded row responds to contact. It has no click action.
    auto& row = app.add<lg::InteractiveGlass>();
    row.effect.radius = 18;
    row.effect.content = [](const auto& c, auto& out, lg::Rect r, lg::ControlState) {
        lg::putTextCmd(c, out, "Read later", r.x + 20, r.center().y, 15,
                       lg::FontWeight::Medium, lg::themeFor(c).textPrimary);
    };
    auto& toggle = app.add<lg::Switch>();
    auto& save = app.button("Save", {}, [&] {
        ++saved;
        app.invalidate(label);
    });
    app.layout = [&](float width, float height) {
        row.frame = {32, 115, width - 64, 62};
        toggle.frame = {width - 56 - toggle.config.trackWidth, 146 - toggle.config.trackHeight / 2, 0, 0};
        save.frame = {width - 144, height - 68, 112, 36};
    };
    return lg::runPlatformApp(app);
}
