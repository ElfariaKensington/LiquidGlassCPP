#include "elements.hpp"
#include "image_renderer.inl"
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
    assert(b.contextMenu.highlightedItem() && b.contextMenu.highlightedItem()->id == 31); // Always opens with selected item highlighted
    auto box = b.contextMenu.bounds();
    // Default macOS NSPopUpButton opens directly over the button aligned to the checked row ("Last").
    assert(box.y <= b.frame.y && box.bottom() >= b.frame.bottom());
    // Clicking disabled row ("Unavailable") keeps menu open.
    click(box.y + 40);
    assert(b.isOpen() && source == 31);
    // Clicking "First" selects 17 and closes.
    click(box.y + 15);
    assert(!b.isOpen() && source == 17);
    // Press-drag-release from button down to "Last" commits 31 on MouseUp.
    assert(host.input(mouse(InputEvent::MouseDown, 20, 20)));
    box = b.contextMenu.bounds();
    host.input(mouse(InputEvent::MouseMove, 20, box.bottom() - 15));
    assert(b.contextMenu.highlightedItem() && b.contextMenu.highlightedItem()->id == 31);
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
    b.pullsDown = true;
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

    // Also verify default macOS pop-up mode shifts vertically so checked item covers the button
    // and shifts horizontally so item text aligns with button label.
    PopUpButton macPop;
    macPop.frame = {180, 140, 160, 24};
    macPop.addItem("All windows from last session", 1);
    macPop.addItem("All non-private windows from last session", 2);
    macPop.addItem("A new window", 3);
    macPop.addItem("A new private window", 4);
    macPop.setValue(3);
    ElementContext wideCtx;
    wideCtx.vpW = 640; wideCtx.vpH = 400;
    assert(macPop.open(wideCtx));
    auto mbox = macPop.contextMenu.bounds();
    assert(mbox.x < macPop.frame.x);       // Checkmark gutter shifted left of button edge
    assert(mbox.w > macPop.frame.w);       // Auto-fits long item width instead of truncating to 160pt
    assert(mbox.y < macPop.frame.y && mbox.bottom() > macPop.frame.bottom()); // Row 3 sits directly over button
    macPop.close();

    // Wide button with short items: menu width matches button width (never narrower than dropdown).
    Renderer popRenderer;
    PopUpButton widePop;
    widePop.frame = {180, 140, 296, 24};
    widePop.addItem("Start Page", 1);
    widePop.addItem("Homepage", 2);
    widePop.addItem("Empty Page", 3);
    widePop.addItem("Same Page", 4);
    widePop.setValue(1);
    assert(widePop.open(wideCtx));
    DrawList wideDl;
    widePop.draw(wideCtx, wideDl, &popRenderer);
    auto wbox = widePop.contextMenu.bounds();
    assert(wbox.w == widePop.frame.w);
    assert(wbox.x < widePop.frame.x);
    widePop.close();

    // Fitted button with icon items: menu width matches button width.
    PopUpButton iconPop;
    iconPop.frame = {180, 140, 151, 24};
    iconPop.addItem("Example", 1).reserveIcon = true;
    iconPop.addItem("Second option", 2).reserveIcon = true;
    iconPop.setValue(2);
    assert(iconPop.open(wideCtx));
    DrawList iconDl;
    iconPop.draw(wideCtx, iconDl, &popRenderer);
    auto ibox = iconPop.contextMenu.bounds();
    assert(ibox.w == iconPop.frame.w);
    assert(ibox.x < iconPop.frame.x);
    iconPop.close();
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

