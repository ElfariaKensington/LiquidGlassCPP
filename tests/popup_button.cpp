#include "elements.hpp"
#include <cassert>

using namespace lg;

static InputEvent key(uint32_t code, char ch = 0) {
    auto e = InputEvent::signal(InputEvent::KeyDown);
    e.keyCode = code;
    e.ch = ch;
    return e;
}
static InputEvent mouse(InputEvent::Type type, float x, float y) {
    auto e = InputEvent::signal(type);
    e.x = x;
    e.y = y;
    return e;
}
static PopUpButton choices() {
    PopUpButton b;
    b.frame = {10, 10, 120, 26};
    b.addItem("First", 17);
    b.addItem("Unavailable", 22).enabled = false;
    b.addItem("Hidden", 25).hidden = true;
    b.contextMenu.addSeparator();
    b.addItem("Last", 31);
    return b;
}

static void keyboard() {
    auto b = choices();
    ElementContext ctx;
    int writes = 0, commits = 0, actions = 0;
    b.onChange = [&](int value) { assert(value == 31 && !b.isOpen()); ++writes; };
    b.onCommit = [&](int value) { assert(value == b.value()); ++commits; };
    b.contextMenu.items.back().action = [&] { ++actions; };
    b.contextMenu.items.back().offSymbol = "-";
    b.setValue(17);
    assert(!b.input(key(KeyCode::Return), ctx));
    b.focus();
    assert(b.input(key(0, ' '), ctx));
    assert(b.state().pressed && b.contextMenu.highlightedItem()->id == 17);
    b.input(key(KeyCode::DownArrow), ctx);
    assert(b.value() == 17 && b.contextMenu.highlightedItem()->id == 31);
    DrawList out;
    b.draw(ctx, out);
    assert(out.glassOverlay.size() == 1 && out.texts.front().text == "First");
    int marks = 0;
    for (auto& t : out.texts) {
        if (t.text == "sf:checkmark") { assert(t.tier == 2); ++marks; }
        assert(t.text != "Hidden");
    }
    assert(marks == 1);
    b.input(key(KeyCode::Escape), ctx);
    assert(!b.isOpen() && b.value() == 17 && !writes && !commits && !actions);
    b.input(key(KeyCode::DownArrow), ctx);
    b.input(key(KeyCode::End), ctx);
    b.input(key(KeyCode::Return), ctx);
    assert(!b.isOpen() && writes == 1 && commits == 1 && actions == 1);
    b.input(key(KeyCode::KeypadEnter), ctx);
    assert(b.contextMenu.highlightedItem()->id == 31);
    b.input(key(0, ' '), ctx);
    assert(!b.isOpen() && writes == 1 && commits == 2 && actions == 2);
    b.setValue(0);
    b.input(key(KeyCode::UpArrow), ctx);
    assert(b.contextMenu.highlightedItem()->id == 31);
    b.input(InputEvent::signal(InputEvent::FocusLost), ctx);
    assert(!b.isOpen() && !b.state().focused && b.value() == 0);
}

static void callbackLifetime() {
    ElementContext ctx;
    auto owner = std::make_unique<PopUpButton>(choices());
    bool committed = false;
    owner->onChange = [&](int) { owner.reset(); };
    owner->onCommit = [&](int id) { committed = id == 17; };
    assert(owner->open(ctx));
    owner->input(key(KeyCode::Return), ctx);
    assert(!owner && committed);
}

static void pointerAndBinding() {
    auto b = choices();
    ElementContext ctx;
    int source = 31;
    ViewHost host;
    auto view = View::bound("choice", b, Binding<int>(source));
    auto draw = [&] {
        DrawList out;
        host.draw(view, b.frame, ctx, out);
    };
    draw();
    assert(b.value() == 31);
    auto click = [&](float y) {
        assert(host.input(mouse(InputEvent::MouseDown, 20, y)));
        assert(host.input(mouse(InputEvent::MouseUp, 20, y)));
    };
    click(20);
    assert(b.isOpen() && host.focused() == "choice");
    auto box = b.contextMenu.bounds();
    assert(box.y == b.frame.bottom() + b.menuGap && box.w == b.frame.w);
    click(box.y + 40);
    assert(b.isOpen() && source == 31);
    click(box.y + 15);
    assert(!b.isOpen() && source == 17);
    assert(host.input(mouse(InputEvent::MouseDown, 20, 20)));
    host.input(mouse(InputEvent::MouseMove, 20, box.bottom() - 15));
    host.input(mouse(InputEvent::MouseUp, 20, box.bottom() - 15));
    assert(!b.isOpen() && source == 31);
    source = 17;
    draw();
    assert(b.value() == 17);
    click(20);
    assert(host.input(mouse(InputEvent::MouseDown, 400, 400)));
    assert(!b.isOpen() && source == 17);
    host.input(key(KeyCode::Return));
    assert(b.isOpen());
    host.clear();
    assert(!b.isOpen() && !b.state().focused);
}

static void layoutAndCustomization() {
    ElementContext ctx;
    ctx.vpW = 240;
    ctx.vpH = 150;
    PopUpButton b;
    b.frame = {140, 100, 90, 24};
    b.menuWidth = 150;
    b.contextMenu.style.maximumHeight = 75;
    b.contextMenu.style.rowHeight = 30;
    b.placeholder = "None";
    DrawList empty;
    b.draw(ctx, empty);
    assert(empty.texts.front().text == "None" && !b.open(ctx));
    for (int i = 1; i <= 20; ++i) b.addItem(std::to_string(i), i);
    b.setValue(20);
    assert(b.open(ctx));
    auto box = b.contextMenu.bounds();
    assert(box.h == 75 && box.bottom() == b.frame.y - b.menuGap && box.right() == ctx.vpW);
    int painted = 0;
    b.drawLabel = [&](const auto&, DrawList&, Rect r, ControlState s) {
        assert(s.selected && s.pressed && r.w < b.frame.w);
        ++painted;
    };
    b.drawIndicator = [&](const auto&, DrawList&, Rect, ControlState) { ++painted; };
    b.frame.y = 0;
    DrawList moved;
    b.draw(ctx, moved);
    assert(painted == 2 && b.contextMenu.bounds().y == b.frame.bottom() + b.menuGap);
    assert(std::any_of(moved.texts.begin(), moved.texts.end(),
                       [](const auto& t) { return t.tier == 2 && t.text == "20"; }));
    b.input(key(KeyCode::Home), ctx);
    b.contextMenu.items.front().enabled = false;
    b.input(key(KeyCode::Return), ctx);
    assert(!b.isOpen() && b.value() == 20);
    b.open(ctx);
    b.setEnabled(false);
    assert(!b.isOpen() && !b.open(ctx) && !b.input(mouse(InputEvent::MouseDown, 150, 10), ctx));
    b.setEnabled(true);
    b.addItem("Duplicate", 20);
    assert(!b.open(ctx));
}

int main() {
    keyboard();
    callbackLifetime();
    pointerAndBinding();
    layoutAndCustomization();
}
