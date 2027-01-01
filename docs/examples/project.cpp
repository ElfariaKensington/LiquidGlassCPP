#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    app.window.title = "Audio settings";
    app.window.defaultWidth = 440;
    app.window.defaultHeight = 364;
    int volume = 40;
    bool playing = true;

    auto& summary = app.layer([&](const auto& c, auto& out, lg::Renderer&) {
        const auto text = playing ? "Volume " + std::to_string(volume) + "%" : "Muted";
        lg::putTextCmd(c, out, text, 24, app.safeArea.top + 48.f, 18,
            lg::FontWeight::Semibold, lg::themeFor(c).textPrimary);
    });
    auto& enabled = app.add<lg::ios::Switch>();
    auto& level = app.add<lg::ios::Slider>();
    auto& reset = app.add<lg::ios::Button>();
    reset.configuration = lg::ios::ButtonConfiguration::prominentGlass();
    reset.configuration.title = "Reset";
    enabled.setOn(true, false);
    level.setRange(0, 100, 5);
    level.setValue(40, false);

    level.onChange = [&](float v) {
        volume = int(v);
        app.invalidate(summary);
    };
    enabled.onCommit = [&](bool on) {
        playing = on;
        level.setEnabled(on);
        app.invalidate(level);
        app.invalidate(summary);
    };
    reset.config.onClick = [&] {
        volume = 40;
        playing = true;
        enabled.setOn(true, false);
        level.setEnabled(true);
        level.setValue(40, false);
        app.invalidate(enabled);
        app.invalidate(level);
        app.invalidate(summary);
    };
    app.layout = [&](float w, float) {
        const float top = app.safeArea.top + 48.f;
        enabled.frame = {w - 88, top - 14, 64, 28};
        level.frame = {24, top + 36, w - 48, 44};
        reset.frame = {24, top + 106, w - 48, 46};
    };
    return lg::runPlatformApp(app);
}