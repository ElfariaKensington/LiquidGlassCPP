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

int main() {
    materials();
    retainedEffects();
    buttons();
    primaryMenu();
    values();
    pages();
}
