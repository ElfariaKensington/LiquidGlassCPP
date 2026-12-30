#include "glass_app.hpp"
#include <cassert>
#include <cmath>

using namespace lg;
using E = InputEvent;
static E event(E::Type type, Vec2 p = {}) {
    auto e = E::signal(type);
    e.x=p.x; e.y=p.y;
    return e;
}
static E key(uint32_t code, char letter = 0) {
    auto e = E::signal(E::KeyDown);
    e.keyCode = code;
    e.ch = letter;
    return e;
}
static void tap(auto& control, Rect r) {
    assert(r.w>0 && r.h>0);
    assert(control.input(event(E::MouseDown,r.center())));
    assert(control.input(event(E::MouseUp,r.center())));
}
static void settle(auto& control) {
    for (int i=0; i<480 && control.needsAnimation(); ++i) control.tick(1.f/120);
    assert(!control.needsAnimation());
}
static void policies() {
    ios::BarMinimization bar;
    bar.restorationBehavior=ios::RestorationBehavior::AtScrollEdge;
    bar.observeScroll(40,100);
    assert(bar.minimized() && bar.needsAnimation());
    settle(bar);
    assert(bar.safeAreaInset(88,22)==22);
    bar.safeAreaAdjustment=ios::SafeAreaAdjustment::Disabled;
    assert(bar.safeAreaInset(88,22)==88);
    bar.observeScroll(10,100);
    assert(bar.minimized());
    bar.observeScroll(-5,100);
    assert(!bar.minimized());
    bar.tick(1,true);
    assert(!bar.needsAnimation());
    bar.minimizationBehavior=ios::MinimizeBehavior::OnScrollUp;
    bar.resetScroll(90);
    bar.observeScroll(60,100);
    assert(bar.minimized());
    bar.observeScroll(95,100);
    assert(!bar.minimized());
    bar.minimizationBehavior=ios::MinimizeBehavior::Never;
    bar.setMinimized(true);
    assert(!bar.minimized() && bar.progress()==0);
    ScrollView view;
    view.frame={0,0,320,500};
    view.contentSize={320,900};
    DrawList out;
    ElementContext c;
    ios::ScrollEdgeEffect edge;
    edge.draw(c,out,{0,0,320,70},view);
    assert(out.glassMain.empty());
    view.scrollTo({0,80});
    edge.draw(c,out,{0,0,320,70},view);
    assert(out.glassMain.size()==1 && out.glassMain[0].shapes[0].radius==28);
    edge.edge=ios::Edge::Bottom;
    edge.style=ios::ScrollEdgeEffectStyle::Hard;
    edge.draw(c,out,{0,430,320,70},view);
    assert(out.glassMain.back().toolbarSurface==3 && out.glassMain.back().shapes[0].radius==0);
    edge.edge=ios::Edge::Leading;
    edge.direction=ios::LayoutDirection::RightToLeft;
    edge.draw(c,out,{280,0,40,500});
    assert(out.glassMain.back().toolbarSurface==5);

    out.clear();
    ios::BackgroundExtensionEffect extension;
    Rect content{160,0,320,420}, full{0,0,480,500};
    ios::backgroundExtensionEffect(c,out,content,full,false);
    extension.draw(c,out,content,content);
    extension.draw(c,out,{},full);
    assert(out.glassMain.empty());
    extension.opacity=.72f;
    extension.blur=2;
    extension.draw(c,out,content,full);
    assert(out.glassMain.size()==1);
    auto& mirror=out.glassMain[0];
    assert(mirror.toolbarSurface==6 && mirror.shapeCount==2 && mirror.blurMix<=1);
    assert(mirror.shapes[1].cx==320 && mirror.shapes[1].hy==210 && mirror.shapes[0].hx==240);
    assert(std::abs(mirror.transparency-.28f)<1e-5f && mirror.refractionHeight==0);
}

