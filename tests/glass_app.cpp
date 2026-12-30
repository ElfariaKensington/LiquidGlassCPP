#include "glass_app.hpp"
#include "frame_history.hpp"
#include <cassert>
#include <cstdio>
#include <thread>

using namespace lg;
using E = InputEvent;

// Drive the same application entry points the native hosts use. These tests
// inspect command streams and scheduling. No device or wall-time budget needed.
struct Fixture {
    GlassApp app;
    Renderer renderer;
    DrawList out;
    Fixture() {
        app.window.trafficLights.visible = false;
        app.setViewport(480, 320);
    }
    void event(E::Type type, float x = 0, float y = 0) {
        auto e = E::signal(type);
        e.x = x; e.y = y;
        app.onInput(e);
    }
    void key(uint32_t code) {
        auto e = E::signal(E::KeyDown);
        e.keyCode = code;
        app.onInput(e);
    }
    void frame() {
        app.tick(1.f/120);
        app.buildDrawList(out, renderer);
    }
    void settle() {
        for (int i = 0; i < 360 && app.frameDelay() == 0; ++i) frame();
        assert(app.frameDelay() < 0);
    }
};

static void interactions() {
    Fixture f;
    int clicks = 0, other = 0, paints = 0;
    auto& label = f.app.layer([&](const auto&, auto&, auto&) { ++paints; });
    auto& b = f.app.button("Save", {40,80,140,40}, [&] { ++clicks; f.app.invalidate(label); });
    f.app.button("Other", {190,80,100,40}, [&] { ++other; });
    f.settle();
    assert(f.out.glassMain.size() == 2 && paints == 1);
    auto shape = [&]() { return f.out.glassMain[0].shapes[0]; };
    const auto normal = shape();
    assert(normal.scale == 1 && normal.stretchX == 1);
    f.event(E::MouseDown, 44, 100); // Empty leading padding.
    f.settle();
    assert(f.out.glassMain[0].pressAmount == 1 && shape().scale > 1);
    assert(!f.app.context().showButtonFocusRings && f.out.uiMainRects.empty());
    f.event(E::MouseMove, 140, 106);
    f.settle();
    assert(f.out.glassMain[0].pointerX == 140 && f.out.glassMain[0].pointerY == 106);
    assert(shape().stretchX > 1 && shape().cx > normal.cx && shape().cy > normal.cy);
    assert(f.app.stats().lastRebuilt == 1 && paints == 1);
    f.event(E::MouseMove, 250, 107);
    f.settle();
    assert(!b.state().pressed && f.out.glassMain[0].pressAmount == 1);
    const auto xEdge = shape().cx + shape().hx * shape().scale * shape().stretchX;
    assert(f.out.glassMain[0].pointerX > 180 && f.out.glassMain[0].pointerX <= xEdge + .001f);
    assert(f.out.glassMain[1].hoverAmount == 0);
    f.event(E::MouseUp, 250, 107);
    f.settle();
    assert(other == 0 && clicks == 0 && shape().scale == 1 && shape().stretchX == 1);
    assert(f.out.glassMain[1].hoverAmount == 1);
    f.event(E::MouseDown, 100, 100);
    f.event(E::PointerLeave, -5, 100);
    f.event(E::MouseMove, 176, 100);
    f.event(E::MouseUp, 176, 100);
    f.frame();
    assert(f.out.glassMain[0].pressAmount > 0); // Click between ticks.
    f.event(E::MouseUp, 176, 100);
    f.settle();
    assert(clicks == 1 && paints == 2);
    for (auto end : {E::Cancel, E::FocusLost, E::KeyDown}) {
        f.event(E::MouseDown, 100, 100);
        f.frame();
        if (end == E::KeyDown) f.key(KeyCode::Escape);
        else f.event(end);
        f.event(E::MouseUp, 100, 100);
        f.settle();
        assert(clicks == 1 && !f.app.context().pointerDown);
        assert(f.out.glassMain[0].pressAmount == 0 && shape().scale == normal.scale);
        if (end == E::FocusLost) f.event(E::FocusGained);
    }
    f.event(E::FocusLost);
    f.event(E::FocusGained);
    f.key(KeyCode::Tab);
    assert(f.app.context().showButtonFocusRings);
    f.key(KeyCode::Return);
    assert(clicks == 2 && other == 0);
    b.setEnabled(false);
    f.app.invalidate(b);
    f.event(E::MouseDown, 100, 100);
    f.event(E::MouseUp, 100, 100);
    f.settle();
    assert(clicks == 2);
}

