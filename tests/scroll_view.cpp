#include "elements.hpp"
#include <cassert>
using namespace lg;

static InputEvent point(InputEvent::Type type, Vec2 p) {
    auto e = InputEvent::signal(type);
    e.x=p.x;
    e.y=p.y;
    return e;
}
static InputEvent wheel(float dy, ScrollPhase phase=ScrollPhase::Unspecified) {
    auto e = point(InputEvent::Scroll,{60,80});
    e.dy=dy;
    e.phase=phase;
    e.precise=phase!=ScrollPhase::Unspecified;
    return e;
}
static ScrollView view() {
    ScrollView v;
    v.frame={10,20,200,160};
    v.contentSize={600,640};
    return v;
}

static void phases() {
    auto v=view();
    using P=ScrollPhase;
    assert(!v.input(point(InputEvent::Scroll,{0,0})));
    assert(!v.input(wheel(20)));
    assert(v.input(wheel(-40)) && v.offset().y==40);
    assert(v.input(wheel(-.5f,P::Began)));
    assert(v.input(wheel(-1,P::Changed)));
    assert(v.input(wheel(0,P::Ended)));
    assert(v.input(wheel(-6,P::MomentumBegan)));
    assert(v.input(wheel(-3,P::MomentumChanged)));
    assert(v.input(wheel(0,P::MomentumEnded)));
    v.tick(1);
    assert(v.offset().y==50.5f);
    v.horizontal=true;
    auto e=wheel(-20);
    e.shift=true;
    assert(v.input(e) && v.offset().x==20 && v.offset().y==50.5f);
    e.shift=false;
    e.dx=-10;
    assert(v.input(e) && v.offset().x==30 && v.offset().y==70.5f);
    v.contentSize={20,20};
    v.tick(.01f);
    assert(v.offset().lenSq()==0 && !v.input(wheel(-20)));
}
static void bars() {
    for (bool h : {false,true}) {
        auto v=view();
        v.horizontal=true;
        auto bar=v.scrollbar(h);
        assert(!detail::intersectBounds(bar.track,v.scrollbar(!h).track).w);
        assert(v.input(point(InputEvent::MouseDown,bar.track.center())));
        assert(v.input(point(InputEvent::MouseUp,bar.track.center())));
        assert((h ? v.offset().x : v.offset().y)==.9f*(h ? v.frame.w : v.frame.h));
        auto center=v.scrollbar(h).thumb.center();
        assert(v.input(point(InputEvent::MouseDown,center)));
        assert(v.input(point(InputEvent::MouseMove,{500,500})));
        assert((h ? v.offset().x : v.offset().y)==(h ? v.maxOffset().x : v.maxOffset().y));
        assert(v.input(point(InputEvent::MouseUp,{500,500})));
        assert(!v.state().pressed);
        auto jump=point(InputEvent::MouseDown,bar.track.center());
        jump.alt=true;
        assert(v.input(jump));
        assert(std::abs((h ? v.offset().x : v.offset().y)-(h ? 200 : 240))<.001f);
        v.input(InputEvent::signal(InputEvent::FocusLost));
        assert(!v.state().pressed && !v.state().focused);
        v.showsIndicators=false;
        assert(!v.input(jump));
    }
}
static void pull() {
    auto v=view();
    using P=ScrollPhase;
    int calls=0;
    v.elastic=true;
    v.onPull=[&]{++calls;};
    assert(v.input(wheel(300,P::Began)));
    v.tick(.5f);
    assert(v.pullProgress()==1 && v.visualOffset().y<0 && v.offset().y==0);
    assert(v.input(wheel(0,P::Cancelled)));
    v.tick(1);
    assert(!calls && v.visualOffset().y==0);
    v.input(wheel(300,P::Began));
    auto end=wheel(0,P::Ended);
    end.y=-1;
    assert(v.input(end) && calls==1);
    assert(!v.input(end));
    v.input(wheel(300,P::MomentumBegan));
    v.input(wheel(0,P::MomentumEnded));
    for (int i=0;i<90;++i) v.tick(1.f/60);
    assert(calls==1 && v.visualOffset().y==0);
    v.input(wheel(300,P::Began));
    v.input(InputEvent::signal(InputEvent::PointerLeave));
    v.tick(1);
    assert(calls==1 && v.visualOffset().y==0);
    v.scrollTo(v.maxOffset());
    v.input(wheel(-80));
    assert(v.visualOffset().y>480 && v.visualOffset().y<560);
    v.tick(1);
    assert(v.visualOffset().y==480);
    v.dragContent=true;
    v.input(point(InputEvent::MouseDown,{60,80}));
    v.tick(.02f);
    v.input(point(InputEvent::MouseMove,{60,110}));
    v.input(point(InputEvent::MouseUp,{60,110}));
    assert(v.offset().y==450);
    v.tick(.1f);
    assert(v.offset().y<450);
    v.input(InputEvent::signal(InputEvent::Cancel));
    float y=v.offset().y;
    v.tick(1);
    assert(v.offset().y==y);
}
static void bounceFittedContent() {
    auto v=view();
    using P=ScrollPhase;
    v.contentSize={v.frame.w,v.frame.h};
    v.elastic=true;
    v.alwaysBounceVertical=true;
    assert(v.maxOffset().y==0);
    assert(v.input(wheel(100,P::Began)));
    assert(v.offset().y==0 && v.visualOffset().y<0);
    assert(v.input(wheel(0,P::Ended)));
    v.tick(1);
    assert(v.visualOffset().y==0);
    assert(v.input(wheel(-100,P::Began)));
    assert(v.offset().y==0 && v.visualOffset().y>0);
    assert(v.input(wheel(0,P::Cancelled)));
    v.tick(1);
    assert(v.visualOffset().y==0);
    v.alwaysBounceVertical=false;
    assert(!v.input(wheel(100,P::Began)));
}
static void mixed() {
    auto v=view();
    DrawList out;
    ElementContext ctx;
    uint8_t pixel[]={255,255,255,255};
    auto image=Image::fromPixels(1,1,pixel);
    assert(out.drawImage(image,v.frame));
    v.scrollTo({0,40});
    v.content=[&](const auto& c,DrawList& o,Rect r,ControlState) {
        assert(r.x==10 && r.y==-20);
        ImageStyle s;
        s.clipRect={20,0,400,80};
        assert(o.drawImage(image,r,s));
        o.uiMainRects.push_back(makeRectCmd(c,r,0,{}));
        o.glassMain.push_back(makeGlassCmd(c,r,0,GlassVariant::Regular));
        putTextCmd(c,o,"Test",20,40,14,FontWeight::Regular,Vec4::hex(0));
    };
    ViewHost host;
    auto root=View::control("scroll",v);
    host.draw(root,v.frame,ctx,out);
    assert(out.images[0].style.clipRect.z==0);
    auto clip=out.images[1].style.clipRect;
    assert(clip.x==20 && clip.y==20 && clip.z==190 && clip.w==60);
    assert(out.uiMainRects[0].clipRect.z==200 && out.glassMain[0].clipRect.w==160);
    assert(out.texts[0].clipRect.y==20 && !out.uiOverlayRects.empty());
    host.tick(2);
    out.clear();
    host.draw(root,v.frame,ctx,out);
    assert(out.uiOverlayRects.empty());
    assert(host.input(wheel(-40)) && v.offset().y==80);
}
int main() {
    phases();
    bars();
    pull();
    bounceFittedContent();
    mixed();
}