static void tabs() {
    ios::TabBar bar;
    bar.frame={12,640,366,62};
    assert(bar.setTabs({{"home","Home","sf:house"},{"books","Books","sf:book"},
                        {.id="disabled",.title="Hidden",.enabled=false},
                        {.id="search",.title="Search",.role=ios::Tab::Role::Search}}));
    int calls=0, searches=0, previews=0, played=0;
    bar.onChange=[&](auto) { ++calls; };
    bar.onPreview=[&](auto) { ++previews; };
    bar.onSearch=[&] { ++searches; };
    assert(!bar.performBatchUpdates([](auto& t){ t.push_back(t.front()); }));
    auto layout=bar.layout();
    assert(bar.value()=="home" && layout.find("search")->prominent);
    auto home=layout.find("home")->frame;
    auto books=layout.find("books")->frame;
    assert(!bar.input(event(E::MouseDown,layout.find("disabled")->frame.center())));
    assert(bar.input(event(E::MouseDown,home.center())));
    auto drag=books.center()+Vec2{0,110};
    bar.input(event(E::MouseMove,drag));
    assert(bar.preview()=="books" && previews==1 && bar.value()=="home");
    bar.input(event(E::Cancel));
    assert(bar.preview()=="home" && !calls);
    bar.input(event(E::MouseDown,home.center()));
    bar.input(event(E::MouseMove,drag));
    bar.input(event(E::MouseUp,drag));
    assert(bar.value()=="books" && calls==1);
    assert(bar.performBatchUpdates([](auto& t) { std::swap(t[0],t[1]); }));
    assert(bar.selectedTab()->id=="books");
    assert(bar.input(key(KeyCode::RightArrow)) && bar.value()=="home");
    tap(bar,layout.find("search")->frame);
    assert(searches==1 && bar.value()=="search");
    bar.setProminentTabIdentifier("books",true);
    bar.setBottomAccessory(ios::TabAccessory{.action=[&] { ++played; }},true);
    assert(bar.needsAnimation());
    settle(bar);
    auto before=bar.layout();
    assert(before.find("books")->prominent && before.accessory.bottom()<=bar.frame.y);
    tap(bar,before.accessory);
    assert(played==1);
    bar.minimization.observeScroll(40,900);
    settle(bar);
    auto after=bar.layout();
    assert(after.accessoryPlacement==ios::BottomAccessoryPlacement::Inline);
    assert(after.track.right()<=after.accessory.x && after.accessory.right()<=after.find("books")->frame.x);
    assert(after.find("search")->opacity==1 && after.find("home")->opacity==0);
    tap(bar,after.find("search")->frame);
    assert(!bar.minimization.minimized());
    bar.tick(.1f,true);
    int painted=0;
    bar.tick(.1f,false);
    bar.setBottomAccessory(ios::TabAccessory{.content=[&](auto&,auto&,auto,auto,auto){++painted;}});
    auto old=bar.layout().accessory;
    bar.setBottomAccessory({},true);
    assert(!bar.bottomAccessory() && bar.needsAnimation() && !bar.contains(old.center()));
    bar.tick(.05f);
    DrawList fading, gone;
    bar.draw({},fading);
    settle(bar);
    bar.draw({},gone);
    assert(fading.glassOverlay.size()==gone.glassOverlay.size()+1 && !painted);
    bar.direction=ios::LayoutDirection::RightToLeft;
    assert(bar.layout().find("books")->frame.x==bar.frame.x);
    bar.setSidebarAvailable(true);
    bar.preferredPlacement=ios::TabBarPlacement::Sidebar;
    bar.frame={0,0,254,400};
    int headers=0,footers=0;
    bar.sidebarHeader=ios::SidebarAccessory{.content=[&](auto&,auto&,auto,auto){++headers;},.height=56};
    bar.sidebarFooter=ios::SidebarAccessory{.action=[&]{++footers;},.height=32};
    bar.sidebarBottomBar=ios::SidebarAccessory{.action=[&]{++footers;},.height=46};
    auto side=bar.layout();
    assert(side.sidebarHeader.bottom()<=side.slots[0].frame.y);
    assert(side.sidebarFooter.bottom()==side.sidebarBottomBar.y && side.sidebarBottomBar.bottom()==400);
    DrawList sidebar;
    bar.draw({},sidebar);
    assert(headers==1);
    tap(bar,side.sidebarFooter);
    tap(bar,side.sidebarBottomBar);
    assert(footers==2);
    assert(side.placement==ios::TabBarPlacement::Sidebar && side.accessory.w==0 && side.slots.size()==4);
    assert(side.slots[0].frame.y<side.slots[1].frame.y);
    bar.preferredPlacement=ios::TabBarPlacement::BottomBar;
    bar.frame={12,640,180,62};
    bar.maximumVisibleTabs=2;
    DrawList out;
    ElementContext c;
    c.vpW=390; c.vpH=820;
    bar.draw(c,out);
    assert(bar.layout().overflow.size()==2);
    tap(bar,bar.layout().more);
    assert(bar.contextMenu.isOpen() && bar.isModal());
    bar.input(key(KeyCode::Escape));
    assert(!bar.isModal());
    bar.setEnabled(false);
    assert(!bar.input(event(E::MouseDown,home.center())) && !bar.select("home"));
}

