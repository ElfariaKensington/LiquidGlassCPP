#include "glass_app.hpp"
#include <cassert>
#include <cmath>

using namespace lg;
using E = InputEvent;
static E pointer(E::Type type, float x, float y) {
    auto event = E::signal(type);
    event.x = x;
    event.y = y;
    return event;
}
static E key(uint32_t code) {
    auto event = E::signal(E::KeyDown);
    event.keyCode = code;
    return event;
}
static void materials() {
    using namespace lg::ios;
    auto original = Glass::regular();
    auto tinted = original.tint(Vec4::hex(0x125566)).interactive();
    assert(!original.tintColor && !original.isInteractive);
    assert(tinted.tint({}).interactive(false) == original);
    ElementContext c;
    DrawList out;
    Rect box{10,10,90,40};
    glassEffect(c,out,box);
    assert(out.glassMain.size() == 1 && out.glassMain[0].shapes[0].radius == 20);
    glassEffect(c,out,box,Glass::clear(),GlassShape::circle());
    assert(out.glassMain.back().shapes[0].hx == 20 && out.glassMain.back().shapes[0].cx == 55);
    assert(out.glassMain.back().blurMix < out.glassMain.front().blurMix);
    int paints = 0;
    glassEffect(c,out,box,Glass::identity(),{},[&](const auto&,auto&,Rect r,auto) { assert(r==box); ++paints; });
    assert(out.glassMain.size()==2 && paints==1);
    assert(GlassShape::concentric(20,8).radius(box)==12);

    GlassEffectContainer group(10);
    GlassEffectContainer::Item a{.id="a",.frame={0,0,40,40},.glass=tinted,.unionId="one"};
    auto b=a;
    b.id="b";
    b.frame.x=50;
    auto d=b;
    d.id="d";
    d.unionId.clear();
    d.frame.x=100;
    d.shape=GlassShape::rect(8);
    auto e=d;
    e.id="e";
    e.frame.x=150;
    e.glass=Glass::clear();
    assert(group.update({a,b,d,e}));
    assert(!group.update({a,a}));
    out.clear();
    group.draw(c,out);
    assert(out.glassMain.size()==2);
    auto& batch=out.glassMain.front();
    assert(batch.shapeCount==2 && batch.shapes[0].hx==45 && batch.shapes[1].radius==8);
    assert(batch.mergeSmoothness==30 && batch.tintColor==*tinted.tintColor);
    a.frame.y=80;
    a.content = [&](const auto&,auto&,auto,auto) { ++paints; };
    assert(group.update({a}, {.duration=1}));
    group.tick(.5f);
    assert(group.frame("a")->y==40 && group.frame("b")->w==20);
    a.frame.y=0;
    group.update({a}, {.duration=1});
    group.tick(.5f);
    assert(group.frame("a")->y==20);
    group.update({}, {.duration=1});
    out.clear();
    group.draw(c,out);
    assert(paints==1); // No removed content callback.
    group.tick(.01f,true);
    assert(!group.needsAnimation() && !group.frame("a"));
    std::vector<GlassEffectContainer::Item> anonymous(19);
    for (size_t i=0; i<anonymous.size(); ++i) anonymous[i].frame={float(i*52),0,44,44};
    assert(group.update(anonymous));
    out.clear();
    group.draw(c,out);
    assert(out.glassMain.size()==3 && out.glassMain.back().shapeCount==3);
}

