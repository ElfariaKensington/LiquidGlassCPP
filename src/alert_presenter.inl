// Included by elements.hpp after TextField and ModalSheet.
#pragma once
namespace lg {

enum class AlertSeverity { Informational, Warning, Critical };
enum class AlertActionRole { Normal, Default, Cancel, Destructive };
enum class AlertResultKind { Action, Cancelled };

struct AlertAction {
    int id = 0;
    std::string title;
    AlertActionRole role = AlertActionRole::Normal;
    bool enabled = true;
    GlassButton::KeyEquivalent keyEquivalent;
};
struct AlertPrompt {
    std::string initialText, placeholder;
    bool selectOnOpen = true;
    bool secure = false;
};
struct AlertSuppression {
    std::string title;
    bool checked = false;
};
struct AlertAccessory {
    float height = 0;
    ControlPainter draw;
    std::function<bool(const InputEvent&, Rect)> input;
};
struct AlertOptions {
    std::string headline, informativeText, icon;
    Image iconImage; // Optional supplied artwork; symbol/severity icon is the fallback.
    AlertSeverity severity = AlertSeverity::Informational;
    std::vector<AlertAction> actions;
    std::optional<int> defaultActionID;
    std::optional<int> cancelActionID;
    std::optional<AlertPrompt> prompt;
    std::optional<AlertSuppression> suppression;
    AlertAccessory accessory;
    bool dismissOnEscape = true;
    bool dismissOnOutsideClick = false;
};
struct AlertResult {
    AlertResultKind kind = AlertResultKind::Cancelled;
    std::optional<int> actionID;
    bool suppressionChecked = false;
    std::optional<std::string> promptText;
};
using AlertCompletion = std::function<void(AlertResult)>;
struct AlertAppearance {
    float width = 420, margin = 16, padding = 24, gap = 14;
    float headlineSize = 16, messageSize = 13, iconSize = 27, buttonHeight = 30;
    float dimOpacity = .28f;
    GlassStyleOverride surface;
    std::optional<Vec4> headlineColor, messageColor, iconColor, destructiveColor;
    enum class Placement { Center, Bottom, Anchored };
    Placement placement = Placement::Center;
    Rect anchor{};
    Insets safeArea{};
    bool touchLayout = false, rightToLeft = false;
    std::function<void(const ElementContext&,DrawList&,Rect,ControlState,const AlertAction&,bool)> drawAction;
};

// A retained, in-window alert. Route its input before the host content, and
// draw it after the host content. It owns the transient input and result only;
// the recipient decides whether/how to remember suppression or perform actions.
class AlertPresenter {
protected:
    static Vec4 mobileLabelColor(const ElementContext& ctx) {
        if (ctx.custom && ctx.custom->theme.textPrimary) return *ctx.custom->theme.textPrimary;
        return Vec4::hex(ctx.darkMode ? 0xffffff : 0x000000);
    }
private:
    static constexpr int none = -1, promptTarget = -2, suppressionTarget = -3;
    AlertOptions options_;
    AlertCompletion completion_;
    std::shared_ptr<char> session_;
    TextField field_;
    bool suppressionChecked_ = false, promptCaptured_ = false, pendingFocus_ = false;
    int focused_ = none, pressed_ = none;
    bool touchScrolling_ = false, canScroll_ = false;
    Vec2 touchStart_{};
    float scrollAtPress_ = 0;
    Rect frame_{}, viewport_{}, promptRect_{}, suppressionRect_{}, accessoryRect_{};
    std::vector<Rect> buttons_;
    // Touch actions keep their resting hit regions while the glass moves.
    std::vector<GlassInteractionState> actionMotion_;
    void stepMotion(float seconds, bool reducedMotion) {
        drag_.step(seconds, interactiveMotion, reducedMotion, elasticMotion);
        for (auto& motion : actionMotion_)
            motion.stepControl(seconds, interactiveMotion, reducedMotion, DragStretchStyle::Liquid);
    }
    float scroll_ = 0, maxScroll_ = 0;
    bool closing_ = false, stepped_ = false;
    float openedAt_ = -1.f, closedAt_ = -1.f, closeStartP_ = 1.f, lastP_ = 0.f, lastTime_ = 0.f;
    float suppressionAnim_ = 0.f, closingSuppressionAnim_ = 0.f, prevDrawTime_ = -1.f;
    AlertOptions closingOptions_;
    bool closingSuppression_ = false;
    ElasticPanelDrag drag_{};
    int movingAction_ = none;

