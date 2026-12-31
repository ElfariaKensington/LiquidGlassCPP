// Exercise real WebGL shaders and the browser text/PNG paths in the same
// virtual filesystem used by applications.
#include "glass_app.hpp"
#include "web_lighting.hpp"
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

static void checkPointerLight(lg::Renderer& renderer,lg::ElementContext ctx) {
    lg::DrawList frame;
    ctx.darkMode=true;
    ctx.displayHeadroom=1.7f;
    frame.backdrop={320,160,0,0,1};
    std::vector<uint8_t> base(320*160*4,125);
    for (size_t i=3;i<base.size();i+=4) base[i]=255;
    frame.drawImage(lg::Image::fromPixels(320,160,base),{0,0,320,160},{.layer=lg::ImageLayer::Backdrop});
    lg::web::PointerLight light;
    for (auto kind:{lg::GlassVariant::Clear,lg::GlassVariant::LensKnob}) {
        auto surface=lg::makeGlassCmd(ctx,{45,45,230,70},35,kind);
        auto sample=[&](float x,float y,bool down) {
            frame.glassMain={surface};
            light.position={x,y};
            light.visible=true;
            light.down=down;
            light.apply(frame);
            const auto& cmd=frame.glassMain.front();
            assert(cmd.pointerX==x && cmd.pointerY==45 && cmd.hoverAmount>.8f);
            assert((cmd.pressAmount>.5f)==down);
            lg::HDRFrameStats stats;
            assert(renderer.measureNextFrameHDR([&](auto result){stats=result;}));
            assert(renderer.captureNextFrameToPNG("shine.png"));
            renderer.render(frame);
            assert(stats.valid && glGetError()==GL_NO_ERROR);
            if (down && EM_ASM_INT({ return !!Module.lgFloat; })) assert(stats.pixelsAboveSDR>0);
            auto img=lg::loadImageFile("shine.png");
            auto data=img.pixels();
            assert(data.size()==640*320*4);
            int delta=0;
            for(int row=91;row<103;++row) for(int dx=-10;dx<=10;++dx) {
                auto a=(row*640+180+dx)*4, b=(row*640+460+dx)*4;
                delta+=int(data[a+1])-int(data[b+1]);
            }
            return delta;
        };
        assert(sample(90,30,false)>1200);
        assert(sample(230,30,false)<-1200);
        assert(sample(90,45,true)>1600);
        light.input(lg::InputEvent::signal(lg::InputEvent::FocusLost));
        assert(!light.visible && !light.down);
    }
    auto menu=lg::makeGlassCmd(ctx,{45,45,130,70},25,lg::GlassVariant::Menu);
    menu.shapes[1]={255,36,20,20,20,1,1,1};
    menu.shapeCount=2;
    frame.glassOverlay={menu};
    light={{255,10},true,true};
    light.apply(frame);
    const auto& bridge=frame.glassOverlay.front();
    assert(bridge.pointerX==255 && bridge.pointerY==16 && bridge.hoverAmount>.9f);
    assert(bridge.pressAmount==0 && bridge.shapes[0].cx==110);
    frame.glassOverlay={menu};
    light.position={320,160};
    light.apply(frame);
    assert(frame.glassOverlay.front().hoverAmount==0);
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
        checkPointerLight(renderer, app.context());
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
