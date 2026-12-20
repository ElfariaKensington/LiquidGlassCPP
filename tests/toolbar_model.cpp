#ifdef NDEBUG
#undef NDEBUG
#endif
#include "elements.hpp"
#include "sf_icons.hpp"
#include <cassert>

using namespace lg;

static void toolbarModel() {
    ToolbarModel bar;
    Rect wide{10, 0, 240, 50};
    assert(bar.items().empty() && bar.layout(wide).visibleItems.empty());
    bar.config.rightInset = 0;
    bar.config.itemGap = 4;
    int changes = 0, added = 0, removed = 0, actions = 0;
    bar.onInsert = [&](auto id) { assert(bar.find(id)); ++added; };
    bar.onRemove = [&](auto id) { assert(!bar.find(id)); ++removed; };
    bar.onSelectionChange = [&](auto id) { assert(id == bar.selectedItemIdentifier()); ++changes; };
    auto make = [](std::string id) {
        ToolbarItem item;
        item.id = std::move(id);
        item.width = 40;
        return item;
    };
    auto a = make("a"), b = make("b"), c = make("c"), d = make("d");
    a.selectable = true;
    a.badge = "2";
    a.label = "First";
    b.visibilityPriority = 1;
    bool allowed = false;
    b.validation = [&] { return allowed; };
    b.action = [&] { ++actions; };
    c.movable = false;
    d.hidden = true;
    assert(bar.append(a) && bar.append(c) && bar.insert(b, 1) && bar.append(d));
    assert(!bar.append(b) && !bar.insert(make("x"), 8) && !bar.append({}));
    assert(added == 4 && !bar.perform("d") && !bar.move("c", 1));
    assert(bar.perform("a") && bar.select("a") && changes == 1);
    auto all = bar.layout(wide, 16);
    assert(all.visibleItems.size() == 3 && all.overflow.empty() && all.overflowFrame.w == 0);
    assert(all.find("a")->state.selected && !all.find("b")->state.enabled);
    assert(all.hit(all.find("a")->frame.center()) == "a");
    assert(!all.hit(all.find("b")->frame.center()) && !bar.perform("b"));
    allowed = true;
    bar.validateVisibleItems(all);
    assert(all.find("b")->state.enabled && bar.perform("b") && actions == 1);

    auto narrow = bar.layout({0,0,60,50}, 16);
    assert(narrow.visibleItems.size() == 1 && narrow.find("b")->frame.w == 40);
    assert(narrow.overflowFrame.x == 44 && narrow.overflowFrame.w == 16);
    assert((narrow.overflow == std::vector<std::string>{"a","c"}));
    assert(bar.move("a", 2) && bar.selectedItemIdentifier() == "a");
    assert((bar.itemIdentifiers() == std::vector<std::string>{"b","c","a","d"}));
    auto medium = bar.layout({0,0,84,50});
    assert(medium.find("b") && medium.find("c") && !medium.find("a"));
    b.width = 100;
    b.autovalidates = false;
    assert(bar.replace(b));
    allowed = false;
    all = bar.layout(wide);
    assert(all.find("b")->state.enabled);
    bar.validateVisibleItems(all);
    assert(!all.find("b")->state.enabled && !bar.perform("b"));
    medium = bar.layout({0,0,84,50});
    assert(!medium.find("b") && medium.find("c") && medium.find("a"));
    a.action = [&] { bar.remove("a"); };
    assert(bar.replace(a) && bar.perform("a"));
    assert(!bar.selectedItemIdentifier() && changes == 2 && removed == 1);
    assert(!bar.remove("a") && !bar.removeAt(6));
    bar.config.visible = false;
    assert(bar.layout(wide).visibleItems.empty() && !bar.perform("b"));
}

