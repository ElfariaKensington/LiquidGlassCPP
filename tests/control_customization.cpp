#include "elements.hpp"
#include <cassert>
#include <cmath>

using namespace lg;
static bool near(float a, float b) { return std::abs(a - b) < .0001f; }

static void motion() {
    auto curve = Animation::timingCurve(.25f, .1f, .25f, 1);
    assert(near(curve(.5f), .802403f));
    assert(near(Animation::easeInOut()(.5f), .5f));
    assert(Animation::easeIn()(.5f) < .5f && Animation::easeOut()(.5f) > .5f);
    for (float damping : {.5f, 1.f, 1.5f}) {
        auto spring = Animation::spring(2, damping);
        assert(spring(0) == 0 && spring(1) == 1 && std::isfinite(spring(.5f)));
    }
    Animated<float> a(2);
    a.animateTo(10, {.duration=1, .delay=.5f, .speed=2});
    assert(a.tick(.125f) == 2 && a.tick(.375f) == 6);
    a.animateTo(0, {.duration=1, .repeats=2, .autoreverses=true});
    assert(a.tick(.5f) == 3 && a.tick(.5f) == 0);
    assert(a.tick(3) == 6 && !a.running());
    a.animateTo(4, {.duration=1, .repeats=0});
    assert(a.tick(12.5f) == 5 && a.running());
    a.animateTo(4, {}, true);
    assert(!a.running() && a.value() == 4);
    Animated<Vec4> color(Vec4{});
    color.animateTo({1,1,1,1}, {.duration=1});
    assert(color.tick(.5f).w == .5f);
    Animated<Rect> r({0,0,10,20});
    r.animateTo({5,10,20,30}, {.duration=0});
    assert(!r.running() && r.value().x == 5);
    TabTransition transition;
    transition.curve = Animation::linear();
    assert(near(transition.interpolate({}, {8,0,0,0}, transition.duration*.25f).x, 2));
}

static void surfaces() {
    ElementContext ctx;
    DrawList out;
    GlassEffect effect;
    int painted = 0;
    effect.content = [&](auto&, auto&, Rect, ControlState){ ++painted; };
    effect.style.tintColor = Vec4{1,0,0,.4f};
    effect.style.effectIsInteractive = false;
    effect.style.cornerRadius = 12;
    effect.drawGroup(ctx, out, std::vector<Rect>(10, {0,0,100,16}), 19, {.hovered=true});
    assert(painted == 10 && out.glassMain.size() == 2);
    assert(out.glassMain[0].shapeCount == 8 && out.glassMain[1].shapeCount == 2);
    assert(out.glassMain[0].shapes[7].radius == 8 && out.glassMain[1].tintColor.w == .4f);
    assert(out.glassMain[0].mergeSmoothness == 19 && out.glassMain[0].hoverAmount == 0);
    effect.identity = true;
    effect.draw(ctx, out, {0,0,40,40});
    assert(painted == 11 && out.glassMain.size() == 2);
    std::vector<GlassShapeGPU> shapes(17, {20,20,20,20,20,1,1,1});
    shapes.back().cx = 100;
    drawMorphContainer(ctx, out, shapes, 4, GlassVariant::Clear);
    assert(out.glassMain.size() == 5 && out.glassMain.back().shapes[0].cx == 100);
    PopoverMenu pop;
    pop.style.revealCurve = Animation::linear();
    pop.style.revealDuration = 1;
    pop.addItem("Action", 1);
    pop.open({200,30},600,500);
    pop.tick(.5f);
    pop.draw(ctx, out);
    assert(near(out.glassOverlay.at(0).shapes[0].hx, 66));
}

static InputEvent pointer(InputEvent::Type type, float x, float y) {
    auto e = InputEvent::signal(type);
    e.x = x;
    e.y = y;
    return e;
}

