#ifdef NDEBUG
#undef NDEBUG
#endif
#include "elements.hpp"
#include <cassert>

using namespace lg;

static InputEvent typing(std::string text) {
    auto key = InputEvent::signal(InputEvent::KeyDown);
    key.text = std::move(text);
    return key;
}

static void editingPolicy() {
    TextEditState edit;
    assert(!edit.replaceRange(0, 0, "\xf0\x9f") && edit.empty());
    edit.maximumCharacters = 3;
    edit.inputFilter = [](std::string value) {
        std::erase(value, '#');
        return value;
    };
    edit.handleKey(typing("a#é"), 0);
    edit.handleKey(typing("b"), 1);
    assert(edit.text == "aéb" && edit.undoStack.size() == 1);
    edit.handleKey(typing("c"), 2);
    assert(edit.text == "aéb" && edit.undoStack.size() == 1);
    assert(edit.undo() && edit.empty() && edit.redo() && edit.text == "aéb");
    edit.setSelectedRange(1, 2);
    assert(edit.selectedText() == "é");
    assert(!edit.replaceRange(2, 3, "x")); // Inside a UTF-8 scalar
    edit.handleKey(typing("#"), 3);
    assert(edit.selectedText() == "é");
    edit.shouldChangeText = [](size_t, size_t, const std::string& value) {
        return !value.empty() && value != "x";
    };
    edit.handleKey(typing("x"), 4);
    edit.clear();
    auto key = typing("");
    key.keyCode = KeyCode::Backspace;
    edit.handleKey(key, 5);
    assert(edit.selectedText() == "é" && edit.undoStack.size() == 1);
    edit.handleKey(typing("y"), 6);
    assert(edit.text == "ayb" && edit.undoStack.size() == 2);
    edit.isEditable = false;
    edit.selectAll();
    edit.handleKey(typing("p"), 7);
    assert(edit.selectedText() == "ayb" && !edit.undo());
    edit.isSelectable = false;
    assert(edit.handleKey(key, 8) == TextEditAction::None);
    edit.isSelectable = edit.isEditable = true;
    edit.allowsUndo = false;
    edit.handleKey(typing("x1"), 9);
    assert(edit.text == "x1" && edit.undoStack.empty() && !edit.undo());
}

static void callbacks() {
    TextField field;
    field.frame = {0,0,200,32};
    int begins = 0, ends = 0, submits = 0, selections = 0;
    field.shouldBeginEditing = [](auto&) { return false; };
    field.focus();
    assert(!field.state().focused);
    field.shouldBeginEditing = {};
    field.onBeginEditing = [&](auto) { ++begins; };
    field.onEndEditing = [&](auto) { ++ends; };
    field.onSelectionChange = [&](size_t, size_t) { ++selections; };
    field.validateSubmit = [](auto& s) { return s == "one two"; };
    field.onSubmit = [&](auto) { ++submits; };
    field.focus();
    field.focus();
    std::string prefix;
    field.isAutomaticTextCompletionEnabled = true;
    field.onRequestCompletion = [&](auto value) { prefix = value; };
    field.input(typing("one tw"));
    assert(prefix == "tw" && !field.submit() && submits == 0);
    assert(field.insertCompletion("two") && field.submit() && submits == 1);
    assert(field.editor.text == "one two" && selections == 2);
    field.shouldEndEditing = [](auto&) { return false; };
    assert(!field.endEditing() && field.state().focused);
    field.input(InputEvent::signal(InputEvent::FocusLost));
    assert(!field.state().focused && begins == 1 && ends == 1 && !field.requestCompletion());
    field.focus();
    field.editor.isSelectable = false;
    assert(!field.input(typing("more")) && !field.state().focused && ends == 2);
}

static void searchActions() {
    SearchField field;
    field.focus();
    std::vector<std::string> sent;
    field.onSearch = [&](std::string value) { sent.push_back(value); };
    field.maximumRecents = 2;
    field.input(typing("a"));
    assert(sent.size() == 1 && sent.back() == "a");
    field.searchPolicy = SearchPolicy::Deferred;
    field.input(typing("b"));
    field.tick(.2f);
    field.input(typing("c"));
    field.tick(.1f);
    assert(sent.size() == 1);
    field.tick(.2f);
    assert(sent.size() == 2 && sent.back() == "abc");
    field.input(typing("d"));
    assert(field.submit());
    field.tick(1);
    assert(sent.size() == 3 && sent.back() == "abcd");
    field.input(typing("e"));
    field.blur();
    field.tick(1);
    assert(sent.size() == 3);
    field.focus();
    field.searchPolicy = SearchPolicy::OnSubmit;
    field.input(typing("f"));
    assert(sent.size() == 3 && field.submit() && field.submit());
    assert(field.recentSearches.size() == 2 && field.recentSearches[0] == "abcdef");
}