static void retainedEffects() {
    using namespace lg::ios;
    auto shape=DefaultGlassEffectShape::circle();
    assert(shape.sizeThatFits(180,52).x==52 && GlassShape{}.sizeThatFits().y==10);
    GlassApp app;
    app.window.trafficLights.visible=false;
    app.setViewport(320,480);
    int taps=0;
    auto& button=app.button("Below",{10,100,140,44},[&]{ ++taps; });
    auto& surface=app.add<GlassEffectView>(button.frame);
    auto tap=[&](float x) {
        app.onInput(pointer(E::MouseDown,x,124));
        app.onInput(pointer(E::MouseUp,x,124));
    };
    tap(86);
    assert(taps==1 && !surface.contains({86,124}) && !app.requestFocus(surface));
    surface.material=Glass::clear().interactive();
    surface.shape=shape;
    assert(surface.bounds().w==44);
    tap(20);
    assert(taps==2);
    tap(86);
    assert(taps==2 && !surface.state().pressed && surface.needsAnimation());
    surface.tick(.01f,true);
    assert(!surface.needsAnimation());
    app.onInput(pointer(E::MouseDown,80,124));
    surface.tick(.04f);
    assert(surface.state().pressed);
    app.onInput(pointer(E::MouseMove,190,234));
    assert(!surface.state().pressed);
    app.onInput(pointer(E::MouseMove,82,121));
    assert(surface.state().pressed);
    DrawList out;
    surface.draw({},out);
    assert(out.glassMain.size()==1 && out.glassMain.front().shapes[0].radius==22);
    app.onInput(E::signal(E::Cancel));
    assert(!surface.state().pressed);
    for (int i=0;i<240 && surface.needsAnimation();++i) surface.tick(1.f/60);
    assert(!surface.needsAnimation());
    surface.setEnabled(false);
    tap(86);
    surface.material=Glass::identity().interactive();
    surface.setEnabled(true);
    tap(86);
    assert(taps==4);
    out.clear();
    surface.draw({},out);
    assert(out.glassMain.empty());
}

static void buttons() {
    using Config = ios::ButtonConfiguration;
    DrawList out;
    ElementContext c;
    int activated=0;
    auto source=Config::prominentGlass();
    source.title="Read";
    ios::GlassButtonStyle style{ios::Glass::clear().interactive()};
    auto plain=style.makeBody(source,[&] { ++activated; });
    auto primary=ios::GlassProminentButtonStyle{}.makeBody(plain.configuration);
    assert(source.prominent && primary.configuration.prominent && !plain.configuration.prominent);
    assert(plain.configuration.material==style.material && plain.configuration.title=="Read");
    assert(plain.performClick() && activated==1);
    plain.config.icon="sf:heart";
    plain.setSelected(true);
    assert(plain.baseConfiguration().image=="sf:heart" && !plain.baseConfiguration().prominent);
    assert(plain.updatedConfiguration().prominent && plain.configuration.image.empty());
    ios::Button rotating;
    rotating.frame={10,10,52,52};
    rotating.role=ios::ButtonRole::Close;
    rotating.configuration.symbolContentTransition=ios::SymbolContentTransition::DownUp;
    rotating.tick(.016f);
    assert(rotating.updatedConfiguration().image=="sf:xmark" && !rotating.needsAnimation());
    rotating.role=ios::ButtonRole::Confirm;
    rotating.tick(.13f);
    out.clear();
    rotating.draw(c,out);
    assert(rotating.needsAnimation() && out.texts.size()==2);
    assert(out.texts[0].text=="sf:xmark" && out.texts[1].text=="sf:checkmark");
    assert(out.texts[0].color.w>0 && out.texts[0].color.w<1);
    rotating.tick(.14f);
    out.clear();
    rotating.draw(c,out);
    assert(!rotating.needsAnimation() && out.texts.size()==1 && out.texts[0].text=="sf:checkmark");
    rotating.configuration.image="sf:heart";
    rotating.tick(.016f,true);
    assert(!rotating.needsAnimation());
    rotating.role=ios::ButtonRole::Destructive;
    assert(rotating.updatedConfiguration().baseForegroundColor.has_value());
    rotating.configuration.prominent=true;
    assert(rotating.updatedConfiguration().baseBackgroundColor.has_value());
    bool busy=true;
    primary.configurationUpdateHandler=[&](auto& cfg,auto) { cfg.showsActivityIndicator=busy; };
    primary.tick(.03f);
    assert(primary.needsAnimation() && primary.updatedConfiguration().showsActivityIndicator);
    busy=false;
    assert(!primary.needsAnimation());
    for (auto cfg : {Config::glass(),Config::prominentGlass(),Config::clearGlass(),Config::prominentClearGlass()}) {
        cfg.title="Share";
        cfg.subtitle="Anyone with link";
        cfg.image="sf:square.and.arrow.up";
        cfg.indicator=Config::Indicator::Popup;
        cfg.imagePlacement=ios::Edge::Trailing;
        cfg.buttonSize=Config::Size::Large;
        cfg.titleTextAttributesTransformer=[](auto& t) { t.size=15; };
        ios::Button b(cfg);
        b.frame={10,10,240,0};
        int clicks=0;
        b.config.onClick=[&] { ++clicks; };
        assert(b.bounds().h==52);
        out.clear();
        b.draw(c,out);
        assert(out.glassMain.size()==1 && out.texts.size()==4);
        assert(out.texts[2].sizePt==15 && out.texts[1].x>out.texts[2].x);
        if (cfg.prominent) assert(out.glassMain[0].tintColor.w>.7f);
        assert(b.input(pointer(E::MouseDown,15,55)));
        b.tick(.016f);
        b.input(pointer(E::MouseMove,100,170));
        assert(!b.state().pressed);
        b.input(pointer(E::MouseUp,100,170));
        assert(!clicks);
        b.input(pointer(E::MouseDown,20,20));
        b.input(pointer(E::MouseMove,400,200));
        b.input(pointer(E::MouseMove,115,26));
        b.input(pointer(E::MouseUp,115,26));
        assert(clicks==1);
        b.input(pointer(E::MouseDown,50,48));
        b.input(E::signal(E::FocusLost));
        b.input(pointer(E::MouseUp,50,48));
        assert(clicks==1 && !b.state().focused);
        b.setEnabled(false);
        assert(!b.performClick());
        b.setEnabled(true);
        b.configuration.showsActivityIndicator=true;
        b.tick(.016f);
        out.clear();
        b.draw(c,out);
        assert(b.needsAnimation() && out.uiMainRects.size()>=11);
        b.tick(.016f,true);
        assert(!b.needsAnimation());
    }
}

