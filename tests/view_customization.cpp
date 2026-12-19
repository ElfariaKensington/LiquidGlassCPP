#include "elements.hpp"
#include <cassert>
using namespace lg;

static InputEvent mouse(InputEvent::Type type,float x,float y=10) {
    auto e=InputEvent::signal(type); e.x=x; e.y=y;
    return e;
}
static InputEvent key(uint32_t code) {
    auto e=InputEvent::signal(InputEvent::KeyDown); e.keyCode=code;
    return e;
}
static void styles() {
    ElementContext ctx;
    DrawList out;
    AppCustomization defaults;
    ctx.custom=&defaults;
    ViewHost host;
    View row("group");
    row.style.axis=ViewStyle::Axis::Horizontal;
    row.style.spacing=5;
    row.style.padding=Insets::all(5);
    row.style.tint=Vec4::hex(0x0000ff);
    row.style.darkMode=true;
    row.style.opacity=.5f;
    row.style.clipped=true;
    View first("a",[](const auto& c, DrawList& out, Rect r, ControlState) {
        assert(c.darkMode && themeFor(c).accentBlue.z==1);
        GlassEffect glass;
        glass.style.opacity=.8f;
        glass.draw(c,out,r);
        putTextCmd(c,out,"A",0,0,12,FontWeight::Medium,Vec4::hex(0),0,1,{10,0,100,80});
    });
    first.style.width(40);
    first.style.opacity=.5f;
    first.style.fontScale=2;
    first.semantics.label="First";
    row.add(first);
    row.add(View("b")).style.maximum.x=20;
    row.add(View("c"));
    host.draw(row,{0,0,200,40},ctx,out);
    assert(host.frame("a")->x==5 && host.frame("b")->w==20 && host.frame("c")->w==120);
    assert(host.elements.size()==1 && host.elements[0].info.label=="First");
    assert(out.texts[0].sizePt==24 && out.texts[0].color.w==.25f && out.texts[0].clipRect.w==40);
    assert(std::abs(out.glassMain[0].transparency-.8f)<.0001f);
    assert(!ctx.darkMode && !ctx.custom->theme.accentColor);
    row.style.rightToLeft=true;
    host.draw(row,{0,0,200,40},ctx,out);
    assert(host.frame("a")->x==155 && host.frame("c")->x==5);
    row.style.hidden=true;
    host.draw(row,{0,0,200,40},ctx,out);
    assert(!host.frame("a") && host.elements.empty());
}
static void routing() {
    ElementContext ctx;
    DrawList out;
    ViewHost host;
    int tapped=0,held=0,appeared=0,removed=0,geometryChanges=0;
    View root("root");
    View back("back");
    back.focusable=true;
    back.onGeometryChange=[&](Rect box){assert(box.w==100); ++geometryChanges;};
    back.onTap=[&]{++tapped;};
    back.onAppear=[&]{++appeared;};
    back.onDisappear=[&]{++removed;};
    View front("front");
    front.focusable=true;
    front.style.zIndex=1;
    front.contentShape=[](Rect,Vec2 p){return p.x>50;};
    front.onLongPress=[&]{++held;};
    front.onTap=[&]{tapped+=2;};
    root.add(front);
    root.add(back);
    auto render=[&]{host.draw(root,{0,0,100,40},ctx,out);};
    render(); render();
    assert(appeared==1 && geometryChanges==1);
    assert(!host.input(mouse(InputEvent::Scroll,10)));
    assert(!host.input(mouse(InputEvent::MiddleMouseDown,10)));
    host.input(mouse(InputEvent::MouseDown,10));
    host.input(mouse(InputEvent::MouseUp,10));
    assert(tapped==1 && host.focused()=="back");
    host.input(key(KeyCode::Tab));
    assert(host.focused()=="front");
    host.input(key(KeyCode::Return));
    assert(tapped==3);
    host.input(mouse(InputEvent::MouseDown,80));
    host.tick(.6f); host.tick(.6f);
    host.input(mouse(InputEvent::MouseUp,80));
    assert(tapped==3 && held==1);
    host.input(mouse(InputEvent::MouseDown,10));
    host.input(InputEvent::signal(InputEvent::FocusLost));
    host.input(mouse(InputEvent::MouseUp,10));
    assert(tapped==3 && host.focused().empty());
    root.children.pop_back(); render();
    assert(removed==1);
    root.style.disabled=true; render();
    assert(!host.input(mouse(InputEvent::MouseDown,80)));
}
static void bindingAndMotion() {
    struct Model { float value=.25f; } model;
    auto binding=Binding<Model>(model).member(&Model::value);
    Slider slider;
    ElementContext ctx;
    DrawList out;
    ViewHost host;
    auto root=View::bound("level",slider,binding);
    root.style.animation=Playback{.duration=1};
    auto render=[&](float x){host.draw(root,{x,0,200,30},ctx,out);};
    render(0);
    assert(slider.value()==.25f);
    host.input(mouse(InputEvent::MouseDown,160));
    assert(model.value>.7f);
    host.input(InputEvent::signal(InputEvent::Cancel));
    assert(model.value==.25f);
    render(100); host.tick(.5f); render(100);
    assert(slider.frame.x==50);
    render(0); host.tick(.5f); render(0);
    assert(slider.frame.x==25);
    host.reduceMotion=true; render(100);
    assert(slider.frame.x==100);
    host.clear();
    KeyframeTimeline<float> keys(1);
    keys.hold(1).move(2).to(6,2).hold(1);
    assert(keys.duration()==4 && keys.valueAt(1)==2 && keys.valueAtProgress(.5f)==4 && keys.valueAt(7)==6);
}
static void nestedMotion() {
    View root("root");
    root.style.animation=Playback{.duration=1};
    root.style.padding=Insets::all(5);
    root.add(View("container")).add(View("label"));
    ViewHost host;
    DrawList out;
    auto draw=[&](float x){host.draw(root,{x,0,100+x,40},{},out);};
    draw(0);
    draw(100);
    for (int i=1; i<=4; ++i) {
        host.tick(.25f);
        draw(100);
        assert(host.frame("label")->x==5+25*i);
        assert(host.frame("label")->w==90+25*i);
    }
}
static void adapters() {
    ElementContext ctx;
    DrawList out;
    Renderer renderer;
    GlassButton button;
    Switch toggle;
    SegmentedControl segments;
    Tab tab;
    TextField field;
    SearchField search;
    ViewHost host;
    View root("root");
    root.style.axis=ViewStyle::Axis::Vertical;
    std::string text="old", query="example";
    root.add(View::bound("field",field,Binding<std::string>(text),&renderer));
    root.add(View::bound("search",search,Binding<std::string>(query),&renderer));
    root.add(View::control("button",button));
    root.add(View::control("toggle",toggle));
    root.add(View::control("segments",segments));
    root.add(View::control("tab",tab));
    host.draw(root,{0,0,300,240},ctx,out);
    assert(field.value()==text && search.value()==query);
    assert(host.focus("field"));
    assert(field.insertCompletion("new") && text=="new");
    host.draw(root,{0,0,300,240},ctx,out);
    assert(!field.editor.undoStack.empty());
    field.shouldEndEditing=[](auto&){return false;};
    assert(!host.focus("button") && field.state().focused);
    host.input(InputEvent::signal(InputEvent::FocusLost));
    assert(!field.state().focused && host.focused().empty());
    assert(host.focus("search") && search.state().focused);
    int deliveries=0;
    search.searchPolicy=SearchPolicy::Deferred;
    search.onSearch=[&](auto){++deliveries;};
    assert(search.insertCompletion("local") && query=="local");
    query="external";
    host.draw(root,{0,0,300,240},ctx,out);
    host.tick(1);
    assert(deliveries==0 && search.value()==query && search.editor.undoStack.empty());
    host.clear();
}