static void secureFields() {
    Renderer renderer;
    ElementContext ctx;
    DrawList out;
    SecureTextField field;
    field.config.showClearButton = false;
    field.frame = {0,0,180,30};
    field.setValue("a\xc3\xa9" "z");
    const std::string bullet = "\xe2\x80\xa2";
    const auto masked = bullet + bullet + bullet;
    assert(field.isSecureEntry() && field.editor.isSecureEntry());
    assert(field.editor.displayText() == masked);
    field.focus();
    field.editor.selectAll(0);
    assert(field.editor.selectedText().empty());
    auto shortcut = InputEvent::signal(InputEvent::KeyDown);
    shortcut.cmd = true;
    shortcut.ch = 'c';
    assert(field.input(shortcut));
    shortcut.ch = 'x';
    assert(field.input(shortcut));
    assert(field.value() == "a\xc3\xa9" "z" && field.editor.hasSelection());
    bool completionRequested = false;
    field.onRequestCompletion = [&](std::string) { completionRequested = true; };
    field.isAutomaticTextCompletionEnabled = true;
    assert(!field.requestCompletion() && !field.insertCompletion("replacement"));
    field.input(typing("abc"));
    assert(field.value() == "abc" && !completionRequested);
    assert(field.editor.undoStack.empty() && !field.editor.undo());
    field.draw(ctx,out,renderer);
    assert(out.texts.back().text == masked && field.editor.cachedMeasureText == masked);
    field.setValue("a\xc3\xa9" "z");
    out.clear();
    field.draw(ctx,out,renderer);
    assert(field.editor.charBoundaries == (std::vector<size_t>{0,1,3,4}));
    assert(field.editor.cachedMeasureText == masked);
    ViewHost host;
    auto view = View::control("password",field,&renderer);
    view.semantics.label = "Password";
    view.semantics.value = field.value();
    out.clear();
    host.draw(view,{0,0,180,30},ctx,out);
    assert(host.elements.size() == 1);
    assert(host.elements[0].info.secureEntry && host.elements[0].info.value.empty());
    assert(host.elements[0].info.role == "secureTextField");
    field.dismiss();
    assert(!field.value().empty());
    field.clearsOnDismiss = true;
    field.dismiss();
    assert(field.value().empty());
    TextArea area;
    area.frame = {0,0,180,60};
    area.editor.enableSecureEntry();
    area.setValue("abc");
    area.measureText = [&](const std::string& str,float,FontWeight) {
        assert(str.find_first_of("abc") == std::string::npos);
        return float(str.size());
    };
    out.clear();
    area.draw(ctx,out,renderer);
    assert(out.texts.back().text == masked);
}
static void pressShineCapture() {
    ElementContext ctx;
    ctx.windowActive = true;
    ctx.displayHeadroom = 2;
    Renderer renderer;
    TextField field;
    field.frame = {0, 0, 180, 30};
    field.config.useGlassSurface = true;
    auto draw = [&](InputEvent::Type type, float x, float y) {
        auto e = InputEvent::signal(type);
        e.x = x; e.y = y;
        ctx.mouse = {x, y};
        field.input(e);
        DrawList out;
        field.draw(ctx, out, renderer);
        return out.glassMain.at(0);
    };
    draw(InputEvent::MouseDown, 40, 15);
    auto edge = draw(InputEvent::MouseMove, 80, 45);
    assert(edge.pressAmount > 0 && edge.hdrPressShine > 0);
    assert(edge.pointerX == 80 && edge.pointerY == 30);
    auto far = draw(InputEvent::MouseMove, 320, 100);
    assert(far.pressAmount > 0 && far.pointerX > 170 && far.pointerX < 180 && far.pointerY > 15 && far.pointerY < 30);
    auto back = draw(InputEvent::MouseMove, 90, 10);
    assert(back.pointerX == 90 && back.pointerY == 10);
    assert(draw(InputEvent::MouseUp, 320, 100).pressAmount == 0);
}