static void primaryMenu() {
    ios::Button button;
    button.setViewport(390,700);
    button.frame={20,80,120,44};
    button.configuration.title="Options";
    button.configuration.showsMenuAsPrimaryAction=true;
    button.configuration.contentInsets=Insets::all(2);
    button.configuration.setDefaultContentInsets();
    assert(!button.configuration.contentInsets);
    int actions=0, selections=0;
    button.config.onClick=[&]{ ++actions; };
    button.menu.addItem("Select",[&]{ ++selections; });
    button.input(pointer(E::MouseDown,44,104));
    button.input(pointer(E::MouseUp,140,200));
    assert(!button.isModal() && !actions);
    button.input(pointer(E::MouseDown,44,104));
    button.input(pointer(E::MouseUp,44,104));
    assert(button.isModal() && !actions && !selections);
    button.input(key(KeyCode::DownArrow));
    button.input(key(KeyCode::Return));
    assert(!button.isModal() && !actions && selections==1);
    assert(button.performClick() && button.isModal());
    button.input(key(KeyCode::Escape));
    assert(!button.isModal());
    button.configuration.showsMenuAsPrimaryAction=false;
    assert(button.performClick() && actions==1);
    assert(button.input(pointer(E::ContextMenu,44,104)) && button.isModal());
    button.setEnabled(false);
    assert(!button.isModal() && !button.showMenu());
    button.setEnabled(true);
    button.frame.y=650;
    button.menu.items.front().height=62;
    button.menu.addItem("Skip",2).hidden=true;
    button.menu.addItem("Last",3);
    button.menu.preferredMenuElementOrder=ios::MenuOrder::Priority;
    assert(button.showMenu());
    assert(button.menu.presentedItemCount()==2 && button.menu.presentedItem(0)->id==3);
    assert(button.menu.bounds().bottom()==644 && button.menu.presentedItemRect(1).h==62);
    assert(button.menu.items.front().label=="Select");
    button.menu.closeImmediately();
    button.menu.preferredMenuElementOrder=ios::MenuOrder::Fixed;
    assert(button.showMenu() && button.menu.presentedItem(0)->label=="Select");
    button.menu.closeImmediately();
    button.menu.prepare=[](auto& rows) { rows.clear(); };
    assert(!button.showMenu() && !button.isModal());
}