static void preferenceToolbar() {
    PreferenceToolbar toolbar;
    toolbar.frame = {10,20,180,48};
    toolbar.model.identifier = "example.preferences";
    int actions = 0;
    auto make = [&](std::string id, bool hidden = false) {
        ToolbarItem item;
        item.id = item.label = item.paletteLabel = item.toolTip = item.accessibilityLabel = id;
        item.selectable = true; item.hidden = hidden;
        item.icon.symbol = "sf:gearshape";
        item.icon.size = 19;
        item.action = [&] { ++actions; };
        return item;
    };
    assert(toolbar.model.append(make("General")) && toolbar.model.append(make("Privacy")) && toolbar.model.append(make("Developer",true)));
    assert(toolbar.model.select("General"));
    assert(toolbar.allowedItemIdentifiers().size()==3 && toolbar.visibleItemIdentifiers().size()==2);
    assert(toolbar.selectableItemIdentifiers().size()==3);
    assert(toolbar.setItemVisible("Developer",true));
    auto layout = toolbar.layout();
    assert(layout.visibleItems.size()==3 && layout.overflow.empty());
    assert(layout.find("General")->state.selected && layout.find("Developer")->frame.right()<=toolbar.frame.right()+.01f);
    ElementContext ctx; ctx.vpW=200; ctx.vpH=100;
    DrawList out;
    toolbar.draw(ctx,out);
    assert(out.glassOverlay.size()==1 && out.texts.size()==6);
    assert(out.texts[0].color.x==out.texts[1].color.x && out.texts[0].color.z==out.texts[1].color.z);
    auto point=layout.find("Privacy")->frame.center();
    auto pointer=InputEvent::signal(InputEvent::MouseDown);pointer.x=point.x;pointer.y=point.y;
    assert(toolbar.input(pointer) && actions==0);
    ctx.mouse=point;out.clear();toolbar.draw(ctx,out);
    assert(out.glassOverlay.size()==2 && out.glassOverlay.back().pressAmount>0);
    pointer.type=InputEvent::MouseUp;pointer.x=0;pointer.y=0;
    assert(toolbar.input(pointer) && actions==0 && toolbar.model.selectedItemIdentifier()=="General");
    pointer.type=InputEvent::MouseDown;pointer.x=point.x;pointer.y=point.y;
    assert(toolbar.input(pointer));pointer.type=InputEvent::MouseUp;assert(toolbar.input(pointer));
    assert(actions==1 && toolbar.model.selectedItemIdentifier()=="Privacy");
    auto key=InputEvent::signal(InputEvent::KeyDown);key.keyCode=KeyCode::Tab;key.ctrl=true;
    assert(toolbar.input(key) && toolbar.model.selectedItemIdentifier()=="Developer");
    key.shift=true;assert(toolbar.input(key) && toolbar.model.selectedItemIdentifier()=="Privacy");
    key.keyCode=0;key.shift=false;key.ctrl=false;key.cmd=true;key.ch='1';
    assert(toolbar.input(key) && toolbar.model.selectedItemIdentifier()=="General");
    assert(toolbar.setItemVisible("Developer",false) && toolbar.visibleItemIdentifiers().size()==2);
    toolbar.displayMode=PreferenceToolbar::DisplayMode::LabelOnly;out.clear();toolbar.draw(ctx,out);
    assert(out.texts.size()==2);
    toolbar.displayMode=PreferenceToolbar::DisplayMode::IconOnly;out.clear();toolbar.draw(ctx,out);
    assert(out.texts.size()==2);
    ctx.windowActive=false;out.clear();toolbar.draw(ctx,out);
    assert(out.glassOverlay.size()==1 && out.glassOverlay[0].hoverAmount==0 && out.glassOverlay[0].pressAmount==0);
    ctx.windowActive=true;
    auto privacy=*toolbar.model.find("Privacy");
    const uint8_t pixel[]={255,0,0,255};
    privacy.icon.artwork=imageArtwork(Image::fromPixels(1,1,pixel));
    privacy.enabled=false;
    assert(toolbar.model.replace(privacy));
    auto disabled=toolbar.layout().find("Privacy")->frame.center();
    pointer.type=InputEvent::MouseDown;pointer.x=disabled.x;pointer.y=disabled.y;
    auto before=actions;
    assert(toolbar.input(pointer));pointer.type=InputEvent::MouseUp;toolbar.input(pointer);
    assert(actions==before && toolbar.model.selectedItemIdentifier()=="General");
    toolbar.displayMode=PreferenceToolbar::DisplayMode::IconAndLabel;out.clear();toolbar.draw(ctx,out);
    assert(out.images.size()==1 && out.images.front().style.layer==ImageLayer::Overlay);
    assert(toolbar.setItemVisible("General",false) && !toolbar.model.selectedItemIdentifier());
    toolbar.model.config.visible=false;out.clear();toolbar.draw(ctx,out);
    assert(out.texts.empty() && !toolbar.input(key));
}

static void preferenceSymbols() {
    std::vector<uint8_t> generic, alpha;
    int w=0,h=0;
    sficons::rasterizeSymbol("unknown",19,2,generic,w,h);
    const char* symbols[]={"gearshape","square.on.square","rectangle.and.pencil.and.ellipsis",
        "magnifyingglass","lock","hand.raised","sparkles","globe","puzzlepiece.extension",
        "gearshape.2","wrench.and.screwdriver"};
    for (auto symbol : symbols) {
        sficons::rasterizeSymbol(symbol,19,2,alpha,w,h);
        assert(alpha!=generic && *std::max_element(alpha.begin(),alpha.end())>180);
    }
}

int main() { toolbarModel(); preferenceToolbar(); preferenceSymbols(); }
