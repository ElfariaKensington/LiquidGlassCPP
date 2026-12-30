#include "elements.hpp"
#include <cstdlib>

namespace {
using namespace lg;
using E = InputEvent;

void check(bool ok) {
    if (!ok) std::abort();
}

E pointer(E::Type type, float x) {
    E event = E::signal(type);
    event.x = x;
    event.y = 18;
    return event;
}

void drawingAndActivation() {
    ElementContext ctx;
    DrawList out;
    Tab tab;
    tab.frame = {0, 0, 200, 36};
    tab.draw(ctx, out);
    check(!tab.itemCount() && out.glassMain.size() == 1 && out.uiMainRects.empty());

    int clicks = 0, body = 0;
    std::string order;
    ControlState itemState;
    tab.style.contentInsetX = 10;
    tab.style.contentInsetY = 5;
    tab.style.spacing = 4;
    tab.style.drawBackground = [&](auto &, auto &, Rect r, ControlState s) {
        check(r.x == 2.5f && s.selected);
        order += 'b';
    };
    tab.style.drawOverlay = [&](auto &, auto &, Rect, ControlState) { order += 'o'; };
    tab.onSelect = [&] { ++body; };
    Tab::Item action;
    action.width = 20;
    action.edge = Tab::Edge::Trailing;
    action.hitTest = [](Rect r, Vec2 p) { return p.x > r.center().x; };
    action.drawWithState = [&](auto &, auto &, Rect, ControlState s) {
        itemState = s;
        order += 'i';
    };
    action.onClick = [&] { ++clicks; };
    tab.addItem(action);
    tab.addItem({0, [&](auto &, auto &, Rect) { order += 'l'; }, {}});
    Rect remaining = tab.itemRect(1);
    check(remaining.x == 10 && remaining.y == 5 && remaining.w == 156 && remaining.h == 26);
    check(tab.focusItem(0));
    check(tab.input(pointer(E::MouseDown, 185), ctx));
    DrawList styled;
    tab.draw(ctx, styled);
    check(order == "bilo" && styled.glassMain.empty() && styled.uiMainRects.size() == 1);
    check(itemState.selected && itemState.focused && itemState.hovered && itemState.pressed && itemState.enabled);
    check(tab.input(pointer(E::MouseMove, 175), ctx));
    tab.draw(ctx, styled);
    check(!itemState.hovered && !itemState.pressed);
    check(tab.input(pointer(E::MouseUp, 175), ctx) && !clicks && !body);
    check(tab.input(pointer(E::MouseDown, 175), ctx) && tab.state().pressed);
    check(tab.input(pointer(E::MouseUp, 175), ctx) && body == 1);

    E key = E::signal(E::KeyDown);
    key.ch = ' ';
    check(tab.input(key, ctx) && clicks == 1);
    tab.setItemEnabled(0, false);
    check(!tab.focusItem(0) && !tab.input(key, ctx));
    check(!tab.input(pointer(E::MouseDown, 185), ctx));
    tab.draw(ctx, styled);
    check(!itemState.enabled && !itemState.focused);
    tab.focus();
    key.ch = 0;
    key.keyCode = KeyCode::Return;
    check(tab.input(key, ctx) && body == 2);
    tab.setEnabled(false);
    check(!tab.state().enabled && !tab.state().focused && !tab.input(key, ctx));
}

void capture() {
    Tab tab;
    ElementContext ctx;
    tab.frame = {0, 0, 180, 36};
    ctx.windowActive = true;
    ctx.displayHeadroom = 2;
    check(tab.input(pointer(E::MouseDown, 40), ctx));
    check(tab.input(pointer(E::MouseMove, 190), ctx));
    auto far = pointer(E::MouseMove, 280);
    far.y = 80;
    check(tab.input(far, ctx));
    DrawList out;
    tab.draw(ctx, out);
    const auto& glass = out.glassMain.at(0);
    check(glass.pressAmount > 0 && glass.hdrPressShine > 0);
    check(glass.pointerX < 177.5f && glass.pointerY > 18);
    check(std::abs(std::hypot(glass.pointerX-162.5f, glass.pointerY-18) - 15) < .001f);
    tab.input(pointer(E::MouseUp, 280), ctx);
    Tab::Item item;
    std::vector<E::Type> events;
    item.onInput = [&](const E &e, Rect slot) {
        check(slot.w == 166);
        events.push_back(e.type);
        if (e.type == E::MouseUp) tab.clearItems();
    };
    item.onClick = [] { std::abort(); };
    tab.addItem(item);
    check(tab.focusItem(0));
    check(tab.input(E::signal(E::KeyDown), ctx));
    check(tab.input(pointer(E::MouseDown, 50), ctx));
    check(tab.input(pointer(E::MouseMove, 250), ctx));
    check(tab.input(pointer(E::MouseUp, 250), ctx));
    check(!tab.itemCount() && events == std::vector<E::Type>{E::KeyDown, E::MouseDown, E::MouseMove, E::MouseUp});
    tab.addItem(item);
    check(tab.input(pointer(E::MouseDown, 50), ctx));
    tab.setItemEnabled(0, false);
    check(events.back() == E::Cancel && !tab.input(pointer(E::MouseUp, 50), ctx));
    tab.setItemEnabled(0, true);
    check(tab.input(pointer(E::MouseDown, 50), ctx));
    check(tab.input(E::signal(E::FocusLost), ctx) && events.back() == E::FocusLost);
    check(!tab.input(pointer(E::MouseUp, 50), ctx));
}

void motion() {
    Tab tab;
    tab.transition.duration = 1;
    tab.transition.curve = [](float t) { return t * t; };
    tab.moveTo({100, 0, 200, 36});
    tab.tick(.5f);
    check(tab.frame.x == 25);
    tab.transition.sample = [](Rect a, Rect, float t) { return Rect{a.x + t, 0, 200, 36}; };
    tab.moveTo({200, 0, 200, 36});
    tab.tick(.5f);
    check(tab.frame.x == 25.5f);
    tab.tick(.5f);
    check(tab.frame.x == 200 && !tab.transition.running());
}

void dragResistanceAndPreview() {
    const Rect track{100, 8, 600, 36};
    const Rect home{400, 8, 200, 36};
    const Vec2 origin{500, 26};
    TabDrag drag;

    // 1. Anywhere inside [track.y, track.bottom()]: locked dead-flat vertically + slot-hold horizontal resistance.
    drag.update(track, {490, track.bottom() - 1.f});
    check(!drag.outside && !drag.preview);
    Rect f = drag.frame(home, track, origin, {490, track.bottom() - 1.f});
    check(std::abs(f.center().y - track.center().y) < 0.01f);
    check(std::abs(f.w - (home.w - 5)) < 0.01f);
    // 10pt drag from origin (500 -> 490) resists leaving home slot (< 6pt actual movement).
    float moved = std::abs(f.center().x - home.center().x);
    check(moved > 2.f && moved < 6.f);

    // 2. Pulling down past track edge (+30pt) within detachPadY (44pt): strongly resists leaving row.
    Vec2 pullingDown{500, track.bottom() + 30.f};
    drag.update(track, pullingDown);
    check(!drag.outside && !drag.preview);
    Rect resisted = drag.frame(home, track, origin, pullingDown);
    check(resisted.center().y > track.center().y + 0.5f && resisted.center().y < track.center().y + drag.maxRowPullY);
    check(std::abs(resisted.w - (home.w - 5)) < 0.01f);

    // trackPoint stays inside track vertically for stable horizontal reordering during resistance.
    Vec2 tp = drag.trackPoint(track, pullingDown);
    check(track.contains(tp) && std::abs(tp.x - pullingDown.x) < 0.01f);

    // targetSlot requires crossing neighbor midpoint plus hysteresis (prevents loose edge swaps).
    std::vector<Rect> slots = {{100, 8, 200, 36}, {300, 8, 200, 36}, {500, 8, 200, 36}};
    check(drag.targetSlot(slots, {210, 8, 200, 36}, 1) == 1); // edge at 210 > midpoint 200
    check(drag.targetSlot(slots, {194, 8, 200, 36}, 1) == 0); // edge at 194 < 200 - 4
    check(drag.targetSlot(slots, {390, 8, 200, 36}, 1) == 1); // right at 590 < midpoint 600
    check(drag.targetSlot(slots, {406, 8, 200, 36}, 1) == 2); // right at 606 > 600 + 4

    // 3. Crossing detachPadY: detaches AND enters preview IMMEDIATELY (no floating pill dead zone).
    Vec2 detachedPt{500, track.bottom() + drag.detachPadY + 2.f};
    drag.update(track, detachedPt);
    check(drag.outside && drag.preview);
    drag.tick(0.20f);
    check(drag.progress() == 1.f);
    Rect card = drag.frame(home, track, origin, detachedPt);
    check(std::abs(card.w - drag.previewWidth) < 0.01f && std::abs(card.h - drag.previewHeight) < 0.01f);
    check(std::abs(card.center().x - detachedPt.x) < 0.01f && std::abs(card.center().y - detachedPt.y) < 0.01f);

    // 4. Re-entry hysteresis: still detached at track.bottom() + 10pt (> reenterPadY), reattaches at +4pt.
    drag.update(track, {500, track.bottom() + drag.reenterPadY + 4.f});
    check(drag.outside && drag.preview);
    drag.update(track, {500, track.bottom() + drag.reenterPadY - 2.f});
    check(!drag.outside && !drag.preview);
    drag.tick(0.25f);
    check(drag.progress() == 0.f);

    // 5. Upward and horizontal tear-off also resist then switch immediately to preview.
    drag.update(track, {500, track.y - drag.detachPadY + 3.f});
    check(!drag.outside && !drag.preview);
    drag.update(track, {500, track.y - drag.detachPadY - 2.f});
    check(drag.outside && drag.preview);
    drag.update(track, {500, track.center().y});
    check(!drag.outside && !drag.preview);

    drag.update(track, {track.right() + drag.detachPadX - 4.f, track.center().y});
    check(!drag.outside && !drag.preview);
    Rect horizResisted = drag.frame(home, track, origin, {track.right() + drag.detachPadX - 4.f, track.center().y});
    check(horizResisted.center().x > track.right() - home.w * 0.5f &&
          horizResisted.center().x < track.right() - home.w * 0.5f + drag.maxRowPullX);
    drag.update(track, {track.right() + drag.detachPadX + 2.f, track.center().y});
    check(drag.outside && drag.preview);
}
void liftedTabHasNoPointerShine() {
    ElementContext ctx;
    ctx.windowActive = true;
    ctx.displayHeadroom = 2.f;
    ctx.hdrPressShine = .9f;
    ctx.hdrHoverShine = .9f;
    for (bool dark : {false, true}) {
        ctx.darkMode = dark;
        DrawList out;
        drawLiftedTab(ctx, out, {20, 20, 180, 30});
        check(out.glassOverlay.size() == 1);
        const auto& glass = out.glassOverlay.front();
        check(glass.hdrPressShine == 0.f && glass.hdrHoverShine == 0.f);
        check(glass.pressAmount == 0.f && glass.hoverAmount == 0.f);
        check(glass.hdrRestingExposure > 1.f);
    }
}
} // namespace

int main() {
    drawingAndActivation();
    capture();
    motion();
    dragResistanceAndPreview();
    liftedTabHasNoPointerShine();
}
