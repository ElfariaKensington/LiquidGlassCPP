#include "glass_app.hpp"
#include <cassert>

using namespace lg;
using E=InputEvent;

static E pointer(E::Type type,Vec2 point) {
    auto e=E::signal(type);
    e.x=point.x; e.y=point.y;
    return e;
}
static void tap(auto& control,Rect r) {
    assert(r.w>0 && r.h>0);
    assert(control.input(pointer(E::MouseDown,r.center())));
    assert(control.input(pointer(E::MouseUp,r.center())));
}
static void alertLayout() {
    Renderer renderer;
    for (bool rtl : {false,true}) {
        ios::Alert panel;
        panel.appearance.rightToLeft=rtl;
        AlertOptions options;
        options.headline="Reset this clock?";
        options.informativeText="This will restore the original shape, tint, and material.";
        options.actions={{1,"Reset",AlertActionRole::Default},{2,"Cancel",AlertActionRole::Cancel}};
        assert(panel.present(options,[](AlertResult){}));
        ElementContext ctx{.vpW=rtl?320.f:402.f,.vpH=640};
        ctx.reducedMotion=true;
        DrawList out;
        panel.draw(ctx,out,renderer);
        const auto box=panel.bounds(), reset=panel.actionFrame(1), cancel=panel.actionFrame(2);
        assert(box.w==(rtl?288:300) && reset.h==48 && reset.w==cancel.w);
        assert(box.bottom()-reset.bottom()==14);
        assert(std::min(reset.x,cancel.x)==box.x+14 && (reset.x<cancel.x)==rtl);
        assert(out.texts.size()>=4 && out.texts.front().text==options.headline);
        for (size_t i=0;i<out.texts.size()-2;++i) {
            const auto& text=out.texts[i];
            assert(text.align==(rtl?2:0));
            assert(text.x==(rtl?box.right()-28:box.x+28));
            assert(text.y<reset.y);
        }
        assert(out.texts.back().align==1);
        for (const auto& text : out.texts) assert(text.mobileLabel && !text.toolbarCoverage);
        const auto& title=out.texts.front();
        const auto& message=out.texts[1];
        assert(title.sizePt==17 && title.weight==FontWeight::Semibold);
        assert(message.sizePt==15 && message.weight==FontWeight::Regular);
        assert(title.y==box.y+34 && message.y==title.y+29);
        const auto& primary=out.texts[out.texts.size()-2];
        const auto& secondary=out.texts.back();
        assert(primary.sizePt==17 && primary.weight==FontWeight::Semibold);
        assert(secondary.sizePt==17 && secondary.weight==FontWeight::Medium);
        assert(title.color==Vec4::hex(0) && message.color==title.color && secondary.color==title.color);
        ctx.darkMode=true;
        out={};
        panel.draw(ctx,out,renderer);
        assert(out.texts.front().color==Vec4::hex(0xffffff));
    }
}
static void destructiveAction() {
    Renderer renderer;
    for (bool dark : {false,true}) {
        ElementContext ctx{.vpW=402,.vpH=874};
        ctx.darkMode=dark;
        ctx.reducedMotion=true;
        ios::Alert alert;
        AlertOptions options;
        options.actions={{1,"Remove",AlertActionRole::Destructive},{2,"Cancel",AlertActionRole::Cancel}};
        AlertResult result;
        assert(alert.present(options,[&](AlertResult r){result=r;}));
        DrawList out;
        alert.draw(ctx,out,renderer);
        assert(out.glassOverlay.size()==3 && out.texts.size()==2);
        const auto fill=out.glassOverlay[1].fillColor;
        assert(fill.x>.7f && fill.y<.2f && fill.z<.2f && fill.w>.9f);
        assert(out.texts[0].color==Vec4::hex(0xffffff) && out.texts[0].weight==FontWeight::Semibold);
        assert(out.glassOverlay[2].fillColor.w<.2f);
        auto key=E::signal(E::KeyDown);
        key.keyCode=KeyCode::Return;
        assert(alert.input(key) && result.kind==AlertResultKind::Cancelled && result.actionID==2);
    }
}
static void anchoredConfirmation() {
    Renderer renderer;
    ios::ConfirmationDialog dialog;
    dialog.anchored=true;
    dialog.frame={110,620,160,44};
    ElementContext ctx{.vpW=390,.vpH=720};
    ctx.reducedMotion=true;
    AlertOptions options;
    options.actions={{2,"Cancel",AlertActionRole::Cancel},{1,"Remove",AlertActionRole::Destructive}};
    AlertResult result;
    int count=0;
    auto present=[&] {
        assert(dialog.present(options,[&](AlertResult r){result=r; ++count;}));
        DrawList out;
        dialog.draw(ctx,out,renderer);
        assert(dialog.bounds().bottom()<dialog.frame.y && dialog.bounds().h==76);
        assert(dialog.actionFrame(2)==Rect{} && dialog.actionFrame(1).y==dialog.bounds().y+14);
        assert(out.texts.size()==1 && out.texts[0].text=="Remove" && out.texts[0].mobileLabel);
    };
    present();
    assert(dialog.input(pointer(E::MouseDown,dialog.frame.center())));
    assert(!dialog.isOpen());
    assert(count==1 && result.actionID==2 && result.kind==AlertResultKind::Cancelled);
    present();
    auto enter=E::signal(E::KeyDown);
    enter.keyCode=KeyCode::Return;
    assert(dialog.input(enter) && count==2 && result.kind==AlertResultKind::Cancelled);
    present();
    tap(dialog,dialog.actionFrame(1));
    assert(count==3 && result.actionID==1 && result.kind==AlertResultKind::Action);
}
static void sheetContentDrag() {
    for (bool reduced : {false,true}) {
        ios::Popover pop;
        pop.frame={0,0,900,760};
        pop.sourceView=Rect{420,90,40,40};
        int downs=0,moves=0,ups=0;
        pop.onContentInput=[&](const InputEvent& e,Rect) {
            downs+=e.type==E::MouseDown;
            moves+=e.type==E::MouseMove;
            ups+=e.type==E::MouseUp;
            return true;
        };
        assert(pop.present(false));
        const auto box=pop.bounds();
        assert(pop.input(pointer(E::MouseDown,box.center())));
        assert(!pop.needsAnimation());
        auto outside=box.center()+Vec2{220,0};
        assert(pop.input(pointer(E::MouseMove,outside)));
        for (int i=0;i<30;++i) pop.tick(1.f/60,reduced);
        DrawList out;
        ElementContext c{.vpW=900,.vpH=760};
        c.reducedMotion=reduced;
        pop.draw(c,out);
        const auto& shape=out.glassOverlay.at(0).shapes[0];
        assert(reduced ? shape.stretchX==1 : shape.stretchX>1.01f);
        assert(pop.bounds()==box);
        assert(pop.input(pointer(E::MouseUp,outside)));
        assert(downs==1 && moves==1 && ups==1 && pop.isOpen());
        for (int i=0;i<120;++i) pop.tick(1.f/60,reduced);
        assert(!pop.needsAnimation());
    }
}
static void sheetGeometry() {
    using D=ios::PresentationDetent;
    ios::Sheet sheet;
    assert(sheet.setDetents({D::large(),D::medium(),D::height(160,"peek")}));
    assert(sheet.setSelectedDetentIdentifier("peek"));
    assert(sheet.selectedDetentIdentifier()=="peek");
    auto order=sheet.orderedDetents(780);
    assert(order.size()==3 && order[0].identifier=="peek" && order[1].identifier=="medium" &&
           order[2].identifier=="large");
    assert(sheet.detents()[0].identifier=="large");
    assert(sheet.setDetents({D::large(),D::medium()}));
    assert(sheet.selectedDetentIdentifier().empty() && sheet.orderedDetents().front().identifier=="medium");
    sheet.frame={0,0,390,844};
    sheet.safeArea={54,0,34,0};
    float customHeight=400;
    assert(sheet.setDetents({D::large(),D::medium(),D::height(180,"small"),D::fraction(.75f,"wide"),
        D::custom("custom",[&](const auto&) { return customHeight; })}));
    assert(!sheet.setDetents({D::medium(),D::medium()}) && !sheet.setDetents({}));
    assert(sheet.present(false));
    assert(!sheet.present(false) && sheet.isOpen() && sheet.isModal());
    sheet.focus();
    DrawList surface;
    sheet.draw({},surface);
    assert(sheet.state().focused && surface.glassOverlay.at(0).focusAmount==0);
    assert(sheet.selectedDetentIdentifier()=="small");
    order=sheet.orderedDetents();
    assert(order.size()==5 && order[0].identifier=="small" && order[1].identifier=="medium" &&
           order[2].identifier=="custom" && order[3].identifier=="wide" && order[4].identifier=="large");
    assert(sheet.bounds()==Rect(10,620,370,180));
    sheet.largestUndimmedDetentIdentifier="small";
    assert(sheet.allowsBackgroundInteraction() && !sheet.contains({30,72}));
    assert(sheet.setSelectedDetentIdentifier("medium") && sheet.bounds().h==368);
    assert(sheet.isModal() && sheet.contains({30,72}));
    int changes=0, attempts=0, closed=0;
    sheet.onDetentChange=[&](auto){ ++changes; };
    sheet.onAttemptToDismiss=[&]{ ++attempts; };
    sheet.onDismiss=[&]{ ++closed; };
    assert(!sheet.scrollAtEdge(30,false));
    assert(sheet.scrollAtEdge(30,true) && sheet.selectedDetentIdentifier()=="custom");
    sheet.tick(.01f,true);
    assert(sheet.bounds().h==400 && changes==1);
    sheet.tick(.01f,false);
    sheet.animateChanges([&]{ customHeight=450; });
    assert(sheet.needsAnimation() && sheet.bounds().h==400);
    sheet.tick(1);
    assert(sheet.bounds().h==450);
    auto grab=sheet.grabberRect().center();
    assert(sheet.input(pointer(E::MouseDown,grab)));
    assert(sheet.input(pointer(E::MouseMove,grab+Vec2{50,-500})));
    assert(sheet.bounds().h>736 && sheet.bounds().h<808);
    sheet.input(E::signal(E::Cancel));
    sheet.tick(1);
    assert(sheet.bounds().h==450 && !sheet.state().pressed);
    sheet.input(pointer(E::MouseDown,grab));
    sheet.input(pointer(E::MouseUp,grab+Vec2{0,-265}));
    sheet.tick(1);
    assert(sheet.selectedDetentIdentifier()=="large" && changes==2);
    sheet.interactiveDismissDisabled=true;
    grab=sheet.grabberRect().center();
    sheet.input(pointer(E::MouseDown,grab));
    sheet.input(pointer(E::MouseUp,grab+Vec2{0,800}));
    sheet.tick(1);
    assert(attempts==1 && sheet.isOpen() && sheet.bounds().h==736 && !closed);
    sheet.interactiveDismissDisabled=false;
    sheet.frame={0,0,1024,900};
    sheet.preferredContentSize={410,0};
    sheet.preferredPlacement=ios::PresentationPlacement::Trailing;
    assert(sheet.bounds().right()==1014);
    sheet.direction=ios::LayoutDirection::RightToLeft;
    assert(sheet.bounds().x==10);
    sheet.sourceView=Rect{480,50,40,40};
    assert(sheet.bounds().center().x==500);
    sheet.frame={0,0,844,390};
    assert(sheet.bounds()==sheet.frame && !sheet.showsGrabber());
    sheet.prefersEdgeAttachedInCompactHeight=true;
    for (auto& d : sheet.resolvedDetents()) assert(d.identifier!="medium");
    sheet.frame={0,0,390,844};
    assert(sheet.dismiss() && !sheet.isOpen() && sheet.isRendered());
    sheet.tick(.01f,true);
    assert(!sheet.isRendered() && closed==1);
}
static void popovers() {
    using namespace lg::ios;
    Popover popup;
    popup.frame={0,0,1024,840};
    popup.safeArea={24,12,16,12};
    popup.preferredContentSize={240,160};
    popup.sourceView=Rect{480,388,64,64};
    popup.present(false);
    ElementContext c;
    c.vpW=1024;
    c.vpH=840;
    DrawList out;
    auto tip=[&](Edge edge) {
        popup.arrowEdge=edge;
        out.clear();
        popup.draw(c,out);
        assert(out.glassOverlay.size()==1 && out.glassOverlay[0].shapeCount==2);
        return out.glassOverlay[0].shapes[1].radius;
    };
    assert(tip(Edge::Top)==-1 && popup.bounds().y>popup.sourceView->bottom());
    assert(tip(Edge::Bottom)==-2 && popup.bounds().bottom()<popup.sourceView->y);
    assert(tip(Edge::Leading)==-3 && popup.bounds().x>popup.sourceView->right());
    assert(tip(Edge::Trailing)==-4 && popup.bounds().right()<popup.sourceView->x);
    popup.direction=LayoutDirection::RightToLeft;
    assert(tip(Edge::Leading)==-4);
    popup.sourceView=Rect{24,24,44,44};
    assert(tip(Edge::Bottom)==-1 && popup.bounds().x>=22);
    popup.frame={0,0,390,844};
    assert(popup.resolvedStyle()==PresentationStyle::Sheet);
    popup.horizontalAdaptation=PresentationAdaptation::None;
    assert(popup.resolvedStyle()==PresentationStyle::Popover);
    popup.frame={0,0,844,390};
    popup.verticalAdaptation=PresentationAdaptation::FullScreenCover;
    assert(popup.bounds()==popup.frame);
    FullScreenCover cover;
    cover.frame={0,0,390,844};
    cover.safeArea={59,0,34,0};
    cover.present(false);
    assert(cover.bounds()==cover.frame && cover.contentRect()==Rect(0,59,390,751));
    Sheet sheet;
    sheet.frame={0,0,1024,840};
    sheet.preferredContentSize={280,260};
    sheet.present(false);
    sheet.sizing=PresentationSizing::Fitted;
    assert(sheet.bounds().w==280 && sheet.bounds().h==260);
    sheet.sizing=PresentationSizing::Form;
    float form=sheet.bounds().w;
    sheet.sizing=PresentationSizing::Page;
    assert(sheet.bounds().w>form);
}
static void search() {
    ios::SearchBar search;
    search.frame={20,80,350,44};
    search.preferredPlacement=ios::SearchBarPlacement::IntegratedButton;
    search.showsScopeBar=search.showsBookmarkButton=search.showsSearchResultsButton=true;
    search.scopes.labels={"All","Saved"};
    int bookmarks=0,cancels=0,results=0,searches=0;
    search.onBookmark=[&]{ ++bookmarks; };
    search.onResults=[&]{ ++results; };
    search.onSearch=[&](auto query){ assert(query=="paper"); ++searches; };
    search.onCancel=[&]{ ++cancels; };
    search.searchPolicy=SearchPolicy::Deferred;
    search.searchDelay=.1f;
    Renderer renderer;
    ElementContext c;
    DrawList out;
    search.draw(c,out,renderer);
    assert(search.minimized() && out.glassOverlay.size()==1);
    auto magnifier=search.layout().search.center();
    assert(search.input(pointer(E::MouseDown,magnifier)));
    for (int i=0;i<24;++i) search.tick(1.f/60);
    out.clear();
    search.draw(c,out,renderer);
    assert(out.glassTopLens.empty() && out.glassOverlay.at(0).pressAmount>0);
    assert(search.input(pointer(E::MouseUp,magnifier)));
    assert(search.state().focused && !search.minimized());
    out.clear();
    search.draw(c,out,renderer);
    auto l=search.layout();
    assert(l.field.w>0 && l.field.right()<=l.bookmark.x && l.scopes.y>l.field.bottom());
    tap(search,l.bookmark);
    tap(search,l.results);
    assert(bookmarks==1 && results==1 && search.isSearchResultsButtonSelected);
    auto text=E::signal(E::KeyDown);
    text.text="paper";
    assert(search.input(text) && search.value()=="paper");
    assert(!searches && search.needsAnimation());
    search.tick(.15f);
    assert(searches==1);
    tap(search,search.scopes.segmentRect(1));
    assert(search.scopes.value()==1);
    tap(search,l.cancel);
    assert(search.minimized() && search.value().empty() && cancels==1);
    search.input(pointer(E::MouseDown,search.layout().search.center()));
    search.input(E::signal(E::FocusLost));
    search.input(pointer(E::MouseUp,search.layout().search.center()));
    assert(!search.state().focused);
    search.setEnabled(false);
    assert(!search.contains(search.layout().search.center()));
}
static void persistentCancel() {
    Renderer renderer;
    for (bool rtl : {false,true}) {
        ios::SearchBar bar;
        bar.frame={16,93,370,44};
        bar.direction=rtl ? ios::LayoutDirection::RightToLeft : ios::LayoutDirection::LeftToRight;
        int cancels=0;
        bar.onCancel=[&]{ ++cancels; };
        assert(!bar.searchActive() && bar.layout().cancel.w==0);
        tap(bar,bar.layout().field);
        auto cancel=bar.layout().cancel;
        assert(cancel.w==44 && bar.searchActive());
        assert(bar.endEditing());
        bar.blur();
        assert(!bar.state().focused && bar.layout().cancel==cancel);
        bar.input(E::signal(E::FocusLost));
        assert(bar.layout().cancel==cancel);
        for (bool dark : {false,true}) {
            DrawList dl;
            ElementContext c;
            c.darkMode=dark;
            bar.draw(c,dl,renderer);
            assert(dl.glassOverlay.size()==2 && dl.texts.back().text=="sf:xmark");
        }
        bar.setValue("reef");
        bar.input(pointer(E::MouseDown,cancel.center()));
        bar.input(pointer(E::MouseUp,{180,12}));
        assert(!cancels && bar.value()=="reef" && bar.layout().cancel==cancel);
        tap(bar,cancel);
        assert(cancels==1 && bar.value().empty() && !bar.searchActive() && bar.layout().cancel.w==0);
        bar.focus();
        bar.blur();
        auto escape=E::signal(E::KeyDown); escape.keyCode=KeyCode::Escape;
        assert(bar.input(escape) && cancels==2 && !bar.searchActive());
        bar.showsCancelButton=true;
        assert(bar.layout().cancel==cancel);
    }
}
static void searchGlass() {
    Renderer renderer;
    for (bool rtl : {false,true}) {
        ios::SearchBar bar;
        bar.frame={20,80,362,49};
        bar.showsCancelButton=true;
        bar.direction=rtl ? ios::LayoutDirection::RightToLeft : ios::LayoutDirection::LeftToRight;
        DrawList dl;
        auto draw=[&](int frames, bool reduced=false) -> const auto& {
            for(int i=0;i<frames;++i) bar.tick(1.f/60,reduced);
            dl.clear();
            bar.draw({.displayHeadroom=2.4f,.reducedMotion=reduced},dl,renderer);
            return bar.overlay ? dl.glassOverlay : dl.glassMain;
        };
        assert(draw(1).size()==2);
        auto layout=bar.layout();
        auto x=layout.cancel.center();
        assert(bar.input(pointer(E::MouseDown,x)));
        auto& pressed=draw(24);
        assert(pressed.size()==1 && pressed[0].shapeCount==2 && pressed[0].mergeSmoothness>=14);
        assert(pressed[0].toolbarSurface==GlassCmdGPU::searchCancel);
        assert(dl.texts.back().text=="sf:xmark" && dl.texts.back().drawScale==1.f);
        assert(dl.glassTopLens.empty() && bar.layout().cancel==layout.cancel);
        bar.input(pointer(E::MouseMove,x+Vec2{rtl ? 100.f : -100.f,0}));
        const auto& merged=draw(40).front();
        const auto& face=merged.shapes[1];
        assert(merged.shapeCount==2 && merged.contactExposure>0);
        assert(dl.glassTopLens.empty());
        float edge=face.cx+(rtl ? 1 : -1)*face.hx*face.scale*face.stretchX;
        assert(std::abs(merged.pointerX-edge)<.01f && std::abs(merged.pointerY-face.cy)<.01f);
        Vec2 away=x+Vec2{rtl ? -80.f : 80.f,0};
        bar.input(pointer(E::MouseMove,away));
        assert(draw(40).size()==2);
        bar.input(pointer(E::MouseMove,x));
        assert(draw(40).size()==1);
        bar.input(pointer(E::MouseUp,away));
        assert(draw(90).size()==2);
        assert(bar.input(pointer(E::MouseDown,layout.field.center())));
        assert(draw(24).size()==1);
        assert(dl.glassOverlay.front().toolbarSurface==GlassCmdGPU::searchCancel);
        assert(dl.glassTopLens.empty() && bar.layout().field==layout.field);
        for (float dx : {-60.f,60.f}) {
            Vec2 drag=layout.field.center()+Vec2{dx,-90};
            bar.input(pointer(E::MouseMove,drag));
            const auto& field=draw(10).front();
            const auto& shape=field.shapes[0];
            assert(dl.glassTopLens.empty());
            assert(field.contactExposure<0 && std::abs(field.pointerX-drag.x)<.01f);
            assert(std::abs(field.pointerY-(shape.cy-shape.hy*shape.scale))<.01f);
        }
        assert(draw(1,true).size()==2 && dl.glassTopLens.empty());
        bar.input(E::signal(E::Cancel));
        assert(draw(90).size()==2);
    }
}
static void dialogs() {
    GlassApp app;
    app.window.trafficLights.visible=false;
    app.setViewport(390,844);
    Renderer renderer;
    DrawList out;
    auto frame=[&] {
        app.tick(1.f/60);
        app.buildDrawList(out,renderer);
    };
    auto settle=[&] {
        for (int i=0;i<180 && app.frameDelay()==0;++i) frame();
        assert(app.frameDelay()!=0);
    };
    int covered=0, callbacks=0;
    auto& below=app.button("Covered",{0,0,390,844},[&]{++covered;});
    auto& menu=app.add<ios::Menu>({20,20,90,44});
    menu.addItem("Select",[&]{++callbacks;});
    menu.addItem("Other",2);
    menu.present(app.context());
    settle();
    assert(menu.presentedItemCount()==2 && !menu.presentedItem(2) && menu.presentedItemRect(2).w==0);
    assert(!out.glassOverlay.empty());
    auto top=menu.presentedItemRect(0);
    assert(top.w>0 && menu.presentedItem(0)->label=="Select");
    app.onInput(pointer(E::MouseDown,top.center()));
    app.onInput(pointer(E::MouseUp,top.center()));
    settle();
    assert(!menu.isModal() && callbacks==1 && covered==0);
    menu.present(app.context(),true);
    app.invalidate(menu);
    settle();
    assert(menu.anchored());
    menu.activatePresentedItem(0);
    assert(callbacks==2 && !menu.isOpen());
    app.invalidate(menu);

    auto& alert=app.add<ios::Alert>();
    AlertOptions options;
    options.headline="Save a copy?";
    options.informativeText="Give the copy a name.";
    options.actions={{1,"Save",AlertActionRole::Default},{2,"Cancel",AlertActionRole::Cancel}};
    options.prompt=AlertPrompt{.initialText="test",.selectOnOpen=true,.secure=true};
    AlertResult result;
    auto done=[&](AlertResult r){result=std::move(r); ++callbacks;};
    assert(alert.present(options,done));
    assert(!alert.present(options,done));
    app.invalidate(alert);
    settle();
    assert(!app.requestFocus(below) && app.wantsTextInput() && app.secureTextInput() && app.hasTextInput());
    auto text=E::signal(E::KeyDown);
    text.text="café";
    app.onInput(text);
    frame();
    assert(alert.promptText()=="café" && app.frameDelay()>0);
    assert(alert.promptFrame().h>=44);
    auto save=alert.actionFrame(1),cancel=alert.actionFrame(2);
    assert(save.w==cancel.w && save.h>=44 && save.x>cancel.x);
    assert(save.x-cancel.right()==8);
    assert(alert.appearance.surface.cornerRadius==40);
    assert(out.glassOverlay.size()>=3);
    // Captured actions follow the pointer on both sides of the resting frame.
    // Release outside disarms the action, and only the painted geometry moves.
    auto pull=[&](auto& panel,int id) {
        int before=callbacks;
        auto r=panel.actionFrame(id);
        auto glass=[&] {
            return out.glassOverlay[out.glassOverlay.size()-2+size_t(id-1)];
        };
        app.onInput(pointer(E::MouseDown,r.center()));
        for (float sign : {1.f,-1.f}) {
            app.onInput(pointer(E::MouseMove,{r.center().x+sign*(r.w/2+60),r.center().y}));
            for (int i=0;i<40;++i) frame();
            auto g=glass();
            const auto& shape=g.shapes[0];
            assert(g.pressAmount>.98f && g.hdrPressShine>0 && g.hoverAmount<.01f);
            // Undo the panel transform to check the child's independent drag budget.
            const auto pivot=panel.bounds().center();
            const auto scale=panel.dragStretch(), offset=panel.dragOffset();
            assert(scale.x>1.01f && sign*offset.x>2);
            const float localX=pivot.x+(shape.cx-pivot.x-offset.x)/scale.x;
            const float travel=(localX-r.center().x)*sign;
            assert(shape.stretchX>scale.x && shape.stretchY<scale.y);
            if (panel.appearance.placement==AlertAppearance::Placement::Center) {
                assert(travel>.5f && travel<.65f);
                assert(std::abs(shape.scale-1)<.005f);
            } else assert(travel>7 && travel<=8.01f);
            assert(std::abs(g.pointerX-shape.cx-sign*shape.hx*shape.scale*shape.stretchX)<.1f);
            assert(panel.actionFrame(id)==r);
            assert((shape.stretchX/scale.x-1)*r.w<=4.81f);
            if (panel.actionFrame(1).y==panel.actionFrame(2).y) {
                float half=shape.hx*shape.scale*shape.stretchX/scale.x;
                if (id==1) assert(localX-half>cancel.right());
                else assert(localX+half<save.x);
            }
            auto& label=out.texts[out.texts.size()-2+size_t(id-1)];
            assert(std::abs(label.x-shape.cx)<.1f && label.drawScale>label.drawScaleY);
        }
        app.onInput(pointer(E::MouseUp,{r.x-60,r.center().y}));
        settle();
        assert(panel.isOpen() && callbacks==before && glass().pressAmount<.01f);
        assert(std::abs(glass().shapes[0].stretchX-1)<.001f);
        assert(panel.dragOffset().len()<.001f && !panel.needsAnimation());
    };
    pull(alert,1);
    pull(alert,2);
    // Pointer focus omits the ring. A hardware key can show it in the padding
    // around the glass action, outside its resting bounds.
    DrawList actions;
    auto c=app.context();
    ControlState focused;
    focused.focused=true;
    c.showButtonFocusRings=false;
    alert.appearance.drawAction(c,actions,save,focused,options.actions[0],true);
    assert(actions.glassOverlay.back().focusAmount==0);
    c.showButtonFocusRings=true;
    alert.appearance.drawAction(c,actions,save,focused,options.actions[0],true);
    assert(actions.glassOverlay.back().focusAmount>0 && actions.glassOverlay.back().clipRect.z==0);
    auto key=E::signal(E::KeyDown);
    key.keyCode=KeyCode::Return;
    app.onInput(key);
    settle();
    assert(!app.wantsTextInput() && !alert.isRendered());
    assert(callbacks==3 && result.kind==AlertResultKind::Action && result.actionID==1 && result.promptText=="café");

    auto& dialog=app.add<ios::ConfirmationDialog>({336,104,44,44});
    options.prompt.reset();
    dialog.appearance.safeArea={55,0,34,0};
    assert(dialog.present(options,done));
    app.invalidate(dialog);
    settle();
    assert(dialog.bounds().bottom()<=800 && dialog.actionFrame(1).bottom()<dialog.actionFrame(2).y);
    pull(dialog,2);
    app.onInput(pointer(E::MouseDown,{50,100}));
    app.onInput(pointer(E::MouseUp,{50,100}));
    settle();
    assert(callbacks==4 && result.kind==AlertResultKind::Cancelled && result.actionID==2 && !covered);
    dialog.anchored=true;
    assert(dialog.present(options,done));
    app.invalidate(dialog);
    settle();
    assert(dialog.bounds().y>dialog.frame.bottom() && dialog.bounds().right()<=380);
    assert(dialog.bounds().w==240 && dialog.actionFrame(1).w==212 && dialog.actionFrame(2)==Rect{});
    key.keyCode=KeyCode::Escape;
    app.onInput(key);
    settle();
    assert(!dialog.isRendered() && callbacks==5 && result.kind==AlertResultKind::Cancelled && result.actionID==2);
    app.setViewport(320,370);
    dialog.anchored=false;
    for (int i=3;i<15;++i) options.actions.push_back({i,"Other"});
    assert(dialog.present(options,done));
    app.invalidate(dialog);
    settle();
    auto p=dialog.actionFrame(1).center();
    app.onInput(pointer(E::MouseDown,p));
    app.onInput(pointer(E::MouseMove,p+Vec2{0,-100}));
    frame();
    app.onInput(pointer(E::MouseUp,p));
    assert(dialog.isOpen() && callbacks==5 && !covered);
    assert(dialog.dragOffset().len()<.001f);
    app.onInput(key);
    settle();
    assert(callbacks==6 && !covered);
}