static void values() {
    lg::Switch single;
    assert(!single.animated);
    single.setValue(true,true);
    assert(!single.animated && single.needsAnimation());
    for (int i=0;i<240 && single.needsAnimation();++i) single.tick(1.f/60);
    assert(!single.needsAnimation());
    single.setValue(false);
    assert(!single.animated && !single.needsAnimation());
    ios::Slider slider;
    slider.frame={0,0,300,44};
    slider.setRange(-2,6);
    slider.trackConfiguration=ios::Slider::TrackConfiguration{
        .enabledRange={{-1.f,4.f}},.ticks={{-2,"Low"},{-1,"A"},{1.25f,"B","sf:star"},{4,"C"},{6,"High"}}};
    slider.setValue(-2);
    assert(slider.value()==-1);
    slider.focus();
    slider.input(key(KeyCode::RightArrow));
    assert(slider.value()==1.25f);
    slider.input(key(KeyCode::RightArrow));
    assert(slider.value()==4);
    slider.input(key(KeyCode::End));
    assert(slider.value()==4 && slider.closestTickValue(-2)==-1);
    slider.rightToLeft=true;
    slider.input(key(KeyCode::RightArrow));
    assert(slider.value()==1.25f);
    slider.input(pointer(E::MouseDown,0,20));
    assert(slider.value()==4);
    slider.input(pointer(E::MouseMove,310,180));
    assert(slider.value()==-1);
    slider.input(E::signal(E::Cancel));
    assert(slider.value()==1.25f);
    slider.sliderStyle=ios::Slider::Style::Thumbless;
    slider.minimumValueImage="sf:speaker";
    assert(slider.thumbRect(3).w==0 && slider.valueImageRect(true).x>slider.trackRect().center().x);
    DrawList out;
    slider.draw({},out);
    assert(out.texts.size()==7 && out.glassOverlay.empty());
    slider.trackConfiguration=ios::Slider::TrackConfiguration::evenlySpaced(5,-2,6);
    assert(slider.tickValue(3)==4);
    slider.vertical=true;
    slider.frame={0,0,44,300};
    assert(slider.tickRect(0).y>slider.tickRect(4).y);

    ios::Switch sw;
    sw.frame={20,20,0,0};
    assert(sw.input(pointer(E::MouseDown,30,14))); // Expanded vertical hit area.
    sw.input(pointer(E::MouseUp,30,14));
    assert(sw.isOn());
    sw.setOn(false,true);
    assert(!sw.isOn() && sw.needsAnimation());
    sw.tick(.01f,true);
    assert(!sw.needsAnimation());
    ios::SegmentedControl choices;
    choices.frame={0,0,200,40};
    int calls=0;
    assert(choices.insertSegment(0,"One"));
    assert(choices.insertSegment(1,"Two","sf:star",[&]{ ++calls; }));
    choices.setSegmentTag(1,42);
    choices.setContentOffset(1,{2,0});
    assert(choices.insertSegment(0,"Zero"));
    assert(choices.segmentTag(2)==42 && choices.segmentImage(2)=="sf:star");
    choices.input(pointer(E::MouseDown,160,20));
    choices.input(pointer(E::MouseUp,160,20));
    assert(calls==1 && choices.value()==2);
    choices.removeSegment(0);
    assert(choices.value()==1 && choices.contentOffset(1).x==2);
    choices.setSegmentSelected(1,false);
    assert(choices.value()==-1 && !choices.state().selected);
    assert(choices.insertSegment(0,"First") && choices.value()==-1);
    out.clear();
    choices.draw({},out);
    assert(out.glassMain.size()==1);
    choices.focus();
    choices.input(key(KeyCode::RightArrow));
    assert(choices.value()==0);
    choices.removeSegment(0);
    assert(choices.value()==-1);
    choices.removeAllSegments();
    assert(choices.numberOfSegments()==0 && choices.value()==-1);
}

static void pageBackground() {
    ios::PageControl page;
    page.numberOfPages=5;
    page.frame={12,20,102,32};
    auto first=page.indicatorRect(0);
    auto center=first.center();
    auto down=pointer(E::MouseDown,center.x,center.y);
    auto up=pointer(E::MouseUp,center.x,center.y);
    DrawList out;
    auto opacity=[&](int frames,bool reduced=false) {
        for (int i=0;i<frames;++i) page.tick(1.f/60,reduced);
        out.clear();
        page.draw({.reducedMotion=reduced},out);
        assert(page.indicatorRect(0)==first && out.uiMainRects.size()==5);
        return out.glassMain.empty() ? 0.f : 1-out.glassMain.front().transparency;
    };
    assert(opacity(1)==0 && page.input(down));
    float start=opacity(1);
    assert(start>0 && start<.2f && out.glassMain.front().shapes[0].scale<1);
    float middle=opacity(4);
    assert(middle>start && middle<1 && opacity(40)>.99f);
    assert(page.input(up));
    float end=opacity(3);
    assert(end>0 && end<1 && page.needsAnimation());
    assert(opacity(90)==0 && !page.needsAnimation());
    assert(page.input(down));
    page.quickPress(false);
    assert(page.input(up) && opacity(1)>0);
    assert(opacity(90)==0);
    assert(page.input(down) && opacity(1,true)==1);
    assert(page.input(E::signal(E::Cancel)) && opacity(1,true)==0);
}