static void toolbars() {
    using P=ios::ToolbarItemPlacement;
    using V=ios::ToolbarItemVisibilityPriority;
    ios::NavigationBar bar;
    bar.frame={10,45,390,44};
    bar.title="Collection";
    bar.subtitle="12 items";
    bar.titleAlignment=ios::TitleAlignment::Leading;
    int edits=0, backs=0;
    bar.backAction=[&]{ ++backs; };
    assert(bar.setItems({
        {.id="move",.title="Move",.image="sf:folder",.visibilityPriority=V::low(),.group="organize"},
        {.id="tag",.title="Tag",.image="sf:tag",.visibilityPriority=V::low(),.group="organize"},
        {.id="edit",.title="Edit",.image="sf:pencil",.action=[&]{ ++edits; },.visibilityPriority=V::high()},
        {.id="pin",.title="Share",.image="sf:square.and.arrow.up",.placement=P::TopBarPinnedTrailing},
        {.id="archive",.title="Archive",.placement=P::Overflow,.enabled=false}
    }));
    assert(!bar.append({.id="edit"}));
    auto full=bar.layout();
    assert(full.slots.size()==4 && full.groups.size()==3 && full.overflow.size()==1);
    assert(full.find("move")->group==full.find("tag")->group);
    assert(full.find("pin")->frame.right()==bar.frame.right());
    assert(full.title.x>full.back.right());
    tap(bar,full.back);
    assert(backs==1);
    auto edit=full.find("edit")->frame;
    bar.input(event(E::MouseDown,edit.center()));
    bar.input(event(E::MouseMove,{0,0}));
    bar.input(event(E::MouseUp,{0,0}));
    assert(edits==0);
    tap(bar,edit);
    assert(edits==1);
    bar.frame.w=294;
    auto compact=bar.layout();
    assert(compact.find("edit") && !compact.find("tag") && !compact.find("move"));
    assert(compact.overflow.size()==3 && compact.find("pin"));
    ElementContext c; c.vpH=844; c.vpW=390;
    DrawList out;
    bar.draw(c,out);
    tap(bar,compact.more);
    assert(bar.contextMenu.isOpen() && bar.contextMenu.items.size()==3 && !bar.contextMenu.items.back().enabled);
    bar.input(event(E::Cancel));
    assert(!bar.isModal());
    bar.direction=ios::LayoutDirection::RightToLeft;
    assert(bar.layout().find("pin")->frame.x==bar.frame.x);
    auto tag=*bar.find("tag");
    tag.axisBehavior=ios::AxisBehavior::HorizontalOnly;
    assert(bar.replace(tag));
    bar.frame={5,4,44,380};
    bar.placement=ios::ToolbarPlacement::Leading;
    auto vertical=bar.layout();
    assert(vertical.vertical && !vertical.find("tag") && vertical.find("pin")->frame.bottom()==bar.frame.bottom());
    bar.reservedTabBarExtent=100;
    assert(bar.layout().find("pin")->frame.bottom()<=bar.frame.bottom()-100);
    bar.verticalCompressionBehavior=ios::VerticalCompressionBehavior::PrefersToolbarItems;
    assert(bar.layout().find("pin")->frame.bottom()==bar.frame.bottom());
    bar.setEnabled(false);
    assert(!bar.perform("edit"));
}

