// A phone-sized interaction gallery. All content is local. The keypad
// edits its own buffer and never requests telephony or contact access.
#include "glass_app.hpp"
#include "landscape.hpp"
#include "search_demo.hpp"
#include <cstdio>

namespace {
using namespace lg;
using Button=ios::Button;
using Weight=FontWeight;
using horizons::places;
constexpr auto blue=Vec4::hex(0x087fff), white=Vec4::hex(0xffffff);
constexpr std::array<const char*,12> symbols={"1","2","3","4","5","6","7","8","9","*","0","#"};
constexpr std::array<const char*,12> letters={"","A B C","D E F","G H I","J K L","M N O","P Q R S","T U V","W X Y Z","","+",""};

// Render the raised key after neighboring keys. Hit testing continues to
// use the original circle, even when the visible surface overlaps a row.
class Key final : public Button {
public:
    void draw(const ElementContext& c,DrawList& out,Renderer* renderer) {
        overlay=isLifted();
        Button::draw(c,out,renderer);
    }
};

class Controls final : public GlassApp {
    const std::array<Image,3> landscapes{horizons::print(0,horizons::Format::Square),
        horizons::print(1,horizons::Format::Square),horizons::print(2,horizons::Format::Square)};
    Rect preview{}, sliderRow{}, group{}, page{};
    float top=0, row=0, keyTop=0, keySide=0;
    int place=0, filter=0;
    std::array<bool,3> liked{};
    std::string number, previous="controls";
    bool searching=false;
    Rect searchFrame{};
    Layer& art=layer([this](auto& c, auto& out, auto& renderer){ paint(c,out,renderer); });
    Button &title=add<Button>(), &next=add<Button>(), &reset=add<Button>(), &heart=add<Button>();
    ios::SegmentedControl& tones=add<ios::SegmentedControl>();
    ios::Slider& tint=add<ios::Slider>();
    ios::Switch &bold=add<ios::Switch>(), &dark=add<ios::Switch>();
    std::array<Button*,12> keys{};
    Button &erase=add<Button>(), &clear=add<Button>();
    ios::PageControl& pages=add<ios::PageControl>();
    std::array<Button*,3> results{};
    ios::TabBar& tabs=add<ios::TabBar>();
    horizons::PlaceSearch& search=add<horizons::PlaceSearch>();
#if !defined(__APPLE__) || !TARGET_OS_IOS
    horizons::PreviewKeyboard keyboard;
    Layer& keysLayer=layer([this](auto& c,auto& out,auto&){
        if(!searching || !search.previewKeyboard || !search.compact)return;
        float y=search.keyboardTop(c.vpH);
        if(y>=c.vpH)return;
        keyboard.layout(c.vpW,y,c.vpH-searchFrame.bottom()-8);
        keyboard.paint(c,out,search.value().empty());
    });
#endif