static void pageCapsuleInApp() {
    GlassApp app;
    app.window.trafficLights.visible=false;
    app.drawsKeyboardFocus=false;
    app.setRetainInactiveGlass(true);
    app.setViewport(320,160);
    auto& page=app.add<ios::PageControl>({120,60,79,32});
    page.numberOfPages=4;
    auto size=page.sizeForNumberOfPages(4);
    assert(size.x==79 && size.y==32);
    Renderer renderer;
    DrawList out;
    auto frame=[&]() {
        app.tick(1.f/60);
        app.buildDrawList(out,renderer);
        assert(out.uiMainRects.size()==4);
        for (int i=0;i<4;++i) {
            const auto& dot=out.uiMainRects[i];
            assert(dot.x==132+16*i && dot.y==72.5f && dot.w==7 && dot.h==7);
        }
        if (out.glassMain.empty()) return 0.f;
        const auto& pill=out.glassMain.front();
        float amount=1-pill.transparency;
        assert(out.glassMain.size()==1 && pill.focusAmount==0);
        assert(std::abs(pill.shapes[0].scale-(.91f+.09f*amount))<.001f);
        return amount;
    };
    auto settle=[&] {
        for (int i=0;i<120;++i) frame();
        assert(frame()==0 && !page.needsAnimation() && app.frameDelay()<0);
    };
    auto first=page.indicatorRect(0).center(), last=page.indicatorRect(3).center();
    assert(frame()==0);
    // A complete tap can arrive before the next requestAnimationFrame.
    app.onInput(pointer(E::MouseDown,first.x,first.y));
    app.onInput(pointer(E::MouseUp,first.x,first.y));
    assert(frame()>0);
    settle();
    app.onInput(pointer(E::MouseDown,first.x,first.y));
    float start=frame();
    assert(start>0 && start<.2f && frame()>start);
    for (int i=0;i<45;++i) frame();
    assert(frame()>.99f);
    app.onInput(pointer(E::MouseMove,last.x,last.y));
    assert(page.currentPage()==3 && frame()>.99f);
    app.onInput(pointer(E::MouseUp,last.x,last.y));
    assert(frame()>.5f && frame()<1);
    settle();
    app.onInput(pointer(E::MouseDown,last.x,last.y));
    for (int i=0;i<8;++i) frame();
    app.onInput(pointer(E::MouseMove,first.x,first.y));
    app.onInput(E::signal(E::Cancel));
    assert(page.currentPage()==3 && frame()>0);
    settle();
}

static void pageFocus() {
    ElementContext c;
    c.showButtonFocusRings=true;
    DrawList out;
    ios::PageControl page;
    page.frame={0,0,92,32};
    page.numberOfPages=4;
    page.focus();
    assert(page.input(key(KeyCode::End)) && page.value()==3 && page.state().focused);
    page.tick(.1f,true);
    page.draw(c,out);
    assert(out.uiMainRects.size()==4 && out.glassMain.empty());
    assert(out.uiMainRects.back().fillColor.w>out.uiMainRects.front().fillColor.w);
    out.clear();
    page.backgroundStyle=ios::PageControl::BackgroundStyle::Prominent;
    page.draw(c,out);
    assert(out.uiMainRects.size()==4 && out.glassMain.front().focusAmount==0);
    out.clear();
    page.showsFocusRing=true;
    page.draw(c,out);
    assert(out.uiMainRects.size()==5);
}

