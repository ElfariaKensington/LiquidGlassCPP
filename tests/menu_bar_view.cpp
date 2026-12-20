#include "elements.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>

using namespace lg;

static InputEvent makeKey(uint32_t code, char ch = 0, bool ctrl = false, bool alt = false, bool shift = false, bool cmd = false) {
    InputEvent e{};
    e.type = InputEvent::KeyDown;
    e.keyCode = code;
    e.ch = ch;
    e.ctrl = ctrl;
    e.alt = alt;
    e.shift = shift;
    e.cmd = cmd;
    return e;
}

int main() {
    AppMenuBarView view;
    assert(view.visibility == MenuBarVisibility::AutoToggle);
    assert(view.toggleBinding.standaloneAlt);
    assert(!view.isRevealed());
    assert(view.occupiedHeight() == 0.0f);

    int newTabCalls = 0, saveCalls = 0, dynamicOpens = 0, customPaintCalls = 0;
    bool canSave = false;

    AppMenuBar bar;
    AppMenu fileMenu;
    fileMenu.title = "File";
    AppMenuItem newTab;
    newTab.id = "new-tab";
    newTab.title = "New Tab";
    newTab.shortcut = MenuBarShortcut::primaryKey("t");
    newTab.onAction = [&] { ++newTabCalls; };
    fileMenu.items.push_back(newTab);

    AppMenuItem saveItem;
    saveItem.id = "save";
    saveItem.title = "Save Page As…";
    saveItem.shortcut = MenuBarShortcut::primaryKey("s");
    saveItem.onValidate = [&](AppMenuItemState& st) { st.enabled = canSave; };
    saveItem.onAction = [&] { ++saveCalls; };
    fileMenu.items.push_back(saveItem);
    fileMenu.items.push_back(AppMenuItem::makeSeparator());

    AppMenuItem recent;
    recent.title = "Recently Closed";
    recent.onWillOpen = [&](std::vector<AppMenuItem>& items) {
        ++dynamicOpens;
        items.clear();
        AppMenuItem entry;
        entry.title = "Example.com";
        items.push_back(entry);
    };
    fileMenu.items.push_back(recent);
    bar.menus.push_back(std::move(fileMenu));

    AppMenu helpMenu;
    helpMenu.title = "Help";
    AppMenuItem about;
    about.title = "About";
    helpMenu.items.push_back(about);
    bar.menus.push_back(std::move(helpMenu));

    view.setMenuBar(std::move(bar));

    // 1. Default hidden, yet shortcuts STILL work while hidden!
    assert(!view.isRevealed());
#ifdef __APPLE__
    assert(view.input(makeKey(0, 't', false, false, false, true)));
    assert(!view.input(makeKey(0, 's', false, false, false, true))); // disabled by onValidate
    canSave = true;
    assert(view.input(makeKey(0, 's', false, false, false, true)));
#else
    assert(view.input(makeKey(0, 't', true)));
    assert(!view.input(makeKey(0, 's', true))); // disabled by onValidate
    canSave = true;
    assert(view.input(makeKey(0, 's', true)));
#endif
    assert(newTabCalls == 1 && saveCalls == 1);

    // 2. Standalone Alt toggles reveal cleanly (bar reveal animates smoothly)
    view.handleStandaloneAltToggle();
    assert(view.isRevealed());
    view.tick(0.05f, false);
    assert(view.occupiedHeight() > 0.0f && view.occupiedHeight() < view.style.height);
    view.tick(0.20f, false);
    assert(std::fabs(view.occupiedHeight() - view.style.height) < 0.1f);

    // 3. Custom toggle binding (Ctrl+M) replaces standalone Alt
    view.toggleBinding = MenuBarToggleBinding::customChar('m', true);
    view.handleStandaloneAltToggle(); // ignored when standaloneAlt == false
    assert(view.isRevealed());
    assert(view.input(makeKey(0, 'm', true))); // hides!
    assert(!view.isRevealed());
    assert(view.input(makeKey(0, 'm', true))); // reveals!
    assert(view.isRevealed());

    // 4. Click top-level menu, hover-scrub to Help, then navigate & activate via keyboard
    Renderer r;
    DrawList dl;
    ElementContext ctx;
    ctx.vpW = 800; ctx.vpH = 500;
    view.tick(0.2f, true);
    view.draw(ctx, dl, r, 48.0f);
    assert(!dl.uiOverlayRects.empty() && !dl.texts.empty());

    // Click "File" at x=20, y=60
    InputEvent click{};
    click.type = InputEvent::MouseDown;
    click.x = 20.0f; click.y = 60.0f;
    assert(view.input(click, &r));
    assert(view.isDropdownOpen() && view.openMenuIndex() == 0);

    // Hover-scrub onto "Help" (second menu) -> switches immediately!
    InputEvent scrub{};
    scrub.type = InputEvent::MouseMove;
    scrub.x = 62.0f; scrub.y = 60.0f;
    assert(view.input(scrub, &r));
    assert(view.openMenuIndex() == 1);

    // Keyboard LeftArrow switches back to File, DownArrow selects New Tab, Return triggers and auto-hides
    assert(view.input(makeKey(KeyCode::LeftArrow), &r));
    assert(view.openMenuIndex() == 0);
    assert(view.input(makeKey(KeyCode::DownArrow), &r));
    assert(view.input(makeKey(KeyCode::Return), &r));
    assert(newTabCalls == 2);
    assert(!view.isDropdownOpen());
    assert(!view.isRevealed()); // AutoToggle hides again after menu action!

    // 5. AlwaysVisible mode stays visible, and Linux global-menu deferral respects preferGlobalMenuOnLinux
    view.visibility = MenuBarVisibility::AlwaysVisible;
    assert(view.isRevealed());
    view.visibility = MenuBarVisibility::AutoToggle;
    view.setRevealed(true);
    view.deferredToGlobalMenu = true;
    view.style.preferGlobalMenuOnLinux = true;
    assert(!view.isRevealed()); // Deferred cleanly when Linux global menu is active
    view.style.preferGlobalMenuOnLinux = false;
    assert(view.isRevealed()); // User override shows in-window strip even with global menu

    // 6. Full design customization (custom colors, radii, height, and custom painter hook)
    view.deferredToGlobalMenu = false;
    view.style.height = 32.0f;
    view.style.itemCornerRadius = 8.0f;
    view.style.barBackground = Vec4{0.1f, 0.12f, 0.16f, 0.9f};
    view.customBarBackground = [&](Rect, float, const ElementContext&, DrawList&) { ++customPaintCalls; };
    dl.clear();
    view.tick(0.2f, true);
    view.draw(ctx, dl, r, 48.0f);
    assert(customPaintCalls == 1);

    // 6b. Right-click inside menu bar or open dropdown is consumed and never leaks to a context menu
    {
        InputEvent rc{};
        rc.type = InputEvent::ContextMenu;
        rc.x = 24.0f;
        rc.y = 60.0f; // inside visible bar strip (topY=48, height=32)
        assert(view.input(rc, &r));
        assert(!view.isDropdownOpen());

        // Open File dropdown, then right-click inside it -> consumed, stays open, no activation
        int beforeCalls = newTabCalls;
        InputEvent clickFile{};
        clickFile.type = InputEvent::MouseDown;
        clickFile.x = 24.0f;
        clickFile.y = 60.0f;
        assert(view.input(clickFile, &r) && view.isDropdownOpen());
        rc.x = 40.0f;
        rc.y = 95.0f; // inside File dropdown panel
        assert(view.input(rc, &r) && view.isDropdownOpen() && newTabCalls == beforeCalls);
        // Right-click outside dropdown -> consumed and closes dropdown
        rc.x = 900.0f;
        rc.y = 500.0f;
        assert(view.input(rc, &r) && !view.isDropdownOpen() && newTabCalls == beforeCalls);
    }

    // 7. Global API setters/getters round-trip
    setMenuBarVisibility(MenuBarVisibility::AlwaysVisible);
    assert(menuBarVisibility() == MenuBarVisibility::AlwaysVisible);
    setMenuBarVisibility(MenuBarVisibility::AutoToggle);
    assert(menuBarVisibility() == MenuBarVisibility::AutoToggle);
    auto customBind = MenuBarToggleBinding::customKey(KeyCode::Tab, true, true);
    setMenuBarToggleBinding(customBind);
    assert(!menuBarToggleBinding().standaloneAlt && menuBarToggleBinding().keyCode == KeyCode::Tab);
    setMenuBarToggleBinding(MenuBarToggleBinding::altKey());
    MenuBarStyleConfig customStyle;
    customStyle.height = 30.0f;
    setMenuBarStyle(customStyle);
    assert(menuBarStyle().height == 30.0f);
    return 0;
}
