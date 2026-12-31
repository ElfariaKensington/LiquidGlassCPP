// Exercise real WebGL shaders and the browser text/PNG paths in the same
// virtual filesystem used by applications.
#include "glass_app.hpp"
#include <GLES3/gl3.h>
#include <emscripten.h>
#include <cassert>

static void checkDispersion(lg::Renderer& renderer, lg::ElementContext ctx) {
    // A monochrome source isolates the channel displacement from the artwork.
    std::vector<uint8_t> pixels(320*160*4,255);
    for (int y=0; y<160; ++y) for (int x=0; x<320; ++x) {
        const auto i = (y*320+x)*4;
        pixels[i]=pixels[i+1]=pixels[i+2]=((x+y/2)/6)%2 ? 235 : 18;
    }
    lg::DrawList scene;
    scene.backdrop = {320,160};
    assert(scene.drawImage(lg::Image::fromPixels(320,160,pixels),{0,0,320,160},{.layer=lg::ImageLayer::Backdrop}));
    for (auto variant : {lg::GlassVariant::Clear, lg::GlassVariant::LensKnob}) {
        scene.glassMain = {lg::makeGlassCmd(ctx,{45,45,230,70},35,variant)};
        const auto natural = scene.glassMain.front().dispersion;
        assert(natural == (variant == lg::GlassVariant::Clear ? 1.4f : 2.8f));
        auto capture = [&](float strength) {
            scene.glassMain.front().dispersion = strength;
            assert(renderer.captureNextFrameToPNG("bevel.png"));
            renderer.render(scene);
            assert(glGetError() == GL_NO_ERROR);
            return lg::loadImageFile("bevel.png");
        };
        const auto reference = capture(0);
        const auto dispersed = capture(natural);
        const auto a=reference.pixels(), b=dispersed.pixels();
        assert(a.size()==640*320*4 && a.size()==b.size());
        int split=0;
        for (size_t i=0; i<a.size(); i+=4)
            if (std::abs((int(b[i])-b[i+2])-(int(a[i])-a[i+2])) > 12) ++split;
        assert(split > 100);
    }
}

int main() {
    lg::GlassApp app;
    app.window.trafficLights.visible = false;
    app.drawsKeyboardFocus = false;
    app.setRetainInactiveGlass(true);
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
        checkDispersion(renderer, app.context());
        app.onInput(lg::InputEvent::signal(lg::InputEvent::FocusLost));
        assert(lg::makeGlassCmd(app.context(),{0,0,120,42},21,lg::GlassVariant::Clear).dispersion == 1.4f);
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
