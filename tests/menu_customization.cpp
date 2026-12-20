#ifdef NDEBUG
#undef NDEBUG
#endif
#include "context_menu.hpp"
#include <cassert>

using namespace lg;

static InputEvent key(uint32_t code) {
    auto event = InputEvent::signal(InputEvent::KeyDown);
    event.keyCode = code;
    return event;
}

static int click(ContextMenu &menu, float x, float y) {
    auto event = InputEvent::signal(InputEvent::MouseDown);
    event.x = x;
    event.y = y;
    menu.input(event);
    event.type = InputEvent::MouseUp;
    return menu.input(event);
}

static void menuCommands() {
    ContextMenu menu;
    menu.addItem("One", 1).selectionGroup = "size";
    auto second = menu.insertItem(1, {"Two", 2});
    assert(second && menu.itemAt(1) == second && menu.indexOfTitle("Two") == 1);
    second->selectionGroup = "size";
    second->subtitle = "Larger";
    second->indentationLevel = 2;
    second->mixed = true;
    second->symbol = "X";
    second->imageVisible = false;
    second->badge = "9";
    menu.style.selectionMode = ContextMenu::SelectionMode::SelectOne;
    menu.addItem("Remove", 3);
    assert(menu.removeItem(menu.indexOfId(3)) && !menu.itemAt(2));
    assert(!menu.removeItem(2) && !menu.insertItem(3, {}));
    menu.openPullDown({}, 600, 400);
    menu.input(key(KeyCode::End));
    assert(menu.highlightedItem()->id == 2);
    DrawList list;
    menu.draw({}, list);
    assert(list.texts.size() == 5 && list.texts[1].text == "−" && list.texts[2].text == "9");
    assert(list.texts[3].text == "Larger" && list.texts[4].x == list.texts[0].x + 24);
    assert(menu.input(key(KeyCode::Return)) == 2 && menu.selectedIds() == std::vector<int>{2});
    assert(menu.performAction(0) == 1 && menu.selectedIds() == std::vector<int>{1});
    menu.style.selectionMode = ContextMenu::SelectionMode::SelectAny;
    assert(menu.performAction(1) == 2 && menu.selectedIds().size() == 2);
    assert(menu.performAction(1) == 2 && menu.selectedIds() == std::vector<int>{1});

    menu.addSubmenu("Tools").addItem("Zoom", 4).shortcut = {.key = 'z'};
    auto event = key(0);
    event.ch = 'z';
    assert(menu.performKeyEquivalent(event) == 4);
    auto &child = menu.items.back().children.front();
    child.hidden = true;
    assert(menu.performKeyEquivalent(event) == 0);
    child.allowsShortcutWhenHidden = true;
    assert(menu.performKeyEquivalent(event) == 4);
    child.hidden = false;
    menu.prepare = [](auto &rows) { rows.erase(rows.begin()); };
    menu.validate = [](const auto &row) { return row.id != 4; };
    menu.open({}, 600, 400);
    menu.input(key(KeyCode::DownArrow));
    assert(menu.highlightedItem()->id == 2 && menu.items.size() == 3);
    assert(!menu.input(event) && menu.isOpen());
    menu.validate = {};
    menu.open({}, 600, 400);
    assert(menu.input(event) == 4 && !menu.isOpen());
}

static void lifecycle() {
    PopoverMenu menu;
    int shown = 0, closed = 0, cancelled = 0;
    menu.onShow = [&] { ++shown; };
    menu.onClose = [&] { ++closed; };
    menu.style.revealCurve = Animation::linear();
    menu.style.revealDuration = .25f;
    menu.addItem("Action", 1).onInput = [&](const InputEvent &event, Rect r) {
        if (event.type == InputEvent::Cancel) ++cancelled;
        return event.type == InputEvent::MouseDown && r.contains({event.x, event.y});
    };
    menu.openRelativeTo({100, 20, 200, 30}, 600, 400);
    assert(menu.anchor().x == 200 && menu.anchor().y == 50 && !shown);
    menu.tick(.3f);
    menu.tick(.1f);
    assert(shown == 1 && !closed);
    menu.shouldClose = [] { return false; };
    menu.input(key(KeyCode::Escape));
    assert(menu.isOpen() && !menu.requestClose());
    assert(!click(menu, 200, 88) && menu.isOpen());
    auto down = InputEvent::signal(InputEvent::MouseDown);
    down.x = 200;
    down.y = 88;
    menu.input(down);
    menu.input(InputEvent::signal(InputEvent::Cancel));
    assert(cancelled == 1 && closed == 1 && !menu.isOpen());
    menu.style.animates = false;
    menu.open({}, 600, 400);
    menu.shouldClose = [&] {
        menu.open({70, 40}, 600, 400);
        return true;
    };
    assert(!menu.requestClose() && menu.isOpen() && menu.anchor().x == 70);
    menu.clear();

    auto owner = std::make_unique<ContextMenu>();
    owner->addItem("Remove", 1).onInput = [&](const InputEvent &, Rect) {
        owner.reset();
        return false;
    };
    owner->openPullDown({}, 600, 400);
    owner->input(key(KeyCode::DownArrow));
    owner->input(key(KeyCode::Return));
    assert(!owner);
    owner = std::make_unique<ContextMenu>();
    owner->prepare = [&](auto &) { owner.reset(); };
    owner->open({}, 600, 400);
    assert(!owner);
}

