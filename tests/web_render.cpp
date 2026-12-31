// Exercise real WebGL shaders and the browser text/PNG paths in the same
// virtual filesystem used by applications.
#include "glass_app.hpp"
#include "web_lighting.hpp"
#include <GLES3/gl3.h>
#include <emscripten.h>
#include <cassert>

// The headless WebGL renderer leaves the final target bound. Compare the
// retained animation path against an independent full submission.
static std::vector<uint8_t> readFrame() {
    const bool wide = EM_ASM_INT({ return !!Module.lgFloat; });
    std::vector<uint8_t> bytes(640*320*4*(wide ? sizeof(float) : 1));
    glReadPixels(0,0,640,320,GL_RGBA,wide ? GL_FLOAT : GL_UNSIGNED_BYTE,bytes.data());
    assert(glGetError()==GL_NO_ERROR);
    return bytes;
}

static void checkRetainedFrames(lg::Renderer& renderer, lg::ElementContext ctx) {
    lg::DrawList list;
    list.backdrop = {320,160,0,0,0,uint32_t(lg::BackdropStyle::OpticalGrid)};
    auto base = lg::makeGlassCmd(ctx,{30,42,260,76},38,lg::GlassVariant::Clear);
    list.glassMain = {base};
    auto& pill = list.glassMain.front().shapes[0];
    pill.stretchX = .875f;
    // Vary the long axis alone. The shader also uses the original height
    // for the face gradient, independent of the final outline.
    pill.stretchY = 1.f;
    assert(renderer.renderIfChanged(list));
    auto stretched = readFrame();
    pill.hx *= pill.stretchX;
    pill.hy *= pill.stretchY;
    pill.radius = pill.hy;
    pill.stretchX = pill.stretchY = 1;
    assert(renderer.renderIfChanged(list));
    assert(readFrame()==stretched);
    list.backdrop.time += 1;
    assert(!renderer.renderIfChanged(list));
    list.glassOverlay = {lg::makeGlassCmd(ctx,{58,51,184,56},28,lg::GlassVariant::Regular)};
    assert(renderer.renderIfChanged(list));
    auto verify = [&] {
        assert(renderer.renderIfChanged(list));
        const auto retained = readFrame();
        assert(!renderer.renderIfChanged(list));
        renderer.render(list);
        assert(readFrame()==retained);
        assert(renderer.renderIfChanged(list));
    };
    list.glassOverlay[0].hoverAmount = .8f;
    verify();
    list.glassTopLens = {lg::makeGlassCmd(ctx,{75,52,92,56},28,lg::GlassVariant::LensKnob)};
    verify();
    list.glassOverlay[0].pressAmount = .55f;
    verify();
    list.glassMain[0].shapes[0].cx += 9;
    verify();
    list.backdrop.scrollY += 5;
    verify();
    renderer.invalidateFrame();
    assert(renderer.renderIfChanged(list));
}

static void checkWebviewExit(lg::Renderer& renderer) {
    lg::GlassApp app;
    app.setRetainInactiveGlass(true);
    app.setViewport(320,160);
    auto& bar = app.add<lg::ios::TabBar>({10,32,300,48});
    bar.setTabs({{"a","Explore"},{"b","Saved"},{"c","Planner"}});
    bar.setValue("b",false);
    auto pointer = [&](lg::InputEvent::Type type, float x) {
        auto e = lg::InputEvent::signal(type);
        e.x=x; e.y=56;
        app.onInput(e);
    };
    lg::DrawList list;
    auto step = [&](int count) {
        while (count--) app.tick(1.f/60);
        app.buildDrawList(list,renderer);
    };
    pointer(lg::InputEvent::MouseDown,160);
    pointer(lg::InputEvent::MouseMove,60);
    step(40);
    assert(list.glassTopLens.size()==1);
    const float x = list.glassTopLens[0].shapes[0].cx;
    pointer(lg::InputEvent::Cancel,0);
    pointer(lg::InputEvent::FocusLost,0);
    step(1);
    assert(!bar.state().pressed && bar.value()=="b");
    assert(list.glassTopLens.size()==1);
    const float first = list.glassTopLens[0].shapes[0].cx;
    assert(first>x && first<x+15);
    step(5);
    assert(list.glassTopLens.size()==1 && list.glassTopLens[0].shapes[0].cx>first);
    step(80);
    assert(list.glassTopLens.empty() && bar.value()=="b");
    lg::web::PointerLight light{{160,56},true,true};
    light.input(lg::InputEvent::signal(lg::InputEvent::PointerLeave));
    assert(light.advance(.08f,false));
    light.apply(list);
    assert(std::abs(list.glassOverlay.front().lightHover-.5f)<.001f);
    assert(!light.advance(.09f,false));
    light.visible=true;
    light.leave();
    assert(!light.advance(.001f,true));
}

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
        if (variant != lg::GlassVariant::Clear) continue;
        // A press at the lower left of a passive Prism plate must not
        // displace the refracted image at its opposite corner.
        auto& plate = scene.glassMain.front();
        plate.refractionAmount = 54;
        plate.refractionHeight = 26;
        plate.blurMix = .03f;
        const auto idle = capture(4.2f);
        lg::web::PointerLight light{{82,115},true,true};
        light.advance(.1f,false);
        light.apply(scene);
        const auto lit = capture(4.2f);
        const auto before = idle.pixels(), after = lit.pixels();
        int peak = 0;
        for (int y=90; y<230; ++y) for (int x=90; x<550; ++x) {
            const int i = (y*640+x)*4;
            const int delta = std::abs(int(before[i])-after[i]);
            if (y<120 && x>474) assert(delta<=2);
            if (y>202 && x<200) peak = std::max(peak,delta);
        }
        assert(peak>10);
    }
}