static void buttonTextBounds() {
    Renderer renderer;
    ElementContext ctx{.vpW=360,.vpH=140};
    ios::Button save(ios::ButtonConfiguration::prominentGlass());
    save.frame={20,40,280,44};
    auto& cfg=save.configuration;
    cfg.title="Save design";
    cfg.image="sf:heart";
    for (bool rtl : {false,true}) {
        cfg.direction=rtl ? ios::LayoutDirection::RightToLeft : ios::LayoutDirection::LeftToRight;
        DrawList out;
        save.draw(ctx,out,&renderer);
        assert(out.texts.size()==2);
        const auto& icon=out.texts.front();
        const auto& label=out.texts.back();
        assert(label.text==cfg.title && label.align==1);
        const float half=renderer.measureTextWidth(label.text,label.sizePt,label.weight)/2;
        assert(label.x-half>label.clipRect.x && label.x+half<label.clipRect.x+label.clipRect.z);
        assert((icon.x>label.x)==rtl);
        assert(std::abs(std::abs(label.x-icon.x)-half-icon.sizePt/2-cfg.imagePadding)<.01f);
    }
    save.frame.w=118;
    DrawList narrow;
    save.draw(ctx,narrow,&renderer);
    assert(narrow.texts.size()==2 && narrow.texts.back().text.ends_with("…"));
}

static void pages() {
    ios::PageControl page;
    page.frame={10,40,150,44};
    page.hidesForSinglePage=true;
    page.numberOfPages=1;
    assert(page.bounds().w==0);
    page.numberOfPages=12;
    page.setCurrentPage(4);
    page.backgroundStyle=ios::PageControl::BackgroundStyle::Prominent;
    page.setIndicatorImage("sf:star",3);
    page.setCurrentPageIndicatorImage("sf:heart",4);
    assert(page.currentPageIndicatorImage(4)=="sf:heart");
    auto p=page.indicatorRect(5).center();
    page.input(pointer(E::MouseDown,p.x,p.y));
    assert(page.interactionState()==ios::PageControl::InteractionState::Discrete);
    page.input(pointer(E::MouseMove,p.x+40,p.y+300));
    assert(page.interactionState()==ios::PageControl::InteractionState::Continuous && page.value()>5);
    page.input(E::signal(E::Cancel));
    assert(page.value()==4);
    page.input(pointer(E::MouseDown,p.x,p.y));
    page.input(pointer(E::MouseUp,p.x,p.y));
    assert(page.value()==5);
    page.direction=ios::PageControl::Direction::RightToLeft;
    assert(page.indicatorRect(5).x>page.indicatorRect(6).x);
    page.direction=ios::PageControl::Direction::BottomToTop;
    page.frame={0,0,44,250};
    assert(page.indicatorRect(5).y>page.indicatorRect(6).y);
    page.progress.emplace();
    page.progress->setDuration(.5f,5);
    page.progress->resumeTimer();
    page.tick(.25f);
    assert(page.progress->currentProgress==.5f);
    page.tick(.25f);
    assert(page.value()==6 && page.progress->currentProgress==0);
    page.progress->preferredDuration=.25f;
    page.progress->shouldAdvanceToPage=[](int) { return false; };
    page.tick(.3f);
    assert(page.value()==6 && !page.progress->isRunning());
    DrawList out;
    page.draw({},out);
    assert(!out.glassMain.empty() && out.uiMainRects.size()>=7);
}

static void keyTravel() {
    ios::Button key;
    key.frame={0,0,80,80};
    key.configuration.title="2";
    key.input(pointer(E::MouseDown,40,40));
    for (int i=0;i<36;++i) key.tick(1.f/60);
    DrawList dl;
    key.draw({},dl);
    auto press=dl.glassMain.at(0).shapes[0];
    assert(dl.glassTopLens.empty() && dl.glassMain.at(0).lensContentScale==0);
    assert(press.scale>1.15f && press.scale<1.20f);
    key.input(pointer(E::MouseMove,40,144));
    for (int i=0;i<36;++i) key.tick(1.f/60);
    dl.clear(); key.draw({},dl);
    assert(dl.glassTopLens.empty());
    auto pull=dl.glassMain.at(0).shapes[0];
    assert(pull.cy>61 && pull.cy<65 && pull.scale*pull.stretchX<1.02f);
    assert(pull.scale*pull.stretchY>1.30f && pull.scale*pull.stretchY<1.39f);
    assert(dl.texts.at(0).drawScaleY>dl.texts.at(0).drawScale);
    key.input(E::signal(E::Cancel));
    for (int i=0;i<180 && key.needsAnimation();++i) key.tick(1.f/60);
    assert(!key.needsAnimation() && !key.state().pressed);
}

