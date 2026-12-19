#include "elements.hpp"
#include <cassert>
using namespace lg;
static void independentLayout() {
    CardConfig card;
    card.padding = 8;
    CardTitle title;
    title.text = "Info";
    title.measureHeight = [](float w) { assert(w == 100); return 16.f; };
    Rect body{100,80,100,40};
    DrawList out;
    for (auto p : {CardTitle::Position::Top, CardTitle::Position::Bottom,
                   CardTitle::Position::Above, CardTitle::Position::Below}) {
        title.position = p;
        auto layout = layoutCard(cardFrameForContent(body,card,title),card,title);
        assert(layout.content.y == body.y && layout.content.h == body.h);
        assert(layout.title.h == 16 && layout.title.w == 100);
        drawCardTitle({},out,layout,title,card);
        assert(out.texts.back().text == "Info");
    }
    DockItem item;
    item.icon = "sf:star";
    item.badgeLabel = "2";
    drawDockItem({},out,{10,10,40,40},item);
    assert(out.texts.back().text == "2");
    int calls = 0;
    item.drawIcon = item.drawBadge = [&](auto&,auto&,Rect r,ControlState state) {
        assert(r.w == 40 && state.selected);
        ++calls;
    };
    drawDockItem({},out,{10,10,40,40},item,{.selected=true});
    assert(calls == 2);

    ProgressTrack track;
    track.frame = {10,0,100,4};
    track.increment(2);
    assert(track.value == 1);
    track.indeterminate = true;
    track.displayedWhenStopped = false;
    track.period = 2;
    track.bandFraction = .25f;
    track.startAnimation();
    track.tick(1);
    track.draw({},out);
    assert(out.uiMainRects.back().x == 85 && out.uiMainRects.back().w == 25);
    track.stopAnimation();
    track.tick(1);
    out.clear();
    track.draw({},out);
    assert(track.phase == .5f && out.uiMainRects.empty());
    track.style = ProgressTrack::Style::Spinning;
    track.sizeToFit();
    track.startAnimation();
    track.tick(1);
    track.draw({},out);
    assert(track.frame.w == track.frame.h && track.phase == 0 && out.uiMainRects.size() == 24);
}

int main() {
    independentLayout();
    AppCustomization cfg;
    ElementContext c;
    c.custom = &cfg;
    DrawList out;
    cfg.theme.accentColor = Vec4{.35f,.2f,.4f,1};
    cfg.theme.cardBackground = Vec4{.1f,.1f,.15f,1};
    cfg.window.backgroundFill = Vec4{.05f,.05f,.05f,1};
    cfg.window.title = "Panel";
    drawWindowBackground(c,out,cfg.window);
    drawWindowTitle(c,out,{0,0,400,50},cfg.window);
    assert(out.backdropRects.at(0).fillColor.x == .05f && out.texts.at(0).text == "Panel");
    auto card = cfg.controls.card;
    card.padding = 12;
    auto r = drawCardSurface(c,out,{0,0,100,60},card);
    assert(r.w == 76 && out.uiMainRects.at(0).fillColor.x == .1f);
    card.useGlassSurface = true;
    card.glass.blurMix = .3f;
    drawCardSurface(c,out,r,card);
    assert(out.glassMain.at(0).blurMix == .3f);
    ProgressTrack progress;
    progress.frame = {10,0,200,4};
    progress.minimum = 1;
    progress.maximum = 5;
    progress.value = 2;
    progress.reversed = true;
    progress.draw(c,out);
    assert(out.uiMainRects.back().fillColor.x == .35f && out.uiMainRects.back().x == 160);
    progress.maximum = 1;
    assert(progress.fraction() == 0);
    auto dock = layoutDock({0,0,120,80},cfg.dock,5,{0,1});
    assert(dock.frame.w <= 120.001f && dock.items[1].y < dock.items[0].y);
    assert(dock.hit(dock.items[2].center()) == 2);
    drawDockSurface(c,out,dock,cfg.dock);
    assert(out.glassMain.size() == 2);
    auto bar = layoutToolbarItems({0,0,400,60},cfg.toolbar,{40,0,20});
    assert(bar[1].w == 306 && bar.back().right() == 382);
    cfg.toolbar.pillGlass.blurMix = .25f;
    cfg.toolbar.activePillBubbleGlass.blurMix = .75f;
    drawToolbarSlot(c, out, bar[0], cfg.toolbar, {.selected=true});
    assert(out.glassMain.back().blurMix == .75f);
    cfg.toolbar.customItems.emplace_back().render = [&](const SidebarCustomContext& slot) {
        assert(slot.rect.x == bar[0].x);
        putTextCmd(c,slot.drawList,"Slot",slot.rect.x,slot.rect.y,12,FontWeight::Regular,{});
    };
    drawToolbarItems(c,out,cfg.toolbar,bar);
    assert(out.texts.back().text == "Slot");
    auto& lights = cfg.window.trafficLights;
    lights.offsetX = 30;
    lights.showMinimize = false;
    int draws = 0;
    lights.drawLight = [&](int i, const SidebarCustomContext& slot) {
        assert(i != 1 && slot.hovered);
        ++draws;
    };
    drawTrafficLights(c,out,lights,true);
    assert(draws == 2 && hitTestTrafficLights({31,20},lights) == 0);
    cfg.sidebar.side = SidebarConfig::Side::Right;
    assert(sidebarWidthForDrag(cfg.sidebar,200,50) == cfg.sidebar.minWidth);
    cfg.overlays.popoverPadding = 24;
    cfg.overlays.popoverCornerRadius = 15;
    PopoverMenu menu;
    menu.applyStyle(cfg.overlays);
    menu.style.animates = false;
    menu.addItem("Action", 1);
    menu.open({150,20}, 300, 300);
    menu.draw(c,out);
    assert(out.glassOverlay.back().shapes[0].radius == 15 && menu.bounds().h == 76);
    cfg.toolbar.visible = false;
    assert(layoutToolbarItems({0,0,400,60},cfg.toolbar,{40}).empty());
}
