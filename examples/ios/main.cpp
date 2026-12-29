#include "glass_app.hpp"
#include "landscape.hpp"
#include <cstdio>

namespace horizons {
using namespace lg;
using Config = ios::ButtonConfiguration;
constexpr Vec4 white = Vec4::hex(0xffffff), navy = Vec4::hex(0x102f41);

class Gallery final : public GlassApp {
    const std::array<Image,3> prints{print(0), print(1), print(2)};
    Image alternate;
    int alternatePlace = -1;
    Format format = Format::Portrait;
    std::array<bool,3> saved{false,true,false};
    std::array<ios::Button*,3> results{};
    int place = 0, matches = 0;
    bool compact = false;
    Rect imageFrame{};
    Layer& art = layer([this](auto& c, auto& out, auto& r) { draw(c,out,r); });
    ios::Button& next = add<ios::Button>();
    ios::Button& info = add<ios::Button>();
    ios::PageControl& pages = add<ios::PageControl>();
    ios::SegmentedControl& tones = add<ios::SegmentedControl>();
    ios::Slider& light = add<ios::Slider>();
    ios::Switch& labels = add<ios::Switch>();
    ios::SearchBar& search = add<ios::SearchBar>();
    ios::NavigationBar& nav = add<ios::NavigationBar>();
    ios::TabBar& tabs = add<ios::TabBar>();
    ios::Sheet& sheet = add<ios::Sheet>();
    ios::Popover& palette = add<ios::Popover>();
    ios::Alert& resetAlert = add<ios::Alert>();

