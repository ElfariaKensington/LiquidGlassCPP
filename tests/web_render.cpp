// Exercise real WebGL shaders and the browser text/PNG paths in the same
// virtual filesystem used by applications.
#include "glass_app.hpp"
#include <GLES3/gl3.h>
#include <emscripten.h>
#include <cassert>

int main() {
    lg::GlassApp app;
    app.window.trafficLights.visible = false;
    app.drawsKeyboardFocus = false;
    app.window.defaultWidth = 320;
    app.window.defaultHeight = 160;
    app.backdrop = lg::BackdropStyle::OpticalGrid;
    app.button("Desktop", {12, 16, 132, 40}, [] {});
    auto& button = app.add<lg::ios::Button>({168, 16, 132, 44});
    button.configuration.title = "Mobile";
    auto& slider = app.add<lg::ios::Slider>({24, 96, 272, 28});
    slider.setValue(.6f);
    int status = lg::runHeadlessSession(app, 2, [&](lg::Renderer& renderer) {
        const float width = renderer.measureTextWidth("Glass", 17, lg::FontWeight::Semibold);
        assert(width > 10 && width < 120);
        // The DOM renders a keyboard cue. Keep keyboard operation without
        // adding a second ring to the WebGL draw list.
        assert(app.requestFocus(slider));
        auto key = lg::InputEvent::signal(lg::InputEvent::KeyDown);
        key.keyCode = lg::KeyCode::RightArrow;
        app.onInput(key);
        assert(slider.value() > .6f);
        assert(!app.context().showButtonFocusRings);
        lg::DrawList list;
        app.tick(1.f / 60);
        app.buildDrawList(list, renderer);
        assert(list.glassMain.size() >= 2 && !list.texts.empty());
        assert(renderer.captureNextFrameToPNG("test.png"));
        renderer.render(list);
        assert(glGetError() == GL_NO_ERROR);
        const auto image = lg::loadImageFile("test.png");
        assert(image.width() == 640 && image.height() == 320);
        const auto pixels = image.pixels();
        bool varied = false;
        for (size_t i = 4; i < pixels.size(); i += 4)
            if (std::abs(int(pixels[0]) - int(pixels[i])) > 80) varied = true;
        assert(varied);
        return 0;
    });
    assert(status == 0);
    // The cache must survive the event-loop handoff and coalesce requests.
    static lg::AsyncImages cache;
    cache.setWake([] {
        const auto image = cache.request("test.png");
        assert(image && image.width() == 640 && cache.stats().loads == 1);
        emscripten_force_exit(0);
    });
    assert(!cache.request("test.png"));
    assert(!cache.request("test.png"));
    assert(cache.stats().coalesced == 1);
    emscripten_exit_with_live_runtime();
}
