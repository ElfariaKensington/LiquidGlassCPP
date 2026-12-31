#include "elements.hpp"
#include <cassert>
using namespace lg;
static void presentation() {
    ElementContext ctx;
    DrawList out;
    ModalSheet sheet;
    sheet.content=[](const ElementContext& c, DrawList& list, Rect r, ControlState) {
        auto colors=themeFor(c);
        drawCheckbox(c,list,colors,r.x,r.y,true,"Check",{},nullptr,{},false,true);
        drawRadioButton(c,list,colors,r.x,r.y+28,true,"Choice",{},nullptr,{},true);
        PopUpButton picker;
        picker.overlay=true;
        picker.frame={r.x,r.y+56,120,25};
        picker.addItem("Default",1);
        picker.setValue(1);
        picker.draw(c,list);
    };
    int closes=0;
    sheet.onDismiss=[&]{++closes;};
    sheet.open();
    sheet.draw(ctx,out);
    assert(out.glassOverlay.size()==1 && out.uiMainRects.empty() && !out.uiOverlayRects.empty());
    assert(out.texts.size()>=5);
    for (auto& text : out.texts) assert(text.tier==2);
    assert(sheet.input(InputEvent::signal(InputEvent::MouseDown)));
    assert(!sheet.input(InputEvent::signal(InputEvent::FocusLost)));
    auto escape=InputEvent::signal(InputEvent::KeyDown);
    escape.keyCode=KeyCode::Escape;
    sheet.shouldDismiss=[] { return false; };
    assert(sheet.input(escape) && sheet.isOpen());
    sheet.shouldDismiss={};
    assert(sheet.input(escape) && !sheet.isOpen() && closes==1);
    assert(!sheet.input(escape));
    View root;
    for (int i=0;i<3;++i) root.add(View{});
    GridLayout grid{.columns=2,.rowHeight=36,.columnGap=10,.rowGap=4};
    root.layout=grid;
    auto slots=layoutViews(root,{0,0,210,90},true);
    assert(slots[0].x==110 && slots[1].x==0 && slots[2].y==40);
    assert(grid.contentHeight(210,3)==76);
}

static void alerts() {
    AlertPresenter alert;
    AlertOptions options;
    options.headline="Remove item?"; options.informativeText="This action removes an item.";
    options.severity=AlertSeverity::Critical;
    options.actions={{7,"Remove",AlertActionRole::Destructive},{8,"Cancel",AlertActionRole::Cancel}};
    options.defaultActionID=8;
    int completions=0; AlertResult result;
    auto completed=[&](AlertResult response){++completions;result=std::move(response);assert(!alert.isOpen());};
    assert(alert.present(options,completed) && !alert.present(options,completed));
    auto enter=InputEvent::signal(InputEvent::KeyDown); enter.keyCode=KeyCode::Return;
    assert(alert.input(enter) && completions==1 && result.kind==AlertResultKind::Cancelled && result.actionID==8);
    assert(!alert.input(enter) && !alert.dismiss());
    options.defaultActionID=7;
    assert(alert.present(options,completed));
    assert(alert.input(enter) && completions==2 && result.kind==AlertResultKind::Action && result.actionID==7);
    options.prompt=AlertPrompt{"Name","Enter a name",true};
    options.suppression=AlertSuppression{"Remember this choice",false};
    assert(alert.present(options,completed));
    auto key=InputEvent::signal(InputEvent::KeyDown);key.keyCode=KeyCode::Tab;
    assert(alert.input(key)); key.keyCode=0;key.ch=' ';
    assert(alert.input(key) && alert.suppressionChecked());
    assert(alert.input(enter) && result.suppressionChecked && result.promptText=="Name" && result.actionID==7);
    assert(completions==3);
    assert(alert.present(options,completed) && alert.setActionEnabled(7,false));
    assert(alert.input(enter) && result.actionID==8 && result.kind==AlertResultKind::Cancelled);
    options.actions.push_back(options.actions[0]);
    assert(!alert.present(options,completed));
    AlertOptions normal; normal.headline="Information";
    assert(alert.present(normal,[&](AlertResult first){assert(first.actionID==1);assert(alert.present(normal,completed));}));
    assert(alert.input(enter) && alert.isOpen());
    auto escape=InputEvent::signal(InputEvent::KeyDown);escape.keyCode=KeyCode::Escape;
    assert(alert.input(escape) && !alert.isOpen() && result.kind==AlertResultKind::Cancelled && !result.actionID);

    // Right-click (ContextMenu) inside ModalSheet / AlertPresenter is consumed; outside dismisses when enabled.
    ModalSheet sheet;
    sheet.size = {240, 140};
    sheet.dismissOnOutsideClick = true;
    sheet.open();
    DrawList dl;
    ElementContext ctx{};
    ctx.vpW = 600; ctx.vpH = 400;
    sheet.draw(ctx, dl);
    InputEvent rc{};
    rc.type = InputEvent::ContextMenu;
    rc.x = sheet.frame().center().x; rc.y = sheet.frame().center().y;
    assert(sheet.input(rc) && sheet.isOpen());
    rc.x = 5; rc.y = 5;
    assert(sheet.input(rc) && !sheet.isOpen());

    AlertOptions dismissible;
    dismissible.headline = "Notice";
    dismissible.dismissOnOutsideClick = true;
    assert(alert.present(dismissible, completed));
    rc.x = 300; rc.y = 200;
    assert(alert.input(rc) && alert.isOpen());
    alert.dismiss();
}