    // Drive the same actions for touch and accessibility. Present only the
    // topmost modal's content, and keep IDs stable through geometry changes.
    std::vector<AccessibilityNode> describe() {
        std::vector<AccessibilityNode> nodes;
        auto button=[&](std::string id, std::string name, Rect r, std::function<void()> action)
                     -> AccessibilityNode& {
            return nodes.emplace_back(AccessibilityNode{.identifier=std::move(id),.role="button",
                .label=std::move(name),.frame=r,.onActivate=std::move(action)});
        };
        auto tap=[this](Rect r) {
            for (auto type : {InputEvent::MouseDown,InputEvent::MouseUp,InputEvent::PointerLeave}) {
                auto event=InputEvent::signal(type);
                event.x=r.center().x;
                event.y=r.center().y;
                onInput(event);
            }
        };
        const auto& spot=places[place];
        if (resetAlert.isModal()) {
            nodes.push_back({.identifier="confirm",.role="header",.label="Reset adjustments?",
                             .frame=resetAlert.bounds()});
            button("reset","Reset",resetAlert.actionFrame(1),[this,tap]{ tap(resetAlert.actionFrame(1)); });
            button("cancel","Cancel",resetAlert.actionFrame(2),[this,tap]{ tap(resetAlert.actionFrame(2)); });
            return nodes;
        }
        if (palette.isModal()) {
            nodes.push_back({.identifier="colors",.role="header",.label=std::string(spot.name)+" colors",
                             .frame=palette.bounds()});
            button("close","Dismiss colors",palette.bounds(),[this]{ palette.dismiss(); invalidate(palette); });
            return nodes;
        }
        if (sheet.isModal()) {
            auto box=sheet.contentRect();
            nodes.push_back({.identifier="location",.role="header",.label=spot.name,
                .value=std::string(spot.region)+", "+spot.coordinates,.frame={box.x,box.y,box.w,120}});
            button("close","Dismiss place details",sheet.grabberRect(),
                   [this] { sheet.dismiss(); invalidate(sheet); });
            return nodes;
        }
        auto menu=[&](auto& owner) {
            auto& panel=owner.contextMenu;
            if (!panel.isOpen()) return false;
            for (size_t i=0;i<panel.presentedItemCount();++i) {
                auto item=panel.presentedItem(i);
                auto r=panel.presentedItemRect(i);
                if (r.h<=0 || item->isSeparator()) continue;
                auto& node=button("menu"+std::to_string(i),item->label,r,[this,&owner,i] {
                    owner.contextMenu.activatePresentedItem(i);
                    invalidate(owner);
                });
                node.enabled=item->enabled;
                node.selected=item->checked;
            }
            button("dismiss","Dismiss menu",panel.bounds(),[this,&owner] {
                owner.contextMenu.close();
                invalidate(owner);
            });
            return true;
        };
        if (menu(tabs) || menu(nav)) return nodes;
        auto bar=nav.layout();
        for (auto& s : bar.slots) {
            std::string name=s.id=="menu" ? "More options" : saved[place] ? "Remove from saved" : "Save place";
            button(s.id,name,s.frame,[tap,r=s.frame]{ tap(r); });
        }
        if (bar.more.w>0) button("more","More",bar.more,[tap,r=bar.more]{ tap(r); });
        if (isVisible(pages)) {
            auto& page=nodes.emplace_back(AccessibilityNode{.identifier="page",.role="adjustable",
                .label=spot.name,.value=std::string(spot.region)+", "+std::to_string(place+1)+" of 3",
                .frame=pages.bounds()});
            page.onIncrement=[this]{ selectPlace(std::min(place+1,2)); };
            page.onDecrement=[this]{ selectPlace(std::max(place-1,0)); };
            button("details","Place details",info.frame,[this]{ info.performClick(); });
            button("next","Next place",next.frame,[this]{ next.performClick(); });
        }
        if (isVisible(tones)) {
            for (size_t i=0;i<tones.numberOfSegments();++i) {
                auto r=tones.segmentRect(i);
                auto& node=button("tone"+std::to_string(i),tones.labels[i],r,[tap,r]{ tap(r); });
                node.role=tones.accessibilityRole();
                node.selected=tones.isSegmentSelected(i);
            }
            nodes.push_back({.identifier="light",.role="slider",.label="Brightness",
                .value=std::to_string(int(std::round(100*light.value())))+"%",.frame=light.bounds(),
                .onIncrement=[this]{ light.setValue(light.value()+.05f); invalidate(light); invalidate(art); },
                .onDecrement=[this]{ light.setValue(light.value()-.05f); invalidate(light); invalidate(art); }});
            auto& toggle=button("labels","Place labels",labels.bounds(),[this,tap]{ tap(labels.bounds()); });
            toggle.role="switch";
            toggle.value=labels.isOn()?"On":"Off";
        }
        if (isVisible(search)) {
            auto field=search.layout();
            auto& node=button("query","Search places",field.field,[this]{ requestFocus(search); });
            node.role="searchField";
            node.value=search.value();
            if (field.cancel.w>0) button("cancel","Cancel",field.cancel,[tap,r=field.cancel]{ tap(r); });
        }
        for (auto row : results) if (isVisible(*row))
            button(row->configuration.title,row->configuration.title,row->frame,[row]{ row->performClick(); });
        auto plan=tabs.layout();
        for (auto& s : plan.slots) if (s.opacity>.5f) {
            auto& node=button("tab."+s.id,tabs.find(s.id)->title,s.frame,[tap,r=s.frame]{ tap(r); });
            node.role="tab";
            node.selected=s.id==tabs.value();
        }
        if (plan.more.w>0) button("tabs.more","More tabs",plan.more,[tap,r=plan.more]{ tap(r); });
        if (plan.sidebarBottomBar.w>0)
            button("sidebar.next","Next place",plan.sidebarBottomBar,[tap,r=plan.sidebarBottomBar]{ tap(r); });
        return nodes;
    }

