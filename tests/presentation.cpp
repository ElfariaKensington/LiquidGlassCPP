#include "elements.hpp"
#include <cassert>
using namespace lg;
static void presentation() {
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

static void alerts() {
    AlertPresenter alert;
    AlertOptions options;
    options.headline="Remove item?"; options.informativeText="This action removes an item.";
    options.severity=AlertSeverity::Critical;
    options.actions={{7,"Remove",AlertActionRole::Destructive},{8,"Cancel",AlertActionRole::Cancel}};
    options.defaultActionID=8;
    int completions=0; AlertResult result;
    auto completed=[&](AlertResult response){++completions;result=std::move(response);assert(!alert.isOpen());};
    assert(alert.present(options,completed) && !alert.present(options,completed));
    auto enter=InputEvent::signal(InputEvent::KeyDown); enter.keyCode=KeyCode::Return;
    assert(alert.input(enter) && completions==1 && result.kind==AlertResultKind::Cancelled && result.actionID==8);
    assert(!alert.input(enter) && !alert.dismiss());
    options.defaultActionID=7;
    assert(alert.present(options,completed));
    assert(alert.input(enter) && completions==2 && result.kind==AlertResultKind::Action && result.actionID==7);
    options.prompt=AlertPrompt{"Name","Enter a name",true};
    options.suppression=AlertSuppression{"Remember this choice",false};
    assert(alert.present(options,completed));
    auto key=InputEvent::signal(InputEvent::KeyDown);key.keyCode=KeyCode::Tab;
    assert(alert.input(key)); key.keyCode=0;key.ch=' ';
    assert(alert.input(key) && alert.suppressionChecked());
    assert(alert.input(enter) && result.suppressionChecked && result.promptText=="Name" && result.actionID==7);
    assert(completions==3);
    assert(alert.present(options,completed) && alert.setActionEnabled(7,false));
    assert(alert.input(enter) && result.actionID==8 && result.kind==AlertResultKind::Cancelled);
    options.actions.push_back(options.actions[0]);
    assert(!alert.present(options,completed));
    AlertOptions normal; normal.headline="Information";
    assert(alert.present(normal,[&](AlertResult first){assert(first.actionID==1);assert(alert.present(normal,completed));}));
    assert(alert.input(enter) && alert.isOpen());
    auto escape=InputEvent::signal(InputEvent::KeyDown);escape.keyCode=KeyCode::Escape;
    assert(alert.input(escape) && !alert.isOpen() && result.kind==AlertResultKind::Cancelled && !result.actionID);

    // Right-click (ContextMenu) inside ModalSheet / AlertPresenter is consumed; outside dismisses when enabled.
    ModalSheet sheet;
    sheet.size = {240, 140};
    sheet.dismissOnOutsideClick = true;
    sheet.open();
    DrawList dl;
    ElementContext ctx{};
    ctx.vpW = 600; ctx.vpH = 400;
    sheet.draw(ctx, dl);
    InputEvent rc{};
    rc.type = InputEvent::ContextMenu;
    rc.x = sheet.frame().center().x; rc.y = sheet.frame().center().y;
    assert(sheet.input(rc) && sheet.isOpen());
    rc.x = 5; rc.y = 5;
    assert(sheet.input(rc) && !sheet.isOpen());

    AlertOptions dismissible;
    dismissible.headline = "Notice";
    dismissible.dismissOnOutsideClick = true;
    assert(alert.present(dismissible, completed));
    rc.x = 300; rc.y = 200;
    assert(alert.input(rc) && alert.isOpen());
    alert.dismiss();
}
int main() { presentation(); alerts(); }