static void surfacesAndValues() {
    Fixture f;
    auto& panel = f.app.add<InteractiveGlass>({40,60,380,64});
    panel.effect.radius = 18;
    auto& toggle = f.app.add<Switch>({310,80,50,26});
    auto& slider = f.app.add<Slider>({40,160,300,40});
    auto& segments = f.app.add<SegmentedControl>({40,240,300,40});
    segments.labels = {"One", "Two"};
    int commits = 0;
    slider.onCommit = [&](float) { ++commits; };
    assert(toggle.animated && slider.animated && segments.animated);
    f.settle();
    for (float x : {45.f, 230.f, 415.f}) {
        f.event(E::MouseDown, x, 92);
        f.settle();
        assert(f.out.glassMain[0].pressAmount == 1 && f.out.glassMain[0].pointerX == x);
        f.event(E::MouseMove, x + 15, 111);
        f.settle();
        assert(f.out.glassMain[0].shapes[0].stretchY > 1);
        f.event(E::MouseUp, x, 92);
        f.event(E::PointerLeave, -20, 90);
        f.settle();
        assert(!toggle.value() && f.out.glassMain[0].pressAmount == 0);
    }
    f.event(E::MouseDown, 330, 92); // Child wins, no second glass surface.
    f.settle();
    assert(!panel.state().pressed && !f.out.glassOverlay.empty());
    f.event(E::MouseUp, 330, 92);
    f.settle();
    assert(toggle.value() && f.out.glassOverlay.empty());
    int changes = 0, releases = 0;
    toggle.onChange = [&](bool on) { assert(!on); ++changes; };
    toggle.onCommit = [&](bool on) { assert(!on); ++releases; };
    f.event(E::MouseDown, 350, 92);
    f.event(E::MouseMove, 316, 180); // Over the slider, still owned by the switch.
    f.frame();
    assert(!toggle.value() && !changes && !releases && !slider.state().pressed);
    f.event(E::PointerLeave, -1, 180);
    f.event(E::MouseUp, -1, 180);
    f.settle();
    assert(!toggle.value() && changes == 1 && releases == 1 && f.out.glassOverlay.empty());
    f.event(E::MouseDown, 316, 92);
    f.event(E::MouseUp, 316, 170); // No horizontal drag.
    f.settle();
    assert(!toggle.value() && changes == 1 && releases == 1);
    f.event(E::MouseDown, 65, 180);
    f.frame();
    f.event(E::MouseMove, 300, 180);
    f.frame();
    assert(slider.value() > .7f && !f.out.glassOverlay.empty());
    f.event(E::Cancel);
    f.settle();
    assert(slider.value() == 0 && commits == 0);
    f.event(E::MouseDown, 65, 180);
    f.event(E::MouseUp, 455, 180); // Slider capture clamps and commits.
    f.settle();
    assert(slider.value() == 1 && commits == 1);
    f.event(E::MouseDown, 60, 259);
    f.event(E::MouseMove, 225, 260);
    f.event(E::MouseUp, 225, 260);
    f.settle();
    assert(segments.value() == 1);
    detail::WindowAccess::updatePreferences(f.app, {.reduceMotion=true});
    f.event(E::MouseDown, 225, 259);
    f.event(E::MouseMove, 60, 200);
    f.frame();
    assert(segments.value() == 0 && segments.state().pressed);
    f.event(E::MouseUp, 60, 200);
    f.settle();
    assert(segments.value() == 0 && !segments.state().pressed);
    f.event(E::MouseDown, 60, 92);
    f.event(E::MouseMove, 180, 92);
    f.frame();
    const auto& g = f.out.glassMain[0];
    assert(g.pressAmount == 1 && g.shapes[0].scale == 1 && g.shapes[0].stretchX == 1);
    assert(g.shapes[0].cx == panel.frame.center().x && f.app.frameDelay() < 0);
}