static void switchTiming() {
    for (int hz : {30,60,120}) {
        ios::Switch sw;
        sw.frame={20,20,0,0};
        sw.config.offTrackColor=Vec4::hex(0);
        sw.config.onTrackColor=Vec4::hex(0xffffff);
        DrawList out;
        auto frames=[&](int count) {
            for (int i=0;i<count;++i) sw.tick(1.f/hz);
            out.clear();
            sw.draw({},out);
            return out.uiMainRects.at(0).fillColor.x;
        };
        auto center=[&] { return out.glassOverlay.at(0).shapes[0].cx; };
        int commits=0;
        sw.onCommit=[&](bool){ ++commits; };
        sw.input(pointer(E::MouseDown,41,34));
        frames(hz/5);
        assert(out.glassOverlay.at(0).lensContentScale==.89f);
        sw.input(pointer(E::MouseMove,63,34));
        // At 100 ms the knob is moving, but the track is still grey.
        assert(frames(hz/10)<.01f);
        assert(center()>49 && center()<55);
        float halfway=frames(hz/5);
        assert(center()>61 && halfway>.3f && halfway<.8f);
        assert(frames(hz/2)>.98f);
        assert(out.glassOverlay.at(0).lensSoftness<.01f);
        sw.input(pointer(E::MouseMove,52,34));
        assert(frames(hz/2)>.98f && std::abs(center()-52)<.2f);
        sw.input(pointer(E::MouseMove,63,34));
        frames(hz/2);
        sw.input(pointer(E::MouseMove,41,34));
        assert(frames(hz/10)>.99f && center()>49 && center()<55);
        sw.input(E::signal(E::Cancel));
        frames(hz/10);
        assert(out.glassOverlay.at(0).lensSoftness>1.f);
        assert(frames(2*hz)<.001f && !sw.isOn() && commits==0);
        assert(!sw.needsAnimation() && out.glassOverlay.empty());
        // A click entirely between two frames must still lift the lens.
        sw.input(pointer(E::MouseDown,41,34));
        sw.input(pointer(E::MouseUp,41,34));
        frames(hz/10);
        assert(out.glassOverlay.size()==1 && sw.isOn() && commits==1);
        assert(frames(2*hz)>.99f && !sw.needsAnimation());
        sw.setOn(false);
        assert(frames(0)==0);
        sw.input(pointer(E::MouseDown,41,34));
        sw.input(pointer(E::MouseUp,41,34));
        sw.tick(1.f/hz,true);
        assert(frames(0)==1 && !sw.needsAnimation() && out.glassOverlay.empty());
    }
    lg::Switch desktop;
    desktop.animated=true;
    desktop.input(pointer(E::MouseDown,17,12));
    for (int i=0;i<30;++i) desktop.tick(1.f/60);
    DrawList dl;
    desktop.draw({},dl);
    assert(dl.glassOverlay.at(0).lensContentScale==.89f);
}

