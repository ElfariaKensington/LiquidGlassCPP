// Included by elements.hpp. A sheet's frame is its presentation area. The
// visible surface and grabber move inside it. All input is in window points.
#pragma once
#include <limits>
namespace lg::ios {

enum class PresentationStyle { Sheet, Popover, FullScreenCover };
enum class PresentationSizing { Automatic, Fitted, Form, Page };
enum class PresentationPlacement { Automatic, Leading, Center, Trailing };
enum class PresentationContentInteraction { Automatic, Resizes, Scrolls };
enum class PresentationBackgroundInteraction { Automatic, Enabled, Disabled };
enum class PresentationAdaptation { Automatic, None, Sheet, Popover, FullScreenCover };

struct PresentationDetent {
    struct Context {
        float maxDetentValue;
        bool compactHeight;
        Insets safeArea;
    };
    using Resolver = std::function<std::optional<float>(const Context&)>;
    std::string identifier;
    Resolver resolver;
    std::optional<Glass> backgroundEffect;
    static PresentationDetent medium() {
        return {"medium",[](const Context& c) -> std::optional<float> {
            if (c.compactHeight) return {};
            return c.maxDetentValue * .5f;
        },{}};
    }
    static PresentationDetent large() {
        return {"large",[](const Context& c) { return c.maxDetentValue; },{}};
    }
    static PresentationDetent height(float points, std::string id = {}) {
        if (id.empty()) id="height:"+std::to_string(points);
        return {std::move(id),[points](const Context&) { return points; },{}};
    }
    static PresentationDetent fraction(float fraction, std::string id = {}) {
        if (id.empty()) id="fraction:"+std::to_string(fraction);
        return {std::move(id),[fraction](const Context& c) { return fraction*c.maxDetentValue; },{}};
    }
    static PresentationDetent custom(std::string id, Resolver resolver) {
        return {std::move(id),std::move(resolver),{}};
    }
    std::optional<float> resolvedValue(const Context& c) const {
        auto result = resolver ? resolver(c) : std::nullopt;
        if (!result || !std::isfinite(*result) || *result <= 0 || c.maxDetentValue <= 0) return {};
        return std::min(*result,c.maxDetentValue);
    }
};

class Sheet {
public:
    using Detent = PresentationDetent;
    struct ResolvedDetent {
        std::string identifier;
        float height;
        Glass material;
    };
    Rect frame{};
    Insets safeArea{};
    std::optional<Rect> sourceView;
    Vec2 preferredContentSize{};
    PresentationStyle presentationStyle = PresentationStyle::Sheet;
    PresentationSizing sizing = PresentationSizing::Automatic;
    // The requested arrow edge belongs to the popover. It flips when the
    // requested side runs out of room. Leading and trailing follow direction.
    std::optional<Edge> arrowEdge;
    std::optional<PresentationAdaptation> horizontalAdaptation, verticalAdaptation;
    PresentationPlacement preferredPlacement = PresentationPlacement::Automatic;
    PresentationContentInteraction contentInteraction = PresentationContentInteraction::Automatic;
    PresentationBackgroundInteraction backgroundInteraction = PresentationBackgroundInteraction::Automatic;
    PresentationAdaptation compactAdaptation = PresentationAdaptation::Automatic;
    LayoutDirection direction = LayoutDirection::LeftToRight;
    bool prefersPageSizing = false, prefersEdgeAttachedInCompactHeight = false;
    bool widthFollowsPreferredContentSizeWhenEdgeAttached = false;
    bool prefersScrollingExpandsWhenScrolledToEdge = true;
    bool interactiveDismissDisabled = false, dismissOnOutsideClick = true, dismissOnEscape = true;
    bool interactiveMotion = true;
    ElasticPanelMotion elasticMotion{};
    Visibility dragIndicator = Visibility::Automatic;
    float preferredCornerRadius = 32, margin = 10, grabberHeight = 32;
    std::optional<std::string> largestUndimmedDetentIdentifier;
    Glass material;
    GlassStyleOverride glassStyle;
    std::optional<Vec4> dimColor, grabberColor;
    ControlPainter content, background;
    std::function<bool(const InputEvent&,Rect)> onContentInput;
    std::function<void(std::string)> onDetentChange;
    std::function<bool()> shouldDismiss;
    std::function<void()> onDismiss, onAttemptToDismiss, onPresent;
    Playback transition{.duration=.34f,.curve=Animation::spring(1.05f,.85f)};
    std::function<bool(Rect,Vec2)> hitTest;

private:
    enum class Capture { None, Grabber, Outside, Content };
    Capture capture_ = Capture::None;
    ElasticPanelDrag drag_;
    ControlState state_;
    std::vector<Detent> detents_{Detent::large()};
    std::optional<std::string> selected_;
    Rect viewport_{};
    Animated<float> reveal_{0}, height_{0};
    float originY_ = 0, originHeight_ = 0, dragHeight_ = 0;
    bool presented_ = false, reduced_ = false;
    Rect area() const { return internal::visible(frame) ? frame : viewport_; }
    Rect safe() const { return internal::inset(area(),safeArea,direction==LayoutDirection::RightToLeft); }
    bool compact() const { return safe().h < 480; }
    PresentationStyle effectiveStyle() const {
        if (presentationStyle==PresentationStyle::FullScreenCover) return presentationStyle;
        bool shortHeight=compact(), narrow=safe().w<600;
        if (!shortHeight && !narrow) return presentationStyle;
        auto policy=(shortHeight ? verticalAdaptation : horizontalAdaptation).value_or(compactAdaptation);
        switch (policy) {
            case PresentationAdaptation::None: return presentationStyle;
            case PresentationAdaptation::Sheet: return PresentationStyle::Sheet;
            case PresentationAdaptation::Popover: return PresentationStyle::Popover;
            case PresentationAdaptation::FullScreenCover: return PresentationStyle::FullScreenCover;
            case PresentationAdaptation::Automatic: break;
        }
        if (shortHeight && !prefersEdgeAttachedInCompactHeight) return PresentationStyle::FullScreenCover;
        return PresentationStyle::Sheet;
    }
    bool fullCover() const { return effectiveStyle()==PresentationStyle::FullScreenCover; }
    bool floating() const {
        return effectiveStyle()==PresentationStyle::Popover ||
               (!fullCover() && safe().w>=600 && (!compact() || !prefersEdgeAttachedInCompactHeight));
    }
    struct AnchorLayout { Rect box; int tip=0; };
    AnchorLayout anchored(Rect box, Rect space) const {
        if (!sourceView || effectiveStyle()!=PresentationStyle::Popover) return {box};
        auto source=*sourceView;
        bool rtl=direction==LayoutDirection::RightToLeft;
        float room[]={space.bottom()-source.bottom(),source.y-space.y,space.right()-source.right(),source.x-space.x};
        int preferred=!arrowEdge ? 0 : *arrowEdge==Edge::Top ? 0 : *arrowEdge==Edge::Bottom ? 1 :
                      ((*arrowEdge==Edge::Leading)!=rtl ? 2 : 3);
        float gap=13;
        int choice=preferred;
        auto remaining=[&](int side){ return room[side]-gap-(side<2?box.h:box.w); };
        if (remaining(preferred)<0) {
            choice=preferred^1;
            if (remaining(choice)<0) {
                for (int i=0;i<4;++i) if (remaining(i)>remaining(choice)) choice=i;
            }
        }
        if (remaining(choice)<0) return {box};
        box.x=clampf(source.center().x-box.w/2,space.x,space.right()-box.w);
        box.y=clampf(source.center().y-box.h/2,space.y,space.bottom()-box.h);
        if (choice==0) box.y=source.bottom()+gap;
        if (choice==1) box.y=source.y-box.h-gap;
        if (choice==2) box.x=source.right()+gap;
        if (choice==3) box.x=source.x-box.w-gap;
        return {box,choice+1};
    }
    void addArrow(GlassCmdGPU& cmd,Rect r,int tip) const {
        auto p=sourceView->center();
        float px=std::min(28.f,r.w/2), py=std::min(28.f,r.h/2);
        float x=clampf(p.x,r.x+px,r.right()-px), y=clampf(p.y,r.y+py,r.bottom()-py);
        cmd.shapeCount=2;
        cmd.mergeSmoothness=9;
        if (tip<=2) cmd.shapes[1]={x,tip==1?r.y-2:r.bottom()+2,12.5f,10,-float(tip),1,1,1};
        else cmd.shapes[1]={tip==3?r.x-2:r.right()+2,y,10,12.5f,-float(tip),1,1,1};
    }
    float maximum() const {
        if (fullCover()) return std::max(0.f,safe().h);
        return std::max(0.f,safe().h - 2*std::max(0.f,margin));
    }
    size_t index(const std::vector<ResolvedDetent>& list, const std::optional<std::string>& id) const {
        if (id) for (size_t i=0;i<list.size();++i) if (list[i].identifier==*id) return i;
        return list.size();
    }
    ResolvedDetent active() const {
        auto list=resolvedDetents();
        auto i=index(list,selected_);
        return list[i<list.size()?i:0];
    }
    float displayedHeight() const {
        if (capture_==Capture::Grabber) return dragHeight_;
        return height_.running() ? height_.value() : active().height;
    }
    void animateHeight(float from, bool animated) {
        float to=active().height;
        height_.snap(from);
        height_.animateTo(to,transition,reduced_ || !animated || from==to);
    }
    void endTracking(bool animated) {
        drag_.cancel();
        if (capture_==Capture::Grabber) animateHeight(dragHeight_,animated);
        if (capture_==Capture::Content && onContentInput) onContentInput(InputEvent::signal(InputEvent::Cancel),contentRect());
        capture_=Capture::None;
        state_.pressed=state_.hovered=false;
    }
    bool select(const std::string& id, bool animated, bool notify) {
        auto list=resolvedDetents();
        if (index(list,id)==list.size()) return false;
        float from=displayedHeight();
        bool changed=active().identifier!=id;
        selected_=id;
        if (capture_==Capture::Grabber) { capture_=Capture::None; state_.pressed=false; }
        animateHeight(from,animated && presented_);
        if (notify && changed && onDetentChange) onDetentChange(id);
        return true;
    }
    bool step(int dir) {
        auto list=resolvedDetents();
        auto i=index(list,selected_);
        int next=(i<list.size() ? int(i) : 0)+dir;
        if (next<0 || next>=int(list.size())) return false;
        return select(list[next].identifier,true,true);
    }
    bool requestDismiss() {
        if (interactiveDismissDisabled || (shouldDismiss && !shouldDismiss())) {
            endTracking(true);
            if (auto action = onAttemptToDismiss) action();
            return false;
        }
        return dismiss();
    }
public:
    PresentationStyle resolvedStyle() const { return effectiveStyle(); }
    void setViewport(float width, float height) { viewport_={0,0,width,height}; }
    const std::vector<Detent>& detents() const { return detents_; }
    bool setDetents(std::vector<Detent> values, bool animated = false) {
        if (values.empty()) return false;
        std::map<std::string,bool> ids;
        for (auto& d : values)
            if (d.identifier.empty() || !d.resolver || !ids.emplace(d.identifier,true).second) return false;
        float from=displayedHeight();
        detents_=std::move(values);
        if (selected_ && !ids.contains(*selected_)) selected_.reset();
        endTracking(false);
        animateHeight(from,animated && presented_);
        return true;
    }
    std::vector<ResolvedDetent> resolvedDetents() const {
        std::vector<ResolvedDetent> result;
        Detent::Context context{maximum(),compact(),safeArea};
        if (!fullCover()) for (auto& d : detents_) if (auto h=d.resolvedValue(context))
            result.push_back({d.identifier,*h,d.backgroundEffect.value_or(material)});
        if (result.empty()) result.push_back({"large",context.maxDetentValue,material});
        std::stable_sort(result.begin(),result.end(),[](auto& a,auto& b){ return a.height<b.height; });
        return result;
    }
    // UIKit needs all detents, including the ones inactive in compact height.
    // Order against the regular height so that switching traits can re-enable
    // medium without replacing the controller's detents. Resolve each only once.
    std::vector<Detent> orderedDetents(float maxDetentValue=0) const {
        float limit=maxDetentValue>0 ? maxDetentValue : maximum();
        Detent::Context context{limit,false,safeArea};
        std::vector<std::pair<float,size_t>> order;
        for (size_t i=0;i<detents_.size();++i) {
            const auto& d=detents_[i];
            float height=limit>0 ? d.resolvedValue(context).value_or(limit) : 0;
            // Without a viewport preserve the caller's custom order. A large
            // system detent always goes last, including ties at the maximum.
            if (d.identifier=="large") height=std::numeric_limits<float>::max();
            order.emplace_back(height,i);
        }
        std::sort(order.begin(),order.end());
        std::vector<Detent> result;
        result.reserve(order.size());
        for (auto entry : order) result.push_back(detents_[entry.second]);
        return result;
    }
    std::string selectedDetentIdentifier() const {
        if (!internal::visible(area())) return selected_.value_or("");
        return active().identifier;
    }
    bool setSelectedDetentIdentifier(const std::string& id, bool animated = false) {
        if (!internal::visible(area())) {
            for (auto& d : detents_) if (d.identifier==id) { selected_=id; return true; }
            return false;
        }
        return select(id,animated,false);
    }
    void invalidateDetents() { height_.stop(); }
    template<class Change> void animateChanges(Change&& changes) {
        float from=displayedHeight();
        changes();
        animateHeight(from,presented_);
    }
    bool allowsBackgroundInteraction() const {
        if (backgroundInteraction==PresentationBackgroundInteraction::Disabled) return false;
        if (!largestUndimmedDetentIdentifier) return backgroundInteraction==PresentationBackgroundInteraction::Enabled;
        auto list=resolvedDetents();
        auto i=index(list,largestUndimmedDetentIdentifier);
        return i<list.size() && active().height<=list[i].height;
    }
    bool isOpen() const { return presented_; }
    bool isRendered() const { return presented_ || reveal_.running(); }
    bool isModal() const { return presented_ && state_.enabled && !allowsBackgroundInteraction(); }
    ControlState state() const { return state_; }
    bool canBecomeFocused() const { return presented_ && state_.enabled; }
    void focus() { state_.focused=canBecomeFocused(); }
    void blur() { state_.focused=false; endTracking(true); }
    void setEnabled(bool enabled) { state_.enabled=enabled; if (!enabled) blur(); }
    bool present(bool animated = true) {
        if (presented_) return false;
        drag_.reset();
        presented_=true;
        reveal_.animateTo(1,transition,!animated || reduced_);
        if (auto action=onPresent) action();
        return true;
    }
    bool dismiss(bool animated = true) {
        if (!presented_) return false;
        presented_=false;
        blur();
        reveal_.animateTo(0,{.duration=.23f,.curve=Animation::easeInOut()},!animated || reduced_);
        if (auto action=onDismiss) action();
        return true;
    }
    bool needsAnimation() const {
        return height_.running() || reveal_.running() || (isRendered() && interactiveMotion && drag_.animating());
    }
    void tick(float seconds,bool reducedMotion = false) {
        reduced_=reducedMotion;
        drag_.step(seconds,interactiveMotion && !fullCover(),reducedMotion,elasticMotion);
        if (reducedMotion) { height_.stop(); reveal_.snap(presented_ ? 1.f : 0.f); }
        else { reveal_.tick(seconds); height_.tick(seconds); }
    }
    Rect bounds() const {
        if (!isRendered() || !internal::visible(area())) return {};
        auto space=safe();
        float inset=std::max(0.f,margin);
        bool floatSheet=floating();
        float width=std::max(0.f,space.w-2*inset);
        bool page=sizing==PresentationSizing::Page || (sizing==PresentationSizing::Automatic && prefersPageSizing);
        bool fitted=sizing==PresentationSizing::Fitted;
        if (floatSheet || fitted || (compact() && widthFollowsPreferredContentSizeWhenEdgeAttached)) {
            float preferred = page ? 680.f : sizing==PresentationSizing::Form ? 540.f :
                              preferredContentSize.x > 0 ? preferredContentSize.x : 540.f;
            width=std::min(width,preferred);
        }
        float h=std::max(0.f,displayedHeight());
        if ((floatSheet || fitted) && !page && preferredContentSize.y>0 &&
            detents_.size()==1 && detents_.front().identifier=="large") h=std::min(h,preferredContentSize.y);
        float x=space.center().x-width/2;
        if (sourceView && floatSheet)
            x=clampf(sourceView->center().x-width/2,space.x+inset,space.right()-inset-width);
        else if (preferredPlacement==PresentationPlacement::Leading || preferredPlacement==PresentationPlacement::Trailing) {
            bool left=(preferredPlacement==PresentationPlacement::Leading)!=(direction==LayoutDirection::RightToLeft);
            x=left ? space.x+inset : space.right()-inset-width;
        }
        float y=floatSheet ? space.center().y-h/2 : space.bottom()-inset-h;
        Rect result=fullCover() ? area() : Rect{x,y,width,h};
        auto placement=anchored(result,space.inset(inset));
        result=placement.box;
        if (!placement.tip) result.y += (area().bottom()-result.y)*(1-clampf(reveal_.value(),0,1));
        return result;
    }
    bool showsGrabber() const {
        return !fullCover() && (dragIndicator == Visibility::Visible ||
              (dragIndicator == Visibility::Automatic && resolvedDetents().size()>1));
    }
    Rect grabberRect() const {
        auto r=bounds();
        if (!showsGrabber() || !internal::visible(r)) return {};
        r.h=clampf(grabberHeight,0,r.h);
        return r;
    }
    Rect contentRect() const {
        auto r=bounds();
        if (fullCover()) return internal::inset(r,safeArea,direction==LayoutDirection::RightToLeft);
        float pad=grabberRect().h;
        return {r.x,r.y+pad,r.w,std::max(0.f,r.h-pad)};
    }
    bool contains(Vec2 p) const {
        if (!presented_ || !state_.enabled) return false;
        return isModal() || (hitTest ? hitTest(bounds(),p) : internal::contains(bounds(),p));
    }
    bool scrollAtEdge(float delta, bool atTop) {
        if (!presented_ || !state_.enabled || !atTop || !prefersScrollingExpandsWhenScrolledToEdge ||
            contentInteraction==PresentationContentInteraction::Scrolls || std::abs(delta)<1) return false;
        return step(delta>0 ? 1 : -1);
    }
    bool input(const InputEvent& e) {
        using E=InputEvent;
        if (!presented_ || !state_.enabled) return false;
        if (e.type==E::FocusLost || e.type==E::Cancel) {
            endTracking(true);
            if (e.type==E::FocusLost) state_.focused=false;
            return false;
        }
        if (e.type==E::KeyDown && e.keyCode==KeyCode::Escape) {
            if (capture_!=Capture::None) endTracking(true);
            else if (dismissOnEscape) requestDismiss();
            return true;
        }
        Vec2 p{e.x,e.y};
        bool inside=hitTest ? hitTest(bounds(),p) : internal::contains(bounds(),p);
        if (e.type==E::MouseDown) {
            if (!inside && !isModal()) return false;
            focus();
            state_.pressed=true;
            if (!inside) capture_=Capture::Outside;
            else if (internal::contains(grabberRect(),p)) {
                originY_=p.y;
                originHeight_=dragHeight_=displayedHeight();
                height_.stop();
                capture_=Capture::Grabber;
            } else {
                capture_=Capture::Content;
                if (interactiveMotion && !fullCover()) drag_.followContent(p);
                if (onContentInput) onContentInput(e,contentRect());
            }
            return true;
        }
        if (e.type==E::MouseMove || e.type==E::MouseUp || e.type==E::PointerLeave) {
            state_.hovered=inside && e.type!=E::PointerLeave;
            auto held=capture_;
            if (held==Capture::Grabber && e.type!=E::PointerLeave) {
                auto list=resolvedDetents();
                float requested=originHeight_ + (originY_-e.y)*(floating() ? 2 : 1);
                float low=list.front().height, high=list.back().height;
                float constrained=clampf(requested,low,high);
                dragHeight_=std::max(1.f,constrained+ElasticPanelDrag::resisted(requested-constrained,72));
                if (e.type==E::MouseUp) {
                    if (requested < low-std::min(90.f,low*.36f)) requestDismiss();
                    else {
                        auto nearest=std::min_element(list.begin(),list.end(),[&](auto& a,auto& b) {
                            return std::abs(a.height-requested)<std::abs(b.height-requested);
                        });
                        select(nearest->identifier,true,true);
                    }
                }
                return true;
            }
            if (e.type==E::MouseUp) {
                capture_=Capture::None;
                state_.pressed=false;
                if (held==Capture::Outside && !inside && dismissOnOutsideClick) requestDismiss();
            }
            if (held==Capture::Content) {
                if (e.type==E::MouseMove) drag_.onPointerMove(p,elasticMotion);
                if (e.type==E::MouseUp) drag_.onPointerUp();
                if (onContentInput) onContentInput(e,contentRect());
            }
            return held!=Capture::None || isModal();
        }
        if (onContentInput && onContentInput(e,contentRect())) return true;
        if (e.type==E::KeyDown && (e.keyCode==KeyCode::UpArrow || e.keyCode==KeyCode::DownArrow))
            return step(e.keyCode==KeyCode::UpArrow ? 1 : -1);
        if (e.type==E::Scroll && inside) return scrollAtEdge(-e.dy,true);
        return isModal();
    }
    void draw(const ElementContext& c, DrawList& out) {
        setViewport(c.vpW,c.vpH);
        auto r=bounds();
        float t=clampf(reveal_.value(),0,1);
        if (!isRendered() || !internal::visible(r) || t<=0) return;
        DrawList::ScopedOverlayGroup panel(out,DrawList::OverlayLayer::Panel);
        if (!allowsBackgroundInteraction()) {
            auto tint=dimColor.value_or(Vec4::hex(0,effectiveStyle()==PresentationStyle::Popover ? .06f : c.darkMode ? .42f : .25f));
            out.uiOverlayRects.push_back(makeRectCmd(c,area(),0,internal::opacity(tint,t)));
            out.beginOverlayGroup(DrawList::OverlayLayer::Panel);
        }
        const auto start=detail::beginOverlaySurface(out);
        detail::PaintRange mark(out);
        const auto surfaces=out.glassOverlay.size();
        if (background) background(c,out,r,state_);
        else {
            auto surface=active().material;
            auto style=glassStyle;
            // Keep text readable when an anchored popover crosses a bright backdrop.
            if (effectiveStyle()==PresentationStyle::Popover && surface.style==Glass::Style::Regular &&
                !surface.tintColor && !style.fillColor)
                style.fillColor=c.darkMode ? Vec4::hex(0x1d1d23,.64f) : Vec4::hex(0xf9f9ff,.55f);
            auto backdrop = state_;
            backdrop.focused = false; // Keyboard focus belongs to the content.
            glassEffect(c,out,r,surface,GlassShape::rect(fullCover() ? 0 : preferredCornerRadius),
                        {},backdrop,true,style);
        }
        auto grab=grabberRect();
        if (internal::visible(grab)) {
            float w=std::min(36.f,grab.w*.35f);
            auto ink=grabberColor.value_or(toolbarInk(c,capture_==Capture::Grabber ? .52f : .26f));
            out.uiOverlayRects.push_back(makeRectCmd(c,{grab.center().x-w/2,grab.center().y-2.5f,w,5},2.5f,ink));
        }
        if (!background && sourceView && effectiveStyle()==PresentationStyle::Popover &&
            out.glassOverlay.size()>surfaces) {
            int tip=anchored(r,safe().inset(std::max(0.f,margin))).tip;
            if (tip) addArrow(out.glassOverlay.back(),r,tip);
        }
        if (content) {
            detail::PaintRange body(out);
            auto region=contentRect();
            content(c,out,region,state_);
            body.apply(out,1,region);
        }
        if (interactiveMotion && !c.reducedMotion && !fullCover())
            detail::finishOverlaySurface(out,start,r.center(),drag_.offset(),drag_.stretch(),1.f);
        mark.apply(out,t,area());
    }
};

class Popover : public Sheet {
public:
    Popover() {
        presentationStyle=PresentationStyle::Popover;
        preferredContentSize={320,240};
        preferredCornerRadius=24;
        dragIndicator=Visibility::Hidden;
    }
};

class FullScreenCover : public Sheet {
public:
    FullScreenCover() {
        presentationStyle=PresentationStyle::FullScreenCover;
        dismissOnOutsideClick=false;
    }
};
} // namespace lg::ios
