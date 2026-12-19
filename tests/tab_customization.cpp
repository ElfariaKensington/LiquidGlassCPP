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
} // namespace

int main() {
    drawingAndActivation();
    capture();
    motion();
}