int main() {
    pressShineCapture();
    secureFields();
    editingPolicy();
    callbacks();
    searchActions();
    ElementContext ctx;
    DrawList out;
    auto tc = makeThemeColors(false);
    AppCustomization theme;
    ctx.custom = &theme;
    theme.controls.checkboxRadio.size = 24;
    theme.controls.checkboxRadio.labelGap = 12;
    drawCheckbox(ctx, out, tc, 10, 0, true, "Enable");
    assert(out.uiMainRects[0].w == 24 && out.texts.back().x == 46);
    drawRadioButton(ctx, out, tc, 10, 0, true, "Blue");
    assert(out.uiMainRects.back().w == 9);
    PushButtonConfig button;
    button.pressedColor = Vec4::hex(0xff0000);
    button.fontSize = 16;
    drawPopUpButton(ctx, out, tc, {0, 0, 120, 24}, "Type", true, {}, &button, {}, "v");
    assert(out.uiMainRects.back().fillColor.x == 1 && out.texts.back().text == "v");
    drawPopoverButton(ctx, out, tc, {0, 0, 120, 24}, true, false, {}, &button, {}, "Show", "Hide");
    assert(out.texts.back().text == "Hide" && out.texts.back().sizePt == 16);

    Renderer renderer;
    TextField field;
    field.frame = {0, 0, 180, 30};
    field.config.caretColor = Vec4::hex(0xff0000);
    field.config.focusBorderWidth = 3;
    field.config.fontSize = 18;
    field.placeholder = "Name";
    field.leading.width = 24;
    int clicks = 0;
    field.leading.onClick = [&] { ++clicks; };
    field.focus();
    out.clear();
    field.draw(ctx, out, renderer);
    assert(out.glassMain.empty() && out.uiMainRects.front().borderWidth == 3);
    assert(out.uiMainRects.back().fillColor.x == 1);
    assert(out.texts[0].sizePt == 18 && field.editor.lastTextOriginX == 34);

    auto mouse = InputEvent::signal(InputEvent::MouseDown);
    mouse.x = mouse.y = 10;
    field.input(mouse);
    field.input(InputEvent::signal(InputEvent::Cancel));
    mouse.type = InputEvent::MouseUp;
    field.input(mouse);
    assert(clicks == 0);
    mouse.type = InputEvent::MouseDown;
    field.input(mouse);
    mouse.type = InputEvent::MouseUp;
    field.input(mouse);
    assert(clicks == 1);

    std::string value, submitted;
    field.onChange = [&](std::string text) { value = text; };
    field.onSubmit = [&](std::string text) { submitted = text; };
    auto key = InputEvent::signal(InputEvent::KeyDown);
    key.text = "abc";
    field.input(key);
    key.text.clear();
    key.keyCode = KeyCode::Return;
    field.input(key);
    assert(value == "abc" && submitted == value);
    field.input(InputEvent::signal(InputEvent::FocusLost));
    assert(!field.state().focused && !field.input(key));

    SearchField search;
    search.config.icon.clear();
    search.config.focusedWidth = 300;
    search.focus();
    out.clear();
    search.draw(ctx, out, renderer);
    assert(search.bounds().w == 300 && out.glassOverlay.size() == 1 && out.texts.size() == 1);
    search.blur();
    search.editor.centersPlaceholder = true;
    out.clear();
    search.draw(ctx, out, renderer);
    assert(out.texts.back().align == 1);
    search.focus();
    search.config.visible = false;
    search.draw(ctx, out, renderer);
    assert(!search.state().focused && !search.input(key));

    field.editor.setText("");
    field.editor.isEditable = false;
    field.editor.alignment = TextEditState::Alignment::Right;
    field.resolveStyle = [](auto& cfg, ControlState state) {
        if (state.focused) cfg.fontSize = 20;
    };
    field.focus();
    out.clear();
    field.draw(ctx, out, renderer);
    assert(out.texts.back().sizePt == 20 && field.config.fontSize == 18);
    assert(out.texts.back().align == 2 && field.editor.lastTextOriginX > 150);
    assert(out.uiMainRects.size() == 1 && field.clearButtonBounds().w == 0);
}
