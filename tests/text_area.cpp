#include "elements.hpp"
#include <cassert>

using namespace lg;

static InputEvent key(uint32_t code, std::string text = {}, bool extend = false) {
    auto e = InputEvent::signal(InputEvent::KeyDown);
    e.keyCode = code;
    e.text = std::move(text);
    e.shift = extend;
    return e;
}

static InputEvent mouse(InputEvent::Type type, float x, float y) {
    auto e = InputEvent::signal(type);
    e.x = x;
    e.y = y;
    return e;
}

// Deterministic widths in points, including one multi-byte scalar.
static float measure(const std::string& s, float, FontWeight) {
    return 10.f * std::count_if(s.begin(), s.end(), [](unsigned char c) { return (c & 0xc0) != 0x80; });
}

static void editing(Renderer& renderer) {
    MultilineTextField area;
    area.measureText = measure;
    std::string model = "one";
    ViewHost host;
    auto root = View::bound("notes", area, Binding<std::string>(model), &renderer);
    DrawList out;
    auto draw = [&] { host.draw(root, {0,0,180,80}, {}, out); };
    draw();
    assert(area.value() == model && host.focus("notes"));
    assert(host.input(key(KeyCode::Return)) && model == "one\n");
    assert(host.input(key(0, "two\r\nthree")) && model == "one\ntwo\nthree");
    draw();
    assert(area.lineCount() == 3 && area.editor.undoStack.size() == 2);
    auto undo = key(0);
    undo.cmd = true;
    undo.ch = 'z';
    assert(host.input(undo) && model == "one\n");
    undo.shift = true;
    assert(host.input(undo) && model == "one\ntwo\nthree");
    area.editor.shouldChangeText = [](size_t, size_t, const std::string& s) { return s != "\n"; };
    assert(host.input(key(KeyCode::KeypadEnter)) && model == "one\ntwo\nthree");
    area.editor.isEditable = false;
    assert(host.input(key(KeyCode::Backspace)) && model == "one\ntwo\nthree");
    area.shouldEndEditing = [](auto&) { return false; };
    assert(!area.endEditing());
    host.input(InputEvent::signal(InputEvent::FocusLost));
    assert(!area.state().focused && host.focused().empty());
    model = "new";
    draw();
    assert(area.value() == model && area.editor.undoStack.empty());
    TextEditState single;
    single.replaceRange(0,0,"a\r\nb");
    assert(single.text == "a b");
}

static void navigation(Renderer& renderer) {
    TextArea area;
    area.measureText = measure;
    area.frame = {0,0,160,100};
    area.config.lineHeight = 20;
    area.setValue("abcd\r\nx\ré123\n");
    assert(area.value() == "abcd\nx\né123\n");
    area.editor.setSelectedRange(3,0);
    area.focus();
    DrawList out;
    area.draw({},out,renderer);
    assert(area.lineCount() == 4);
    assert(area.input(key(KeyCode::DownArrow)) && area.editor.caret == 6);
    assert(area.input(key(KeyCode::DownArrow)) && area.editor.caret == 11);
    assert(area.input(key(KeyCode::Home, {}, true)) && area.editor.selectedText() == "é12");
    assert(area.hitTest({20,50}) == 9);
    assert(area.input(mouse(InputEvent::MouseDown,20,10)));
    assert(area.input(mouse(InputEvent::MouseMove,20,50)));
    assert(area.editor.selectedText() == "bcd\nx\né");
    area.input(InputEvent::signal(InputEvent::Cancel));
    assert(!area.editor.mouseSelecting && !area.state().pressed);
    area.setEnabled(false);
    assert(!area.input(key(0,"a")) && !area.state().focused);
}

static void wrapping(Renderer& renderer) {
    TextArea area;
    area.measureText = measure;
    area.frame = {0,0,52,56};
    area.config.lineHeight = 20;
    area.overlay = true;
    area.setValue("abcdefg");
    area.focus();
    area.resolveStyle = [](auto& cfg, ControlState s) { cfg.useGlassSurface = s.focused; };
    int paints = 0;
    area.drawOverlay = [&](const auto&, auto&, Rect, ControlState) { ++paints; };
    DrawList out;
    auto draw = [&] { out = {}; area.draw({},out,renderer); };
    draw();
    assert(area.scrollY == 20 && area.lineCount() == 3 && paints == 1);
    assert(out.glassOverlay.size() == 1 && out.texts.front().text == "def");
    assert(out.texts.front().clipRect.z == 32 && out.texts.front().tier == 2);
    auto wheel = mouse(InputEvent::Scroll,20,20);
    wheel.dy = 20;
    assert(area.input(wheel));
    draw();
    assert(area.scrollY == 0 && !area.input(wheel));
    assert(area.input(mouse(InputEvent::MouseDown,40,10)));
    assert(area.input(mouse(InputEvent::MouseUp,40,10)));
    assert(area.editor.caret == 3 && area.caretRect().y == 8);
    assert(area.input(key(KeyCode::DownArrow)) && area.editor.caret == 6);
    area.config.wrap = false;
    area.input(key(KeyCode::End));
    draw();
    assert(area.lineCount() == 1 && area.editor.scrollX > 0 && area.caretRect().right() <= 42);
}

int main() {
    Renderer renderer;
    editing(renderer);
    navigation(renderer);
    wrapping(renderer);
}
