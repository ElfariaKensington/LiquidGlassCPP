#include "elements.hpp"
#include <cassert>

using namespace lg;

static void selectionDragTest() {
    using E = InputEvent;
    for (bool floating : {false, true}) {
        SidebarConfig cfg;
        cfg.selection.mode = SidebarSelectionConfig::Mode::LiquidGlassBubble;
        std::vector<SidebarItem> items(8);
        items[1].hidden = true;
        items[2].style.height = 44;
        items[3] = SidebarItem::sectionHeader("Section");
        items[4] = SidebarItem::separator();
        items[5].enabled = false;
        items[6].selectable = false;
        auto layout = layoutSidebar({40, 10, 180, 300}, items, cfg, {.floating=floating});
        const auto& rows = layout.rows;
        SidebarSelectionDrag drag;
        std::vector<int> commits;
        drag.onCommit = [&](int row) {
            assert(drag.held() == -1 && !drag.dragging() && drag.preview() == -1);
            commits.push_back(row);
        };
        auto send = [&](E e) { return drag.input(e, layout, items, cfg.selection); };
        auto down = [&] { assert(send({E::MouseDown, rows[0].x + 1, rows[0].y + 1})); };
        float grab = rows[0].y + 1 - rows[0].center().y;
        float outside = layout.bounds.right() + 80;
        float y = rows[2].y + 4 + grab; // Cursor above row 2, bubble center inside it.
        assert(!send({E::MouseDown, outside, rows[0].center().y}));
        assert(!send({E::MouseUp, outside, y}));
        down();
        assert(send({E::MouseMove, outside, rows[0].y + 2}) && !drag.dragging());
        assert(send({E::MouseUp, outside, rows[0].y + 2}) && commits.empty());
        down();
        assert(send({E::MouseMove, outside, y}));
        assert(drag.dragging() && drag.preview() == 2 && drag.centerY() == rows[2].y + 4);
        assert(send(E::signal(E::PointerLeave)) && drag.preview() == 2 && commits.empty());
        assert(send({E::MouseUp, outside, y}) && commits == std::vector<int>{2});
        assert(!send({E::MouseUp, outside, y}) && commits.size() == 1);
        down();
        assert(send({E::MouseMove, -30, y}) && drag.preview() == 2);
        assert(send({E::MouseMove, 80, rows[7].center().y + grab}) && drag.preview() == 7);
        assert(send({E::MouseUp, -30, 900}) && commits.back() == 7);
        down();
        assert(send({E::MouseMove, -30, y}));
        assert(send({E::MouseUp, -30, -90}) && commits.back() == 0);
        down();
        assert(send({E::MouseUp, 80, rows[0].y + 1}) && commits.size() == 4);
        for (int row : {3, 4, 5, 6}) {
            down();
            assert(send({E::MouseMove, outside, y}) && drag.preview() == 2);
            assert(send({E::MouseUp, outside, rows[row].center().y + grab}));
            assert(commits.size() == 4);
        }
        for (auto reason : {E::Cancel, E::FocusLost, E::KeyDown}) {
            down();
            assert(send({E::MouseMove, outside, y}));
            auto e = E::signal(reason);
            e.keyCode = KeyCode::Escape;
            assert(send(e) && drag.held() < 0 && !drag.dragging());
            assert(!send({E::MouseUp, 80, rows[2].center().y}) && commits.size() == 4);
        }
        cfg.selection.enableDragGlide = false;
        down();
        assert(send({E::MouseMove, outside, y}) && !drag.dragging());
        assert(send({E::MouseUp, outside, y}) && commits.size() == 4);
        cfg.selection.enableDragGlide = true;
        cfg.selection.tracksOutside = false;
        down();
        assert(send({E::MouseMove, outside, y}) && drag.dragging() && drag.preview() == -1);
        assert(send({E::MouseUp, outside, y}) && commits.size() == 4);
        cfg.selection.tracksOutside = true;
        down();
        assert(send({E::MouseMove, outside, y}));
        items[2].enabled = false;
        assert(send({E::MouseUp, outside, y}) && commits.size() == 4);
        down();
        items.clear();
        assert(send({E::MouseUp, outside, y}) && commits.size() == 4);
    }

    SidebarConfig cfg;
    std::vector<SidebarItem> rows(6);
    auto layout = layoutSidebar({0, 0, 150, 70}, rows, cfg, {.scroll=40});
    assert(layout.dragTarget(-200, rows) == 1 && layout.dragTarget(200, rows) == 3);
    assert(layout.dragTarget(layout.rows[1].bottom() + .5f, rows) == 1);
    assert(layout.dragTarget(layout.rows[2].y - .5f, rows) == 2);
    layout.viewport.h = 0;
    assert(layout.dragTarget(10, rows) == -1);
}