    void refresh() {
        auto& caption=title.configuration;
        auto& arrow=next.configuration;
        float t=tint.value();
        for (auto cfg : {&caption,&arrow,&heart.configuration}) {
            cfg->background.blurMix=.06f+t*.84f;
            cfg->background.fillColor=Vec4::hex(0x10253b,.12f+.55f*t);
            cfg->background.shadowAlpha=.09f;
        }
        caption.title=places[place].name;
        caption.subtitle=places[place].region;
        heart.configuration.image=liked[place]?"sf:heart.fill":"sf:heart";
        heart.configuration.baseForegroundColor=liked[place]?Vec4::hex(0xff486a):white;
        if (pages.value()!=place) pages.setCurrentPage(place);
        invalidate(pages);
        invalidate(title);
        invalidate(next);
        invalidate(heart);
        invalidate(art);
    }
    void choose(int i) { place=i; refresh(); }
    void restore() {
        tones.setValue(0);
        filter=0;
        tint.setValue(.38f);
        bold.setOn(false,true);
        dark.setOn(false,true);
        setDarkMode(false);
        refresh();
        invalidate();
    }
    void updateResults() {
        std::string q=search.value();
        auto lower=[](unsigned char ch){return char(std::tolower(ch));};
        std::transform(q.begin(),q.end(),q.begin(),lower);
        float y=top+66;
        for (int i=0;i<3;i++) {
            auto& item=*results[i];
            std::string name=std::string(places[i].name)+" "+places[i].region;
            std::transform(name.begin(),name.end(),name.begin(),lower);
            bool show=searching && search.elapsed>=.215f && name.find(q)!=std::string::npos;
            setVisible(item,show);
            if (!show) continue;
            item.frame={page.x,y,page.w,54};
            y+=65;
            invalidate(item);
        }
        invalidate(art);
    }
    void show(const std::string& id) {
        bool controls=id=="controls", photo=id=="places", pad=id=="keypad";
        searching=id=="search";
        if (!searching) {
            previous=id;
            search.elapsed=1;
#if !defined(__APPLE__) || !TARGET_OS_IOS
            keyboard={};
#endif
        }
        setVisible(tabs,!searching);
        setVisible(search,searching);
        setVisible(tones,controls);
        setVisible(tint,controls);
        setVisible(bold,controls);
        setVisible(dark,controls);
        setVisible(reset,controls && reset.frame.bottom()+10<sliderRow.y);
        setVisible(heart,controls||photo);
        setVisible(next,controls||photo);
        setVisible(title,controls||photo);
        setVisible(pages,photo);
        for (auto k:keys) setVisible(*k,pad);
        setVisible(erase,pad);
        setVisible(clear,pad && !number.empty());
        auto r=photo ? page : preview;
        auto h=std::min(57.f,std::max(45.f,r.h*.30f));
        float y=r.bottom()-h-14;
        title.frame={r.x+14,y,r.w-h-38,h};
        next.frame={title.frame.right()+10,y,h,h};
        heart.frame={r.right()-58,r.y+13,45,45};
        title.configuration.title=places[place].name;
        title.config.onClick=[this,photo]{ tabs.select(photo?"controls":"places"); invalidate(tabs); };
        updateResults();
        invalidate();
    }
    void arrange(float width,float height) {
        auto area=ios::internal::inset({0,0,width,height},safeArea,rightToLeft);
        float w=std::min(402.f,area.w), mid=area.center().x;
        float pad=std::min(20.f,w*.05f);
        top=std::max(13.f,area.y+4);
        float bottom=std::min(height-18,area.bottom()-5);
        float th=clampf((bottom-top)*.09f,52,63);
        tabs.frame={mid-w/2+pad,bottom-th,w-2*pad,th};
        tabs.direction=search.direction=rightToLeft?ios::LayoutDirection::RightToLeft:ios::LayoutDirection::LeftToRight;
        float h=tabs.frame.y-top-24;
        page={tabs.frame.x,top,tabs.frame.w,h};
        bool wide=area.w>area.h && h<430;
        if (wide) {
            w=std::min(390.f,(area.w-36)/2);
            mid=area.x+area.w*.75f-6;
            page={mid-w/2,top,w,h};
        }
        float titleHeight=clampf(h*.104f,48.f,78.f);
        reset.frame={page.right()-44,top+titleHeight/2-22,44,44};
        row=clampf(h*.079f,45,56);
        float gap=clampf(h*.032f,11,22);
        group={page.x,page.bottom()-row*2,page.w,row*2};
        tones.frame={page.x,group.y-gap-36,page.w,36};
        sliderRow={page.x,tones.frame.y-gap-54,page.w,54};
        tint.frame=sliderRow.inset(14,5);
        float sx=page.right()-16-bold.config.trackWidth;
        bold.frame={sx,group.y+(row-bold.config.trackHeight)/2,0,0};
        dark.frame={sx,bold.frame.y+row,0,0};
        preview={page.x,top+titleHeight,page.w,sliderRow.y-gap-42-top-titleHeight};
        if (wide) {
            preview={area.x+12,top,w,h};
            titleHeight=std::max(0.f,sliderRow.y-top-40);
            reset.frame.y=top;
            if (titleHeight<40) {
                sliderRow.y=top+2;
                tint.frame=sliderRow.inset(14,5);
                tones.frame.y=sliderRow.bottom()+5;
                group.y=tones.frame.bottom()+6;
                bold.frame.y=group.y+(row-28)/2;
                dark.frame.y=bold.frame.y+row;
            }
        }
        pages.frame={page.center().x-42,page.bottom()-119,84,31};
        search.compact=!wide && area.w<=600 && height>=500;
        searchFrame=wide ? Rect{preview.x,top+12,preview.w,49}
                         : Rect{page.x,std::min(page.bottom()-50,top+272),page.w,49};
        if(search.compact && search.previewKeyboard) {
            float keyboardHeight=std::min(377.f,std::max(100.f,height-top-252));
            searchFrame={area.x+8,height-keyboardHeight-56,area.w-16,48};
        }
        search.frame=searchFrame;
        float kw=std::min(area.w,402.f);
        keySide=std::min({80.f,kw*.205f,h/6.1f});
        auto dy=keySide*1.196f, dx=keySide*1.275f;
        keyTop=page.bottom()-keySide-4*dy-std::min(36.f,h*.05f);
        for (int i=0;i<12;i++)
            keys[i]->frame={area.center().x-keySide/2+(i%3-1)*dx,keyTop+(i/3)*dy,keySide,keySide};
        erase.frame={area.center().x-keySide/2,keyTop+4*dy,keySide,keySide};
        clear.frame={erase.frame.center().x+dx-22,erase.frame.center().y-22,44,44};
        show(tabs.value());
    }
    void paint(const ElementContext& c,DrawList& out,Renderer& renderer) {
        auto palette=themeFor(c);
        auto ink=palette.textPrimary;
        auto font=bold.isOn()?Weight::Semibold:Weight::Regular;
        auto panel=c.darkMode?Vec4::hex(0x1d1d1f):white;
        bool pad=tabs.value()=="keypad", controls=tabs.value()=="controls";
        auto bg=c.darkMode?Vec4::hex(0x000000):Vec4::hex(pad?0xffffff:0xf2f2f7);
        auto back=[&](Rect r,float radius,Vec4 color) {
            out.backdropRects.push_back(makeRectCmd(c,r,radius,color));
        };
        back({0,0,c.vpW,c.vpH},0,bg);
        if (searching) {
            if(search.elapsed<.215f)return;
            putTextCmd(c,out,"Search places",page.x+4,top+31,30,Weight::Bold,ink);
            if (std::none_of(results.begin(),results.end(),[&](auto b){return isVisible(*b);}))
                putTextCmd(c,out,"No results",page.center().x,top+110,17,font,palette.textSecondary,1);
            return;
        }
        if (pad) {
            if (!number.empty()) {
                float y=top+std::max(20.f,(keyTop-top)*.55f);
                auto text=number.size()>14 ? "…"+number.substr(number.size()-12) : number;
                float size=clampf((page.w-10)/(.65f*text.size()),21.f,42.f);
                putTextCmd(c,out,renderer.fitText(text,page.w-8,size,Weight::Regular),c.vpW/2,y,size,Weight::Regular,ink,1);
            }
            return;
        }
        Rect r=controls?preview:page;
        Vec4 color=filter==1?Vec4{1,.87f,.73f,1}:filter==2?Vec4{.76f,.91f,1,1}:white;
        if (r.h>0) out.drawImage(landscapes[place],r,
            {.layer=ImageLayer::Backdrop,.scale=ImageScale::Fill,.radius=32,.tint=color});
        if (!controls) return;
        auto headerY=reset.frame.center().y;
        bool shortLayout=sliderRow.y<reset.frame.bottom()+10;
        if (!shortLayout) {
            putTextCmd(c,out,"Liquid Glass",page.x+3,headerY,32,Weight::Bold,ink);
            putTextCmd(c,out,"Tint",page.x+14,sliderRow.y-21,16,Weight::Semibold,ink);
            auto value=std::to_string(int(std::lround(100*tint.value())))+"%";
            putTextCmd(c,out,value,page.right()-14,sliderRow.y-21,15,Weight::Medium,palette.textSecondary,2);
        }
        back(sliderRow,27,panel);
        back(group,25,panel);
        back({group.x+18,group.y+row-.25f,group.w-36,.5f},.25f,palette.separator);
        putTextCmd(c,out,"Bold Text",page.x+18,bold.bounds().center().y,17,font,ink);
        putTextCmd(c,out,"Dark Mode",page.x+18,dark.bounds().center().y,17,font,ink);
    }
    void edit(std::string text) {
        number=std::move(text);
        setVisible(clear,!number.empty() && tabs.value()=="keypad");
        invalidate(art);
    }
    void configureKeys() {
        for (int i=0;i<12;++i) {
            auto& b=add<Key>();
            keys[i]=&b;
            b.originalTouch=true;
            b.configuration.background.variant=GlassVariant::ControlPill;
            b.configuration.background.shadowAlpha=.035f;
            b.configuration.background.shadowBlur=6;
            b.configuration.background.shadowOffsetY=2;
            b.config.onClick=[this,i]{ if (number.size()<24) edit(number+symbols[i]); };
            b.drawLabel=[i,&b](const ElementContext& c,DrawList& out,Rect r,ControlState s){
                float scale=r.h/80;
                auto ink=themeFor(c).textPrimary;
                if (s.pressed) ink.w*=.28f;
                int tier=b.overlay ? 2 : 1;
                auto p=r.center();
                bool numeric=i<9||i==10;
                putTextCmd(c,out,symbols[i],p.x,p.y-(numeric?5.f:0)*scale,scale*(numeric?37:30),
                           Weight::Regular,ink,1,tier);
                if (*letters[i]) putTextCmd(c,out,letters[i],p.x,p.y+17*scale,
                                              10.f*scale,Weight::Bold,ink,1,tier);
            };
            b.hitTest=[](Rect r,Vec2 p){return std::hypot(p.x-r.center().x,p.y-r.center().y)<=r.w/2;};
        }
        erase.originalTouch=clear.originalTouch=true;
        erase.configuration=ios::ButtonConfiguration::prominentGlass();
        erase.configuration.baseBackgroundColor=Vec4::hex(0x27c956);
        erase.configuration.image="sf:delete.left.fill";
        erase.configuration.symbolSize=30;
        erase.config.onClick=[this]{
            if (number.empty()) return;
            edit(number.substr(0,number.size()-1));
        };
        clear.configuration.image="sf:xmark";
        clear.config.onClick=[this]{edit({});};
    }
    std::vector<AccessibilityNode> describe() {
        std::vector<AccessibilityNode> nodes;
        auto button=[&](std::string id,std::string name,Rect r, std::string role="button") -> AccessibilityNode& {
            return nodes.emplace_back(AccessibilityNode{.identifier=id,.role=role,.label=name,.frame=r,
                .onActivate=[this,r]{ tap(r.center()); }});
        };
        if (searching) {
            button("query","Search places",search.layout().field,"searchField");
            button("close","Cancel",search.layout().cancel);
            for (int i=0;i<3;++i) if (isVisible(*results[i]))
                button("result"+std::to_string(i),places[i].name,results[i]->frame);
            return nodes;
        }
        if (isVisible(tones)) {
            if (isVisible(reset)) button("reset","Reset appearance",reset.frame);
            for (size_t i=0;i<tones.labels.size();i++)
                button("tone"+std::to_string(i),tones.labels[i],tones.segmentRect(i)).selected=tones.isSegmentSelected(i);
            auto& adjust=button("tint","Tint",tint.frame,"slider");
            adjust.value=std::to_string(int(std::lround(100*tint.value())))+"%";
            adjust.onIncrement=[this]{ tint.setValue(tint.value()+.05f); invalidate(tint); refresh(); };
            adjust.onDecrement=[this]{ tint.setValue(tint.value()-.05f); invalidate(tint); refresh(); };
            button("bold","Bold Text",bold.bounds(),"switch").value=bold.isOn()?"On":"Off";
            button("dark","Dark Mode",dark.bounds(),"switch").value=dark.isOn()?"On":"Off";
        }
        if (isVisible(title)) {
            button("photo",places[place].name,title.frame);
            button("next","Next place",next.frame);
            button("heart",liked[place]?"Remove from favorites":"Favorite",heart.frame);
        }
        if (isVisible(erase)) {
            for (int i=0;i<12;++i) button("key"+std::to_string(i),symbols[i],keys[i]->frame);
            button("erase","Delete last digit",erase.frame).value=number;
            if (isVisible(clear)) button("clear","Clear",clear.frame);
        }
        auto l=tabs.layout();
        for (auto& it:l.slots)
            button("tab."+it.id,tabs.find(it.id)->title,it.frame,"tab").selected=tabs.value()==it.id;
        return nodes;
    }
    void send(InputEvent::Type type,Vec2 p) {
        auto e=InputEvent::signal(type);
        e.x=p.x; e.y=p.y;
        onInput(e);
    }
    void tap(Vec2 p) {
        send(InputEvent::MouseDown,p);
        send(InputEvent::MouseUp,p);
        send(InputEvent::PointerLeave,{-1,-1});
    }
public:
    bool wantsTextInput() const override {
        return (!searching || search.elapsed>=.215f) && GlassApp::wantsTextInput();
    }
    void onInput(const InputEvent& e) override {
        using E=InputEvent;
        if(searching && search.presenting() && e.type==E::MouseDown)return;
#if !defined(__APPLE__) || !TARGET_OS_IOS
        if(searching && search.previewKeyboard && search.compact && !search.presenting()){
            if(e.type==E::Cancel || e.type==E::FocusLost){
                keyboard.down=-1;
                invalidate(keysLayer);
            }
            bool press=e.type==E::MouseDown && e.y>=searchFrame.bottom()+8;
            if(press || (keyboard.down>=0 && (e.type==E::MouseMove || e.type==E::MouseUp))){
                int key=keyboard.hit({e.x,e.y});
                if(press)keyboard.down=key;
                if(e.type==E::MouseUp && std::exchange(keyboard.down,-1)==key && key>=0){
                    std::string action=keyboard.keys[key].action;
                    requestFocus(search);
                    if(action=="shift")keyboard.caps=!keyboard.caps;
                    else if(action=="numbers")keyboard.numbers=!keyboard.numbers;
                    else if(key>=int(keyboard.keys.size())-3){
                        search.setValue(action);
                        updateResults();
                        invalidate(search);
                    } else {
                        auto event=E::signal(E::KeyDown);
                        if(action=="back")event.keyCode=KeyCode::Backspace;
                        else if(action=="go")event.keyCode=KeyCode::Return;
                        else { event.text=action; keyboard.caps=false; }
                        GlassApp::onInput(event);
                    }
                }
                invalidate(keysLayer);
                return;
            }
        }
#endif
        GlassApp::onInput(e);
    }
    explicit Controls(bool previewKeyboard=false) {
        search.previewKeyboard=previewKeyboard;
        window.title="Glass Controls 2.9.7";
        window.defaultWidth=402;
        window.defaultHeight=840;
        window.minWidth=320;
        window.minHeight=568;
        window.titlebarHeight=60;
        window.trafficLights.visible=window.macOSNativeWindowButtons=window.showsApplicationMenuBar=false;
        window.statusBarColorScheme=ios::InterfaceStyle::Light;
        followsSystemAppearance=false;
        accessibility=[this]{return describe();};
        configureKeys();
        reset.configuration.image="sf:arrow.counterclockwise";
        reset.configuration.symbolSize=18;
        reset.config.onClick=[this]{restore();};
        heart.configuration.symbolSize=19;
        heart.config.onClick=[this]{liked[place]=!liked[place]; refresh();};
        next.configuration.image="sf:arrow.right";
        next.configuration.baseForegroundColor=white;
        next.configuration.symbolSize=21;
        next.config.onClick=[this]{choose((place+1)%3);};
        title.configuration.titleAlignment=ios::ButtonConfiguration::TitleAlignment::Leading;
        title.configuration.baseForegroundColor=white;
        title.configuration.image="sf:mappin.and.ellipse";
        title.configuration.symbolSize=20;
        title.configuration.imagePadding=10;
        title.configuration.contentInsets=Insets{0,16,0,10};
        title.configuration.subtitleTextAttributesTransformer=[](auto& t){ t.size=12; };
        title.configuration.titleTextAttributesTransformer=[this](auto& t){
            t.size=17; t.weight=bold.isOn()?Weight::Bold:Weight::Semibold;
        };
        pages.numberOfPages=3;
        pages.backgroundStyle=ios::PageControl::BackgroundStyle::Prominent;
        pages.onChange=[this](int i){choose(i);};
        tint.setValue(.38f,false);
        tint.minimumValueImage="sf:rectangle.on.rectangle";
        tint.maximumValueImage="sf:rectangle.fill.on.rectangle.fill";
        tint.config.fillColor=blue;
        tint.imageSize=17;
        tint.imagePadding=10;
        tint.ticks=3;
        tint.snapToTicks=false;
        tint.drawTick=[](auto& c,auto& out,Rect r,auto,int){
            out.uiMainRects.push_back(makeRectCmd(c,{r.center().x-1.5f,r.y,3,3},1.5f,themeFor(c).separator));
        };
        tint.onChange=[this](float){refresh();};
        tones.labels={"Natural","Warm","Cool"};
        tones.config.separatorColor=Vec4{};
        tones.config.trackGlass.fillColor=Vec4::hex(0xaaaaaa,.09f);
        tones.drawSegment=[this](auto& c,auto& out,Rect r,auto state,int i) {
            putTextCmd(c,out,tones.labels[i],r.center().x,r.center().y,14,
                state.selected?Weight::Semibold:Weight::Medium,themeFor(c).textPrimary,1);
        };
        tones.onChange=[this](int i){filter=i; invalidate(art);};
        for (auto sw:{&bold,&dark}) {
            sw->config.showOnOffLabels=true;
            sw->config.onTrackColor=Vec4::hex(0x34c759);
        }
        bold.onChange=[this](bool){invalidate(art);invalidate(title);};
        dark.onChange=[this](bool on){setDarkMode(on);};
        tabs.setTabs({{"controls","Controls","sf:slider.horizontal.3"},
                      {"places","Places","sf:globe.americas.fill"},
                      {"keypad","Keypad","sf:circle.grid.3x3.fill"},
                      {.id="search",.title="Search",.role=ios::Tab::Role::Search}});
        tabs.tintColor=blue;
        tabs.imageSize=22;
        tabs.labelSize=11;
        tabs.onChange=[this](auto id){show(id);};
        tabs.glassStyle.hdrMaxHeadroom=1.38f;
        tabs.onSearch=[this]{
            requestFocus(search);
            if (context().reducedMotion || !search.compact) return;
            auto plan=tabs.layout();
            search.dockCentre=tabs.frame.center().y;
            search.items.clear();
            search.origin=previous;
            for(auto& slot:plan.slots) if(!slot.prominent) {
                auto t=tabs.find(slot.id);
                if(!t)continue;
                float px=slot.frame.center().x-(context().vpW-402)/2;
                search.items.push_back({t->id,t->image,t->title,rightToLeft?402-px:px});
            }
            search.elapsed=0;
            updateResults();
            animate([this](float dt) {
                if(!searching)return false;
                float before=search.elapsed;
                search.elapsed=context().reducedMotion||!search.compact ? 1.f : before+dt;
                if(before<.215f && search.elapsed>=.215f)updateResults();
                invalidate(search);
#if !defined(__APPLE__) || !TARGET_OS_IOS
                invalidate(keysLayer);
#endif
                return search.presenting();
            });
        };
        search.config.placeholder="Search";
        search.onSubmit=[this](auto text){
            if(text.empty())return;
            for(int i=0;i<3;i++)if(isVisible(*results[i])){
                choose(i);
                search.setValue({});
                tabs.select("places");
                invalidate(tabs);
                return;
            }
        };
        search.showsCancelButton=true;
        search.onChange=[this](auto){
            updateResults();
#if !defined(__APPLE__) || !TARGET_OS_IOS
            invalidate(keysLayer);
#endif
        };
        search.onCancel=[this]{
            search.frame=searchFrame;
            auto id=previous;
            tabs.setValue(id);
            show(id);
        };
        for (int i=0;i<3;++i) {
            auto& b=add<Button>();
            results[i]=&b;
            b.originalTouch=true;
            b.configuration.title=places[i].name;
            b.configuration.subtitle=places[i].region;
            b.configuration.titleAlignment=ios::ButtonConfiguration::TitleAlignment::Leading;
            b.configuration.image="sf:mappin.circle.fill";
            b.configuration.symbolSize=22;
            b.config.onClick=[this,i] {
                choose(i);
                search.setValue({});
                tabs.select("places");
                invalidate(tabs);
            };
        }
        refresh();
        layout=[this](float w,float h){arrange(w,h);};
    }
#if !defined(__APPLE__) || !TARGET_OS_IOS
    int capture(const std::filesystem::path& dir) {
        std::filesystem::create_directories(dir);
        return runHeadlessSession(*this,2,[&](Renderer& renderer){
            DrawList list;
            auto run=[&](int n){
                for (int i=0;i<n;++i) { tick(1.f/60); buildDrawList(list,renderer); }
            };
            auto save=[&](const char* id,int frames=90){
                run(frames);
                if (!renderer.captureNextFrameToPNG((dir/(std::string(id)+".png")).string())) std::abort();
                renderer.render(list);
                std::printf("%s  delay %.3f  top lenses %zu  builds %llu  reuses %llu\n",id,frameDelay(),list.glassTopLens.size(),
                    (unsigned long long)stats().componentBuilds,(unsigned long long)stats().componentReuses);
            };
            auto tab=[&](const char* id){return tabs.layout().find(id)->frame.center();};
            auto down=[&](Vec2 p){send(InputEvent::MouseDown,p);};
            auto move=[&](Vec2 p){send(InputEvent::MouseMove,p);};
            auto up=[&](Vec2 p){send(InputEvent::MouseUp,p);send(InputEvent::PointerLeave,{-1,-1});};
            auto cancel=[&] { onInput(InputEvent::signal(InputEvent::Cancel)); run(105); };
            save("controls");
            if (frameDelay()>=0) return 1;
            down(tint.thumbRect(tint.value()).center());
            run(20);
            auto tip=tint.thumbRect(.72f).center();
            move(tip); save("tint",6);
            move(tint.thumbRect(1).center()); save("tint-max",40);
            if (tint.value()!=1) return 15;
            move(tint.thumbRect(1).center()+Vec2{55,0}); save("tint-max-edge",20);
            move(tint.thumbRect(0).center()); save("tint-min",40);
            if (tint.value()!=0) return 14;
            move(tint.thumbRect(0).center()-Vec2{55,4}); save("tint-edge",20);
            cancel();
            down(bold.bounds().center()-Vec2{11,0}); run(25);
            move(bold.bounds().center()+Vec2{19,0}); save("switch",40);
            move(bold.bounds().center()); save("switch-middle",42);
            move(bold.bounds().center()+Vec2{19,0}); run(40);
            up(bold.bounds().center()+Vec2{19,0});
            save("switch-release",5);
            if (!bold.isOn()) return 2;
            run(60);
            down(tones.segmentRect(0).center());
            move(tones.segmentRect(1).center()+Vec2{36,0}); save("tone",37);
            cancel();
            tap(dark.bounds().center()); save("dark");
            if (!context().darkMode) return 3;
            tap(reset.bounds().center());run(60);
            tap(tab("places")); save("places");
            down(heart.frame.center()); move(heart.frame.center()+Vec2{-90,135}); save("heart",24);
            if (!list.glassTopLens.empty()) return 34;
            up(heart.frame.center()+Vec2{-90,135});
            if (liked[place]) return 4;
            tap(tab("keypad")); save("keypad");
            Vec2 from=tab("keypad"), to=tab("places"), mid=(from+to)*.5f;
            down(from); save("tab-press",29);
            move(mid); save("tab-middle",32);
            if (tabs.value()!="keypad" || list.glassTopLens.size()!=1) return 5;
            move(tab("controls")); save("tab-edge",32); cancel();
            if (tabs.value()!="keypad" || frameDelay()>=0) return 6;
            Vec2 two=keys[1]->frame.center();
            down(two); save("key-press",24); move(two+Vec2{1,100}); save("key-drag",24);
            if (!list.glassTopLens.empty()) return 26;
            up(two+Vec2{1,100});
            if (!number.empty()) return 7;
            tap(two); save("two");
            if (number!="2") return 8;
            if (clear.frame.w!=44 || clear.frame.h!=44) return 22;
            auto x=clear.frame.center();
            down(x); save("clear-press",24);
            if (!list.glassTopLens.empty()) return 23;
            move(x+Vec2{1,-100}); save("clear-drag",24);
            up(x+Vec2{1,-100}); run(60);
            if (number!="2") return 24;
            tap(clear.frame.center()); run(60);
            if (!number.empty() || isVisible(clear)) return 25;
            tap(two); run(60);
            auto backspace=erase.frame.center();
            down(backspace); save("erase-press",24);
            if (!list.glassTopLens.empty()) return 31;
            move(backspace+Vec2{9,85}); save("erase-drag",24);
            up(backspace+Vec2{9,85}); run(60);
            if (number!="2" || !list.glassTopLens.empty()) return 32;
            tap(backspace);
            if (!number.empty()) return 9;
            Vec2 find=tab("search");
            down(find); save("find-press",24); move(find-Vec2{17,7}); save("find-drag",18);
            if (!list.glassTopLens.empty()) return 33;
            up(find); save("merge",2);
            if (search.compact && std::none_of(list.glassMain.begin(),list.glassMain.end(),
                [](const auto& g){return g.shapeCount==2 && g.mergeSmoothness>0;})) return 21;
            save("fold",3); save("dock",7); save("rise",7);
            save("split",3); save("split-end",1); save("keyboard",5); save("search");
            if (!searching || !wantsTextInput()) return 10;
            auto field=search.layout().field;
            down(field.center()+Vec2{86,0});save("field-press",9);
            move(field.center()-Vec2{95,0});save("field-drag",26);
            up(field.center()-Vec2{95,0});run(65);
            if(!searching || !wantsTextInput())return 19;
            save("after-field-drag",60);
            if(search.previewKeyboard){
                if(keyboard.keys.empty())return 16;
                tap(keyboard.keys[10].rect.center());run(3);
                if(search.value()!="q")return 17;
                for(auto& key:keyboard.keys)if(key.action=="back")tap(key.rect.center());
                run(3);
                if(!search.value().empty())return 18;
            }else if(!keyboard.keys.empty())return 20;
            auto key=InputEvent::signal(InputEvent::KeyDown); key.text="Norway";
            onInput(key); save("filtered");
            if (isVisible(*results[0]) || !isVisible(*results[1])) return 11;
            Vec2 close=search.layout().cancel.center();
            down(close); save("close-press",24); move(close+Vec2{-21,44}); save("close-drag",18);
            up(close+Vec2{-21,44});save("close-return",3);run(42);
            if (!searching) return 12;
            save("after-close-drag",65);
            tap(close);save("returned");
            if (tabs.value()!="keypad") return 13;
            // The keypad and place rows retain their original single glass surface.
            tap(tab("search")); run(90);
            for (int i=0;i<3;++i) {
                if (!isVisible(*results[i])) return 27;
                auto row=results[i]->frame.center();
                auto id="result-"+std::to_string(i);
                down(row); save((id+"-press").c_str(),24);
                if (!results[i]->state().pressed || !list.glassTopLens.empty()) return 28;
                auto outside=row+Vec2{60,50};
                move(outside); save((id+"-drag").c_str(),24);
                if (!list.glassTopLens.empty()) return 29;
                up(outside); run(60);
                if (!searching) return 30;
            }
            tap(search.layout().cancel.center()); run(75);
            tap(tab("controls"));run(75);
            auto resize=[&](int w,int h,Insets area,bool rtl=false){
                renderer.resize(w*2,h*2,2);
                onSafeAreaChanged(area,rtl);
                setViewport(float(w),float(h));
            };
            resize(402,874,{62,0,34,0});save("phone");
            resize(320,568,{20,0,0,0});save("small");
            resize(874,402,{0,52,21,52}); save("wide");
            resize(402,874,{62,0,34,0},true);save("rtl");
            return frameDelay()<0 ? 0 : 14;
        });
    }
#endif
};
}
int main(int argc,char** argv) {
#if !defined(__APPLE__) || !TARGET_OS_IOS
    const bool preview=argc>1 && std::string(argv[1])=="--preview-keyboard";
    Controls app(preview);
    int arg=preview?2:1;
    if (argc==arg+2 && std::string(argv[arg])=="--capture") return app.capture(argv[arg+1]);
#else
    Controls app;
#endif
    return lg::runPlatformApp(app);
}
