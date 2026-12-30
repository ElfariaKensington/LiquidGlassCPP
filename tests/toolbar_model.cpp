#ifdef NDEBUG
#undef NDEBUG
#endif
#include "elements.hpp"
#include "sf_icons.hpp"
#include <cassert>

using namespace lg;

static void toolbarBackdrop() {
    ElementContext context{};
    DrawList frame;
    const Rect chrome{40, 0, 960, 52};
    drawToolbarBackdrop(context, frame, chrome, false, 24, {});
    drawToolbarBackdrop(context, frame, chrome, true, 0, {});
    drawToolbarBackdrop(context, frame, chrome, true, 24, {}, .5f);
    drawToolbarBackdrop(context, frame, chrome, true, 12, {}, 0.f);
    assert(frame.glassMain.size() == 3);
    const auto& standard = frame.glassMain[0];
    assert(standard.shapes[0].hy == 26 && standard.shapes[0].radius == 0);
    assert(standard.refractionAmount == 0 && standard.blurMix == 1.f);
    for (int i : {1, 2}) {
        const auto& glass = frame.glassMain[i];
        assert(glass.shapes[0].hy == 39 && glass.shapes[0].radius == 26);
        assert(glass.refractionAmount == 2.25f && glass.dispersion == 0.f);
        assert(glass.saturation == 1.98f && glass.hdrMaxHeadroom == 1.f);
    }
    assert(frame.glassMain[1].blurMix == 0.f && frame.glassMain[2].blurMix == 1.f);
    assert(frame.glassMain[2].transparency == .5f);
    float previous = -1.f;
    for (int frost = 0; frost <= 24; ++frost) {
        DrawList list;
        drawToolbarBackdrop(context, list, chrome, true, float(frost), {});
        drawTabTrack(context, list, {100, 8, 620, 36});
        const auto& body = list.glassMain.front();
        assert(body.blurMix > previous && body.blurMix <= 1.f);
        assert(body.refractionAmount == 2.25f && body.saturation == 1.98f);
        assert(list.glassMain.back().blurMix == 0.f);
        previous = body.blurMix;
    }
    for (bool liquid : {false, true}) {
        DrawList list;
        drawToolbarBackdrop(context, list, chrome, liquid, 0, {});
        drawTabTrack(context, list, {100, 8, 620, 36});
        const auto& track = list.glassMain.back();
        assert((track.refractionAmount > 0.f) == liquid);
        assert(track.fillColor.w == (liquid ? .60f : .09f));
        drawTabTrack(context, list, {100, 100, 620, 36});
        assert(list.glassMain.back().refractionAmount == 0.f);
    }
    {
        ElementContext dark{};
        dark.darkMode = true;
        dark.frostedToolbar = true;
        const Rect pill{100, 11, 220, 30};
        const auto selected = makeTabGlassCmd(dark, pill, 1.f);
        const auto lifted = makeTabGlassCmd(dark, pill, 1.f, true);
        dark.frostedToolbar = false;
        const auto liquid = makeTabGlassCmd(dark, pill, 1.f);
        assert(selected.tabContact < .05f && selected.fillColor.x > liquid.fillColor.x);
        assert(liquid.tabContact == 1.f && lifted.tabContact == 1.f);
    }
    context.displayHeadroom = 2.f;
    for (int mode = 0; mode < 3; ++mode) {
        context.windowActive = mode != 1;
        context.hdrMaxHeadroom = mode == 2 ? 1.f : 1.26f;
        DrawList list;
        drawToolbarBackdrop(context, list, chrome, true, 10, {});
        drawTabTrack(context, list, {100, 8, 620, 36});
        const auto& body = list.glassMain.front();
        const auto& track = list.glassMain.back();
        assert(body.saturation == 1.98f && !body.toolbarSurface);
        if (mode == 0) {
            assert(body.hdrMaxHeadroom > 1.08f && body.hdrMaxHeadroom < 1.09f);
            assert(track.hdrMaxHeadroom > 1.19f && track.hdrMaxHeadroom < 1.20f);
        } else {
            assert(body.hdrMaxHeadroom == 1.f && track.hdrMaxHeadroom == 1.f);
        }
        DrawList frosted;
        drawToolbarBackdrop(context, frosted, chrome, false, 0, {});
        const auto& background = frosted.glassMain.front();
        assert(background.toolbarSurface && background.hdrMaxHeadroom == 1.f);
        assert(background.saturation == 1.f && background.blurMix == 1.f);
    }
}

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
    const Rect privacyFrame = layout.find("Privacy")->frame;
    auto drag = [&](Vec2 p, bool reducedMotion = false) {
        pointer.type = InputEvent::MouseMove;
        ctx.mouse = p;
        pointer.x = p.x; pointer.y = p.y;
        assert(toolbar.input(pointer));
        for (int i = 0; i < 30; ++i) toolbar.tick(.016f, reducedMotion);
        out.clear();
        toolbar.draw(ctx, out);
        assert(out.glassOverlay.size() == 2);
        return out.glassOverlay.back();
    };
    const auto right = drag(layout.find("Developer")->frame.center());
    assert(right.pressAmount == 1 && std::abs(right.pointerX - (right.shapes[0].cx + right.shapes[0].hx)) < .001f);
    assert(right.shapes[0].cx > point.x && right.shapes[0].hx > privacyFrame.w / 2);
    assert(out.texts[2].x == out.texts[3].x && std::abs(out.texts[2].x - right.shapes[0].cx) < .001f);
    assert(out.texts[2].drawScale > out.texts[2].drawScaleY);
    assert(std::abs(out.texts[3].drawScale * privacyFrame.w - right.shapes[0].hx * 2) < .001f);
    const auto below = drag({point.x, 98});
    assert(below.pointerX == point.x);
    assert(std::abs(below.pointerY - (below.shapes[0].cy + below.shapes[0].hy)) < .001f);
    assert(below.shapes[0].cy > point.y && below.shapes[0].hy > privacyFrame.h / 2);
    assert(out.texts[2].drawScaleY > out.texts[2].drawScale);
    const auto reduced = drag({point.x, 98}, true);
    assert(reduced.shapes[0].cy == point.y && reduced.pressAmount == 1);
    const auto back = drag({point.x - 3, point.y});
    assert(back.pointerX == point.x - 3 && back.pointerY == point.y);
    pointer.type=InputEvent::MouseUp;pointer.x=0;pointer.y=0;
    assert(toolbar.input(pointer) && actions==0 && toolbar.model.selectedItemIdentifier()=="General");
    for (int i = 0; i < 45; ++i) toolbar.tick(.016f);
    out.clear();toolbar.draw(ctx,out);
    assert(out.glassOverlay.size()==1);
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
        "gearshape.2","wrench.and.screwdriver","shield.lefthalf.filled",
        "puzzlepiece.extension.fill","book","checkmark.shield.fill","checkmark.circle.fill",
        "exclamationmark.circle.fill","hand.raised.fill","safari","eyeglasses","chevron.up",
        "video.fill","mic.fill","location.fill","arrow.down.circle.fill","macwindow.on.rectangle",
        "bell.badge.fill","gearshape.fill","clock.fill","fireworks","hammer.fill","paintbrush.fill",
        "person.crop.circle","chevron.right.2","lock.shield.fill","eye.slash.circle.fill",
        "arrow.uturn.backward","speaker.slash.fill","speaker.wave.2.fill","link","doc.on.doc",
        "printer","return","chevron.backward","ellipsis","laptopcomputer","square.stack.fill",
        "square.stack","star.fill","rectangle.stack","photo","arrow.down","eye.slash.fill",
        "exclamationmark.shield.fill","exclamationmark.triangle.fill","shield.slash.fill",
        "heart","globe.americas","globe.americas.fill","map","mappin.circle.fill","arrow.right",
        "arrow.right.circle","arrow.down.right.and.arrow.up.left","bookmark","bookmark.fill","sun.min","list.bullet"};
    for (auto symbol : symbols) {
        sficons::rasterizeSymbol(symbol,19,2,alpha,w,h);
        assert(alpha!=generic && *std::max_element(alpha.begin(),alpha.end())>180);
    }
}