static void button() {
    int clicks = 0;
    GlassButton button;
    button.config.label = "Run";
    button.config.onClick = [&] { ++clicks; };
    button.frame = {0,0,120,0};
    button.hitTest = [](Rect r, Vec2 p){ return r.inset(4).contains(p); };
    button.resolveStyle = [](auto& config, ControlState state) {
        if (state.pressed) config.fontSize = 17;
    };
    assert(!button.input(pointer(InputEvent::MouseDown,1,1)));
    assert(button.input(pointer(InputEvent::MouseDown,10,10)));
    DrawList out;
    button.draw({},out);
    assert(out.texts.at(0).sizePt == 17 && out.glassMain.at(0).pressAmount == 1);
    assert(button.input(pointer(InputEvent::MouseMove,130,10)) && !button.state().pressed);
    assert(button.input(pointer(InputEvent::MouseMove,10,10)) && button.state().pressed);
    button.input(InputEvent::signal(InputEvent::FocusLost));
    assert(!button.input(pointer(InputEvent::MouseUp,10,10)) && !clicks && !button.state().focused);
    button.input(pointer(InputEvent::MouseDown,10,10));
    button.input(pointer(InputEvent::MouseUp,140,10));
    assert(!clicks);
    button.input(pointer(InputEvent::MouseDown,10,10));
    button.input(pointer(InputEvent::MouseUp,10,10));
    auto e = InputEvent::signal(InputEvent::KeyDown);
    e.keyCode = KeyCode::Return;
    assert(button.input(e) && clicks == 2);
    button.setEnabled(false);
    assert(!button.performClick() && !button.input(e));
    button.drawLabel = [](auto&, auto&, Rect, ControlState state){ assert(!state.enabled); };
    button.draw({},out);
    assert(out.texts.size() == 1);
}
static void buttonModes() {
    using B = GlassButton;
    B b;
    b.frame = {0,0,120,60};
    b.behavior = B::Behavior::Toggle;
    b.allowsMixedState = true;
    b.mixedTitle = "Some";
    b.alternateTitle = "All";
    b.alternateImage = "sf:checkmark";
    b.imagePosition = B::ImagePosition::Above;
    b.keyEquivalent = {.key='b', .cmd=true};
    int clicks = 0, changes = 0;
    b.config.onClick = [&] { ++clicks; };
    b.onChange = [&](B::Value v) { assert(b.value() == v); ++changes; };
    auto e = InputEvent::signal(InputEvent::KeyDown);
    e.ch = 'B';
    assert(!b.performKeyEquivalent(e));
    e.cmd = true;
    assert(b.input(e) && b.value() == B::Value::Mixed);
    DrawList out;
    b.draw({},out);
    assert(out.texts.at(0).text == "Some");
    assert(b.input(e) && b.state().selected);
    b.backgroundColor = Vec4::hex(0xffffff);
    b.borderColor = Vec4::hex(0);
    out.clear();
    b.draw({},out);
    assert(out.glassMain.empty() && out.uiMainRects.at(0).borderWidth == 1);
    assert(out.texts.at(1).text == "All" && out.texts[0].y < out.texts[1].y);
    b.behavior = B::Behavior::Radio;
    assert(b.performClick() && b.state().selected && changes == 2 && clicks == 3);
    b.behavior = B::Behavior::Momentary;
    b.continuous = true;
    b.repeatDelay = .5f;
    b.repeatInterval = .25f;
    b.transparent = true;
    out.clear();
    b.draw({},out);
    assert(out.texts.empty() && out.uiMainRects.empty());
    assert(b.input(pointer(InputEvent::MouseDown,10,10)));
    b.tick(.25f);
    assert(clicks == 3);
    b.tick(.25f);
    b.tick(.25f);
    assert(clicks == 5);
    assert(b.input(pointer(InputEvent::MouseUp,10,10)) && clicks == 5);
    assert(b.input(pointer(InputEvent::MouseDown,10,10)));
    b.blur();
    b.tick(1);
    assert(clicks == 5);
}
static void classicGlassButtonTouchDownAndDrag() {
    GlassButton b;
    b.dragStretchStyle = DragStretchStyle::Classic;
    b.frame = {40, 40, 140, 32};
    b.overlay = true;
    b.config.label = "Set to Current Page";
    int clicks = 0;
    b.config.onClick = [&] { ++clicks; };

    ElementContext ctx;
    ctx.vpW = 400; ctx.vpH = 240;

    // 1. Touch down captures, presses, and scales down subtly
    assert(b.input(pointer(InputEvent::MouseDown, 90, 56)));
    b.tick(0.05f);
    DrawList out;
    b.draw(ctx, out);
    assert(out.glassMain.empty() && out.glassOverlay.size() == 1);
    assert(out.texts.size() == 1 && out.texts[0].tier == 2);
    assert(out.glassOverlay[0].pressAmount > 0.2f);
    assert(out.glassOverlay[0].shapes[0].scale < 0.995f);

    // 2. Drag horizontally while held inside -> rubber-band travel & gelatinous stretchX > 1
    assert(b.input(pointer(InputEvent::MouseMove, 125, 56)));
    for (int i = 0; i < 6; ++i) b.tick(0.016f);
    out.clear();
    b.draw(ctx, out);
    assert(out.glassOverlay[0].shapes[0].cx > b.frame.center().x + 1.0f);
    assert(out.glassOverlay[0].shapes[0].stretchX > 1.01f);
    assert(out.glassOverlay[0].shapes[0].stretchY < 1.0f);

    // 3. Dragging outside disarms the action but keeps following the captured pointer.
    auto settledShape = [&] {
        for (int i = 0; i < 50; ++i) b.tick(.016f);
        out.clear();
        b.draw(ctx, out);
        return out.glassOverlay.at(0).shapes[0];
    };
    assert(b.input(pointer(InputEvent::MouseMove, 185, 56)));
    const auto justOutside = settledShape();
    assert(justOutside.cx > b.frame.center().x && justOutside.stretchX > 1.f);
    assert(out.glassOverlay[0].pressAmount > .99f);
    float right = justOutside.cx + justOutside.hx * justOutside.scale * justOutside.stretchX;
    assert(near(out.glassOverlay[0].pointerX, std::min(185.f, right)) && near(out.glassOverlay[0].pointerY, 56));
    assert(b.input(pointer(InputEvent::MouseMove, 260, 56)));
    assert(!b.state().pressed);
    const auto farther = settledShape();
    assert(farther.cx > justOutside.cx && farther.stretchX > justOutside.stretchX);
    assert(farther.cx <= b.frame.center().x + 4.5f && farther.stretchX <= 1.06f);
    assert(b.input(pointer(InputEvent::MouseMove, 90, 130)));
    const auto below = settledShape();
    assert(below.cy > b.frame.center().y && below.stretchY > 1.f && below.stretchX < 1.f);
    assert(near(out.glassOverlay[0].pointerX, 90));
    assert(near(out.glassOverlay[0].pointerY, below.cy + below.hy * below.scale * below.stretchY));
    assert(b.input(pointer(InputEvent::MouseUp, 90, 130)));
    b.tick(.016f);
    out.clear();
    b.draw(ctx, out);
    assert(out.glassOverlay[0].pressAmount > 0 && near(out.glassOverlay[0].pointerX, 90));
    const auto released = settledShape();
    assert(near(released.cy, b.frame.center().y) && near(released.stretchY, 1.f));
    assert(clicks == 0);

    // 4. Touch down -> drag out -> drag back inside -> MouseUp commits once
    assert(b.input(pointer(InputEvent::MouseDown, 90, 56)));
    assert(b.input(pointer(InputEvent::MouseMove, 130, 88)));
    assert(!b.state().pressed);
    const auto diagonal = settledShape();
    assert(near(out.glassOverlay[0].pointerX, 130));
    assert(near(out.glassOverlay[0].pointerY, diagonal.cy + diagonal.hy * diagonal.scale * diagonal.stretchY));
    assert(b.input(pointer(InputEvent::MouseMove, 100, 56)));
    assert(b.state().pressed);
    settledShape();
    assert(near(out.glassOverlay[0].pointerX, 100) && near(out.glassOverlay[0].pointerY, 56));
    assert(b.input(pointer(InputEvent::MouseUp, 100, 56)));
    assert(clicks == 1);

    // 5. Reduced motion suppresses elastic offset/stretch while keeping press highlight
    assert(b.input(pointer(InputEvent::MouseDown, 90, 56)));
    assert(b.input(pointer(InputEvent::MouseMove, 130, 56)));
    b.tick(0.05f, true);
    out.clear();
    b.draw(ctx, out);
    assert(near(out.glassOverlay[0].shapes[0].cx, b.frame.center().x));
    assert(near(out.glassOverlay[0].shapes[0].stretchX, 1.0f));
    assert(out.glassOverlay[0].pressAmount > 0.9f);
    b.input(pointer(InputEvent::Cancel, 130, 56));

    b.nativeGlassCapsule = true;
    assert(b.input(pointer(InputEvent::MouseDown, 90, 56)));
    assert(b.input(pointer(InputEvent::MouseMove, 10, 56)));
    assert(settledShape().cx < b.frame.center().x);
    b.input(pointer(InputEvent::FocusLost, 10, 56));
    assert(near(settledShape().cx, b.frame.center().x));
    assert(!b.input(pointer(InputEvent::MouseUp, 90, 56)) && clicks == 1);

    // 6. Stateless drawGlassButton automatically detects ctx.pointerDown press shine & scale
    out.clear();
    ctx.mouse = {100, 56};
    ctx.pointerDown = true;
    drawGlassButton(ctx, out, {40, 40, 140, 24}, "Manage", {}, GlassVariant::ControlPill, {}, Vec4::hex(0), {}, true);
    assert(out.glassOverlay.size() == 1);
    assert(out.glassOverlay[0].pressAmount == 1.0f);
    assert(out.glassOverlay[0].shapes[0].scale < 0.99f);
    assert(out.glassTopLens.size() == 1 && out.glassTopLens[0].lensContentScale == .89f);
    assert(out.texts[0].drawScale < 0.99f);
}