int main() {
    menuCommands();
    lifecycle();
    ContextMenu menu;
    menu.items = {{"Hidden", 20}, {"Group", 10}, {"Open", 1}, {}, {"Close", 2}};
    menu.items[0].hidden = true;
    menu.items[1].isSectionHeader = true;
    menu.items[2].shortcut = {.key = 'o', .cmd = true};
    menu.items[4].height = 47;
    menu.style.minimumWidth = 250;
    menu.style.fontWeight = FontWeight::Medium;
    menu.style.fontSize = 16;
    menu.style.rowHeight = 31;
    menu.style.separatorHeight = 15;
    menu.style.selectionColor = Vec4::hex(0xff0000);
    menu.openPullDown({0, 0}, 600, 400);
    assert(menu.bounds().h == 134 && menu.bounds().w == 250);
    menu.style.rowHeight = 24; // Existing presentation keeps its geometry.
    assert(click(menu, 20, 12) == 0 && menu.isOpen());
    menu.input(key(KeyCode::DownArrow));
    DrawList list;
    menu.draw({}, list);
    assert(list.texts.size() == 4 && list.texts[0].text == "Group");
    assert(list.texts[1].text == "Cmd+O");
    assert(list.texts[2].sizePt == 16 && list.texts[2].weight == FontWeight::Medium);
    assert(list.uiOverlayRects[0].fillColor.x == 1 && list.uiOverlayRects[0].y == 36);
    assert(click(menu, 20, 82) == 2 && !menu.isOpen());
    menu.open({100, 100}, 600, 400);
    auto command = key(0);
    command.ch = 'O';
    assert(!menu.input(command) && menu.isOpen());
    command.cmd = true;
    assert(menu.input(command) == 1 && !menu.isOpen());
    menu.items[2].enabled = false;
    menu.open({100, 100}, 600, 400);
    assert(!menu.input(command) && menu.isOpen());

    menu.clear();
    menu.addSubmenu("Folder").addItem("Child", 3).height = 40;
    menu.openPullDown({20, 10}, 800, 400);
    menu.input(key(KeyCode::DownArrow));
    menu.input(key(KeyCode::RightArrow));
    assert(click(menu, 300, 50) == 3);

    menu.clear();
    menu.addItem("First", 1).height = 60;
    menu.addItem("Last", 2).height = 40;
    menu.openPullDown({0, 0}, 600, 60);
    menu.input(key(KeyCode::End));
    assert(click(menu, 20, 30) == 2);

    PopoverMenu popover;
    popover.style.animates = false;
    popover.style.dismissOnOutsideClick = false;
    popover.style.dismissOnFocusLoss = false;
    bool drawn = false;
    auto &custom = popover.addItem("", 9);
    custom.height = 45;
    custom.customContent = [&](const ContextMenu::RowContext &row) {
        assert(row.rect.h == 45 && row.highlighted && row.transform.scale == 1);
        drawPopoverRect(row.context, row.drawList, row.transform, row.rect, 5, row.foreground, row.clip);
        drawn = true;
    };
    popover.open({250, 40}, 600, 400);
    click(popover, 10, 10);
    popover.input(InputEvent::signal(InputEvent::FocusLost));
    popover.input(key(KeyCode::DownArrow));
    list.clear();
    popover.draw({}, list);
    assert(drawn && list.uiOverlayRects.back().clipRect.w == 45);
    assert(click(popover, 250, 110) == 9);

    popover.clear();
    auto &picker = popover.addPicker("Size", "Large");
    picker.addItem("Small", 1).height = 37;
    picker.addItem("Large", 2).height = 33;
    popover.style.pickerWidth = 120;
    popover.open({250, 150}, 600, 400);
    click(popover, 250, 191);
    list.clear();
    popover.draw({}, list);
    assert(list.glassOverlay.back().shapes[0].hx == 60);
    assert(click(popover, 325, 191) == 2 && popover.isOpen());
    popover.input(InputEvent::signal(InputEvent::Cancel));
    assert(!popover.isOpen());

    // Right-click (ContextMenu) inside an open PopoverMenu or ContextMenu must not trigger
    // actions or open a nested context menu; right-click outside dismisses when enabled.
    {
        auto rightClick = [](ContextMenu &m, float x, float y) {
            InputEvent e{};
            e.type = InputEvent::ContextMenu;
            e.x = x;
            e.y = y;
            return m.input(e);
        };
        PopoverMenu pm;
        pm.style.animates = false;
        pm.style.dismissOnOutsideClick = true;
        int rowInputs = 0;
        auto &row = pm.addItem("Page Zoom", 42);
        row.onInput = [&](const InputEvent &e, Rect) {
            if (e.type == InputEvent::ContextMenu) ++rowInputs;
            return false;
        };
        pm.addItem("Reader Mode", 43);
        pm.open({250, 40}, 600, 400);
        assert(pm.isOpen());
        Rect pb = pm.bounds();
        assert(pm.contains(pb.center()));
        assert(!pm.contains({10, 10}));
        // Right-click inside popover: ignored, stays open, no item activated, no row ContextMenu.
        assert(rightClick(pm, pb.center().x, pb.center().y) == 0);
        assert(pm.isOpen() && rowInputs == 0);
        // Right-click outside popover: dismisses cleanly.
        assert(rightClick(pm, 10, 10) == 0);
        assert(!pm.isOpen());
        // With dismissOnOutsideClick = false, right-click outside keeps popover open.
        pm.style.dismissOnOutsideClick = false;
        pm.open({250, 40}, 600, 400);
        assert(rightClick(pm, 10, 10) == 0 && pm.isOpen());
        pm.close();

        ContextMenu cm;
        cm.addItem("Copy", 1);
        cm.addItem("Paste", 2);
        cm.open({100, 100}, 600, 400);
        Rect cb = cm.bounds();
        assert(cm.contains(cb.center()));
        assert(rightClick(cm, cb.center().x, cb.center().y) == 0 && cm.isOpen());
        assert(rightClick(cm, 10, 10) == 0 && !cm.isOpen());
        // Middle-click outside also dismisses cleanly; inside stays open without activating.
        cm.open({100, 100}, 600, 400);
        InputEvent mc{};
        mc.type = InputEvent::MiddleMouseDown;
        mc.x = cb.center().x; mc.y = cb.center().y;
        assert(cm.input(mc) == 0 && cm.isOpen());
        mc.x = 10; mc.y = 10;
        assert(cm.input(mc) == 0 && !cm.isOpen());
    }

    // Scrolling inside a submenu/picker preserves menu item highlight on the row under the pointer,
    // and picker parent rows remain highlighted while moving/scrolling inside their open picker.
    {
        PopoverMenu pm;
        pm.style.animates = false;
        pm.style.maximumHeight = 130.0f;
        pm.style.pickerWidth = 100.0f;
        pm.addItem("Top", 1);
        bool parentHighlighted = false;
        auto &zoom = pm.addPicker("Zoom", "50%");
        zoom.customContent = [&](const ContextMenu::RowContext &row) {
            parentHighlighted = row.highlighted;
        };
        for (int i = 0; i < 10; ++i) zoom.addItem(std::to_string(50 + i * 25) + "%", 50 + i * 25);
        pm.open({250, 40}, 600, 300);

        // Open the Zoom picker by clicking its row.
        Rect pb = pm.bounds();
        float zoomY = pb.y + pm.style.popoverPadding + 28.0f + 14.0f;
        click(pm, pb.center().x, zoomY);
        assert(pm.isOpen() && pm.highlightedItem() && pm.highlightedItem()->id == 50);

        // Move to a lower picker row and verify both picker highlight and parent Zoom highlight remain active.
        Rect allBounds = pm.bounds();
        float pickerX = allBounds.right() - 40.0f;
        float lowerRowY = zoomY + 48.0f;
        InputEvent mv{};
        mv.type = InputEvent::MouseMove;
        mv.x = pickerX;
        mv.y = lowerRowY;
        pm.input(mv);
        assert(pm.highlightedItem() && pm.highlightedItem()->id > 50);
        DrawList dl;
        parentHighlighted = false;
        pm.draw({}, dl);
        assert(parentHighlighted);

        // Scroll inside the picker submenu: highlight must NOT disappear, and must track the new item under cursor.
        int beforeScrollId = pm.highlightedItem()->id;
        InputEvent sc{};
        sc.type = InputEvent::Scroll;
        sc.x = pickerX;
        sc.y = lowerRowY;
        sc.dy = -48.0f;
        pm.input(sc);
        assert(pm.highlightedItem() != nullptr && pm.highlightedItem()->id > beforeScrollId);

        parentHighlighted = false;
        dl.clear();
        pm.draw({}, dl);
        assert(parentHighlighted);
    }

    // Anchored popovers play a smooth retract close transition back into the beak
    // while immediately marking isOpen() false so input and callbacks remain responsive.
    {
        PopoverMenu pm;
        pm.style.animates = true;
        pm.addItem("Hide Distracting Items", 1);
        pm.addItem("Website Settings", 2);
        int closedCount = 0;
        pm.onClose = [&] { ++closedCount; };
        pm.open({250, 40}, 600, 400);
        for (int i = 0; i < 60; ++i) pm.tick(1.0f / 60.0f);
        assert(pm.isOpen() && !pm.isAnimatingClose());

        // Outside click closes logically right away and starts smooth retract transition (0.32 / 0.89).
        click(pm, 10, 10);
        assert(!pm.isOpen() && closedCount == 1 && pm.isAnimatingClose());
        pm.tick(0.10f);
        DrawList mid;
        pm.draw({}, mid);
        assert(mid.glassOverlay.size() == 1 && !mid.texts.empty());
        assert(mid.texts[0].drawScale > 0.25f && mid.texts[0].drawScale < 0.75f);

        // Retract settles cleanly and emits nothing once complete.
        for (int i = 0; i < 40; ++i) pm.tick(1.0f / 60.0f);
        assert(!pm.isAnimatingClose());

        // Verify stepPopoverSpring matches the smooth Downloads popover spring curve (0.31/0.74 open, 0.32/0.89 close).
        Spring1D sp{0.0f, 0.31f, 0.74f};
        stepPopoverSpring(sp, true, 0.10f);
        assert(std::abs(sp.response - 0.31f) < 0.001f && std::abs(sp.dampingRatio - 0.74f) < 0.001f);
        sp.snap(1.0f);
        stepPopoverSpring(sp, false, 0.10f);
        assert(std::abs(sp.response - 0.32f) < 0.001f && std::abs(sp.dampingRatio - 0.89f) < 0.001f);
        assert(sp.value > 0.25f && sp.value < 0.75f);
        DrawList done;
        pm.draw({}, done);
        assert(done.glassOverlay.empty() && done.texts.empty());

        // closeImmediately() skips the retract animation.
        pm.open({250, 40}, 600, 400);
        for (int i = 0; i < 60; ++i) pm.tick(1.0f / 60.0f);
        pm.closeImmediately();
        assert(!pm.isOpen() && !pm.isAnimatingClose());

        // Anchored popover style supports separate vertical padding, hairline separator inset/thickness, and selection insetY.
        pm.style.animates = false;
        pm.style.rowHeight = 26;
        pm.style.separatorHeight = 8;
        pm.style.popoverPadding = 6;
        pm.style.popoverPaddingY = 10;
        pm.style.separatorInset = 8;
        pm.style.separatorThickness = 0.5f;
        pm.style.selectionInsetY = 1;
        pm.clear();
        pm.addItem("Hide Distracting Items", 1);
        pm.addSeparator();
        pm.addItem("Website Settings", 2);
        pm.open({250, 40}, 600, 400, 244);
        Rect b = pm.bounds();
        assert(std::abs(b.h - (10 + 26 + 8 + 26 + 10)) < 0.01f);
        InputEvent mv{};
        mv.type = InputEvent::MouseMove;
        mv.x = b.center().x;
        mv.y = b.y + 20;
        pm.input(mv);
        DrawList styled;
        pm.draw({}, styled);
        assert(styled.uiOverlayRects.size() == 2); // selection pill + separator
        assert(std::abs(styled.uiOverlayRects[0].h - 24.0f) < 0.01f);
        assert(std::abs(styled.uiOverlayRects[1].h - 0.5f) < 0.01f);
        assert(std::abs(styled.uiOverlayRects[1].w - (244.0f - 28.0f)) < 0.01f);
    }
}