static void toolbarSymbolInkMetrics() {
    constexpr float pointSize = 16.f;
    constexpr float scale = 2.f;
    struct Expected { const char* symbol; float width, height; };
    const Expected symbols[] = {{"sidebar.left", 1.156f, .906f},
        {"chevron.down", .844f, .469f}, {"shield.lefthalf.filled", .813f, .969f},
        {"square.and.arrow.up", .875f, 1.094f}, {"arrow.down.circle", 1.f, 1.f}};
    for (const auto& expected : symbols) {
        std::vector<uint8_t> alpha;
        int width = 0, height = 0;
        sficons::rasterizeSymbol(expected.symbol, pointSize, scale, alpha, width, height, true);
        int left = width, right = -1, top = height, bottom = -1;
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                if (alpha[static_cast<size_t>(y) * width + x] < 128) continue;
                left = std::min(left, x); right = std::max(right, x);
                top = std::min(top, y); bottom = std::max(bottom, y);
            }
        }
        assert(right >= left && bottom >= top);
        const float inkWidth = (right - left + 1) / (pointSize * scale);
        const float inkHeight = (bottom - top + 1) / (pointSize * scale);
        assert(inkWidth <= expected.width + .08f && inkHeight <= expected.height + .08f);
        assert(std::max(inkWidth / expected.width, inkHeight / expected.height) >= .83f);
    }
}

int main() { toolbarBackdrop(); toolbarModel(); preferenceToolbar(); preferenceSymbols(); toolbarSymbolInkMetrics(); }