static void roundShineCapture() {
    using E = InputEvent;
    GlassButton key;
    key.frame = {40, 40, 80, 80};
    key.hitTest = [](Rect r, Vec2 p) {
        auto d = p - r.center();
        return std::hypot(d.x, d.y) <= r.w / 2;
    };
    int clicks = 0;
    key.config.onClick = [&] { ++clicks; };
    assert(key.input(pointer(E::MouseDown, 80, 80)));
    for (bool reduced : {false, true}) {
        for (auto p : {Vec2{200, 80}, Vec2{160, 200}, Vec2{-30, 120}, Vec2{80, -70}}) {
            assert(key.input(pointer(E::MouseMove, p.x, p.y)));
            for (int i = 0; i < 45; ++i) key.tick(.016f, reduced);
            DrawList out;
            key.draw({.reducedMotion=reduced}, out);
            const auto& g = out.glassMain.at(0);
            const auto& s = g.shapes[0];
            float dx = g.pointerX - s.cx, dy = g.pointerY - s.cy;
            assert(g.pressAmount > .99f && !key.state().pressed);
            assert(out.glassTopLens.size() == (reduced ? 0u : 1u));
            if (!reduced) {
                const auto& lens = out.glassTopLens.front();
                assert(lens.lensContentScale == .89f && lens.lensAxisScale == 1);
                assert(lens.shapes[0].cx == s.cx && lens.shapes[0].cy == s.cy);
                assert(near(lens.refractionHeight, .102f * 2 * s.hy * s.scale));
            }
            assert(near(std::hypot(dx/(s.hx*s.stretchX), dy/(s.hy*s.stretchY)), s.scale));
            assert(dx*(p.x-s.cx) + dy*(p.y-s.cy) > 0);
        }
    }
    assert(key.input(pointer(E::MouseUp, 80, -70)) && clicks == 0);
}