static InputEvent pointerEvent(InputEvent::Type type, float x, float y) {
    InputEvent e{};
    e.type = type;
    e.x = x;
    e.y = y;
    return e;
}

static void elasticDrag() {
    Renderer renderer;
    ElementContext ctx{};
    ctx.vpW = 800;
    ctx.vpH = 600;
    ctx.time = 1.0f;

    // Panel contact lifts within the configured budget. Classic retains
    // the original independent springs and starts at unit scale.
    {
        ElasticPanelDrag drag;
        ElasticPanelMotion cfg;
        drag.onPointerDown({0,0}, cfg);
        assert(drag.animating() && drag.targetStretch(cfg).x > 1.f);
        drag.onPointerMove({500,500}, cfg);
        const auto diagonal = drag.targetOffset(cfg);
        assert(std::hypot(diagonal.x / cfg.maxOffset.x, diagonal.y / cfg.maxOffset.y) < 1.f);
        cfg.maxOffset.x = 0;
        assert(drag.targetOffset(cfg).x == 0 && drag.targetOffset(cfg).y > 0);
        drag.reset();
        cfg = {};
        cfg.dragStretchStyle = DragStretchStyle::Classic;
        drag.onPointerDown({0,0}, cfg);
        assert(!drag.animating() && drag.targetStretch(cfg).x == 1.f);
        drag.onPointerMove({500,500}, cfg);
        assert(drag.targetOffset(cfg).x > diagonal.x && drag.targetOffset(cfg).y > diagonal.y);
    }

    // 1. AlertPresenter: drag right stretches X, squashes Y, shifts glass + buttons + text, bounces on release.
    {
        AlertPresenter alert;
        AlertOptions opts;
        opts.headline = "Delete profile?";
        opts.informativeText = "This removes local history and site data.";
        opts.actions = {{1, "Delete", AlertActionRole::Destructive}, {2, "Cancel", AlertActionRole::Cancel}};
        int fired = 0;
        assert(alert.present(opts, [&](AlertResult r) { fired = r.actionID.value_or(-1); }));

        // Settle open animation.
        DrawList rest;
        alert.draw(ctx, rest, renderer);
        ctx.time += 0.30f;
        rest.clear();
        alert.draw(ctx, rest, renderer);
        assert(!alert.isAnimating());
        const Rect restFrame = alert.frame();
        const Rect restBtn = alert.actionFrame(1);
        assert(rest.glassOverlay.size() == 1);
        const float restCx = rest.glassOverlay[0].shapes[0].cx;
        const float restCy = rest.glassOverlay[0].shapes[0].cy;
        assert(std::abs(rest.glassOverlay[0].shapes[0].stretchX - 1.f) < 1e-4f);
        assert(std::abs(rest.glassOverlay[0].shapes[0].stretchY - 1.f) < 1e-4f);
        assert(rest.uiOverlayRects.size() >= 2); // dimmer + buttons
        const Rect restDimmer{rest.uiOverlayRects[0].x, rest.uiOverlayRects[0].y,
                              rest.uiOverlayRects[0].w, rest.uiOverlayRects[0].h};
        const float restBtnDrawW = rest.uiOverlayRects[1].w;

        // Grab non-control area (top-left inside alert body) and drag far right (outside frame).
        const Vec2 grab{restFrame.x + 28.f, restFrame.y + 28.f};
        assert(alert.input(pointerEvent(InputEvent::MouseDown, grab.x, grab.y)));
        assert(alert.input(pointerEvent(InputEvent::MouseMove, grab.x + 240.f, grab.y)));
        assert(alert.isAnimating());

        DrawList dragged;
        for (int i = 0; i < 20; ++i) {
            ctx.time += 1.f / 60.f;
            dragged.clear();
            alert.draw(ctx, dragged, renderer);
        }
        // Resting hit-test bounds remain anchored while visual commands stretch & shift.
        assert(alert.frame().x == restFrame.x && alert.frame().y == restFrame.y);
        assert(alert.actionFrame(1).x == restBtn.x && alert.actionFrame(1).y == restBtn.y);
        assert(alert.dragOffset().x > 2.5f && std::abs(alert.dragOffset().y) < 0.2f);
        assert(alert.dragStretch().x > 1.012f && alert.dragStretch().y < 0.992f);
        const auto& g = dragged.glassOverlay[0].shapes[0];
        assert(g.cx > restCx + 2.5f);
        assert(g.stretchX > 1.012f && g.stretchY < 0.992f);
        // Full-window dimmer stays stationary; buttons and text transform with the surface.
        assert(dragged.uiOverlayRects[0].x == restDimmer.x && dragged.uiOverlayRects[0].w == restDimmer.w);
        assert(dragged.uiOverlayRects[1].w > restBtnDrawW * 1.01f);
        assert(!dragged.texts.empty() && dragged.texts[0].drawScale > 1.01f && dragged.texts[0].drawScaleY < 0.992f);

        // Release outside frame: must not fire any button and must overshoot negatively before settling.
        assert(alert.input(pointerEvent(InputEvent::MouseUp, grab.x + 240.f, grab.y)));
        assert(fired == 0 && alert.isOpen() && alert.isAnimating());
        float minOffsetX = 100.f;
        float maxStretchY = 0.f;
        for (int i = 0; i < 90; ++i) {
            ctx.time += 1.f / 60.f;
            dragged.clear();
            alert.draw(ctx, dragged, renderer);
            minOffsetX = std::min(minOffsetX, alert.dragOffset().x);
            maxStretchY = std::max(maxStretchY, alert.dragStretch().y);
        }
        assert(minOffsetX < -0.10f && minOffsetX > -0.8f); // crisp single rebound without excessive bounce
        assert(maxStretchY > 1.0003f); // subtle perpendicular rebound overshoot
        assert(!alert.isAnimating());
        assert(std::abs(alert.dragOffset().x) < 1e-3f && std::abs(alert.dragStretch().x - 1.f) < 1e-3f);

        // Vertical drag stretches Y and squashes X.
        assert(alert.input(pointerEvent(InputEvent::MouseDown, grab.x, grab.y)));
        assert(alert.input(pointerEvent(InputEvent::MouseMove, grab.x, grab.y + 180.f)));
        for (int i = 0; i < 18; ++i) {
            ctx.time += 1.f / 60.f;
            dragged.clear();
            alert.draw(ctx, dragged, renderer);
        }
        assert(alert.dragOffset().y > 1.8f);
        assert(alert.dragStretch().y > 1.01f && alert.dragStretch().x < 0.994f);
        assert(dragged.glassOverlay[0].shapes[0].cy > restCy + 1.8f);

        // FocusLost cancels capture and returns cleanly to rest.
        assert(!alert.input(InputEvent::signal(InputEvent::FocusLost)));
        for (int i = 0; i < 90; ++i) {
            ctx.time += 1.f / 60.f;
            dragged.clear();
            alert.draw(ctx, dragged, renderer);
        }
        assert(!alert.isAnimating() && std::abs(alert.dragOffset().y) < 1e-3f);

        // Reduced motion disables drag stretch immediately.
        ctx.reducedMotion = true;
        assert(alert.input(pointerEvent(InputEvent::MouseDown, grab.x, grab.y)));
        assert(alert.input(pointerEvent(InputEvent::MouseMove, grab.x + 200.f, grab.y)));
        ctx.time += 1.f / 60.f;
        dragged.clear();
        alert.draw(ctx, dragged, renderer);
        assert(std::abs(alert.dragOffset().x) < 1e-4f && std::abs(alert.dragStretch().x - 1.f) < 1e-4f);
        assert(alert.input(pointerEvent(InputEvent::MouseUp, grab.x + 200.f, grab.y)));
        ctx.reducedMotion = false;

        // Dragging a button stretches its parent and child, without moving hit targets.
        const Vec2 start=restBtn.center();
        for (const auto delta : {Vec2{220,0},Vec2{0,-180}}) {
            assert(alert.input(pointerEvent(InputEvent::MouseDown,start.x,start.y)));
            alert.tick(.1f);
            assert(alert.dragStretch().x==1 && alert.dragStretch().y==1);
            assert(alert.input(pointerEvent(InputEvent::MouseMove,start.x+delta.x,start.y+delta.y)));
            for (int i=0;i<30;++i) alert.tick(1.f/60);
            dragged.clear();
            alert.draw(ctx,dragged,renderer);
            const auto stretch=alert.dragStretch();
            assert(delta.x ? stretch.x>1.01f : stretch.y>1.01f);
            assert(dragged.glassOverlay[0].shapes[0].stretchX==stretch.x);
            assert(dragged.uiOverlayRects[0].w==restDimmer.w);
            assert(alert.actionFrame(1)==restBtn && alert.frame()==restFrame);
            if (delta.x) assert(dragged.uiOverlayRects[1].w>restBtnDrawW*stretch.x);
            assert(alert.input(pointerEvent(InputEvent::MouseUp,start.x+delta.x,start.y+delta.y)));
            assert(alert.isOpen() && fired==0);
            for (int i=0;i<120;++i) alert.tick(1.f/60);
            assert(!alert.isAnimating() && std::abs(alert.dragOffset().x)<.001f);
        }
        alert.input(pointerEvent(InputEvent::MouseDown,start.x,start.y));
        alert.input(pointerEvent(InputEvent::MouseMove,start.x+120,start.y));
        alert.tick(.1f,true);
        assert(alert.dragStretch().x==1 && alert.dragStretch().y==1);
        alert.input(InputEvent::signal(InputEvent::Cancel));
        // A short tap still activates the original action exactly once.
        assert(alert.input(pointerEvent(InputEvent::MouseDown, restBtn.center().x, restBtn.center().y)));
        assert(alert.input(pointerEvent(InputEvent::MouseMove, restBtn.center().x + 4.f, restBtn.center().y)));
        assert(alert.input(pointerEvent(InputEvent::MouseUp, restBtn.center().x + 4.f, restBtn.center().y)));
        assert(fired == 1 && !alert.isOpen());
    }

    // 2. ModalSheet: background drag stretches & bounces; consumed onInput does not hijack drag.
    {
        ModalSheet sheet;
        sheet.size = {320, 200};
        Rect childRect{};
        bool childConsumed = false;
        int moves=0, releases=0;
        sheet.content = [&](const ElementContext& c, DrawList& dl, Rect r, ControlState) {
            childRect = {r.x + 20.f, r.y + 20.f, 100.f, 28.f};
            dl.uiOverlayRects.push_back(makeRectCmd(c, childRect, 8.f, Vec4::hex(0x007aff)));
            putTextCmd(c, dl, "Sheet Action", childRect.center().x, childRect.center().y, 13.f,
                       FontWeight::Medium, Vec4::hex(0xffffff), 1, 2);
        };
        sheet.onInput = [&](const InputEvent& e) {
            if (e.type==InputEvent::MouseMove) ++moves;
            if (e.type==InputEvent::MouseUp) ++releases;
            if (e.type == InputEvent::MouseDown && childRect.contains({e.x, e.y})) {
                childConsumed = true;
                return true;
            }
            return false;
        };
        sheet.open();
        ctx.time = 2.0f;
        DrawList dl;
        sheet.draw(ctx, dl);
        ctx.time += 0.30f;
        dl.clear();
        sheet.draw(ctx, dl);
        assert(!sheet.animating());

        // A consumed press keeps child input ownership while the sheet follows.
        assert(sheet.input(pointerEvent(InputEvent::MouseDown, childRect.center().x, childRect.center().y)));
        assert(childConsumed && !sheet.animating());
        assert(sheet.input(pointerEvent(InputEvent::MouseMove, childRect.center().x + 180.f, childRect.center().y)));
        ctx.time += 0.10f;
        dl.clear();
        sheet.draw(ctx, dl);
        assert(sheet.dragOffset().x>2 && sheet.dragStretch().x>1.01f && moves==1);
        assert(sheet.input(pointerEvent(InputEvent::MouseUp, childRect.center().x + 180.f, childRect.center().y)));
        assert(releases==1);
        for (int i=0;i<120;++i) sheet.tick(1.f/60);
        assert(!sheet.animating());

        // Clicking empty sheet surface stretches and bounces on release.
        const Vec2 bg{sheet.frame().right() - 24.f, sheet.frame().bottom() - 24.f};
        assert(sheet.input(pointerEvent(InputEvent::MouseDown, bg.x, bg.y)));
        assert(sheet.animating());
        sheet.tick(.016f);
        assert(sheet.dragStretch().x > 1 && sheet.dragStretch().y > 1);
        assert(sheet.input(pointerEvent(InputEvent::MouseMove, bg.x - 200.f, bg.y)));
        assert(sheet.animating());
        for (int i = 0; i < 18; ++i) {
            ctx.time += 1.f / 60.f;
            dl.clear();
            sheet.draw(ctx, dl);
        }
        assert(sheet.dragOffset().x < -2.f);
        assert(sheet.dragStretch().x > 1.01f && sheet.dragStretch().y < 0.993f);
        assert(dl.glassOverlay.size() == 1 && dl.glassOverlay[0].shapes[0].stretchX > 1.01f);
        assert(dl.texts.size() == 1 && dl.texts[0].drawScale > 1.01f && dl.texts[0].drawScaleY < 0.993f);

        assert(sheet.input(pointerEvent(InputEvent::MouseUp, bg.x - 200.f, bg.y)));
        float maxOvershootX = -100.f;
        for (int i = 0; i < 90; ++i) {
            ctx.time += 1.f / 60.f;
            dl.clear();
            sheet.draw(ctx, dl);
            maxOvershootX = std::max(maxOvershootX, sheet.dragOffset().x);
        }
        assert(maxOvershootX > 0.08f && maxOvershootX < 0.8f);
        assert(!sheet.animating());

        // interactiveMotion = false disables drag physics.
        sheet.interactiveMotion = false;
        assert(sheet.input(pointerEvent(InputEvent::MouseDown, bg.x, bg.y)));
        assert(sheet.input(pointerEvent(InputEvent::MouseMove, bg.x + 200.f, bg.y)));
        ctx.time += 0.05f;
        dl.clear();
        sheet.draw(ctx, dl);
        assert(!sheet.animating() && std::abs(sheet.dragOffset().x) < 1e-4f);

        // Custom elasticMotion object attributes adjust stretch, travel, and rebound damping.
        sheet.interactiveMotion = true;
        sheet.elasticMotion.offsetGain = {0.06f, 0.06f};
        sheet.elasticMotion.maxOffset = {12.f, 10.f};
        sheet.elasticMotion.stretchGain = 0.0005f;
        sheet.elasticMotion.maxStretch = 0.08f;
        sheet.elasticMotion.squashCoupling = 0.5f;
        sheet.elasticMotion.releaseDamping = 1.0f; // critically damped: zero overshoot
        assert(sheet.input(pointerEvent(InputEvent::MouseDown, bg.x, bg.y)));
        assert(sheet.input(pointerEvent(InputEvent::MouseMove, bg.x + 240.f, bg.y)));
        for (int i = 0; i < 20; ++i) {
            ctx.time += 1.f / 60.f;
            dl.clear();
            sheet.draw(ctx, dl);
        }
        assert(sheet.dragOffset().x > 8.f);
        assert(sheet.dragStretch().x > 1.055f);
        assert(sheet.input(pointerEvent(InputEvent::MouseUp, bg.x + 240.f, bg.y)));
        float minOvershootX = 100.f;
        for (int i = 0; i < 90; ++i) {
            ctx.time += 1.f / 60.f;
            dl.clear();
            sheet.draw(ctx, dl);
            minOvershootX = std::min(minOvershootX, sheet.dragOffset().x);
        }
        assert(minOvershootX >= -0.05f); // critically damped avoids bounce-back
        assert(!sheet.animating());

        // Zero limits safely disable individual channels without NaN.
        sheet.elasticMotion.maxOffset = {0.f, 0.f};
        sheet.elasticMotion.maxStretch = 0.f;
        assert(sheet.input(pointerEvent(InputEvent::MouseDown, bg.x, bg.y)));
        assert(sheet.input(pointerEvent(InputEvent::MouseMove, bg.x + 200.f, bg.y + 200.f)));
        ctx.time += 1.f / 60.f;
        dl.clear();
        sheet.draw(ctx, dl);
        assert(std::isfinite(sheet.dragOffset().x) && std::abs(sheet.dragOffset().x) < 1e-4f);
        assert(std::isfinite(sheet.dragStretch().x) && std::abs(sheet.dragStretch().x - 1.f) < 1e-4f);
        assert(sheet.input(pointerEvent(InputEvent::MouseUp, bg.x + 200.f, bg.y + 200.f)));
    }

    // 3. AlertPresenter custom elasticMotion attributes override defaults.
    {
        AlertPresenter alert;
        AlertOptions opts;
        opts.headline = "Custom physics";
        opts.actions = {{1, "OK", AlertActionRole::Default}};
        alert.elasticMotion.maxOffset = {10.f, 9.f};
        alert.elasticMotion.offsetGain = {0.06f, 0.06f};
        alert.elasticMotion.maxStretch = 0.07f;
        alert.elasticMotion.stretchGain = 0.00045f;
        alert.elasticMotion.releaseDamping = 0.42f;
        assert(alert.present(opts, [](AlertResult) {}));
        DrawList dl;
        ctx.time = 5.0f;
        alert.draw(ctx, dl, renderer);
        ctx.time += 0.30f;
        dl.clear();
        alert.draw(ctx, dl, renderer);
        const Vec2 grab{alert.frame().x + 24.f, alert.frame().y + 24.f};
        assert(alert.input(pointerEvent(InputEvent::MouseDown, grab.x, grab.y)));
        assert(alert.input(pointerEvent(InputEvent::MouseMove, grab.x + 240.f, grab.y)));
        for (int i = 0; i < 20; ++i) {
            ctx.time += 1.f / 60.f;
            dl.clear();
            alert.draw(ctx, dl, renderer);
        }
        assert(alert.dragOffset().x > 7.f);
        assert(alert.dragStretch().x > 1.045f);
        assert(alert.input(pointerEvent(InputEvent::MouseUp, grab.x + 240.f, grab.y)));
        float minOvershoot = 100.f;
        for (int i = 0; i < 90; ++i) {
            ctx.time += 1.f / 60.f;
            dl.clear();
            alert.draw(ctx, dl, renderer);
            minOvershoot = std::min(minOvershoot, alert.dragOffset().x);
        }
        assert(minOvershoot < -1.0f); // lower releaseDamping produces stronger rebound
        assert(!alert.isAnimating());
    }
}

int main() { presentation(); alerts(); elasticDrag(); }
