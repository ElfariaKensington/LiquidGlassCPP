// Included by elements.hpp. The desktop presenter owns action dispatch,
// key equivalents, secure prompts, cancellation and reentrant completion.
#pragma once
namespace lg::ios {

class Alert : public lg::AlertPresenter {
    using Base=lg::AlertPresenter;
    static void action(const ElementContext& c, DrawList& out, Rect r, ControlState s,
                       const AlertAction& item, bool primary) {
        auto theme=themeFor(c);
        bool destructive=item.role==AlertActionRole::Destructive;
        bool prominent=primary && item.role!=AlertActionRole::Cancel;
        Vec4 red=Vec4::hex(c.darkMode?0xff6961:0xc41c19);
        auto tint=destructive?red:theme.accentBlue;
        auto fill=prominent?internal::opacity(tint,s.pressed?.97f:.86f):
                            internal::opacity(theme.textPrimary,s.pressed?.18f:.08f);
        auto ink=prominent?Vec4::hex(0xffffff):destructive?red:theme.textPrimary;
        GlassStyleOverride style;
        style.fillColor=fill;
        detail::PaintRange mark(out);
        s.focused &= c.showButtonFocusRings;
        glassEffect(c,out,r,Glass::regular().interactive(),GlassShape::capsule(),{},s,true,style);
        putTextCmd(c,out,item.title,r.center().x,r.center().y,17,
                   prominent?FontWeight::Semibold:FontWeight::Medium,ink,1,2,internal::clip(r.inset(6,0)));
        mark.apply(out,s.enabled?1.f:.42f,std::nullopt);
    }

public:
    // The trigger for an anchored confirmation dialog. Centered alerts use
    // the whole viewport and respect appearance.safeArea.
    Rect frame{};
    Alert() {
        appearance.width=316;
        appearance.padding=20;
        appearance.headlineSize=18;
        appearance.messageSize=15;
        appearance.iconSize=0;
        appearance.buttonHeight=48;
        appearance.touchLayout=true;
        appearance.surface.cornerRadius=32;
        appearance.drawAction=action;
    }
    bool isModal() const { return isOpen(); }
    ControlState state() const { return {.enabled=isOpen()}; }
    Rect bounds() const { return Base::frame(); }
    bool needsAnimation() const { return isAnimating(); }
    void draw(const ElementContext& c,DrawList& out,Renderer& renderer,float editorTime) {
        appearance.anchor=frame;
        Base::draw(c,out,renderer,editorTime);
    }
    void draw(const ElementContext& c,DrawList& out,Renderer& renderer) { draw(c,out,renderer,c.time); }
};

class ConfirmationDialog : public Alert {
public:
    bool anchored=false;
    ConfirmationDialog() {
        appearance.width=414;
        appearance.margin=10;
        appearance.padding=14;
        appearance.buttonHeight=52;
        appearance.placement=AlertAppearance::Placement::Bottom;
    }
    bool present(AlertOptions options,AlertCompletion completion) {
        appearance.placement=anchored ? AlertAppearance::Placement::Anchored : AlertAppearance::Placement::Bottom;
        options.dismissOnOutsideClick=true;
        return Alert::present(std::move(options),std::move(completion));
    }
};

} // namespace lg::ios