    void draw(const ElementContext& c, DrawList& out, Renderer& renderer) {
        const auto& p = places[place];
        const float amount = .54f + .62f*light.value();
        Vec4 tone = tones.value()==1 ? Vec4{1,.88f,.76f,1} : tones.value()==2 ? Vec4{.78f,.92f,1,1} : white;
        tone.x*=amount; tone.y*=amount; tone.z*=amount;
        out.drawImage(format==Format::Portrait ? prints[place] : alternate,imageFrame,
                      {.layer=ImageLayer::Backdrop,.scale=ImageScale::Stretch,.tint=tone});
        if (tabs.isSidebarAvailable())
            ios::backgroundExtensionEffect(c,out,imageFrame,{0,0,c.vpW,c.vpH});
        const float x = nav.frame.center().x;
        if (tabs.value()=="search" || tabs.value()=="saved") {
            if (!matches)
                putTextCmd(c,out,tabs.value()=="search" ? "No matching places" : "No saved places",
                           x,search.frame.bottom()+46,19,FontWeight::Semibold,navy,1);
            return;
        }
        if (labels.isOn()) {
            float y = compact ? c.vpH*.43f : std::max(nav.frame.bottom()+40,c.vpH*.194f);
            float titleSize = compact ? 29.f : c.vpW<355 ? 37.f : 43.f;
            const float center = compact ? c.vpW*.25f : x;
            if (compact) {
                GlassStyleOverride style;
                style.fillColor=Vec4::hex(0xffffff,.62f);
                ios::glassEffect(c,out,{center-c.vpW*.21f,y-32,c.vpW*.42f,86},
                                 {},ios::GlassShape::rect(30),{},{},false,style);
            }
            auto title = renderer.fitText(p.name,c.vpW*(compact?.41f:.88f),titleSize,FontWeight::Bold);
            putTextCmd(c,out,title,center,y,titleSize,FontWeight::Bold,navy,1);
            putTextCmd(c,out,p.region,center,y+titleSize*.85f,16,FontWeight::Medium,navy,1);
        }
        if (tabs.value()=="adjust") {
            putTextCmd(c,out,"Place labels",tones.frame.x,labels.bounds().center().y,
                       16,FontWeight::Semibold,white);
        }
    }
    void details() {
        sheet.present();
        invalidate(sheet);
    }
    void showPalette() {
        auto plan=nav.layout();
        if (auto slot=plan.find("menu")) palette.sourceView=slot->frame;
        else palette.sourceView=plan.more;
        palette.present();
        invalidate(palette);
    }
    void resetAdjustments() {
        AlertOptions options;
        options.headline="Reset adjustments?";
        options.informativeText="Restore the original colors, brightness and labels for all places.";
        options.actions={{1,"Reset",AlertActionRole::Default},{2,"Cancel",AlertActionRole::Cancel}};
        resetAlert.present(std::move(options),[this](AlertResult result) {
            if (result.kind!=AlertResultKind::Action || result.actionID!=1) return;
            tones.setValue(0);
            light.setValue(.74f);
            labels.setOn(true,true);
            invalidate(tones);
            invalidate(light);
            invalidate(labels);
            invalidate(art);
        });
        invalidate(resetAlert);
    }
    void updateFavorite() {
        auto item = *nav.find("favorite");
        item.image=saved[place] ? "sf:heart.fill" : "sf:heart";
        item.tintColor=saved[place] ? std::optional(Vec4::hex(0xf53257)) : std::nullopt;
        nav.replace(std::move(item));
        invalidate(nav);
    }
    void updatePrint() {
        auto next=compact ? Format::Landscape : imageFrame.w>imageFrame.h*.75f ? Format::Square : Format::Portrait;
        if (next!=format || alternatePlace!=place) {
            format=next;
            alternatePlace=place;
            alternate=next==Format::Portrait ? Image{} : print(place,next);
        }
    }
    void selectPlace(int index) {
        place=index;
        updatePrint();
        if (pages.value()!=place) { pages.setCurrentPage(place); invalidate(pages); }
        updateFavorite();
        invalidate(art);
    }
    void showResults() {
        const bool searching = tabs.value()=="search";
        auto query = search.value();
        auto lower = [](unsigned char ch) { return char(std::tolower(ch)); };
        std::transform(query.begin(),query.end(),query.begin(),lower);
        float y = searching ? search.frame.bottom()+12 : nav.frame.bottom()+24;
        matches=0;
        for (int i=0;i<3;++i) {
            std::string text=std::string(places[i].name)+" "+places[i].region;
            std::transform(text.begin(),text.end(),text.begin(),lower);
            bool show=searching ? text.find(query)!=std::string::npos : tabs.value()=="saved" && saved[i];
            auto& row=*results[i];
            setVisible(row,show);
            if (!show) continue;
            row.frame={search.frame.x,y,search.frame.w,compact?42.f:59.f};
            y+=row.frame.h+(compact?5:10);
            invalidate(row);
            ++matches;
        }
        invalidate(art);
    }
    void showTab(const std::string& id) {
        bool adjust=id=="adjust", explore=id=="explore";
        setVisible(pages,explore);
        setVisible(info,explore);
        setVisible(next,explore);
        setVisible(tones,adjust);
        setVisible(light,adjust);
        setVisible(labels,adjust);
        setVisible(search,id=="search");
        nav.title=id=="saved" ? "Saved" : adjust ? "Adjust" : id=="search" ? "Search" : tabs.isSidebarAvailable() ? "Explore" : "Horizons";
        invalidate(nav);
        invalidate(tabs);
        showResults();
    }
    void arrange(float width, float height) {
        auto s=safeArea;
        bool sidebar=width-s.leading-s.trailing>=800 && height>=600;
        float inset=sidebar?272:0;
        imageFrame={rightToLeft?0:inset,0,width-inset,height};
        float usable=width-s.leading-s.trailing-inset;
        float w=std::min(480.f,usable-32);
        float x=imageFrame.x+(rightToLeft?s.trailing:s.leading)+(usable-w)/2;
        float top=std::max(12.f,s.top+5), bottom=height-std::max(18.f,s.bottom+6);
        compact=bottom-top<520 && width>height;
        updatePrint();
        auto direction=rightToLeft ? ios::LayoutDirection::RightToLeft : ios::LayoutDirection::LeftToRight;
        tabs.direction=nav.direction=sheet.direction=search.direction=pages.layoutDirection=direction;
        nav.frame={x,top,w,44};
        tabs.setSidebarAvailable(sidebar);
        tabs.preferredPlacement=sidebar?ios::TabBarPlacement::Sidebar:ios::TabBarPlacement::BottomBar;
        tabs.frame=sidebar ? Rect{rightToLeft?width-inset+10:14,top,inset-24,bottom-top} :
                             Rect{x,bottom-(compact ? 50.f : 64.f),w,compact ? 50.f : 64.f};
        tabs.showsLabels=!compact;
        tabs.glassStyle.fillColor=sidebar ? Vec4::hex(0x062335,.60f) : Vec4::hex(0x19384b,.38f);
        tabs.selectionColor=Vec4::hex(0xffffff,.1f);
        search.frame={x+6,nav.frame.bottom()+12,w-12,44};
        float controls=std::min(320.f,compact ? usable*.41f : w-28);
        float cx=compact ? width*.74f : x+w/2;
        float y=(sidebar?bottom:tabs.frame.y)-(compact?70.f:94.f);
        info.frame={cx-controls/2,y,controls-64,52};
        next.frame={info.frame.right()+12,y,52,52};
        pages.frame={cx-40,y-(compact?49:66),80,30};
        labels.frame={cx+controls/2-64,y+12,0,0};
        light.frame={cx-controls/2,y-46,controls,44};
        tones.frame={light.frame.x,y-97,controls,36};
        sheet.frame={0,0,width,height};
        sheet.safeArea=s;
        palette.frame=sheet.frame;
        palette.safeArea=s;
        palette.direction=direction;
        if (palette.isOpen()) showPalette();
        resetAlert.appearance.safeArea=s;
        resetAlert.appearance.rightToLeft=rightToLeft;
        showTab(tabs.value());
    }
public:
    Gallery() {
        window.title="Horizons";
        window.statusBarColorScheme=ios::InterfaceStyle::Light;
        accessibility=[this] { return describe(); };
        window.defaultWidth=393;
        window.defaultHeight=852;
        window.minWidth=320;
        window.minHeight=570;
        window.titlebarHeight=0;
        window.trafficLights.visible=window.macOSNativeWindowButtons=window.showsApplicationMenuBar=false;
        nav.foregroundColor=navy;
        nav.setItems({
            {.id="menu",.image="sf:ellipsis",.placement=ios::ToolbarItemPlacement::Leading,
             .menu={{.label="Place details",.symbol="sf:info.circle",.action=[this]{ details(); }},
                    {.label="Color palette",.symbol="sf:paintbrush.fill",.action=[this]{ showPalette(); }},
                    {.label="Minimize tabs",.symbol="sf:arrow.down.right.and.arrow.up.left",.action=[this]{
                        tabs.minimization.setMinimized(!tabs.minimization.minimized());
                        invalidate(tabs);
                    }},
                    {.label="Switch appearance",.symbol="sf:circle.lefthalf.filled",.action=[this]{
                        followsSystemAppearance=false;
                        setDarkMode(!context().darkMode);
                    }},
                    {.label="Reset adjustments",.symbol="sf:arrow.uturn.backward",.action=[this]{
                        resetAdjustments();
                    }}}},
            {.id="favorite",.image="sf:heart",.action=[this] {
                saved[place]=!saved[place];
                updateFavorite();
                showResults();
            }}
        });
        pages.numberOfPages=3;
        const auto deepGlass=Vec4::hex(0x19384b,.31f);
        pages.config.glass.fillColor=deepGlass;
        pages.backgroundStyle=ios::PageControl::BackgroundStyle::Prominent;
        pages.currentPageIndicatorTintColor=white;
        pages.pageIndicatorTintColor=Vec4::hex(0xffffff,.48f);
        pages.onChange=[this](int index) { selectPlace(index); };
        info.configuration=Config::prominentClearGlass();
        info.configuration.title="Place details";
        info.configuration.image="sf:map";
        info.configuration.buttonSize=Config::Size::Large;
        info.configuration.baseBackgroundColor=Vec4::hex(0xff8552);
        info.configuration.baseForegroundColor=Vec4::hex(0x24170e);
        info.config.onClick=[this] { details(); };
        next.configuration=Config::clearGlass();
        next.configuration.image="sf:arrow.right";
        next.configuration.symbolSize=20;
        next.configuration.baseForegroundColor=white;
        next.config.onClick=[this] { selectPlace((place+1)%3); };
        tones.labels={"Natural","Warm","Cool"};
        tones.config.trackGlass.fillColor=deepGlass;
        tones.config.thumbGlass.fillColor=Vec4::hex(0xefffff,.23f);
        tones.config.textColor=tones.config.activeTextColor=white;
        tones.onChange=[this](int) { invalidate(art); };
        light.setValue(.74f,false);
        light.maximumValueImageTintColor=light.minimumValueImageTintColor=white;
        light.minimumValueImage="sf:sun.min";
        light.maximumValueImage="sf:sun.max.fill";
        light.config.fillColor=white;
        light.config.trackColor=Vec4::hex(0xffffff,.23f);
        light.onChange=[this](float) { invalidate(art); };
        labels.setOn(true);
        labels.onChange=[this](bool) { invalidate(art); };
        search.config.placeholder="Search places";
        search.onSearch=[this](auto) { showResults(); };
        search.onCancel=[this] { tabs.select("explore"); };
        for (int i=0;i<3;++i) {
            auto& row=add<ios::Button>();
            results[i]=&row;
            row.configuration.title=places[i].name;
            row.configuration.subtitle=places[i].region;
            row.configuration.titleAlignment=Config::TitleAlignment::Leading;
            row.configuration.image="sf:mappin.circle.fill";
            row.configuration.symbolSize=24;
            row.config.onClick=[this,i] { selectPlace(i); tabs.select("explore"); };
        }
        tabs.setTabs({{"explore","Explore","sf:globe.americas","sf:globe.americas.fill"},
                      {"saved","Saved","sf:heart","sf:heart.fill"},
                      {"adjust","Adjust","sf:slider.horizontal.3"},
                      {.id="search",.title="Search",.role=ios::Tab::Role::Search}});
        tabs.sidebarHeader=ios::SidebarAccessory{.content=[](auto& c,auto& out,Rect r,auto) {
            putTextCmd(c,out,"Horizons",r.x+22,r.center().y,25,FontWeight::Bold,white,0,2);
        },.height=82};
        tabs.sidebarBottomBar=ios::SidebarAccessory{.content=[this](auto& c,auto& out,Rect r,auto) {
            putTextCmd(c,out,"sf:arrow.right.circle",r.x+30,r.center().y,20,FontWeight::Semibold,white,1,2);
            putTextCmd(c,out,"Next place",r.x+52,r.center().y,16,FontWeight::Semibold,white,0,2);
        },.action=[this]{ selectPlace((place+1)%3); tabs.select("explore"); },.height=64};
        tabs.tintColor=Vec4::hex(0xffbb95);
        tabs.foregroundColor=white;
        tabs.onChange=[this](auto id){ showTab(id); };
        tabs.onSearch=[this] { requestFocus(search); };
        palette.preferredContentSize={276,180};
        palette.compactAdaptation=ios::PresentationAdaptation::Popover;
        palette.arrowEdge=ios::Edge::Top;
        palette.content=[this](auto& c,auto& out,Rect r,auto) {
            const auto& spot=places[place];
            auto ink=themeFor(c).textPrimary;
            putTextCmd(c,out,spot.name,r.x+20,r.y+28,19,FontWeight::Bold,ink,0,2);
            putTextCmd(c,out,"Color palette",r.x+20,r.y+52,14,FontWeight::Medium,ink,0,2);
            for (int i=0;i<6;++i) {
                unsigned rgb=spot.palette[i];
                float x=r.x+20+(i%2)*(r.w/2-9), y=r.y+80+(i/2)*34;
                out.uiOverlayRects.push_back(makeRectCmd(c,{x,y-11,23,23},7,Vec4::hex(rgb)));
                char hex[9];
                std::snprintf(hex,sizeof(hex),"#%06X",rgb&0xffffff);
                putTextCmd(c,out,hex,x+31,y,13,FontWeight::Semibold,ink,0,2);
            }
        };
        sheet.setDetents({ios::PresentationDetent::height(226,"summary"),ios::PresentationDetent::medium()});
        sheet.prefersEdgeAttachedInCompactHeight=true;
        sheet.background=[this](auto& c, auto& out, Rect r, auto state) {
            GlassStyleOverride style;
            style.fillColor=c.darkMode ? Vec4::hex(0x102234,.68f) : Vec4::hex(0xfafafa,.68f);
            ios::glassEffect(c,out,r,sheet.material,ios::GlassShape::rect(sheet.preferredCornerRadius),
                             {},state,true,style);
        };
        sheet.content=[this](auto& c, auto& out, Rect r, auto) {
            auto ink=themeFor(c).textPrimary;
            const auto& p=places[place];
            float cx=r.center().x;
            putTextCmd(c,out,p.name,cx,r.y+32,27,FontWeight::Bold,ink,1,2);
            putTextCmd(c,out,p.region,cx,r.y+64,16,FontWeight::Medium,ink,1,2);
            putTextCmd(c,out,p.coordinates,cx,r.y+101,14,FontWeight::Regular,ink,1,2);
            float swatch=std::min(40.f,(r.w-60)/6);
            for (int i=0;i<6;++i) {
                Rect chip{cx+(i-3)*(swatch+4)+2,r.y+132,swatch,30};
                out.uiOverlayRects.push_back(makeRectCmd(c,chip,9,Vec4::hex(p.palette[i])));
            }
            if (r.h>248)
                out.drawImage(prints[place],{r.x+20,r.y+188,r.w-40,r.h-208},
                              {.layer=ImageLayer::Overlay,.scale=ImageScale::Fill,.radius=20});
        };
        layout=[this](float w,float h){ arrange(w,h); };
        unhandled=[this](const InputEvent& e) {
            if (e.type==InputEvent::Scroll) {
                tabs.minimization.setMinimized(e.dy<0);
                invalidate(tabs);
            }
        };
    }

#if !defined(__APPLE__) || !TARGET_OS_IOS
    int capture(const std::filesystem::path& dir) {
        std::filesystem::create_directories(dir);
        return runHeadlessSession(*this,2,[&](Renderer& renderer) {
            DrawList list;
            auto pointer=[&](InputEvent::Type type,Vec2 p) {
                auto e=InputEvent::signal(type);
                e.x=p.x; e.y=p.y;
                onInput(e);
            };
            auto tap=[&](Rect r) {
                pointer(InputEvent::MouseDown,r.center());
                pointer(InputEvent::MouseUp,r.center());
                pointer(InputEvent::PointerLeave,{-1,-1});
            };
            auto snap=[&](std::string name,int frames=90) {
                for (int i=0;i<frames && frameDelay()==0;++i) {
                    tick(1.f/60);
                    buildDrawList(list,renderer);
                }
                std::string file=(dir/(name+".png")).string();
                if (!renderer.captureNextFrameToPNG(file)) return false;
                renderer.render(list);
                std::printf("%s: %llu builds, %llu reuses, delay %.3f\n",name.c_str(),
                            (unsigned long long)stats().componentBuilds,
                            (unsigned long long)stats().componentReuses,frameDelay());
                return std::filesystem::exists(file);
            };
            auto node=[&](std::string id) {
                for (auto& n : accessibilityNodes()) if (n.identifier==id) return n;
                return AccessibilityNode{};
            };
            if (!snap("explore") || frameDelay()>=0 || !node("tab.explore").selected) return 1;
            pointer(InputEvent::MouseDown,info.frame.center());
            pointer(InputEvent::MouseMove,info.frame.center()+Vec2{32,-12});
            if (!snap("pressed",10)) return 2;
            pointer(InputEvent::MouseUp,info.frame.center());
            if (!sheet.isOpen() || !snap("sheet") || !node("close").onActivate || node("next").onActivate) return 3;
            tap({4,60,8,8});
            if (sheet.isOpen()) return 4;
            if (!snap("dismissed")) return 5;
            tap(tabs.layout().find("adjust")->frame);
            if (tabs.value()!="adjust" || !snap("adjust")) return 6;
            auto slider=node("light");
            auto start=light.value();
            if (!slider.onIncrement || !slider.onDecrement) return 17;
            slider.onIncrement();
            if (light.value()<=start) return 18;
            slider.onDecrement();
            tap(tabs.layout().find("search")->frame);
            auto text=InputEvent::signal(InputEvent::KeyDown);
            text.text="Norway";
            onInput(text);
            if (!wantsTextInput() || matches!=1 || !snap("search")) return 7;
            tap(results[1]->frame);
            if (place!=1 || tabs.value()!="explore") return 8;
            setDarkMode(true);
            tabs.minimization.setMinimized(true);
            invalidate(tabs);
            if (!snap("minimized")) return 9;
            tabs.minimization.setMinimized(false,false);
            invalidate(tabs);
            if (!snap("dark")) return 10;
            tap(nav.layout().find("menu")->frame);
            if (!nav.isModal() || !snap("menu")) return 11;
            tap(nav.contextMenu.presentedItemRect(1));
            if (!palette.isOpen() || !snap("popover")) return 22;
            tap({8,610,4,4});
            if (palette.isOpen()) return 23;
            setDarkMode(false);
            tap(nav.layout().find("menu")->frame);
            if (!nav.isModal()) return 24;
            tap(nav.contextMenu.presentedItemRect(4));
            if (!resetAlert.isOpen() || !snap("alert")) return 25;
            tap(resetAlert.actionFrame(2));
            if (resetAlert.isOpen()) return 26;
            selectPlace(2);
            auto resize=[&](int w,int h,Insets insets) {
                renderer.resize(w*2,h*2,2);
                onSafeAreaChanged(insets,false);
                setViewport(float(w),float(h));
            };
            resize(320,568,{20,0,0,0});
            if (!snap("compact")) return 12;
            resize(844,390,{0,52,21,52});
            if (!snap("landscape")) return 13;
            resize(402,874,{62,0,34,0});
            selectPlace(0);
            if (!snap("safe-area")) return 14;
            resize(1024,768,{24,0,20,0});
            if (!snap("sidebar")) return 15;
            palette.arrowEdge=ios::Edge::Leading;
            showPalette();
            if (!snap("popover-side")) return 27;
            palette.dismiss(false);
            invalidate(palette);
            tap(tabs.layout().sidebarBottomBar);
            if (place!=1) return 16;
            if (!snap("sidebar-next") || !node("sidebar.next").onActivate) return 19;
            node("sidebar.next").onActivate();
            if (place!=2) return 20;
            onSafeAreaChanged({24,0,20,0},true);
            setViewport(1024,768);
            if (!snap("sidebar-rtl") || tabs.frame.x<700 || frameDelay()>=0) return 21;
            return 0;
        });
    }
#endif
};
} // namespace horizons

#if defined(LG_IOS_NATIVE_CHECK)
namespace lg::ios { void runChecksOnActivation(); }
#endif

int main(int argc,char** argv) {
    horizons::Gallery app;
#if !defined(__APPLE__) || !TARGET_OS_IOS
    if (argc==3 && std::string(argv[1])=="--capture") return app.capture(argv[2]);
#elif defined(LG_IOS_NATIVE_CHECK)
    if (argc==2 && std::string(argv[1])=="--native-check") lg::ios::runChecksOnActivation();
#endif
    return lg::runPlatformApp(app);
}