static void unions() {
    GlassGroup group;
    group.spacing=13;
    GlassGroup::Shape a{"one",{10,0,30,30},"union"}, b{"two",{80,0,30,30},"union"};
    assert(group.update({a,b}));
    DrawList out;
    group.draw({},out);
    assert(out.glassMain.size()==1 && out.glassMain[0].shapeCount==2);
    assert(out.glassMain[0].mergeSmoothness==13);
    assert(!group.update({a,a}));
    a.frame.x=50;
    group.update({b,a},{.duration=1});
    group.tick(.5f);
    assert(group.frame("one")->x==30 && group.frame("two")->x==80);
    a.frame.x=10;
    group.update({a},{.duration=1});
    group.tick(.5f);
    assert(group.frame("one")->x==20 && group.frame("two")->w==15);
    group.tick(.5f);
    assert(!group.frame("two"));
    b.transition=GlassGroup::Transition::Materialize;
    group.update({a,b},{.duration=1});
    group.tick(.5f);
    out.clear();
    group.draw({},out);
    assert(out.glassMain.size()==2 && out.glassMain[1].transparency==.5f);
    group.update({}, {.duration=1},true);
    assert(!group.frame("one") && !group.frame("two"));
}

static void geometry() {
    ViewHost host;
    DrawList out;
    View root;
    root.style.fill=Vec4::hex(0xffffff);
    root.style.border=Vec4::hex(0);
    root.style.borderWidth=2;
    root.style.shadow=Vec4::hex(0,.25f);
    root.style.shadowOffset={2,5};
    root.layout=[](const View&,Rect area,bool) {return std::vector<Rect>{area.inset(8)};};
    root.add(View("slot"));
    host.draw(root,{0,0,50,50},{},out);
    assert(host.frame("slot")->w==34);
    assert(out.uiOverlayRects.at(0).borderWidth==2 && out.backdropRects.at(0).x==2);
}
int main() { styles(); routing(); bindingAndMotion(); nestedMotion(); adapters(); unions(); geometry(); }
