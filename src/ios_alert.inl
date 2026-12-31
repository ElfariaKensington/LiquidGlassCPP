// Included by elements.hpp. The desktop presenter owns action dispatch,
// key equivalents, secure prompts, cancellation and reentrant completion.
#pragma once
namespace lg::ios {

class Alert : public lg::AlertPresenter {
    using Base=lg::AlertPresenter;
protected:
    template<bool sheet>
    static void action(const ElementContext& c, DrawList& out, Rect r, ControlState s,
                       const AlertAction& item, bool primary) {
        auto theme=themeFor(c);
        bool destructive=item.role==AlertActionRole::Destructive;
        // A filled destructive action must still require explicit activation.
        const bool prominent=!sheet && (destructive || (primary && item.role!=AlertActionRole::Cancel));
        const auto red=sheet ? Vec4::hex(c.darkMode?0xff453a:0xff3b30)
                             : Vec4::hex(s.pressed?0xb21c22:0xcc242a);
        auto tint=destructive?red:theme.accentBlue;
        auto fill=prominent?internal::opacity(tint,s.pressed?.99f:.97f):
                            internal::opacity(theme.textPrimary,s.pressed?.18f:.08f);
        auto ink=prominent?Vec4::hex(0xffffff):destructive?red:mobileLabelColor(c);
        GlassStyleOverride style;
        style.fillColor=fill;
        // A short blur keeps the action inside the panel's material.
        style.blurMix=clampf(.42f*c.optBlur,0,1);
        style.saturation=c.optSaturation;
        style.rimHighlightAmount=.05f*c.optRim;
        style.shadowAlpha=0;
        style.bleedAmount=0;
        detail::PaintRange mark(out);
        s.focused &= c.showButtonFocusRings;
        glassEffect(c,out,r,Glass::regular().interactive(),GlassShape::capsule(),{},s,true,style);
        const bool neutral=sheet || item.role==AlertActionRole::Cancel;
        const auto weight=neutral ? FontWeight::Medium : prominent ? FontWeight::Semibold : FontWeight::Regular;
        putTextCmd(c,out,item.title,r.center().x,r.center().y,17,weight,ink,1,2,internal::clip(r.inset(6,0)));
        out.texts.back().mobileLabel=true;
        mark.apply(out,s.enabled?1.f:.42f,std::nullopt);
    }

public:
    // The trigger for an anchored confirmation dialog. Centered alerts use
    // the whole viewport and respect appearance.safeArea.
    Rect frame{};
    Alert() {
        appearance.width=300;
        appearance.padding=14;
        appearance.gap=16;
        appearance.headlineSize=17;
        appearance.messageSize=15;
        appearance.iconSize=0;
        appearance.buttonHeight=48;
        appearance.touchLayout=true;
        appearance.surface.cornerRadius=40;
        appearance.surface.saturation=.65f;
        appearance.surface.rimHighlightAmount=.13f;
        appearance.surface.shadowAlpha=.17f;
        appearance.surface.shadowBlur=32;
        appearance.surface.shadowOffsetY=10;
        appearance.drawAction=action<false>;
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
        appearance.messageSize=17;
        appearance.dimOpacity=.12f;
        appearance.drawAction=action<true>;
        appearance.placement=AlertAppearance::Placement::Bottom;
    }
    bool present(AlertOptions options,AlertCompletion completion) {
        appearance.placement=anchored ? AlertAppearance::Placement::Anchored : AlertAppearance::Placement::Bottom;
        options.dismissOnOutsideClick=true;
        return Alert::present(std::move(options),std::move(completion));
    }
};

} // namespace lg::ios