static void spacesAndRoles() {
    using Item=ios::BarButtonItem;
    ios::Toolbar bar;
    bar.frame={10,45,380,44};
    bar.setItems({{.id="a",.title="A",.width=44},
                  Item::fixedSpace("gap",14),{.id="b",.title="B",.width=44},
                  Item::flexibleSpace("rest"),{.id="c",.title="C",.width=44}});
    auto plan=bar.layout();
    assert(plan.slots.size()==3 && plan.groups.size()==3 && plan.spacers.size()==2);
    assert(plan.spacers[0].w==14 && plan.spacers[1].w==234);
    assert(plan.slots.front().frame.x==10 && plan.slots.back().frame.right()==390);
    assert(!bar.contains(plan.spacers[0].center()) && !bar.perform("gap"));
    bar.direction=ios::LayoutDirection::RightToLeft;
    assert(bar.layout().find("a")->frame.right()==390);
    bar.frame.w=133;
    assert(bar.layout().overflow.empty() && bar.layout().spacers[0].w==1);
    bar.frame.w=96; // One 44-point item, 8-point gap and a 44-point More button.
    assert(bar.layout().overflow.size()==2);
    bar.frame.w=91;
    assert(bar.layout().overflow.size()==3 && bar.layout().more.w==44);
    ios::TabBar tabs;
    tabs.frame={0,0,350,62};
    assert(tabs.setTabs({{.id="search",.role=ios::Tab::Role::Search},
                         {.id="map",.role=ios::Tab::Role::Prominent},{"home","Home"}}));
    assert(tabs.resolvedProminentIdentifier()=="map" && tabs.layout().find("map")->prominent);
    tabs.setProminentTabIdentifier("home");
    assert(tabs.resolvedProminentIdentifier()=="home");
    tabs.compactTabIdentifiers={{"home","map"}};
    assert(tabs.value()=="map" && !tabs.layout().find("search"));
    tabs.input(event(E::MouseDown,tabs.layout().find("home")->frame.center()));
    tabs.setHidden(true);
    assert(tabs.preview()=="map" && !tabs.state().pressed);
}

static void menus() {
    ios::Menu menu;
    int highlights=0, actions=0;
    menu.addItem("Disabled",1).enabled=false;
    auto& star=menu.addItem("Star",[&] { ++actions; });
    star.keepsMenuPresented=true;
    star.highlightStateUpdateHandler=[&](bool on) { highlights+=on ? 1 : -1; };
    menu.addItem("Unstar",3);
    menu.open({10,10},390,844);
    menu.input(key(0,'s'));
    assert(menu.highlightedItem() && menu.highlightedItem()->label=="Star" && highlights==1);
    menu.input(key(KeyCode::Return));
    assert(actions==1 && menu.isOpen());
    menu.input(key(KeyCode::DownArrow));
    assert(highlights==0);
    menu.tick(1);
    menu.input(key(0,'s'));
    assert(highlights==1);
    menu.close();
    assert(highlights==0 && !menu.needsAnimation());
}

