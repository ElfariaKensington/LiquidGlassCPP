#include "elements.hpp"
#include <cassert>
using namespace lg;
int main() {
    ElementContext ctx;
    DrawList out;
    ModalSheet sheet;
    sheet.content=[](const ElementContext& c, DrawList& list, Rect r, ControlState) {
        auto colors=themeFor(c);
        drawCheckbox(c,list,colors,r.x,r.y,true,"Check",{},nullptr,{},false,true);
        drawRadioButton(c,list,colors,r.x,r.y+28,true,"Choice",{},nullptr,{},true);
        PopUpButton picker;
        picker.overlay=true;
        picker.frame={r.x,r.y+56,120,25};
        picker.addItem("Default",1);
        picker.setValue(1);
        picker.draw(c,list);
    };
    int closes=0;
    sheet.onDismiss=[&]{++closes;};
    sheet.open();
    sheet.draw(ctx,out);
    assert(out.glassOverlay.size()==1 && out.uiMainRects.empty() && !out.uiOverlayRects.empty());
    assert(out.texts.size()>=5);
    for (auto& text : out.texts) assert(text.tier==2);
    assert(sheet.input(InputEvent::signal(InputEvent::MouseDown)));
    assert(!sheet.input(InputEvent::signal(InputEvent::FocusLost)));
    auto escape=InputEvent::signal(InputEvent::KeyDown);
    escape.keyCode=KeyCode::Escape;
    sheet.shouldDismiss=[] { return false; };
    assert(sheet.input(escape) && sheet.isOpen());
    sheet.shouldDismiss={};
    assert(sheet.input(escape) && !sheet.isOpen() && closes==1);
    assert(!sheet.input(escape));
    View root;
    for (int i=0;i<3;++i) root.add(View{});
    GridLayout grid{.columns=2,.rowHeight=36,.columnGap=10,.rowGap=4};
    root.layout=grid;
    auto slots=layoutViews(root,{0,0,210,90},true);
    assert(slots[0].x==110 && slots[1].x==0 && slots[2].y==40);
    assert(grid.contentHeight(210,3)==76);
}