static void overlayLayeringAndAllFloatingElements() {
    auto flatSplit = [](std::span<const GlassCmdGPU> glass) {
        std::vector<std::vector<GlassCmdGPU>> batches;
        if (!glass.empty()) batches.emplace_back(glass.begin(), glass.end());
        return batches;
    };
    auto findPassWithText = [](const std::vector<detail::OverlayPass>& passes, const std::string& needle) -> int {
        for (size_t i = 0; i < passes.size(); ++i) {
            for (const auto& t : passes[i].texts) {
                if (t.tier == 2 && t.text == needle) return int(i);
            }
        }
        return -1;
    };

    ElementContext ctx;
    ctx.vpW = 640; ctx.vpH = 480;
    ThemeColors tc = themeFor(ctx);
    Renderer renderer;

    // The isolated rectangular panel uses a scale-aware blur. A menu or a
    // beaked popover with the same base material keeps its usual rendering.
    {
        DrawList out;
        {
            DrawList::ScopedOverlayGroup panel(out, DrawList::OverlayLayer::Popover);
            auto glass = makeGlassCmd(ctx, {20, 30, 300, 180}, 22, GlassVariant::Menu);
            glass.menuSurface = 1;
            out.glassOverlay.push_back(glass);
        }
        drawFloatingPopover(ctx, out, {20, 30, 300, 180}, {170, 20});
        drawGlassMenu(ctx, out, tc, {40, 40, 180, 60}, {"Cut", "Copy"}, {}, 0, 1);
        auto passes = detail::overlayPasses(out, flatSplit);
        assert(passes.size() == 3 && passes[0].usesPopoverBlur());
        assert(!passes[1].usesPopoverBlur() && !passes[2].usesPopoverBlur());
        setDefaultMaterialStyle(MaterialStyle::Vibrant);
        auto vibrant = detail::overlayPasses(out, flatSplit);
        assert(vibrant[0].usesPopoverBlur() && vibrant[1].usesPopoverBlur() && vibrant[2].usesPopoverBlur());
        setDefaultMaterialStyle(MaterialStyle::Standard);
        assert(out.glassOverlay.front().menuSurface == 1);
    }

    // 1. PopUpButton drawn BEFORE subsequent overlay checkboxes/labels (exact Settings sheet case)
    {
        PopUpButton popup;
        popup.overlay = true;
        popup.frame = {120, 40, 260, 24};
        popup.addItem("Downloads", 1);
        popup.addItem("Desktop", 2);
        popup.addItem("Ask for each download", 3);
        popup.setValue(1);
        assert(popup.open(ctx));

        DrawList out;
        popup.draw(ctx, out);
        drawCheckbox(ctx, out, tc, 120, 76, true, "Restore windows and tabs from last session", {}, nullptr, {}, false, true);
        drawCheckbox(ctx, out, tc, 120, 106, false, "Open safe files after downloading", {}, nullptr, {}, false, true);

        auto passes = detail::overlayPasses(out, flatSplit);
        int checkPass = findPassWithText(passes, "Restore windows and tabs from last session");
        int menuPass = findPassWithText(passes, "Ask for each download");
        assert(checkPass >= 0 && menuPass > checkPass);
        assert(!passes[menuPass].glass.empty());
    }

    // 2. PopUpButton inside ModalSheet followed by checkboxes + glassTopLens + ToolTip
    {
        ModalSheet sheet;
        sheet.size = {520, 340};
        sheet.open();
        PopUpButton popup;
        popup.overlay = true;
        popup.addItem("Option A", 1);
        popup.addItem("Option B", 2);
        popup.setValue(1);
        popup.frame = {100, 100, 200, 24};
        assert(popup.open(ctx));

        DrawList out;
        putTextCmd(ctx, out, "ToolbarLabel", 20, 14, 12, FontWeight::Regular, tc.textPrimary, 0, 2);
        out.glassTopLens.push_back(makeGlassCmd(ctx, {10, 4, 80, 24}, 12, GlassVariant::LensKnob));
        sheet.content = [&](const ElementContext& c, DrawList& dl, Rect sh, ControlState) {
            popup.frame = {sh.x + 20, sh.y + 40, 200, 24};
            popup.draw(c, dl);
            drawCheckbox(c, dl, tc, sh.x + 20, sh.y + 80, true, "AfterPopupInSheet", {}, nullptr, {}, false, true);
        };
        sheet.draw(ctx, out);
        drawToolTipLabel(ctx, out, {200, 20, 80, 22}, "TopTip");

        auto passes = detail::overlayPasses(out, flatSplit);
        int toolbarIdx = findPassWithText(passes, "ToolbarLabel");
        int lensIdx = -1;
        for (size_t i = 0; i < passes.size(); ++i) {
            if (!passes[i].glass.empty() && passes[i].rects.empty() && passes[i].texts.empty()) {
                lensIdx = int(i); break;
            }
        }
        int sheetCheckIdx = findPassWithText(passes, "AfterPopupInSheet");
        int popupMenuIdx = findPassWithText(passes, "Option B");
        int tipIdx = findPassWithText(passes, "TopTip");
        assert(toolbarIdx >= 0 && lensIdx > toolbarIdx);
        assert(sheetCheckIdx > lensIdx);
        assert(popupMenuIdx > sheetCheckIdx);
        assert(tipIdx > popupMenuIdx);
    }

    // 3. PopUpButton inside ScrollView escapes container clip & sorts above ScrollView scrollbar
    {
        ScrollView sv;
        sv.frame = {40, 40, 260, 60};
        sv.contentSize = {260, 240};
        sv.autoHide = false;
        PopUpButton popup;
        popup.overlay = true;
        popup.frame = {50, 50, 180, 24};
        popup.addItem("First", 1);
        popup.addItem("Second", 2);
        popup.addItem("Third", 3);
        popup.setValue(1);
        assert(popup.open(ctx));
        sv.content = [&](const ElementContext& c, DrawList& dl, Rect, ControlState) {
            popup.draw(c, dl);
        };
        DrawList out;
        sv.draw(ctx, out);
        auto passes = detail::overlayPasses(out, flatSplit);
        int menuPass = findPassWithText(passes, "Third");
        assert(menuPass >= 0 && !passes[menuPass].glass.empty());
        assert(passes[menuPass].glass[0].clipRect.w == 0 || passes[menuPass].glass[0].clipRect.w > sv.frame.h);
    }

    // 4. PopUpButton inside AlertPresenter accessory escapes clip and sorts above Alert buttons
    {
        AlertPresenter alert;
        PopUpButton popup;
        popup.overlay = true;
        popup.addItem("Keep", 1);
        popup.addItem("Remove", 2);
        popup.setValue(1);
        AlertOptions opts;
        opts.headline = "Confirm";
        opts.suppression = AlertSuppression{"Do not ask again", false};
        opts.actions = {{1, "OK", AlertActionRole::Default}};
        opts.accessory.height = 28;
        opts.accessory.draw = [&](const ElementContext& c, DrawList& dl, Rect area, ControlState) {
            popup.frame = {area.x, area.y, area.w, 24};
            if (!popup.isOpen()) popup.open(c);
            popup.draw(c, dl);
        };
        assert(alert.present(opts, [](AlertResult) {}));
        DrawList out;
        alert.draw(ctx, out, renderer);
        auto passes = detail::overlayPasses(out, flatSplit);
        int alertBtnPass = findPassWithText(passes, "OK");
        int accMenuPass = findPassWithText(passes, "Remove");
        assert(alertBtnPass >= 0 && accMenuPass > alertBtnPass);
    }

    // 5. drawGlassMenu sorts above subsequent overlay controls
    {
        DrawList out;
        drawGlassMenu(ctx, out, tc, {40, 40, 180, 60}, {"Cut", "Copy"}, {}, 0, 1);
        putTextCmd(ctx, out, "LaterControl", 60, 60, 13, FontWeight::Regular, tc.textPrimary, 0, 2);
        auto passes = detail::overlayPasses(out, flatSplit);
        int laterPass = findPassWithText(passes, "LaterControl");
        int menuPass = findPassWithText(passes, "Copy");
        assert(laterPass >= 0 && menuPass > laterPass);
    }

    // 6. Main-layer TableView scrollbar stays in uiMainRects, not uiOverlayRects
    {
        TableView tv;
        tv.overlay = false;
        tv.frame = {0, 0, 240, 80};
        tv.config.showHeader = false;
        std::vector<TableRow> rows;
        for (int i = 0; i < 12; ++i) rows.push_back({std::to_string(i), {"Row " + std::to_string(i)}});
        tv.setRows(rows);
        DrawList out;
        tv.draw(ctx, out, renderer);
        assert(out.uiOverlayRects.empty() && !out.uiMainRects.empty());
    }

    // 7. Activation must not change either theme's menu elevation.
    for (bool dark : {false, true}) {
        ElementContext menuCtx = ctx;
        menuCtx.darkMode = dark;
        menuCtx.windowActive = true;
        const Rect box{20, 20, 200, 120};
        auto active = makeGlassCmd(menuCtx, box, 14.f, GlassVariant::Menu);
        menuCtx.windowActive = false;
        auto inactive = makeGlassCmd(menuCtx, box, 14.f, GlassVariant::Menu);
        assert(active.shadowAlpha > 0.f && inactive.shadowAlpha == active.shadowAlpha);
        assert(inactive.shadowBlur == active.shadowBlur && inactive.shadowOffsetY == active.shadowOffsetY);
    }

    // 8. Right-click (ContextMenu) inside open PopUpButton menu or on closed PopUpButton is consumed
    {
        PopUpButton popup;
        popup.frame = {100, 100, 180, 24};
        popup.addItem("Alpha", 1);
        popup.addItem("Beta", 2);
        popup.setValue(1);
        int changes = 0;
        popup.onChange = [&](int) { ++changes; };

        InputEvent rc{};
        rc.type = InputEvent::ContextMenu;
        rc.x = 140; rc.y = 112;
        // Closed button: consumes right-click over button, does not open menu.
        assert(popup.input(rc, ctx) && !popup.isOpen() && changes == 0);
        rc.x = 10; rc.y = 10;
        assert(!popup.input(rc, ctx));

        // Open menu: right-click inside menu is consumed, keeps menu open, no change.
        assert(popup.open(ctx));
        Rect mb = popup.contextMenu.bounds();
        rc.x = mb.center().x; rc.y = mb.center().y;
        assert(popup.input(rc, ctx) && popup.isOpen() && changes == 0);
        // Right-click outside open menu: consumed and dismisses menu.
        rc.x = 10; rc.y = 10;
        assert(popup.input(rc, ctx) && !popup.isOpen() && changes == 0);
    }

    // 9. ScopedPopoverTransform scales & fades checkboxes, PopUpButtons, and labels proportionally
    // during popover bloom/retract while skipping escaped Menu overlays and truncating at scale 0.
    {
        DrawList out;
        Rect box{100, 50, 320, 200};
        Vec2 beak{260, 40};
        auto xf = drawFloatingPopover(ctx, out, box, beak, 0.5f);
        assert(std::abs(xf.scale - 0.5f) < 0.01f && xf.opacity > 0.7f && xf.opacity < 0.75f);

        PopUpButton popup;
        popup.overlay = true;
        popup.frame = {box.x + 140, box.y + 80, 160, 24};
        popup.addItem("Choose", 1);
        popup.addItem("100%", 2);
        popup.setValue(1);

        {
            ScopedPopoverTransform scope(out, xf, box);
            drawCheckbox(ctx, out, tc, box.x + 90, box.y + 44, true, "Enable content blockers", {}, nullptr, {}, false, true);
            popup.draw(ctx, out);
        }
        // Every text emitted inside the popover must be scaled by xf.scale (~0.5) and faded by xf.opacity.
        assert(!out.texts.empty());
        for (const auto& t : out.texts) {
            assert(std::abs(t.drawScale - xf.scale) < 0.01f);
            assert(t.color.w <= xf.opacity + 0.01f);
        }
        // Checkbox rect and popup button rect must be scaled by 0.5x (not full 14px/24px size).
        assert(!out.uiOverlayRects.empty());
        for (const auto& r : out.uiOverlayRects) {
            assert(r.h <= 14.0f); // 24 * 0.5 = 12 <= 14
            assert(r.fillColor.w <= xf.opacity + 0.01f);
        }

        // Scale 0 drops all emitted commands cleanly without leaving dangling overlayStarts.
        DrawList zeroOut;
        auto zeroXf = drawFloatingPopover(ctx, zeroOut, box, beak, 0.0f);
        {
            ScopedPopoverTransform scope(zeroOut, zeroXf, box);
            drawCheckbox(ctx, zeroOut, tc, box.x + 90, box.y + 44, true, "Hidden", {}, nullptr, {}, false, true);
            popup.draw(ctx, zeroOut);
        }
        assert(zeroOut.texts.empty() && zeroOut.uiOverlayRects.empty() && zeroOut.glassOverlay.empty());
    }
}