static void crystalGlide() {
    ios::TabBar bar;
    bar.frame={20,640,362,63};
    bar.setTabs({{"a","A","sf:heart"},{"b","B","sf:globe"},{"c","C","sf:circle"},
                 {.id="d",.title="Find",.role=ios::Tab::Role::Search}});
    int changes=0, searches=0;
    bar.onChange=[&](auto){++changes;};
    bar.onSearch=[&]{++searches;};
    auto plan=bar.layout();
    auto a=plan.find("a")->frame.center(), b=plan.find("b")->frame.center();
    auto find=plan.find("d")->frame.center();
    assert(bar.input(event(E::MouseDown,a)));
    for (int i=0;i<40;i++) bar.tick(1.f/60);
    assert(bar.input(event(E::MouseMove,(a+b)*.5f+Vec2{0,80})));
    for (int i=0;i<50;i++) bar.tick(1.f/60);
    DrawList dl;
    bar.draw({},dl);
    assert(dl.glassTopLens.size()==1 && bar.value()=="a" && changes==0);
    assert(dl.glassTopLens.front().lensContentScale==.89f);
    assert(dl.glassTopLens.front().lensAxisScale==1.f);
    assert(dl.texts[0].x<a.x && bar.layout().find("a")->frame==plan.find("a")->frame);
    auto body=dl.glassTopLens.front().shapes[0];
    assert(std::abs(body.cx-(a.x+b.x)*.5f)<.1f && body.cy==a.y && body.hy>bar.frame.h/2);
    assert(dl.glassTopLens.front().blurMix==0 && dl.glassTopLens.front().refractionAmount>8);
#ifdef __APPLE__
    assert(dl.textTints.size()>=2 && dl.texts[0].tint && dl.texts[2].tint);
    DrawList both;
    detail::appendCommands(both,dl);
    detail::appendCommands(both,dl);
    auto second=both.texts[dl.texts.size()].tint;
    assert(second==dl.textTints.size()+dl.texts.front().tint);
    assert(both.textTints[second-1].frame==dl.textTints.front().frame);
#endif
    bar.input(event(E::Cancel));
    settle(bar);
    dl.clear(); bar.draw({},dl);
    assert(dl.glassTopLens.empty() && bar.value()=="a" && !changes);
    bar.glassStyle.hdrMaxHeadroom=1.38f;
    bar.input(event(E::MouseDown,find));
    ElementContext hdr;
    hdr.displayHeadroom=2.1f;
    for(int i=0;i<9;++i) bar.tick(1.f/60);
    dl.clear(); bar.draw(hdr,dl);
    assert(dl.glassOverlay.size()==1 && dl.glassOverlay.front().shapeCount==2);
    assert(dl.glassOverlay.front().mergeSmoothness>=14.f);
    auto flash=dl.glassOverlay.front().contactExposure;
    assert(flash>.31f && flash<.38f);
    auto face=dl.glassOverlay.front().shapes[1];
    assert(std::abs(2*face.hx*face.scale-79)<2);
    auto checkSearch=[&](float opacity) {
        for (int i=0;i<30;++i) bar.tick(1.f/60);
        dl.clear(); bar.draw({},dl);
        assert(dl.glassTopLens.empty());
        auto& icon=dl.texts.back();
        assert(icon.text=="sf:magnifyingglass");
        assert(std::abs(icon.color.w-themeFor({}).textPrimary.w*opacity)<.001f);
        assert(bar.value()=="a" && !changes && !searches);
    };
    checkSearch(.19f);
    assert(dl.glassOverlay.front().contactExposure==0);
    dl.clear(); bar.draw(hdr,dl);
    float held=dl.glassOverlay.front().contactExposure;
    assert(held>.18f && held<.25f && held<flash);
    bar.input(event(E::MouseMove,find-Vec2{12,0}));
    checkSearch(1.f);
    bar.input(event(E::MouseMove,b));
    checkSearch(1.f);
    const auto& joined=dl.glassOverlay.front();
    const auto& circle=joined.shapes[1];
    assert(joined.shapeCount==2 && joined.pointerX<circle.cx);
    assert(std::abs(std::hypot((joined.pointerX-circle.cx)/(circle.hx*circle.stretchX),
                               (joined.pointerY-circle.cy)/(circle.hy*circle.stretchY))-circle.scale)<.001f);
    bar.input(event(E::MouseUp,b));
    assert(!changes && !searches && bar.value()=="a");
    for (int i=0;i<3;++i) bar.tick(1.f/60);
    dl.clear(); bar.draw(hdr,dl);
    assert(dl.glassOverlay.size()==1 && dl.glassOverlay.front().shapeCount==2);
    assert(dl.glassOverlay.front().mergeSmoothness>=14.f);
    settle(bar);
    dl.clear(); bar.draw(hdr,dl);
    assert(dl.glassOverlay.size()==2 && dl.glassOverlay.front().shapeCount==1);
    bar.input(event(E::MouseDown,a));
    bar.input(event(E::MouseMove,b));
    bar.tick(.1f,true);
    dl.clear(); bar.draw({.reducedMotion=true},dl);
    assert(dl.glassTopLens.empty() && bar.value()=="a");
    bar.input(event(E::MouseUp,b));
    assert(changes==1 && bar.value()=="b");
    settle(bar);
    tap(bar,plan.find("d")->frame);
    assert(searches==1 && changes==2);
}