static void liquidDrag() {
    using E = InputEvent;
    ElementContext ctx;
    ctx.showButtonFocusRings = false;
    GlassButton b;
    b.frame = {86,86,28,28};
    b.config.label = "+";
    DrawList out;
    auto draw = [&] {
        out.clear();
        b.draw(ctx,out);
        return out.glassMain.at(0).shapes[0];
    };
    auto settle = [&](float x, float y) {
        assert(b.input(pointer(E::MouseMove,x,y)));
        for (int i = 0; i < 120; ++i) b.tick(1.f/120);
        assert(!b.needsAnimation());
        return draw();
    };
    assert(b.input(pointer(E::MouseDown,100,100)));
    assert(draw().scale > 1); // Hosts can draw before their first tick.
    const auto held = settle(100,100);
    assert(near(held.scale,1.2f) && near(held.stretchX,1) && near(held.stretchY,1));
    const auto right = settle(320,100);
    assert(right.cx > 109 && right.cx <= 110 && near(right.cy,100));
    assert(right.stretchX > 1.14f && right.stretchY < .92f);
    auto label = out.texts.at(0);
    assert(near(label.drawScale,right.scale * right.stretchX));
    assert(near(label.drawScaleY,right.scale * right.stretchY));
    assert(near(label.x,right.cx) && near(label.y,right.cy));
    assert(near(label.clipRect.z,b.frame.w * label.drawScale));
    const auto above = settle(100,-120);
    assert(near(100-above.cy,right.cx-100) && near(above.stretchY,right.stretchX));
    assert(near(above.stretchX,right.stretchY));
    const auto diagonal = settle(-200,-200);
    assert(near(diagonal.stretchX,diagonal.stretchY));
    assert(std::hypot(diagonal.cx-100,diagonal.cy-100) <= 10.001f);
    assert(near(settle(100,100).stretchX,1));
    b.nativeGlassCapsule = true;
    assert(settle(250,100).scale > 1);
    b.tick(.01f,true);
    assert(near(draw().scale,1) && near(draw().cx,100));
    b.interactiveMotion = false;
    assert(near(settle(250,100).scale,1) && near(draw().stretchX,1));
    b.interactiveMotion = true;
    b.config.glass.effectIsInteractive = false;
    assert(near(draw().scale,1) && near(out.glassMain[0].pressAmount,0));
    b.input(pointer(E::Cancel,250,100));

    InteractiveGlass row;
    row.frame = {20,60,400,28};
    row.effect.clip = {20,55,400,50};
    const uint8_t px[4] = {255,255,255,255};
    auto icon = Image::fromPixels(1,1,px);
    row.effect.content = [&](const auto& c, DrawList& list, Rect r, ControlState) {
        putTextCmd(c,list,"Read",r.x+20,r.center().y,12,FontWeight::Medium,{},0,1,
                   {r.x,r.y,r.w,r.h});
        list.uiMainRects.push_back(makeRectCmd(c,r.inset(2),8,{}));
        list.drawImage(icon,{r.center().x-10,r.center().y-5,20,10});
    };
    assert(row.input(pointer(E::MouseDown,220,74)));
    assert(row.input(pointer(E::MouseMove,500,74)));
    for (int i=0; i<80; ++i) row.tick(.016f);
    out.clear();
    putTextCmd(ctx,out,"Other",10,10,12,FontWeight::Medium,{});
    row.draw(ctx,out);
    const auto& g = out.glassMain.at(0).shapes[0];
    const float sx = g.scale*g.stretchX, sy = g.scale*g.stretchY;
    assert(sx > 1 && sx < 1.04f && sy < 1);
    assert(near(out.texts[0].x,10) && out.texts[0].snapToPixels);
    assert(near(out.texts[1].x,g.cx-180*sx) && near(out.texts[1].drawScaleY,sy));
    assert(out.texts[1].clipRect.x >= 20 && out.texts[1].clipRect.x+out.texts[1].clipRect.z <= 420);
    assert(near(out.uiMainRects[0].w,396*sx));
    assert(near(out.images[0].frame.w,10*sx) && near(out.images[0].frame.h,10*sy));
    assert(out.images[0].style.scale == ImageScale::Stretch);
    row.input(pointer(E::FocusLost,0,0));
    for (int i=0; i<80; ++i) row.tick(.016f);
    assert(!row.needsAnimation());
    out.clear();
    row.draw(ctx,out);
    assert(near(out.glassMain[0].shapes[0].scale,1) && near(out.texts[0].x,40));
}