static void opaquePopupSurface() {
    auto popup = choices();
    popup.config.cornerRadius = -1.f;
    popup.overlay = true;
    ElementContext ctx;
    DrawList out;
    for (bool dark : {false, true}) {
        ctx.darkMode = dark;
        for (bool active : {false, true}) {
            ctx.windowActive = active;
            out.clear();
            popup.draw(ctx, out);
            assert(out.glassOverlay.empty() && out.uiOverlayRects.size() == 1);
            auto fill = out.uiOverlayRects.front().fillColor;
            assert(fill.w == 1.f && fill.x == fill.y && fill.y == fill.z);
            assert(fill.x == Vec4::hex(dark ? 0x3b3b3b : 0xeaeaea).x);
            assert(out.uiOverlayRects.front().radius == popup.frame.h / 2.f);
        }
    }
    popup.setEnabled(false);
    out.clear();
    popup.draw(ctx, out);
    assert(out.uiOverlayRects.front().fillColor.w == 1.f);
}

static void glassControlSurface() {
    auto b = choices();
    b.overlay = true;
    b.config.cornerRadius = -1.f;
    b.glassStyle.emplace();
    b.setValue(17);
    ElementContext ctx;
    DrawList out;
    b.draw(ctx, out);
    assert(out.glassMain.empty() && out.glassOverlay.size() == 1);
    auto surface = out.glassOverlay.front();
    assert(surface.shapes[0].radius == b.frame.h / 2.f);
    assert(surface.shadowAlpha > 0.f && surface.shadowBlur > 0.f);
    assert(surface.fillColor.w < .4f);
    assert(out.texts.front().text == "First");
    // A deactivated window still uses true translucent glass.
    ctx.windowActive = false;
    out = {};
    b.draw(ctx, out);
    auto inactive = out.glassOverlay.front();
    assert(inactive.fillColor.w == surface.fillColor.w);
    assert(inactive.refractionAmount == surface.refractionAmount);
    assert(inactive.shadowAlpha == surface.shadowAlpha);
    assert(inactive.hoverAmount == 0.f && inactive.pressAmount == 0.f);
    ctx.windowActive = true;
    assert(b.open(ctx));
    out = {};
    b.draw(ctx, out);
    assert(out.glassOverlay.size() == 2);
    b.setEnabled(false);
    out = {};
    b.draw(ctx, out);
    assert(out.glassOverlay.size() == 1);
    assert(out.glassOverlay.front().transparency > surface.transparency);
}

int main() {
    opaquePopupSurface();
    glassControlSurface();
    keyboard();
    callbackLifetime();
    pointerAndBinding();
    layoutAndCustomization();
    overlayLayeringAndAllFloatingElements();
}