int main() {
    selectionDragTest();
    SidebarSplit split;
    split.config.side = SidebarConfig::Side::Right;
    Rect window{0,0,800,480};
    auto right = split.layout(window);
    assert(right.sidebar.x == 600 && right.content.w == 600);
    assert(split.input({InputEvent::MouseDown,600,100},window));
    assert(split.input({InputEvent::MouseMove,510,100},window));
    assert(split.layout(window).sidebar.w == 290);
    assert(split.input(InputEvent::signal(InputEvent::FocusLost),window));
    assert(split.layout(window).sidebar.w == 200 && !split.dragging());
    split.canCollapseFromWindowResize = true;
    split.minimumContentWidth = 360;
    assert(split.layout({0,0,480,400}).sidebar.w == 0);
    split.setCollapsed(true);
    assert(split.layout(window).content.w == 800);
    split.setCollapsed(false);
    assert(split.layout(window).sidebar.w == 200);

    ElementContext ctx;
    DrawList out;
    auto theme = makeThemeColors(false);
    SidebarConfig cfg;
    Rect bounds{40, 10, 220, 360};
    std::vector<SidebarItem> items;
    drawSidebarContent(ctx, out, theme, layoutSidebar(bounds, items, cfg), items, cfg);
    assert(out.texts.empty() && out.uiOverlayRects.empty() && out.glassOverlay.empty());

    items.resize(4);
    items[0] = SidebarItem::sectionHeader("Section");
    items[1].hidden = true;
    items[3] = SidebarItem::separator();
    auto& item = items[2];
    item.style.height = 42;
    item.style.selectedLabelColor = Vec4{1,0,0,1};
    item.style.selectedFontWeight = FontWeight::Bold;
    item.style.badgeCornerRadius = 3;
    item.label = "Item";
    item.subtitle = "Detail";
    item.badge = "2";
    item.sfIcon = "sf:star";
    item.indentLevel = 1;
    int actions = 0;
    item.onSelect = [&] { ++actions; };
    item.onToggle = [&](bool on) { assert(!on); ++actions; };
    assert(!activateSidebarItem(items[0]) && !activateSidebarItem(items[1]));
    assert(activateSidebarItem(item) && activateSidebarItem(item, true) && actions == 2);
    item.enabled = false;
    assert(!activateSidebarItem(item));
    item.enabled = true;

    cfg.side = SidebarConfig::Side::Right;
    cfg.selection.mode = SidebarSelectionConfig::Mode::LiquidGlassBubble;
    cfg.selection.bubbleGlass.blurMix = .25f;
    item.style.itemGlass.cornerRadius = 5;
    std::string calls;
    auto record = [&](char key) {
        return [&, key](const SidebarCustomContext& c) {
            assert(c.floating && c.tier == 2 && c.clip.w > 0 && c.clip.z > 0);
            calls += key;
        };
    };
    cfg.customHeader = record('H');
    cfg.customFooter = record('F');
    cfg.customBackdrop = record('B');
    cfg.customOverlay = record('O');
    using P = SidebarWidgetSlot::Position;
    for (auto pos : {P::Top, P::AboveItems, P::BelowItems, P::Bottom, P::CustomOverlay})
        cfg.widgets.push_back({pos, 12, 3, {50, 12, 10, 10}, record('W')});
    auto layout = layoutSidebar(bounds, items, cfg, {.floating=true});
    assert(layout.rows[1].h == 0 && layout.rows[2].h == 42);
    assert(layout.rows[2].y == layout.rows[0].bottom() + 2);
    assert(layout.resizeHandle.x == bounds.x && layout.widgets.back().x == 50);
    ctx.mouse = layout.rows[2].center();
    assert(layout.hitTest(ctx.mouse, items) == 2);
    assert(layout.hitTest(layout.rows[0].center(), items) == -1);
    drawSidebarContent(ctx, out, theme, layout, items, cfg, {.selected=2});
    assert(calls == "BHFWWWWWO");
    assert(out.glassOverlay.size() == 1 && out.glassOverlay[0].blurMix == .25f);
    assert(out.glassOverlay[0].shapes[0].radius == 5);
    assert(out.texts.size() == 5 && out.texts[3].text == "Item");
    assert(out.texts[3].weight == FontWeight::Bold && out.texts[3].color.x == 1);
    assert(out.texts[3].clipRect.x > layout.rows[2].x + 20);

    // A single moving mask spans adjacent labels even before the host commits selection.
    {
        SidebarConfig test;
        test.selection.mode = SidebarSelectionConfig::Mode::LiquidGlassBubble;
        test.selection.tintFollowsBubble = true;
        std::vector<SidebarItem> rows(2);
        for (auto& row : rows) {
            row.label = "Row";
            row.sfIcon = "sf:star";
            row.style.labelColor = row.style.iconColor = Vec4::hex(0);
            row.style.selectedLabelColor = row.style.selectedIconColor = Vec4::hex(0xff0000);
        }
        auto l = layoutSidebar({0,0,180,240}, rows, test, {.floating=true});
        auto mark = l.rows[0];
        mark.y = l.rows[0].center().y;
        DrawList frame;
        drawSidebarContent(ctx, frame, theme, l, rows, test, {.selected=0, .lift=1, .selectionFrame=mark});
        assert(frame.texts.size() == 4 && frame.glassTopLens.size() == 1);
        assert(frame.glassTopLens.front().lensContentScale == .89f);
        for (const auto& t : frame.texts) {
#ifdef __APPLE__
            const auto& shape = frame.glassTopLens[0].shapes[0];
            assert(t.tint == 1 && frame.textTints.size() == 1);
            const auto& tint = frame.textTints.front();
            assert(tint.frame.center().y == shape.cy && tint.frame.h == 2 * shape.hy);
            assert(tint.color.x == 1 && t.color.x == 0);
#else
            assert(t.color.x > 0 && t.color.x < 1);
#endif
        }
    }

    calls.clear();
    out.clear();
    item.customBackground = record('B');
    item.customLeading = record('L');
    item.customContent = [&](const SidebarCustomContext& c) {
        assert(c.selected && c.hovered && c.pressed && c.rect.w < layout.rows[2].w);
        calls += 'C';
    };
    item.customTrailing = record('T');
    item.customOverlay = record('O');
    drawSidebarRow(ctx, out, theme, layout.rows[2], item, {{true,true,true}, true, {}, 1});
    assert(calls == "BLTCO" && out.texts.empty() && out.glassTopLens.size() == 1);
    assert(actions == 2);

    cfg = {};
    layout = layoutSidebar({0,0,200,40}, items, cfg, {.scroll=500});
    assert(layout.scroll == layout.maxScroll && layout.scroll > 0);
    assert(layout.hitTest({50,-1}, items) < 0);
    assert(layout.hitTest({50,10}, items) == 2);
    item.enabled = false;
    assert(layout.hitTest({50,10}, items) < 0);
}