static void dragStyleDefaults() {
    Fixture f;
    f.app.defaultDragStretchStyle = DragStretchStyle::Classic;
    auto& row = f.app.add<InteractiveGlass>({40,60,120,40});
    auto& b = f.app.button("Open", {40,130,120,40}, [] {});
    assert(row.dragStretchStyle == DragStretchStyle::Classic);
    assert(b.dragStretchStyle == DragStretchStyle::Classic);
    b.dragStretchStyle = DragStretchStyle::Liquid;
    f.settle();
    f.event(E::MouseDown,100,80);
    f.event(E::MouseMove,300,80);
    f.settle();
    const auto classic = f.out.glassMain[0].shapes[0];
    assert(classic.scale < 1 && classic.cx <= 104.5f && classic.stretchX <= 1.06f);
    f.event(E::MouseUp,300,80);
    f.event(E::MouseDown,100,150);
    f.event(E::MouseMove,300,150);
    f.settle();
    const auto liquid = f.out.glassMain[1].shapes[0];
    assert(liquid.scale > 1 && liquid.cx > 109);
    f.event(E::MouseUp,300,150);
    f.frame();
    assert(f.out.glassMain[1].shapes[0].cx > 100);
    f.settle();
    assert(f.out.glassMain[1].shapes[0].cx == 100 && f.out.texts[0].drawScale == 1);
}

static void invalidation() {
    Fixture f;
    int layouts = 0, paints = 0;
    f.app.layout = [&](float, float) { ++layouts; };
    f.app.layer([&](const auto&, auto&, auto&) { ++paints; });
    for (int i=0; i<24; ++i)
        f.app.button("Item", {float(20+70*(i%6)), float(60+54*(i/6)),60,36}, [] {});
    f.app.setViewport(480, 320);
    f.settle();
    const auto before = f.app.stats();
    for (int i=0; i<500; ++i) f.event(E::MouseMove, float(i%200), 300);
    assert(f.app.frameDelay() < 0 && f.app.stats().frames == before.frames);
    f.event(E::MouseDown, 40, 80);
    for (int i=0; i<120; ++i) {
        f.event(E::MouseMove, 30 + float(i%40), 80);
        f.frame();
    }
    auto after = f.app.stats();
    assert(layouts == 1 && paints == 1);
    assert(after.componentBuilds - before.componentBuilds == 120);
    assert(after.componentReuses - before.componentReuses == 24 * 120);
    std::printf("120 drag frames, %llu component builds, %llu reused, %d layouts\n",
                (unsigned long long)(after.componentBuilds-before.componentBuilds),
                (unsigned long long)(after.componentReuses-before.componentReuses), layouts);
    f.event(E::MouseUp, 40, 80);
    f.settle();
    auto wake = f.app.wakeCallback();
    std::atomic<int> notified = 0;
    f.app.setFrameWake([&]{ ++notified; });
    std::thread worker([&] { for (int i=0; i<100; ++i) wake(); });
    worker.join();
    assert(notified == 1 && f.app.frameDelay() == 0);
    f.settle();
    assert(paints == 2 && f.app.stats().producerWakeups == 1);
    int fired = 0;
    f.app.wakeAfter(5, [&] { assert(false); });
    assert(f.app.frameDelay() > 0);
    f.app.wakeAfter(0, [&] { ++fired; f.app.wakeAfter(0, [&] { ++fired; }); });
    f.settle();
    assert(fired == 2);
    int steps = 0;
    f.app.animate([&](float) { return ++steps < 5; });
    f.settle();
    assert(steps == 5);
    f.app.setFrameWake({});
    { GlassApp temporary; wake = temporary.wakeCallback(); }
    wake();
}