    static std::vector<std::string> wrap(Renderer& renderer, const std::string& value, float size, FontWeight weight, float width) {
        std::vector<std::string> lines;
        if (value.empty()) return lines;
        TextEditState text(value);
        size_t first = 0;
        while (first < value.size()) {
            size_t last = first;
            while (last < value.size() && value[last] != '\n') {
                // Shape each candidate line as a run. Summing rounded glyph
                // widths loses kerning and can push a fitting word to the next line.
                size_t end = value.find_first_of(" \t\n", last);
                if (end == std::string::npos) end = value.size();
                if (renderer.measureTextWidth(value.substr(first,end-first),size,weight) > width) {
                    if (last == first) {
                        // Split an oversized word only at a character boundary.
                        last = text.nextChar(first);
                        while (last < end) {
                            size_t next = text.nextChar(last);
                            if (renderer.measureTextWidth(value.substr(first,next-first),size,weight) > width) break;
                            last = next;
                        }
                    }
                    break;
                }
                last = end;
                while (last < value.size() && (value[last]==' ' || value[last]=='\t')) ++last;
            }
            std::string line = value.substr(first,last-first);
            while (!line.empty() && (line.back()==' ' || line.back()=='\t' || line.back()=='\r')) line.pop_back();
            lines.push_back(std::move(line));
            if (last == value.size()) break;
            if (value[last]=='\n') ++last;
            else while (last < value.size() && (value[last]==' ' || value[last]=='\t')) ++last;
            first = last;
        }
        return lines;
    }
    bool enabled(int index) const {
        return index >= 0 && size_t(index) < options_.actions.size() && options_.actions[index].enabled;
    }
    int indexOf(std::optional<int> id) const {
        if (!id) return none;
        for (size_t i=0;i<options_.actions.size();++i) if (options_.actions[i].id == *id) return int(i);
        return none;
    }
    // A popover dismisses on an outside tap. Keep the cancel action in the
    // model for Escape, shortcuts and completion, but omit it from the rows.
    bool hiddenCancel(const AlertOptions& opts, const AlertAction& item) const {
        return appearance.touchLayout && appearance.placement==AlertAppearance::Placement::Anchored &&
               item.role==AlertActionRole::Cancel && std::any_of(opts.actions.begin(),opts.actions.end(),
                    [](const auto& a){return a.role!=AlertActionRole::Cancel;});
    }
    int defaultIndex() const {
        if (enabled(indexOf(options_.defaultActionID))) return indexOf(options_.defaultActionID);
        for (size_t i=0;i<options_.actions.size();++i)
            if (enabled(int(i)) && options_.actions[i].role == AlertActionRole::Default) return int(i);
        for (size_t i=0;i<options_.actions.size();++i)
            if (enabled(int(i)) && options_.actions[i].role == AlertActionRole::Normal) return int(i);
        return cancelIndex();
    }
    int cancelIndex() const {
        if (enabled(indexOf(options_.cancelActionID))) return indexOf(options_.cancelActionID);
        for (size_t i=0;i<options_.actions.size();++i)
            if (enabled(int(i)) && options_.actions[i].role == AlertActionRole::Cancel) return int(i);
        return none;
    }
    void finish(int index) {
        if (!completion_) return;
        AlertResult result;
        result.suppressionChecked = suppressionChecked_;
        if (options_.prompt) result.promptText = field_.value();
        if (enabled(index)) {
            result.actionID = options_.actions[index].id;
            if (index != cancelIndex() && options_.actions[index].role != AlertActionRole::Cancel) result.kind = AlertResultKind::Action;
        }
        auto completion = std::exchange(completion_,{});
        closing_ = lastP_ > 0.02f;
        closeStartP_ = std::max(0.05f, lastP_);
        closedAt_ = lastTime_;
        openedAt_ = -1.f;
        drag_.cancel();
        if (closing_) {
            closingOptions_ = options_;
            closingOptions_.accessory.draw = {};
            closingOptions_.accessory.input = {};
            closingSuppression_ = suppressionChecked_;
            closingSuppressionAnim_ = suppressionAnim_;
        }
        session_.reset();
        touchScrolling_ = canScroll_ = false;
        field_.blur(); field_.setValue({});
        field_.frame = {}; frame_ = {}; viewport_ = {};
        options_ = {};
        actionMotion_.clear();
        buttons_.clear(); promptRect_ = suppressionRect_ = accessoryRect_ = {};
        pressed_ = focused_ = none; promptCaptured_ = pendingFocus_ = false; scroll_ = maxScroll_ = 0;
        completion(std::move(result));
    }
    void reveal(Rect r) {
        if (r.w <= 0 || r.h <= 0) return;
        if (r.y < viewport_.y) scroll_ -= viewport_.y-r.y;
        else if (r.bottom() > viewport_.bottom()) scroll_ += r.bottom()-viewport_.bottom();
        scroll_ = clampf(scroll_,0,maxScroll_);
    }
    void focus(int target) {
        focused_ = target;
        if (target == promptTarget) {
            reveal(promptRect_);
            field_.focus();
        } else {
            field_.blur();
            if (target == suppressionTarget) reveal(suppressionRect_);
            else if (enabled(target) && size_t(target)<buttons_.size()) reveal(buttons_[target]);
        }
    }
    void cycle(bool reverse) {
        std::vector<int> targets;
        if (options_.prompt) targets.push_back(promptTarget);
        if (options_.suppression) targets.push_back(suppressionTarget);
        for (size_t i=0;i<options_.actions.size();++i) if (enabled(int(i)) && !hiddenCancel(options_,options_.actions[i])) targets.push_back(int(i));
        if (targets.empty()) return;
        auto it = std::find(targets.begin(),targets.end(),focused_);
        int i = it==targets.end() ? (reverse?0:-1) : int(it-targets.begin());
        int n = int(targets.size());
        focus(targets[(i+(reverse?-1:1)+n)%n]);
    }
    int hit(Vec2 point) const {
        if (viewport_.w<=0 || !viewport_.contains(point)) return none;
        if (options_.prompt && promptRect_.contains(point)) return promptTarget;
        if (options_.suppression && suppressionRect_.contains(point)) return suppressionTarget;
        for (size_t i=0;i<buttons_.size();++i) if (enabled(int(i)) && buttons_[i].w>0 && buttons_[i].contains(point)) return int(i);
        return none;
    }
    static bool intersects(Rect a, Rect b) {
        return a.w>0 && a.h>0 && a.right()>b.x && a.x<b.right() && a.bottom()>b.y && a.y<b.bottom();
    }
    static Vec4 intersectClip(Vec4 clip, Rect frame) {
        if (clip.z <= 0 || clip.w <= 0) return {frame.x,frame.y,frame.w,frame.h};
        float x=std::max(clip.x,frame.x),y=std::max(clip.y,frame.y);
        float right=std::min(clip.x+clip.z,frame.right()),bottom=std::min(clip.y+clip.w,frame.bottom());
        if (right<=x || bottom<=y) return {-10000,-10000,1,1};
        return {x,y,right-x,bottom-y};
    }
    // Custom accessories and the built-in text field draw into the current
    // overlay group. Limit their commands to the scrollable alert viewport,
    // while allowing floating menus/popups/tooltips to escape the clip rect.
    template<class Paint> static void paintClipped(DrawList& out, Rect viewport, Paint paint) {
        const uint8_t basePrio = out.currentOverlayPriority();
        const uint8_t minEscape = static_cast<uint8_t>(DrawList::OverlayLayer::Menu);
        auto escapes = [&](uint8_t prio) { return prio > basePrio && prio >= minEscape; };
        auto glass = out.glassOverlay.size(), rects = out.uiOverlayRects.size(), texts = out.texts.size(), images = out.images.size();
        paint();
        for (;glass<out.glassOverlay.size();++glass)
            if (!escapes(out.overlayPriorityAtGlass(glass)))
                out.glassOverlay[glass].clipRect=intersectClip(out.glassOverlay[glass].clipRect,viewport);
        for (;rects<out.uiOverlayRects.size();++rects)
            if (!escapes(out.overlayPriorityAtRect(rects)))
                out.uiOverlayRects[rects].clipRect=intersectClip(out.uiOverlayRects[rects].clipRect,viewport);
        for (;texts<out.texts.size();++texts)
            if (out.texts[texts].tier==2 && !escapes(out.overlayPriorityAtText(texts)))
                out.texts[texts].clipRect=intersectClip(out.texts[texts].clipRect,viewport);
        for (;images<out.images.size();++images)
            if (out.images[images].style.layer==ImageLayer::Overlay && !escapes(out.overlayPriorityAtImage(images)))
                out.images[images].style.clipRect=intersectClip(out.images[images].style.clipRect,viewport);
    }

public:
    AlertAppearance appearance;
    bool interactiveMotion = true;
    ElasticPanelMotion elasticMotion{};
    bool isOpen() const { return bool(completion_); }
    bool isRendered() const { return bool(completion_) || closing_; }
    bool isAnimating() const {
        if (closing_) return true;
        if (!isOpen()) return false;
        if (openedAt_ < 0.f || lastP_ < 0.999f) return true;
        if (interactiveMotion && drag_.animating()) return true;
        for (const auto& motion : actionMotion_) if (motion.moving()) return true;
        if (options_.suppression) {
            const float target = suppressionChecked_ ? 1.f : 0.f;
            if (std::abs(suppressionAnim_ - target) > 0.001f) return true;
        }
        return false;
    }
    Rect frame() const { return frame_; }
    const TextEditState* promptEditor() const {
        return isOpen() && options_.prompt && focused_==promptTarget &&
               (pendingFocus_ || field_.state().focused) ? &field_.editor : nullptr;
    }
    bool isSecureEntry() const { return options_.prompt && options_.prompt->secure; }
    Rect promptFrame() const { return promptRect_; }
    Vec2 dragOffset() const { return drag_.offset(); }
    Vec2 dragStretch() const { return drag_.stretch(); }
    void tick(float seconds, bool reducedMotion = false) {
        stepMotion(seconds,reducedMotion);
        stepped_ = true;
    }
    bool suppressionChecked() const { return suppressionChecked_; }
    std::string promptText() const { return options_.prompt ? field_.value() : std::string{}; }
    Rect actionFrame(int id) const {
        int index = indexOf(id);
        return index>=0 && size_t(index)<buttons_.size() ? buttons_[index] : Rect{};
    }
    bool present(AlertOptions options, AlertCompletion completion) {
        if (isOpen() || !completion) return false;
        if (options.actions.empty()) options.actions.push_back({1,"OK",AlertActionRole::Default,true,{}});
        for (size_t i=0;i<options.actions.size();++i) {
            if (options.actions[i].title.empty()) return false;
            for (size_t j=0;j<i;++j) if (options.actions[i].id==options.actions[j].id) return false;
        }
        auto validID = [&](std::optional<int> id) {
            return !id || std::any_of(options.actions.begin(),options.actions.end(),[&](const auto& action){return action.id==*id;});
        };
        if (!validID(options.defaultActionID) || !validID(options.cancelActionID)) return false;
        options_ = std::move(options); completion_ = std::move(completion);
        closing_ = false; stepped_ = false; openedAt_ = -1.f; prevDrawTime_ = -1.f; closingOptions_ = {};
        drag_.reset();
        movingAction_ = none;
        if (appearance.touchLayout && appearance.drawAction) actionMotion_.resize(options_.actions.size());
        session_ = std::make_shared<char>();
        suppressionChecked_ = options_.suppression && options_.suppression->checked;
        suppressionAnim_ = suppressionChecked_ ? 1.f : 0.f;
        field_.blur(); field_.editor = TextEditState{}; field_.frame = {};
        field_.overlay = true; field_.config.showClearButton = false;
        if (options_.prompt) {
            if (options_.prompt->secure) field_.enableSecureEntry();
            field_.setValue(options_.prompt->initialText);
            field_.placeholder = options_.prompt->placeholder;
            focused_ = promptTarget; pendingFocus_ = true;
        } else focused_ = defaultIndex();
        return true;
    }
    bool dismiss() {
        if (!isOpen()) return false;
        finish(cancelIndex());
        return true;
    }
    bool setActionEnabled(int id, bool enabledValue) {
        if (!isOpen()) return false;
        int index = indexOf(id);
        if (index == none) return false;
        options_.actions[index].enabled = enabledValue;
        if (!enabledValue && size_t(index)<actionMotion_.size()) actionMotion_[index]={};
        if (!enabledValue && pressed_==index) {
            pressed_=none;
            drag_.cancel();
        }
        if (!enabledValue && focused_==index) cycle(false);
        return true;
    }
    bool input(const InputEvent& event, float seconds = 0) {
        if (!isOpen()) return false;
        using E = InputEvent;
        if (event.type==E::FocusLost || event.type==E::Cancel) {
            pressed_=none; promptCaptured_=false;
            touchScrolling_=canScroll_=false;
            drag_.cancel();
            for (auto& motion : actionMotion_) motion.reset();
            if (options_.prompt) field_.input(event,seconds);
            if (auto handler=options_.accessory.input) handler(event,accessoryRect_);
            return false;
        }
        if (event.type==E::FocusGained) { if (focused_==promptTarget) field_.focus(); return false; }
        if (event.type==E::KeyDown) {
            if (event.keyCode==KeyCode::Escape && options_.dismissOnEscape) { dismiss(); return true; }
            if (event.keyCode==KeyCode::Tab && !event.cmd && !event.ctrl && !event.alt) { cycle(event.shift); return true; }
            for (size_t i=0;i<options_.actions.size();++i) if (enabled(int(i)) && options_.actions[i].keyEquivalent.matches(event)) { finish(int(i)); return true; }
            if (event.keyCode==KeyCode::Return || event.keyCode==KeyCode::KeypadEnter) {
                int action = defaultIndex();
                if (enabled(action)) finish(action);
                return true;
            }
            if (event.ch==' ' && focused_!=promptTarget && !event.ctrl && !event.cmd && !event.alt) {
                if (focused_==suppressionTarget) suppressionChecked_=!suppressionChecked_;
                else if (enabled(focused_)) finish(focused_);
                return true;
            }
            if (options_.prompt && focused_==promptTarget) field_.input(event,seconds);
            else if (auto handler=options_.accessory.input) handler(event,accessoryRect_);
            return true;
        }
        Vec2 point{event.x,event.y};
        if (event.type==E::Scroll && frame_.contains(point)) {
            if (options_.accessory.input && accessoryRect_.contains(point)) {
                auto handler=options_.accessory.input; std::weak_ptr<char> session=session_;
                if (handler(event,accessoryRect_) || session.expired()) return true;
            }
            scroll_=clampf(scroll_-event.dy,0,maxScroll_);
            return true;
        }
        if (event.type==E::ContextMenu || event.type==E::MiddleMouseDown) {
            if (options_.dismissOnOutsideClick && !frame_.contains(point) && frame_.w>0) dismiss();
            return true;
        }
        if (event.type==E::MouseDown) {
            if (options_.dismissOnOutsideClick && !frame_.contains(point) && frame_.w>0) { dismiss(); return true; }
            pressed_=hit(point); promptCaptured_=pressed_==promptTarget;
            if (pressed_!=none) focus(pressed_);
            for (size_t i=0;i<actionMotion_.size();++i) {
                if (int(i)==pressed_) actionMotion_[i].onPointerDown(point);
                else actionMotion_[i].reset();
            }
            bool handled = false;
            if (promptCaptured_) { field_.input(event,seconds); handled = true; }
            else if (options_.accessory.input && viewport_.contains(point) && accessoryRect_.contains(point)) {
                auto handler=options_.accessory.input;
                std::weak_ptr<char> session=session_;
                handled = handler(event,accessoryRect_);
                if (session.expired()) return true;
            }
            touchScrolling_ = false;
            canScroll_ = appearance.touchLayout && maxScroll_>0 && !handled && frame_.contains(point);
            touchStart_ = point;
            scrollAtPress_ = scroll_;
            movingAction_=none;
            if (interactiveMotion && frame_.contains(point)) {
                if (pressed_!=none || handled) {
                    const bool alertAction=pressed_>=0 && appearance.touchLayout &&
                        appearance.placement==AlertAppearance::Placement::Center && !canScroll_;
                    drag_.followContent(point,alertAction);
                    movingAction_=pressed_;
                } else if (!canScroll_) drag_.onPointerDown(point,elasticMotion);
            }
            return true;
        }
        if (event.type==E::PointerLeave) {
            for (auto& motion : actionMotion_) if (!motion.captured) motion.reset();
            return true;
        }
        if (event.type==E::MouseMove || event.type==E::MouseUp) {
            if (canScroll_) {
                float dy=point.y-touchStart_.y;
                touchScrolling_|=std::abs(dy)>5;
                if (event.type==E::MouseUp) canScroll_=false;
                if (touchScrolling_) {
                    drag_.cancel();
                    for (auto& motion : actionMotion_) motion.reset();
                    pressed_=none;
                    scroll_=clampf(scrollAtPress_-dy,0,maxScroll_);
                    return true;
                }
            }
            if (!actionMotion_.empty()) {
                const int target=hit(point);
                for (size_t i=0;i<actionMotion_.size() && i<buttons_.size();++i) {
                    if (buttons_[i].w<=0) continue;
                    auto& motion=actionMotion_[i];
                    bool inside=int(i)==target && (pressed_==none || pressed_==target);
                    if (event.type==E::MouseUp) motion.onPointerUp(point,inside,buttons_[i]);
                    else motion.onPointerMove(point,inside,buttons_[i]);
                }
            }
            if (drag_.captured || drag_.followsContent) {
                const bool owned=!drag_.followsContent;
                if (event.type==E::MouseUp) drag_.onPointerUp();
                else drag_.onPointerMove(point,elasticMotion);
                if (owned) return true;
            }
            if (promptCaptured_) field_.input(event,seconds);
            else if (options_.accessory.input && pressed_==none) {
                auto handler=options_.accessory.input; std::weak_ptr<char> session=session_;
                handler(event,accessoryRect_);
                if(session.expired())return true;
            }
            if (event.type==E::MouseUp) {
                int target=std::exchange(pressed_,none);promptCaptured_=false;
                if (target!=none && target==hit(point)) {
                    if (target==suppressionTarget) suppressionChecked_=!suppressionChecked_;
                    else if (enabled(target)) finish(target);
                }
            }
            return true;
        }
        return true;
    }