static void sliderLimits() {
    for (int axis : {0,1,2}) for (int hz : {30,60,120}) {
        ios::Slider slider;
        slider.vertical=axis==2;
        slider.showsFocusRing=false;
        slider.rightToLeft=axis==1;
        slider.frame=slider.vertical ? Rect{20,20,44,280} : Rect{20,20,280,44};
        slider.minimumValueImage="min";
        slider.maximumValueImage="max";
        slider.setValue(.5f,false);
        DrawList out;
        auto move=[&](E::Type type,Vec2 point) {
            assert(slider.input(pointer(type,point.x,point.y)));
            for (int i=0;i<hz;++i) slider.tick(1.f/hz);
            out.clear();
            slider.draw({},out);
        };
        auto track=slider.trackRect();
        auto mid=slider.thumbRect(.5f).center();
        move(E::MouseDown,mid);
        for (int end : {1,0}) {
            auto tip=slider.thumbRect(float(end)).center();
            move(E::MouseMove,tip);
            assert(slider.value()==end && slider.trackRect()==track);
            assert(out.texts.at(end).drawScale>1.20f && out.texts.at(1-end).drawScale==1);
            assert(out.uiMainRects.size()==size_t(1+end));
            if (end) {
                auto fill=out.uiMainRects.at(1);
                assert(fill.w==track.w && fill.h==track.h);
            }
            move(E::MouseMove,tip+(tip-mid)*.75f);
            auto rail=out.uiMainRects.front();
            assert(slider.value()==end && slider.trackRect()==track);
            assert(slider.vertical ? rail.w<track.w && rail.h>track.h : rail.h<track.h && rail.w>track.w);
            move(E::MouseMove,mid);
            assert(out.texts.at(end).drawScale==1);
        }
        move(E::MouseMove,slider.thumbRect(0).center());
        slider.tick(1.f/hz,true);
        out.clear();
        slider.draw({.reducedMotion=true},out);
        assert(out.texts.at(0).drawScale==1);
        slider.input(E::signal(E::Cancel));
        for (int i=0;i<4*hz && slider.needsAnimation();++i) slider.tick(1.f/hz);
        assert(!slider.needsAnimation() && slider.value()==.5f);
    }
}

static void lensTravel() {
    for (int hz : {30,60,120}) {
        ios::Slider slider;
        slider.frame={20,20,280,44};
        slider.setValue(.5f,false);
        slider.input(pointer(E::MouseDown,160,42));
        for (int i=0;i<hz/2;++i) slider.tick(1.f/hz);
        slider.input(pointer(E::MouseMove,-70,42));
        for (int i=0;i<hz;++i) slider.tick(1.f/hz);
        DrawList out;
        slider.draw({},out);
        assert(slider.value()==0 && out.glassOverlay.size()==1);
        auto s=out.glassOverlay.front().shapes[0];
        assert(s.cx<slider.thumbRect(0).center().x && s.cx>=slider.frame.x-1);
        assert(out.uiMainRects.front().x<slider.trackRect().x);
        assert(slider.trackRect().x==slider.frame.x);
        assert(out.glassOverlay.front().lensContentScale==.89f);
        assert(s.hy>17 && out.glassOverlay.front().blurMix==0);
        slider.input(E::signal(E::FocusLost));
        for (int i=0;i<hz*4 && slider.needsAnimation();++i) slider.tick(1.f/hz);
        assert(slider.value()==.5f && !slider.needsAnimation());
        out.clear(); slider.draw({},out);
        assert(out.glassOverlay.empty());
        assert(out.uiMainRects.front().x==slider.trackRect().x);
    }
    ios::Switch sw;
    sw.frame={20,20,0,0};
    sw.input(pointer(E::MouseDown,40,34));
    sw.input(pointer(E::MouseMove,100,34));
    for (int i=0;i<60;++i) sw.tick(1.f/60);
    DrawList out;
    sw.draw({},out);
    auto lens=out.glassOverlay.at(0);
    assert(lens.shapes[0].hx>29 && lens.shapes[0].hy>18);
    assert(lens.shapes[0].cx+lens.shapes[0].hx>sw.bounds().right());
    assert(std::abs(lens.refractionHeight-38*.102f)<.01f && lens.blurMix==0);
    sw.input(E::signal(E::Cancel));
    assert(!sw.isOn());
    ios::SegmentedControl seg;
    seg.labels={"A","B","C"};
    seg.frame={0,0,300,36};
    seg.input(pointer(E::MouseDown,50,18));
    seg.input(pointer(E::MouseMove,119,18));
    for (int i=0;i<60;i++) seg.tick(1.f/60);
    out.clear();
    seg.draw({},out);
    assert(out.glassTopLens.size()==1 && std::abs(out.glassTopLens[0].shapes[0].cx-119)<.1f);
    assert(out.glassTopLens.front().lensContentScale==.89f);
    seg.input(E::signal(E::Cancel));
    assert(seg.value()==0);
}

int main() {
    materials();
    retainedEffects();
    buttons();
    primaryMenu();
    values();
    keyTravel();
    switchTiming();
    sliderLimits();
    lensTravel();
    pageBackground();
    pageCapsuleInApp();
    pageFocus();
    buttonTextBounds();
    pages();
}