void pushButtonAndAnimatedCheckbox() {
    ElementContext ctx{};
    ctx.windowActive = true;
    ctx.darkMode = false;
    auto pointer = [](InputEvent::Type t, float x, float y) {
        InputEvent e{};
        e.type = t; e.x = x; e.y = y;
        return e;
    };

    // 1. Standard content-area PushButton: 6 pt corners, steady on hover, press and drag-out tracking.
    PushButton pb;
    pb.frame = {20, 20, 100, 24};
    pb.label = "Revoke All";
    int clicks = 0;
    pb.onClick = [&] { ++clicks; };

    DrawList idleOut, hoverOut, pressOut;
    pb.draw(ctx, idleOut);
    assert(idleOut.uiMainRects.size() == 1);
    assert(near(idleOut.uiMainRects[0].radius, 6.f));
    assert(idleOut.uiMainRects[0].borderWidth == 0.f);

    pb.input(pointer(InputEvent::MouseMove, 60, 32));
    pb.draw(ctx, hoverOut);
    assert(near(hoverOut.uiMainRects[0].fillColor.w, idleOut.uiMainRects[0].fillColor.w)); // Steady on hover

    assert(pb.input(pointer(InputEvent::MouseDown, 60, 32)));
    pb.draw(ctx, pressOut);
    assert(pressOut.uiMainRects[0].fillColor.w > idleOut.uiMainRects[0].fillColor.w + 0.04f); // Darkens on press
    assert(pressOut.texts[0].color.w < idleOut.texts[0].color.w); // Subtle label dim

    // Drag outside disarms press; release outside does not trigger onClick.
    assert(pb.input(pointer(InputEvent::MouseMove, 200, 32)));
    assert(!pb.state().pressed);
    assert(pb.input(pointer(InputEvent::MouseUp, 200, 32)));
    assert(clicks == 0);

    // Click inside triggers onClick.
    assert(pb.input(pointer(InputEvent::MouseDown, 60, 32)));
    assert(pb.input(pointer(InputEvent::MouseUp, 60, 32)));
    assert(clicks == 1);

    // 2. Checkbox: visible unchecked border/fill on white + optional check/uncheck transition animation.
    Checkbox cb;
    cb.frame = {20, 60, 180, 22};
    cb.label = "Show Favorites";
    cb.config.animate = true;
    cb.config.animationDuration = 0.20f;
    DrawList cbOut;
    cb.draw(ctx, cbOut);
    assert(cbOut.uiMainRects.size() == 1);
    assert(cbOut.uiMainRects[0].fillColor.w >= 0.05f && cbOut.uiMainRects[0].borderColor.w >= 0.24f);

    cb.setChecked(true);
    assert(cb.animationProgress() == 0.f);
    cb.tick(0.10f);
    assert(cb.animationProgress() > 0.45f && cb.animationProgress() < 0.55f);
    cbOut.clear();
    cb.draw(ctx, cbOut);
    assert(cbOut.texts.size() == 2); // checkmark + label
    assert(cbOut.texts[0].drawScale > 0.55f && cbOut.texts[0].drawScale < 0.99f); // animated scale
    cb.tick(0.15f);
    assert(near(cb.animationProgress(), 1.f));
    cb.setChecked(false);
    cb.tick(0.10f);
    assert(cb.animationProgress() > 0.45f && cb.animationProgress() < 0.55f);
}
int main() { motion(); surfaces(); button(); buttonModes(); classicGlassButtonTouchDownAndDrag(); roundShineCapture(); liquidDrag(); pushButtonAndAnimatedCheckbox(); }