    void draw(const ElementContext& ctx, DrawList& out, Renderer& renderer,
              std::optional<float> editorTime={}) {
        const float dt = (prevDrawTime_ >= 0.f && ctx.time >= prevDrawTime_)
            ? std::min(0.1f, ctx.time - prevDrawTime_) : 0.f;
        prevDrawTime_ = ctx.time;
        lastTime_ = ctx.time;
        if (!isOpen() && !closing_) return;
        if (!stepped_) stepMotion(dt,ctx.reducedMotion);
        stepped_ = false;
        float p = 1.f;
        if (isOpen()) {
            if (openedAt_ < 0.f) openedAt_ = ctx.time;
            constexpr float openDuration = 0.22f;
            float u = ctx.reducedMotion ? 1.f : clampf((ctx.time - openedAt_) / openDuration, 0.f, 1.f);
            float inv = 1.f - u;
            p = 1.f - inv * inv * inv;
            lastP_ = p;
        } else {
            constexpr float closeDuration = 0.20f;
            float u = ctx.reducedMotion ? 1.f : clampf((ctx.time - closedAt_) / closeDuration, 0.f, 1.f);
            if (u >= 1.f) {
                closing_ = false;
                lastP_ = 0.f;
                closingOptions_ = {};
                drag_.reset();
                return;
            }
            float inv = 1.f - u;
            float ease = 1.f - inv * inv * inv;
            p = closeStartP_ * (1.f - ease);
            lastP_ = p;
        }
        const bool live = isOpen();
        const AlertOptions& opts = live ? options_ : closingOptions_;
        const bool suppChecked = live ? suppressionChecked_ : closingSuppression_;
        const auto& safe=appearance.safeArea;
        const bool touch=appearance.touchLayout;
        const bool rtl=appearance.rightToLeft;
        const float left=rtl?safe.trailing:safe.leading;
        const float availableW=ctx.vpW-safe.leading-safe.trailing, availableH=ctx.vpH-safe.top-safe.bottom;
        const bool popover=touch && appearance.placement==AlertAppearance::Placement::Anchored;
        const float preferredWidth=popover ? std::min(240.f,appearance.width) : appearance.width;
        float margin=std::max(0.f,appearance.margin), width=std::min(preferredWidth,std::max(0.f,availableW-2*margin));
        float pad=clampf(appearance.padding,0,width*.25f), contentWidth=width-2*pad;
        if (contentWidth<=0 || availableH<=2*margin) { frame_ = {}; viewport_ = {}; return; }
        float gap=std::max(0.f,appearance.gap), iconSize=std::min(appearance.iconSize,contentWidth*.2f);
        const bool plainTouch=touch && iconSize<=0;
        const bool alert=plainTouch && appearance.placement==AlertAppearance::Placement::Center;
        const bool destructiveAlert=alert && std::any_of(opts.actions.begin(),opts.actions.end(),
            [](const auto& a){return a.role==AlertActionRole::Destructive;});
        const bool leadingText=alert || (plainTouch && popover);
        const bool centerText=plainTouch && !leadingText;
        const bool hasText=!opts.headline.empty() || !opts.informativeText.empty();
        const float textInset=leadingText ? std::min({pad,14.f,contentWidth*.25f}) : 0.f;
        const float textWidth=contentWidth-2*textInset;
        const float topInset=popover ? (hasText ? 6.f : 0.f) : alert ? std::min(destructiveAlert?7.f:10.f,gap) : 0.f;
        float messageGap=gap;
        if (leadingText) messageGap=opts.headline.empty() ? 0.f : std::min(destructiveAlert?4.f:8.f,gap);
        const bool plainContent=!opts.prompt && !opts.accessory.draw && !opts.suppression;
        float actionSpacing=gap;
        if (plainContent && alert) actionSpacing += (destructiveAlert ? 3.f : topInset);
        if (plainContent && popover && !hasText) actionSpacing=0;
        constexpr float actionGap=8.f;
        const float rowGap=popover?10.f:6.f;
        float headingWidth=std::max(1.f,textWidth-iconSize-(iconSize>0?gap:0));
        auto headline=wrap(renderer,opts.headline,appearance.headlineSize,FontWeight::Semibold,headingWidth);
        auto message=wrap(renderer,opts.informativeText,appearance.messageSize,FontWeight::Regular,textWidth);
        auto suppression=opts.suppression?wrap(renderer,opts.suppression->title,appearance.messageSize,FontWeight::Regular,std::max(1.f,contentWidth-25)):std::vector<std::string>{};
        float headingLine=appearance.headlineSize+5, messageLine=appearance.messageSize+(alert && !destructiveAlert ? 3 : 5);
        float headingHeight=std::max(iconSize,float(headline.size())*headingLine);
        float messageHeight=float(message.size())*messageLine;
        float suppressionHeight=opts.suppression?std::max(18.f,float(suppression.size())*messageLine):0;
        float accessoryHeight=opts.accessory.draw?std::max(0.f,opts.accessory.height):0;
        float buttonHeight=std::max(20.f,appearance.buttonHeight), total=0;
        std::vector<float> widths;
        size_t rows=0;
        for (const auto& action:opts.actions) {
            if (hiddenCancel(opts,action)) { widths.push_back(0); continue; }
            ++rows;
            float w=std::min(contentWidth,std::max(76.f,renderer.measureTextWidth(action.title,touch?17:13,FontWeight::Medium)+26));
            total+=w+ (widths.empty()?0:actionGap);widths.push_back(w);
        }
        bool stacked=total>contentWidth || (touch && (widths.size()>2 ||
                     appearance.placement!=AlertAppearance::Placement::Center));
        if (touch && !stacked && !widths.empty()) {
            float equal=(contentWidth-(widths.size()-1)*actionGap)/widths.size();
            if (*std::max_element(widths.begin(),widths.end())>equal) stacked=true;
            else std::fill(widths.begin(),widths.end(),equal);
        }
        float promptHeight=touch?44.f:30.f;
        float actionsHeight=stacked?float(rows)*buttonHeight+float(rows-1)*rowGap:buttonHeight;
        float natural=topInset+headingHeight+(messageHeight?messageGap+messageHeight:0)+(opts.prompt?gap+promptHeight:0)+
            (accessoryHeight?gap+accessoryHeight:0)+(suppressionHeight?gap+suppressionHeight:0)+actionSpacing+actionsHeight;
        float height=std::min(natural+2*pad,availableH-2*margin);
        if (height<=2*pad) { frame_ = {}; viewport_ = {}; return; }
        float targetX=left+(availableW-width)*.5f, targetY=safe.top+(availableH-height)*.5f;
        bool bottom=appearance.placement==AlertAppearance::Placement::Bottom;
        if (bottom) targetY=safe.top+availableH-margin-height;
        if (appearance.placement==AlertAppearance::Placement::Anchored) {
            auto a=appearance.anchor;
            targetX=clampf(a.center().x-width/2,left+margin,left+availableW-margin-width);
            float below=a.bottom()+8;
            float y=below+height<=safe.top+availableH-margin ? below : a.y-height-8;
            targetY=clampf(y,safe.top+margin,safe.top+availableH-margin-height);
        }
        Rect drawFrame{std::round(targetX),std::round(std::round(targetY)+(popover?0.f:bottom?36.f:-18.f)*(1.f-p)),width,height};
        if (live) { frame_ = drawFrame; viewport_ = frame_.inset(pad); }
        Rect drawViewport = drawFrame.inset(pad);
        maxScroll_=std::max(0.f,natural-drawViewport.h);scroll_=clampf(scroll_,0,maxScroll_);
        auto theme=themeFor(ctx);Vec4 clip{drawViewport.x,drawViewport.y,drawViewport.w,drawViewport.h};
        Rect ringBounds=drawViewport.inset(-std::min(appearance.touchLayout?4.5f:3.f,pad));
        Vec4 controlClip{ringBounds.x,ringBounds.y,ringBounds.w,ringBounds.h};
        DrawList::ScopedOverlayGroup alertScope(out, DrawList::OverlayLayer::Alert);
        if (appearance.dimOpacity>0) {
            const float effDim = clampf(appearance.dimOpacity + (ctx.darkMode ? 0.14f : 0.f), 0.f, 1.f) * p;
            out.uiOverlayRects.push_back(makeRectCmd(ctx,{0,0,ctx.vpW,ctx.vpH},0,Vec4::hex(0,effDim)));
        }
        const auto surfaceStart = detail::beginOverlaySurface(out);
        drawFloatingPanel(ctx,out,drawFrame,appearance.surface);
        // The controls sample the finished panel, not the wallpaper underneath it.
        if (touch) out.beginOverlayGroup(DrawList::OverlayLayer::Alert);
        float x=drawViewport.x,y=drawViewport.y+topInset-scroll_;
        std::string symbol=opts.icon.empty()?(opts.severity==AlertSeverity::Informational?"sf:info.circle":"sf:exclamationmark.triangle"):opts.icon;
        Vec4 iconColor=appearance.iconColor.value_or(opts.severity==AlertSeverity::Critical?Vec4::hex(0xe34f43):opts.severity==AlertSeverity::Warning?Vec4::hex(0xd38f17):theme.accentBlue);
        if (iconSize>0 && opts.iconImage) {
            ImageStyle style; style.layer=ImageLayer::Overlay; style.clipRect=clip;
            out.drawImage(opts.iconImage,{x,y,iconSize,iconSize},style);
        } else if (iconSize>0) putTextCmd(ctx,out,symbol,x+iconSize*.5f,y+iconSize*.5f,iconSize,FontWeight::Regular,iconColor,1,2,clip);
        const int alignment=centerText ? 1 : (leadingText && rtl ? 2 : 0);
        const float textX=centerText ? drawViewport.center().x :
                          (leadingText && rtl ? drawViewport.right()-textInset : x+textInset);
        const float headingX=plainTouch ? textX : x+iconSize+gap;
        const Vec4 label=leadingText ? mobileLabelColor(ctx) : theme.textPrimary;
        const float headingY=alert ? y-1.f : y;
        for(size_t i=0;i<headline.size();++i) {
            putTextCmd(ctx,out,headline[i],headingX,headingY+(float(i)+.5f)*headingLine,appearance.headlineSize,
                       FontWeight::Semibold,appearance.headlineColor.value_or(label),alignment,2,clip);
            out.texts.back().mobileLabel=leadingText;
        }
        y+=headingHeight;
        if (messageHeight) {
            y+=messageGap;
            auto ink=label;
            if (destructiveAlert) ink.w*=ctx.darkMode?.65f:.55f;
            else if (centerText) ink.w*=.82f;
            for (const auto& line : message) {
                putTextCmd(ctx,out,line,textX,y+messageLine*.5f,
                           appearance.messageSize,FontWeight::Regular,appearance.messageColor.value_or(ink),
                           alignment,2,clip);
                out.texts.back().mobileLabel=leadingText;
                y+=messageLine;
            }
        }
        if (live) promptRect_=suppressionRect_=accessoryRect_={};
        if(opts.prompt){
            y+=gap; Rect pr{x,y,contentWidth,promptHeight};
            if (live) {
                promptRect_ = pr; field_.frame = promptRect_;
                auto editorContext=ctx;
                editorContext.time=editorTime.value_or(ctx.time);
                if(pendingFocus_){field_.focus();if(opts.prompt->selectOnOpen)field_.editor.selectAll(editorContext.time);pendingFocus_=false;}
                if(intersects(promptRect_,drawViewport))paintClipped(out,drawViewport,[&]{field_.draw(editorContext,out,renderer);});
            }
            y+=promptHeight;
        }
        if(accessoryHeight && live){
            y+=gap;accessoryRect_={x,y,contentWidth,accessoryHeight};
            if(intersects(accessoryRect_,drawViewport)){
                auto draw=opts.accessory.draw; auto frame=accessoryRect_; std::weak_ptr<char> session=session_;
                paintClipped(out,drawViewport,[&]{draw(ctx,out,frame,{});});
                if(session.expired())return;
            }
            y+=accessoryHeight;
        }
        if(opts.suppression){
            y+=gap; Rect sr{x,y,contentWidth,suppressionHeight};
            if (live) suppressionRect_ = sr;
            ControlState state;
            state.focused=live && ctx.windowActive&&focused_==suppressionTarget;state.pressed=live && pressed_==suppressionTarget&&sr.contains(ctx.mouse);
            const float checkProgress = live
                ? stepCheckboxAnim(suppressionAnim_, suppChecked, dt, 0.14f, true)
                : (closingSuppressionAnim_ * closingSuppressionAnim_ * (3.f - 2.f * closingSuppressionAnim_));
            drawCheckbox(ctx,out,theme,x,y+(messageLine-16)*.5f,suppChecked,suppression.empty()?std::string{}:suppression.front(),controlClip,nullptr,state,false,true,checkProgress);
            for(size_t i=1;i<suppression.size();++i)putTextCmd(ctx,out,suppression[i],x+24,y+(float(i)+.5f)*messageLine,appearance.messageSize,FontWeight::Regular,theme.textPrimary,0,2,clip);
            y+=suppressionHeight;
        }
        y+=actionSpacing; if (live) buttons_.clear(); float right=drawViewport.right();
        size_t row=0;
        for(size_t i=0;i<widths.size();++i){
            if (widths[i]==0.f) {
                if (live) buttons_.push_back({});
                continue;
            }
            const size_t position=row++;
            Rect r=stacked?Rect{x,y+float(position)*(buttonHeight+rowGap),contentWidth,buttonHeight}:Rect{right-widths[i],y,widths[i],buttonHeight};
            if(!stacked)right=r.x-actionGap;
            if(rtl) r.x=drawViewport.right()-(r.right()-drawViewport.x);
            if(live) buttons_.push_back(r);
            if(!intersects(r,drawViewport))continue;
            const auto& action=opts.actions[i];ControlState state;
            state.enabled=action.enabled;state.hovered=live && ctx.windowActive&&r.contains(ctx.mouse);state.pressed=live && pressed_==int(i)&&state.hovered;state.focused=live && ctx.windowActive&&focused_==int(i);
            bool destructive=action.role==AlertActionRole::Destructive, primary=live ? (int(i)==defaultIndex()) : (action.role==AlertActionRole::Default);
            Vec4 bg=destructive?appearance.destructiveColor.value_or(Vec4::hex(0xd9483e)):primary?theme.accentBlue:theme.borderedIdle;
            if(state.pressed)bg=destructive?lerp4(bg,Vec4::hex(0),.14f):primary?theme.accentBlueClicked:theme.borderedClicked;
            else if(state.hovered)bg=lerp4(bg,Vec4::hex(ctx.darkMode?0xffffff:0),.04f);
            if (appearance.drawAction) {
                if (i>=actionMotion_.size() || !interactiveMotion || !state.enabled || !ctx.windowActive) {
                    paintClipped(out,ringBounds,[&]{appearance.drawAction(ctx,out,r,state,action,primary);});
                    continue;
                }
                const auto& motion=actionMotion_[i];
                auto pose=motion.buttonPose(r,!ctx.reducedMotion,DragStretchStyle::Liquid);
                if (alert) {
                    // The whole alert follows the finger. Keep both buttons on
                    // the same baseline and allow only a small local deflection.
                    constexpr float local=.08f;
                    pose.scale=1.f+(pose.scale-1.f)*local;
                    pose.offset=pose.offset*local;
                    pose.stretch=Vec2{1,1}+(pose.stretch-Vec2{1,1})*local;
                }
                // Keep a gap between adjacent actions, including on reversed layouts.
                if (rows>1) {
                    if (stacked) {
                        const float room=std::max(0.f,rowGap-1-r.h*.5f*(pose.contentScale().y-1));
                        if (position>0) pose.offset.y=std::max(pose.offset.y,-room);
                        if (position+1<rows) pose.offset.y=std::min(pose.offset.y,room);
                    } else {
                        const float room=std::max(0.f,actionGap-1-r.w*.5f*(pose.contentScale().x-1));
                        if (r.center().x<drawViewport.center().x) pose.offset.x=std::min(pose.offset.x,room);
                        else pose.offset.x=std::max(pose.offset.x,-room);
                    }
                }
                Rect visual{r.x+pose.offset.x,r.y+pose.offset.y,r.w,r.h};
                // Let the end caps travel into the padding. Scrolling still clips hidden rows.
                Rect bounds=maxScroll_>0 ? ringBounds : drawFrame;
                paintClipped(out,bounds,[&] {
                    detail::ControlContent content(out);
                    appearance.drawAction(ctx,out,visual,state,action,primary);
                    auto* surface=out.glassOverlay.size()>content.overlayGlass ?
                        &out.glassOverlay[content.overlayGlass] : nullptr;
                    content.transform(out,visual.center(),pose.contentScale(),{},surface);
                    if (surface && surface->shapeCount) motion.applyPose(*surface,pose,true);
                });
                continue;
            }
            // Desktop actions share the panel spring, with a second local stretch
            // around the pressed action's center. Hit testing stays at rest.
            const auto start=detail::beginOverlaySurface(out);
            drawPushButton(ctx,out,r,action.title,bg,primary||destructive?Vec4::hex(0xffffff):theme.textPrimary,controlClip,true,7,nullptr,state);
            if (interactiveMotion && !ctx.reducedMotion && movingAction_==int(i) && state.enabled)
                detail::finishOverlaySurface(out,start,r.center(),{},drag_.stretch(),1.f);
        }
        // Grow from the trigger without moving the resting hit regions.
        Vec2 offset=interactiveMotion ? drag_.offset() : Vec2{0.f,0.f};
        Vec2 stretch=interactiveMotion ? drag_.stretch() : Vec2{1.f,1.f};
        if (popover) {
            const float travel=.22f*(1.f-p);
            offset=offset+(appearance.anchor.center()-drawFrame.center())*travel;
            stretch=stretch*(1.f-travel);
        }
        detail::finishOverlaySurface(out,surfaceStart,drawFrame.center(),offset,stretch,p);
    }
};

} // namespace lg