static void checkSwitchLens(lg::Renderer& renderer, lg::ElementContext ctx) {
    // A light rail on white must remain visible through a held thumb.
    ctx.darkMode = false;
    ctx.windowActive = true;
    lg::ios::Switch sw;
    sw.frame = {128,66,64,28};
    auto press = lg::InputEvent::signal(lg::InputEvent::MouseDown);
    press.x = 149;
    press.y = 80;
    assert(sw.input(press));
    for (int i=0; i<60; ++i) sw.tick(1.f/60);
    lg::DrawList scene;
    scene.backdrop = {320,160};
    std::vector<uint8_t> white(320*160*4,255);
    scene.drawImage(lg::Image::fromPixels(320,160,white),{0,0,320,160},{.layer=lg::ImageLayer::Backdrop});
    sw.draw(ctx,scene);
    const auto lens = scene.glassOverlay.at(0);
    auto sample = [&] {
        assert(renderer.captureNextFrameToPNG("switch.png"));
        renderer.render(scene);
        auto img = lg::loadImageFile("switch.png");
        assert(img.width()==640 && glGetError()==GL_NO_ERROR);
        return int(img.pixels()[(160*640+298)*4]);
    };
    int unlit = sample();
    lg::web::PointerLight light{{149,80},true,true};
    light.advance(.1f,false);
    light.apply(scene);
    assert(unlit < 235 && sample() <= unlit+8);
    auto at = [&](float distance) {
        scene.glassOverlay = {lens};
        light.position.x = lens.shapes[0].cx + lens.shapes[0].hx + distance;
        light.apply(scene);
        return scene.glassOverlay[0].lightPress;
    };
    assert(at(0)>.99f && at(3)>.2f && at(3)<.8f && at(7)==0);
    assert(std::abs(at(.95f)-at(1.05f)) < .05f);
    light.down = false;
    assert(light.advance(.06f,false) && std::abs(at(0)-.5f)<.001f);
    assert(!light.advance(.07f,false) && at(0)==0);
    light.down = true;
    assert(!light.advance(.001f,true) && at(0)==1);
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
            light.advance(.15f,false);
            light.apply(frame);
            const auto& cmd=frame.glassMain.front();
            assert(cmd.pointerX==x && cmd.pointerY==45 && cmd.lightHover>.8f);
            assert((cmd.lightPress>.5f)==down);
            assert(cmd.hoverAmount==0 && cmd.pressAmount==0);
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
    light.advance(.1f,false);
    light.apply(frame);
    const auto& bridge=frame.glassOverlay.front();
    assert(bridge.pointerX==255 && bridge.pointerY==16 && bridge.lightHover>.9f);
    assert(bridge.lightPress==0 && bridge.shapes[0].cx==110);
    frame.glassOverlay={menu};
    light.position={320,160};
    light.apply(frame);
    assert(frame.glassOverlay.front().lightHover==0);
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
        checkSwitchLens(renderer, app.context());
        checkPointerLight(renderer, app.context());
        checkRetainedFrames(renderer,app.context());
        checkWebviewExit(renderer);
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
