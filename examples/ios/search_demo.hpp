#pragma once
#include "glass_app.hpp"
#include "landscape.hpp"

namespace horizons {
using namespace lg;

// Geometry in points for the compact search presentation. Time is measured
// from release, so a dropped display callback does not change the duration.
class PlaceSearch final : public ios::SearchBar {
    float phase(float start,float end) const { return clampf((elapsed-start)/(end-start),0,1); }
    struct Dock {
        float time, railLeft, railRight, fieldLeft, fieldRight, height, rise;
    };
    Dock geometry() const {
        static constexpr Dock keys[]={
            {0,20,311,310,390,78,0}, {.017f,21,239,239,370,66,2},
            {.033f,23,204,204,358,63,2}, {.067f,24,172,174,346,59,2},
            {.083f,25,144,148,336,56,2}, {.100f,26,122,128,326,53,2},
            {.117f,26,106,114,319,51,2}, {.133f,27,93,102,315,49,2},
            {.150f,27,85,95,311,48,2}, {.167f,27,80,90,308,48,2},
            {.200f,27,75,87,307,48,2}, {.233f,27,73,84,310,48,3},
            {.267f,27,73,84,326,48,14}, {.300f,27,73,80,343,48,22},
            {.333f,27,73,70,357,48,30}, {.367f,27,73,53,381,48,35},
            {.39f,27,73,36,390,48,37}
        };
        for (size_t i=1;i<std::size(keys);++i) if(elapsed<=keys[i].time){
            auto a=keys[i-1],b=keys[i];
            float t=phase(a.time,b.time);
            return {elapsed,lerpf(a.railLeft,b.railLeft,t),lerpf(a.railRight,b.railRight,t),
                lerpf(a.fieldLeft,b.fieldLeft,t),lerpf(a.fieldRight,b.fieldRight,t),
                lerpf(a.height,b.height,t),lerpf(a.rise,b.rise,t)};
        }
        return keys[std::size(keys)-1];
    }
    void dock(const ElementContext& c,DrawList& out) const {
        auto d=geometry();
        float w=std::min(402.f,c.vpW), k=w/402;
        bool rtl=direction==ios::LayoutDirection::RightToLeft;
        auto x=[&](float v){return (c.vpW-w)/2+(rtl ? 402-v : v)*k;};
        auto box=[&](float a,float b,float y,float h){
            return Rect{std::min(x(a),x(b)),y-h*.5f,(b-a)*k,h};
        };
        float cy=dockCentre-d.rise;
        float h=std::min(62.f,d.height)*k;
        auto strip=box(d.railLeft,d.railRight,dockCentre-2,h);
        auto field=box(d.fieldLeft,d.fieldRight,cy,d.height*k);
        auto ink=themeFor(c).textPrimary;
        auto text=[&](std::string value,float px,float py,float size,float alpha,Vec4 clip={}) {
            if(alpha<=.001f)return;
            auto color=ink;color.w*=alpha;
            putTextCmd(c,out,value,x(px),py,size*k,FontWeight::Medium,color,1,1,clip);
        };
        auto capsule=[&](Rect r){
            auto g=makeGlassCmd(c,r,r.h/2,GlassVariant::Regular);
            g.shadowAlpha=.08f;g.shadowBlur=7;g.shadowOffsetY=2;
            return g;
        };
        auto surface=capsule(field);
        if(elapsed<.36f){
            float retire=phase(.30f,.36f);
            auto rail=capsule(strip.inset(std::min(strip.w,strip.h)*.48f*retire*retire));
            if (elapsed>=.15f || !ios::internal::mergeSearchGlass(surface,rail.shapes[0],k))
                out.glassMain.push_back(rail);
            float fade=1-phase(.01f,.115f);
            float saved=std::min(d.railRight-24,lerpf(257,d.railRight-24,phase(0,.1f)));
            saved=lerpf(saved,(d.railLeft+d.railRight)*.5f,phase(.09f,.165f));
            auto clip=ios::internal::clip(strip);
            if(fade>0) {
                auto selected=box(std::max(d.railLeft,saved-48),std::min(d.railRight,saved+48),strip.center().y,h-8);
                out.uiMainRects.push_back(makeRectCmd(c,selected,selected.h/2,toolbarInk(c,.08f*fade),{},0,{},0,0,clip));
            }
            int index=0;
            for(auto& item:items) {
                bool active=item.id==origin;
                float px=active ? saved : lerpf(item.centre,44+72*index++,phase(0,.11f));
                float distance=std::abs(saved-px);
                float opacity=active ? 1.f-retire : fade*clampf((distance-24)/32,0,1);
                text(item.icon,px,strip.center().y-7*fade,22,opacity,clip);
                float label=active ? 1.f : clampf((distance-56)/16,0,1);
                text(item.label,px,strip.center().y+14,11,label*opacity*(1-phase(0,.056f)),clip);
            }
        }
        float hold=1-phase(0,.20f);
        float icon=d.fieldLeft+22+18*hold*hold;
        float glow=1-phase(0,.115f);
        if(glow>0 && !c.darkMode) {
            float peak=std::min(1.38f,1.055f*std::pow(std::min(2.f,std::max(1.f,c.displayHeadroom)),1/2.4f)-.055f);
            float diameter=field.h;
            Rect pool{rtl ? field.right()-diameter : field.x,field.y,diameter,diameter};
            out.uiMainRects.push_back(makeRectCmd(c,pool,diameter/2,{peak,peak,peak,glow*.70f}));
        }
        text("sf:magnifyingglass",icon,cy,17+11*hold,1);
        auto clip=ios::internal::clip(field);
        float title=std::min(d.fieldRight-34,icon+47+15*phase(.19f,.22f)*(1-phase(.22f,.33f)));
        text("Search",title,cy,17,.60f*phase(.025f,.14f),clip);
        if(elapsed>.215f && title-icon>40)
            out.uiMainRects.push_back(makeRectCmd(c,{x(title-29),cy-11,2,22},1,themeFor(c).accentBlue));
        float close=phase(.23f,.33f);
        float cx=d.fieldRight-24;
        if(elapsed>.34f){
            // Let the close button peel away from inside the end cap.
            // Only the field deforms at the junction.
            float t=phase(.34f,.39f);
            float delta=56*k*t*(2-t);
            surface.shapes[0].hx-=delta*.5f;
            surface.shapes[0].cx+=(rtl?1:-1)*delta*.5f;
            auto cancel=capsule(box(cx-24,cx+24,cy,48*k));
            if (ios::internal::mergeCancelGlass(surface,cancel.shapes[0],k)) {
                // Both caps initially coincide. Grow the bridge only
                // as the close button emerges from the field.
                surface.mergeSmoothness*=clampf(delta/(48*k),0,1);
            } else out.glassMain.push_back(cancel);
        }
        out.glassMain.push_back(surface);
        text("sf:xmark",cx-60*(1-close)*(1-close),cy,12+6*close,close,clip);
    }
public:
    struct Item { std::string id,icon,label; float centre; };
    std::vector<Item> items;
    std::string origin;
    float elapsed=1,dockCentre=0;
    bool compact=false, previewKeyboard=false;
    static constexpr float duration=.80f;
    bool presenting() const { return elapsed<duration; }
    float keyboardTop(float height) const {
        const float target=frame.bottom()+8;
        if(elapsed<.24f)return height;
        float slide=phase(.24f,.367f);
        float reveal=phase(.367f,.40f);
        return lerpf(height-68*slide,target,reveal);
    }
    void draw(const ElementContext& c,DrawList& out,Renderer& renderer) {
        if(elapsed<.39f){ dock(c,out);return; }
        // The dock is temporary. At rest use the unmodified SearchBar,
        // including its original editor layout and theme-dependent colours.
        if(!presenting())return ios::SearchBar::draw(c,out,renderer);
        auto rest=frame;
        if(previewKeyboard) {
            if(elapsed<.65f)return;
            float lift=phase(.65f,duration);
            frame.y+=(1-lift)*(1-lift)*78;
        } else {
            auto d=geometry();
            float w=std::min(402.f,c.vpW), k=w/402;
            float left=direction==ios::LayoutDirection::RightToLeft?402-d.fieldRight:d.fieldLeft;
            Rect start{(c.vpW-w)/2+left*k,dockCentre-d.rise-d.height*k/2,
                       (d.fieldRight-d.fieldLeft)*k,d.height*k};
            float t=phase(.39f,duration);
            frame=Interpolate<Rect>{}(start,rest,t*t*(3-2*t));
        }
        auto first=out.texts.size();
        ios::SearchBar::draw(c,out,renderer);
        if(previewKeyboard)for(size_t i=first;i<out.texts.size();++i)
            out.texts[i].clipRect={0,0,c.vpW,rest.bottom()+8};
        frame=rest;
    }
};

// The desktop preview routes key clicks to the actual editor. On an iPhone
// UIKit provides its own keyboard, including composition and accessibility.
#if !defined(__APPLE__) || !TARGET_OS_IOS
struct PreviewKeyboard {
    struct Key { Rect rect; std::string label,action; float font; };
    std::vector<Key> keys;
    int down=-1;
    bool caps=false,numbers=false;
    float top=0,zoom=1;
    void layout(float w,float y,float height) {
        keys.clear();top=y;
        float sx=w/402.f,sy=height/377.f;
        zoom=std::min({sx,sy,1.12f});
        auto add=[&](float x,float offset,float width,float h,std::string label,std::string value,float font) {
            keys.push_back({{x*sx,y+offset*sy,width*sx,h*sy},label,value,font*zoom});
        };
        auto row=[&](std::string s,float x,float y,float pitch,float h) {
            for(char ch:s){
                std::string v(1,caps ? char(std::toupper(static_cast<unsigned char>(ch))) : ch);
                add(x,y,pitch-7,h,v,v,22);
                x+=pitch;
            }
        };
        row("1234567890",8,45,38.6f,36);
        row(numbers?"-/:;()$&@\"":"qwertyuiop",8,91,38.6f,43);
        row(numbers?"[]{}#%^*+":"asdfghjkl",27,145,38.6f,43);
        row(numbers?"_=<>!?~":"zxcvbnm",73,199,37.6f,43);
        add(8,199,57,43,caps?"sf:shift.fill":"sf:shift","shift",20);
        add(333,199,57,43,"sf:delete.left","back",20);
        add(8,253,66,43,numbers?"ABC":"123","numbers",16);
        add(81,253,33,43,",",",",20);
        add(121,253,156,43,"English"," ",13);
        add(284,253,33,43,".",".",20);
        add(324,253,66,43,"sf:magnifyingglass","go",18);
        for(int i=0;i<3;i++) {
            std::string name=places[i].name;
            add(6+115*i,3,111,35,name,name,14);
        }
    }
    int hit(Vec2 p) const {
        for(int i=0;i<int(keys.size());++i)if(keys[i].rect.inset(-2).contains(p))return i;
        return -1;
    }
    void paint(const ElementContext& c,DrawList& out,bool empty) const {
        auto ink=themeFor(c).textPrimary;
        auto& rects=out.uiOverlayRects;
        auto panel=c.darkMode?Vec4::hex(0x28282a):Vec4::hex(0xe3e3e5);
        auto key=c.darkMode?Vec4::hex(0x555558):Vec4::hex(0xf6f6f7);
        rects.push_back(makeRectCmd(c,{0,top,c.vpW,std::max(80.f,c.vpH-top+36)},31*zoom,panel,toolbarInk(c,.09f),.5f));
        for(int i=0;i<int(keys.size());++i){
            auto& v=keys[i];auto r=v.rect;
            bool special=v.action=="back"||v.action=="shift"||v.action=="numbers";
            bool go=v.action=="go";
            bool suggestion=i>=int(keys.size())-3;
            auto alt=c.darkMode?Vec4::hex(0x444447):Vec4::hex(0xe4e4e6);
            auto fill=go?(empty?toolbarInk(c,.09f):themeFor(c).accentBlue):special?alt:key;
            if(i==down)fill=toolbarInk(c,.22f);
            if(!suggestion||i==down)
                rects.push_back(makeRectCmd(c,r,zoom*(special?15:11),fill,Vec4::hex(0xffffff,.48f),.6f,
                    Vec4::hex(0,.09f),1,.7f));
            auto color=go?(empty?toolbarInk(c,.30f):Vec4::hex(0xffffff)):ink;
            putTextCmd(c,out,v.label,r.center().x,r.center().y,v.font,FontWeight::Regular,color,1,2);
        }
        auto sy=(keys.back().rect.h/35);
        for(int i=1;i<3;i++)
            rects.push_back(makeRectCmd(c,{c.vpW*(4+115*i)/402,top+11*sy,.5f,20*sy},0,toolbarInk(c,.16f)));
        putTextCmd(c,out,"sf:list.bullet",c.vpW*.925f,top+21*sy,17*zoom,FontWeight::Regular,ink,1,2);
        putTextCmd(c,out,"sf:globe",c.vpW*.105f,top+337*sy,25*zoom,FontWeight::Regular,toolbarInk(c,.55f),1,2);
        putTextCmd(c,out,"sf:mic",c.vpW*.892f,top+337*sy,25*zoom,FontWeight::Regular,toolbarInk(c,.55f),1,2);
    }
};
#endif
} // namespace horizons