static void lifecycle() {
    Fixture f;
    int clicks = 0;
    auto& item = f.app.button("Save", {40,80,140,40}, [&] { ++clicks; });
    f.settle();
    f.event(E::MouseDown, 80, 100);
    f.app.buildDrawList(f.out, f.renderer);
    f.settle();
    assert(f.out.glassMain[0].pressAmount == 1);
    f.app.setVisible(item, false);
    f.event(E::MouseUp, 80, 100);
    f.settle();
    assert(clicks == 0 && f.out.glassMain.empty());
    f.app.setVisible(item, true);
    f.settle();
    assert(f.out.glassMain[0].pressAmount == 0 && !item.state().focused);
    InteractiveGlass surface;
    auto view = View::control("surface", surface);
    assert(!view.focusable && !view.syncFocus);
}

static void compose() {
    const uint8_t rgba[]{0,0,0,255};
    auto image = Image::fromPixels(1, 1, rgba);
    DrawList out, src;
    auto record = [&](DrawList& list) {
        list.backdropRects.push_back({});
        list.toolbarReflections.push_back({.w=128.f, .h=48.f, .frost=6.f});
        list.uiMainRects.push_back({});
        list.uiOverlayRects.push_back({});
        for (auto layer : {ImageLayer::Main, ImageLayer::Backdrop, ImageLayer::Overlay})
            list.drawImage(image, {0,0,2,2}, {.layer=layer});
        DrawList::ScopedOverlayGroup group(list, DrawList::OverlayLayer::Menu);
        list.glassOverlay.push_back({});
        list.uiOverlayRects.push_back({});
        list.drawImage(image, {3,3,2,2}, {.layer=ImageLayer::Overlay});
        list.texts.push_back({.text="Menu", .tier=2});
    };
    record(src);
    detail::appendCommands(out, src);
    detail::appendCommands(out, src);
    DrawList reference;
    record(reference); record(reference);
    detail::FrameHistory history;
    history.remember(reference);
    assert(history.matches(out));
    assert(out.toolbarReflections.size() == 2);
    out.toolbarReflections.front().frost += 1.f;
    assert(!history.matches(out));
    assert(!history.matchesInput(out, detail::GlassInput::Backdrop));
    out.clear();
    assert(out.toolbarReflections.empty());
}

static void appearance() {
    assert(!embeddedFonts());
    assert(!setEmbeddedFonts({}));
    assert(!embeddedFonts());

    ElementContext original;
    setDefaultMaterialStyle(MaterialStyle::Vibrant);
    ElementContext vibrant;
    assert(original.materialStyle == MaterialStyle::Standard);
    assert(vibrant.materialStyle == MaterialStyle::Vibrant);
    const Rect rect{20, 20, 160, 80};
    auto menu = makeGlassCmd(original, rect, 12, GlassVariant::Menu);
    auto bright = makeGlassCmd(vibrant, rect, 12, GlassVariant::Menu);
    assert(bright.fillColor.w < menu.fillColor.w && bright.blurMix < menu.blurMix);
    setDefaultMaterialStyle(MaterialStyle::Standard);

    DrawList out;
    drawToolbarBackdrop(original, out, rect, true, 32.f, {}, 0.f, ToolbarReflection::Top);
    assert(out.glassMain.empty() && out.toolbarReflections.empty());
    drawToolbarBackdrop(original, out, rect, true, 32.f, {}, .5f, ToolbarReflection::Top);
    drawToolbarBackdrop(original, out, {0,0,44,480}, true, 4.f, {}, 1.f, ToolbarReflection::Side);
#ifdef __APPLE__
    assert(out.toolbarReflections.size() == 2 && out.glassMain.empty());
    const auto& top = out.toolbarReflections.front();
    const auto& side = out.toolbarReflections.back();
    assert(top.frost == 24.f && top.fadeBottom > 0 && top.opacity == .5f);
    assert(side.mode == 1 && side.fadeBottom == 0 && side.frost == 4.f);
    assert(!detail::constantGlassInput(out, detail::GlassInput::Backdrop));
    drawTabTrack(original, out, rect);
    assert(out.glassMain.size() == 1 && out.glassMain.front().refractionAmount > 0);
#else
    assert(out.toolbarReflections.empty() && out.glassMain.size() == 2);
#endif
}

int main() {
    appearance();
    interactions();
    dragStyleDefaults();
    surfacesAndValues();
    invalidation();
    lifecycle();
    compose();
}