static void morphingMenus() {
    ios::NavigationBar bar;
    bar.frame={16,50,360,44};
    bar.menuPresentation=ios::MenuPresentation::Morphing;
    bar.morphingMenu.caption="Horizons";
    bar.morphingMenu.style.promoteFirstItem=true;
    int firstCount=0, secondCount=0;
    bar.setItems({
        {.id="menu",.image="sf:ellipsis",.placement=ios::ToolbarItemPlacement::Leading,
         .menu={{.label="Details",.symbol="sf:info.circle",.action=[&]{ ++firstCount; }},
                {.label="Palette",.symbol="sf:paintbrush.fill",.action=[&]{ ++secondCount; }},
                {.label="Reset",.symbol="sf:arrow.uturn.backward",.destructive=true}}}
    });
    ElementContext c; c.vpW=393; c.vpH=852;
    DrawList dl;
    bar.draw(c,dl);
    assert(!bar.isModal() && !bar.morphingMenu.isActive());
    auto trigger=bar.layout().find("menu")->frame;
    tap(bar,trigger);
    assert(bar.isModal() && bar.morphingMenu.isOpen() && bar.morphingMenu.isActive());
    for (int i=0;i<25;++i) bar.tick(1.f/60);
    dl.clear(); bar.draw(c,dl);
    assert(bar.morphingMenu.bounds().w==250.f);
    assert(bar.morphingMenu.presentedItemCount()==3);
    assert(dl.glassOverlay.size()==1 && dl.glassOverlay.front().menuSurface==1u);
    auto row1=bar.morphingMenu.presentedItemRect(1);
    assert(row1.w>200.f && row1.h==36.f);
    tap(bar,row1);
    assert(secondCount==1 && !bar.isModal() && bar.morphingMenu.isActive());
    // Mid-close: 2-shape SDF cap bridge active
    for (int i=0;i<9;++i) bar.tick(1.f/60);
    dl.clear(); bar.draw(c,dl);
    assert(dl.glassOverlay.size()==1 && dl.glassOverlay.front().shapeCount==2);
    assert(dl.glassOverlay.front().mergeSmoothness==28.f);
    // Finish close: resting toolbar button resumes
    for (int i=0;i<20;++i) bar.tick(1.f/60);
    assert(!bar.morphingMenu.isActive());

    // Verify GlassStyleOverride precedence in ios::glassEffect
    dl.clear();
    GlassStyleOverride ov;
    ov.variant=GlassVariant::Clear;
    ov.rimHighlightAmount=0.77f;
    ios::glassEffect(c,dl,{20,20,120,44},ios::Glass::regular().interactive(),ios::GlassShape::capsule(),{}, {}, true, ov);
    assert(dl.glassOverlay.size()==1);
    assert(dl.glassOverlay.front().blurMix==makeGlassParams(GlassVariant::Clear,false).blurMix);
    assert(dl.glassOverlay.front().rimHighlightAmount==0.77f);
    // Verify TabBar icon fill masks pixel-by-pixel with the moving crystal bubble
    ios::TabBar iconBar;
    iconBar.frame={16,740,360,62};
    iconBar.setTabs({{"explore","Explore","sf:globe.americas","sf:globe.americas.fill"},
                     {"saved","Saved","sf:heart","sf:heart.fill"}});
    dl.clear();
    iconBar.draw(c,dl);
    bool sawOutline=false, sawFill=false;
    for (const auto& t : dl.texts) {
        if (t.text=="sf:heart" && t.tint>0) {
            assert(t.color.w>0.5f && dl.textTints[t.tint-1].color.w==0.f);
            sawOutline=true;
        }
        if (t.text=="sf:heart.fill" && t.tint>0) {
            assert(t.color.w==0.f && dl.textTints[t.tint-1].color.w>0.5f);
            sawFill=true;
        }
    }
    assert(sawOutline && sawFill);
}

int main() {
    policies();
    tabs();
    crystalGlide();
    toolbars();
    spacesAndRoles();
    menus();
    morphingMenus();
}