static void host() {
    GlassApp app;
    app.window.trafficLights.visible=false;
    app.setViewport(390,844);
    Renderer renderer;
    DrawList out;
    auto frame=[&] {
        app.tick(1.f/60);
        app.buildDrawList(out,renderer);
    };
    auto settle=[&] {
        for (int i=0; i<360 && app.frameDelay()==0; ++i) frame();
        assert(app.frameDelay()<0);
    };
    auto click=[&](Vec2 p) {
        app.onInput(pointer(E::MouseDown,p));
        app.onInput(pointer(E::MouseUp,p));
    };
    auto& button=app.add<ios::Button>({20,40,140,44});
    button.configuration.title="Open";
    auto& search=app.add<ios::SearchBar>({20,100,350,44});
    search.preferredPlacement=ios::SearchBarPlacement::IntegratedButton;
    auto& tabs=app.add<ios::TabBar>({12,730,366,62});
    tabs.setTabs({{.id="a",.title="One"},{.id="b",.title="Two"}});
    auto& sheet=app.add<ios::Sheet>();
    assert(sheet.setDetents({ios::PresentationDetent::medium(),ios::PresentationDetent::large()}));
    int opens=0;
    button.config.onClick=[&]{ ++opens; sheet.present(); app.invalidate(sheet); };
    settle();
    click(search.layout().search.center());
    frame();
    assert(app.wantsTextInput() && !app.secureTextInput());
    auto text=E::signal(E::KeyDown);
    text.text="café";
    app.onInput(text);
    frame();
    assert(search.value()=="café");
    auto esc=E::signal(E::KeyDown); esc.keyCode=KeyCode::Escape;
    app.onInput(esc);
    assert(!app.wantsTextInput());
    click(button.frame.center());
    settle();
    assert(sheet.isModal() && opens==1);
    click(button.frame.center());
    settle();
    assert(!sheet.isOpen() && opens==1);
    click(tabs.layout().find("b")->frame.center());
    settle();
    assert(tabs.value()=="b");
    frame();
    assert(app.stats().lastRebuilt==0);
    auto& pages=app.add<ios::PageControl>({20,220,150,44});
    pages.numberOfPages=1;
    pages.hidesForSinglePage=true;
    assert(!app.requestFocus(sheet) && !app.requestFocus(pages));
    tabs.setHidden(true);
    app.invalidate(tabs);
    assert(!app.requestFocus(tabs));
    assert(app.requestFocus(search));
    auto tab=E::signal(E::KeyDown);
    tab.keyCode=KeyCode::Tab;
    app.onInput(tab);
    assert(button.state().focused);
    tabs.setHidden(false);
    app.invalidate(tabs);
    pages.numberOfPages=3;
    assert(app.requestFocus(pages));
    auto& secure=app.add<SecureTextField>({20,170,300,44});
    frame();
    click(secure.frame.center());
    frame();
    assert(app.wantsTextInput() && app.secureTextInput());
    app.onInput(E::signal(E::FocusLost));
    settle();
    assert(!app.wantsTextInput() && !secure.state().focused);
}
int main() {
    alertLayout();
    destructiveAction();
    anchoredConfirmation();
    sheetContentDrag();
    sheetGeometry();
    popovers();
    dialogs();
    search();
    searchGlass();
    persistentCancel();
    host();
}
