// Included by elements.hpp. Opt-in iOS metrics keep the desktop defaults intact.
#pragma once
namespace lg::ios {

class Switch : public lg::Switch {
public:
    enum class Style { Automatic, Sliding };
    Style preferredStyle=Style::Automatic;
    std::string onImage, offImage;
    Style style() const { return Style::Sliding; }
    Switch() {
        animated = true;
        showsFocusRing = false;
        config.trackWidth = 64;
        config.trackHeight = 28;
        config.knobWidth = 38;
        config.knobHeight = 24;
        crystalTracking = true;
        config.spring={.44f,.93f,1,1};
        config.lensWidth = 59;
        config.lensHeight = 38;
        hitTest = [](Rect r, Vec2 p) { return r.inset(0, std::min(0.f, (r.h-44)/2)).contains(p); };
    }
    bool isOn() const { return value(); }
    void setOn(bool on, bool animate = false) { setValue(on, animate); }
    void draw(const ElementContext& c, DrawList& out) const {
        lg::Switch::draw(c,out);
        auto r=bounds();
        if (!internal::visible(r) || (onImage.empty() && offImage.empty())) return;
        float space=std::max(0.f,r.w-config.knobWidth-4);
        float size=std::min(space*.8f,r.h*.55f);
        if (size<=0) return;
        float t=clampf(position(),0,1);
        auto paint=[&](const std::string& image,float x,float opacity,Vec4 color) {
            if (!image.empty() && opacity>.001f)
                putTextCmd(c,out,image,x,r.center().y,size,FontWeight::Semibold,
                           internal::opacity(color,opacity*(state().enabled?1.f:.42f)),1,overlay?2:1,internal::clip(r));
        };
        paint(onImage,r.x+space/2+2,2*t-1,Vec4::hex(0xffffff));
        paint(offImage,r.right()-space/2-2,1-2*t,themeFor(c).textPrimary);
    }
};

class Slider : public lg::Slider {
public:
    Slider() {
        animated = true;
        showsFocusRing = false;
        config.trackHeight = 6;
        config.thumbWidth = 38;
        config.thumbHeight = 24;
        crystalTracking = true;
        config.spring={.095f,.64f,1,1};
        config.lensWidth = 58;
        config.lensHeight = 36;
        hitTest = [](Rect r, Vec2 p) {
            return r.inset(std::min(0.f,(r.w-44)/2), std::min(0.f,(r.h-44)/2)).contains(p);
        };
    }
};

class SegmentedControl : public lg::SegmentedControl {
public:
    enum class PickerStyle { Segmented, Tabs };
    PickerStyle pickerStyle=PickerStyle::Segmented;
    const char* accessibilityRole() const { return pickerStyle==PickerStyle::Tabs ? "tab" : "button"; }
    SegmentedControl() {
        animated = true;
        showsFocusRing = false;
        continuous = false;
        allowsEmptySelection = true;
        config.height = 36;
        config.useGlassThumb = true;
        crystalTracking = true;
        config.spring={.28f,.72f,1,1};
        config.thumbGlass.variant = GlassVariant::LensKnob;
        config.thumbGlass.effectIsInteractive = true;
        config.trackGlass.variant = GlassVariant::ControlPill;
        hitTest = [](Rect r, Vec2 p) { return r.inset(0, std::min(0.f, (r.h-44)/2)).contains(p); };
    }
};

// On iOS the tabs picker keeps segmented visuals and changes its semantics.
struct TabsPickerStyle {
    void apply(SegmentedControl& control) const {
        control.pickerStyle=SegmentedControl::PickerStyle::Tabs;
        control.trackingMode=SegmentedControl::TrackingMode::SelectOne;
    }
};

struct PageControlConfig {
    SpringConfig spring;
    float dotSize = 7, spacing = 9, padding = 12, height = 32;
    int maximumVisible = 9;
    GlassStyleOverride glass;
};

// Optional, driven by the host clock. A paused or manually driven progress
// indicator can update currentProgress without scheduling display ticks.
struct PageControlProgress {
    float currentProgress = 0;
    float preferredDuration = 0;
    bool resetsToInitialPageAfterEnd = false;
    std::function<float(int)> initialProgressForPage;
    std::function<bool(int)> shouldAdvanceToPage;
    std::function<void(bool)> onVisibilityChange;
    std::function<void()> onTimerChange;

private:
    std::map<int,float> durations_;
    bool running_ = false, visible_ = true;
public:
    bool isRunning() const { return running_; }
    bool isProgressVisible() const { return visible_; }
    void setVisible(bool visible) {
        if (std::exchange(visible_, visible) != visible && onVisibilityChange) onVisibilityChange(visible);
    }
    void resumeTimer() { if (!std::exchange(running_, true) && onTimerChange) onTimerChange(); }
    void pauseTimer() { if (std::exchange(running_, false) && onTimerChange) onTimerChange(); }
    void setDuration(float seconds, int page) {
        if (page < 0) return;
        if (seconds > 0) durations_[page] = seconds;
        else durations_.erase(page);
    }
    const std::map<int,float>& durations() const { return durations_; }
    float durationForPage(int page) const {
        auto it = durations_.find(page);
        return it == durations_.end() ? preferredDuration : it->second;
    }
    void reset(int page) {
        currentProgress = initialProgressForPage ? clampf(initialProgressForPage(page), 0, 1) : 0;
    }
};

class PageControl : public lg::detail::ValueControl<PageControl, int, PageControlConfig> {
    using Base = lg::detail::ValueControl<PageControl, int, PageControlConfig>;
    friend Base;
public:
    enum class BackgroundStyle { Automatic, Prominent, Minimal };
    enum class Direction { Natural, LeftToRight, RightToLeft, TopToBottom, BottomToTop };
    enum class InteractionState { None, Discrete, Continuous };
    int numberOfPages = 0;
    bool hidesForSinglePage = false, allowsContinuousInteraction = true;
    BackgroundStyle backgroundStyle = BackgroundStyle::Automatic;
    Direction direction = Direction::Natural;
    LayoutDirection layoutDirection = LayoutDirection::LeftToRight;
    std::optional<Vec4> pageIndicatorTintColor, currentPageIndicatorTintColor;
    std::string preferredIndicatorImage, preferredCurrentPageIndicatorImage;
    std::optional<PageControlProgress> progress;
    std::function<void(const ElementContext&,DrawList&,Rect,ControlState,int)> drawIndicator;

private:
    InteractionState interaction_ = InteractionState::None;
    std::map<int,std::string> images_, currentImages_;
    int pressedPage_ = 0;
    float initialPitch_ = 1;
    int normalize(int v) const { return std::clamp(v, 0, std::max(1,numberOfPages)-1); }
    bool selected() const { return numberOfPages > 0; }
    bool accepts(float) const { return numberOfPages > 1; }
    bool vertical() const { return direction == Direction::TopToBottom || direction == Direction::BottomToTop; }
    bool reversed() const {
        return direction == Direction::RightToLeft || direction == Direction::BottomToTop ||
               (direction == Direction::Natural && layoutDirection == LayoutDirection::RightToLeft);
    }
    float axis(const InputEvent& e) const { return vertical() ? e.y : e.x; }
    int visibleCount() const { return std::clamp(numberOfPages, 0, std::max(1, config.maximumVisible)); }
    int firstPage() const {
        int count = visibleCount();
        return std::clamp(value()-count/2, 0, std::max(0,numberOfPages-count));
    }
    float pitch() const {
        auto r = bounds();
        return std::max(1.f, std::min(config.dotSize + config.spacing,
            (vertical() ? r.h : r.w) / std::max(1,visibleCount())));
    }
    int pointer(const InputEvent& e, int original) {
        float p = axis(e);
        if (e.type == InputEvent::MouseDown) {
            interaction_ = InteractionState::Discrete;
            initialPitch_ = pitch();
            auto r = indicatorRect(original);
            float offset = (p - (vertical() ? r.center().y : r.center().x)) * (reversed() ? -1 : 1);
            pressedPage_ = normalize(original + (offset > initialPitch_/2 ? 1 : offset < -initialPitch_/2 ? -1 : 0));
        } else if (allowsContinuousInteraction && std::abs(p - downX_) >= 3) {
            interaction_ = InteractionState::Continuous;
        }
        if (interaction_ == InteractionState::Continuous) {
            float delta = (p - downX_) * (reversed() ? -1 : 1) / initialPitch_;
            auto next=int64_t(pressedPage_) + int64_t(std::round(clampf(delta, -1e6f,1e6f)));
            return int(std::clamp<int64_t>(next,0,std::max(1,numberOfPages)-1));
        }
        return e.type == InputEvent::MouseUp && state_.hovered ? pressedPage_ : original;
    }
    bool commits() const { return interaction_ == InteractionState::Continuous || state_.hovered; }
    std::optional<int> key(const InputEvent& e) const {
        if (numberOfPages < 2) return {};
        if (e.keyCode == KeyCode::Home) return 0;
        if (e.keyCode == KeyCode::End) return numberOfPages-1;
        int dir = detail::arrowDirection(e.keyCode);
        if (!dir) return {};
        if (vertical()) dir = -dir;
        return normalize(value() + (reversed() ? -dir : dir));
    }
    void settle(Edit phase, int v, bool& notify, bool&) {
        if (progress && (notify || phase == Edit::Cancel)) progress->reset(v);
    }
    static void assign(std::map<int,std::string>& map, int page, std::string image) {
        if (page < 0) return;
        if (image.empty()) map.erase(page);
        else map[page] = std::move(image);
    }
public:
    PageControl() {
        animated = true;
        showsFocusRing = false;
        hitTest = [](Rect r, Vec2 p) {
            return internal::visible(r) && r.inset(std::min(0.f,(r.w-44)/2),std::min(0.f,(r.h-44)/2)).contains(p);
        };
    }
    void setValue(int page) {
        int previous = value();
        Base::setValue(page);
        if (progress && value() != previous) progress->reset(value());
    }
    bool canBecomeFocused() const { return state_.enabled && numberOfPages>1; }
    int currentPage() const { return value(); }
    void setCurrentPage(int page) { setValue(page); }
    InteractionState interactionState() const { return interaction_; }
    void setIndicatorImage(std::string image, int page) { assign(images_,page,std::move(image)); }
    void setCurrentPageIndicatorImage(std::string image, int page) { assign(currentImages_,page,std::move(image)); }
    const std::map<int,std::string>& indicatorImages() const { return images_; }
    const std::map<int,std::string>& currentPageIndicatorImages() const { return currentImages_; }
    std::string indicatorImage(int page) const {
        auto it = images_.find(page);
        return it != images_.end() ? it->second : preferredIndicatorImage;
    }
    std::string currentPageIndicatorImage(int page) const {
        auto it = currentImages_.find(page);
        if (it != currentImages_.end()) return it->second;
        return preferredCurrentPageIndicatorImage.empty() ? indicatorImage(page) : preferredCurrentPageIndicatorImage;
    }
    Vec2 sizeForNumberOfPages(int count) const {
        int visible = std::clamp(count,0,std::max(1,config.maximumVisible));
        if (!visible || (hidesForSinglePage && visible == 1 && count == 1)) return {};
        float span = 2*config.padding + visible*config.dotSize + (visible-1)*config.spacing;
        return vertical() ? Vec2{config.height,span} : Vec2{span,config.height};
    }
    Rect bounds() const {
        auto size = sizeForNumberOfPages(numberOfPages);
        if (size.x <= 0 || size.y <= 0) return {};
        return {frame.x, frame.y, frame.w > 0 ? frame.w : size.x, frame.h > 0 ? frame.h : size.y};
    }
    Rect indicatorRect(int page) const {
        int first = firstPage(), count = visibleCount();
        if (page < first || page >= first + count) return {};
        auto r = bounds();
        float t = (page - first - (count-1)*.5f) * pitch() * (reversed() ? -1 : 1);
        auto p = r.center() + (vertical() ? Vec2{0,t} : Vec2{t,0});
        float d = std::min({pitch(), config.dotSize, r.h, r.w});
        if ((page == first && first > 0) || (page == first+count-1 && page < numberOfPages-1)) d *= .65f;
        return {p.x-d/2,p.y-d/2,d,d};
    }
    bool input(const InputEvent& e) {
        bool handled = Base::input(e);
        if (!state_.pressed) interaction_ = InteractionState::None;
        return handled;
    }
    void blur() { Base::blur(); interaction_ = InteractionState::None; }
    void setEnabled(bool enabled) { Base::setEnabled(enabled); if (!enabled) interaction_ = InteractionState::None; }
    bool timerActive() const {
        return progress && progress->isRunning() && progress->durationForPage(value()) > 0 &&
               state_.enabled && !state_.pressed && numberOfPages > 0;
    }
    bool needsAnimation() const { return Base::needsAnimation() || timerActive(); }
    void quickPress(bool reducedMotion) {
        if (!reducedMotion && backgroundStyle==BackgroundStyle::Automatic)
            Base::tick(1.f/60,false);
    }
    void tick(float seconds, bool reducedMotion = false) {
        Base::tick(seconds, reducedMotion);
        if (!(seconds > 0) || !timerActive()) return;
        progress->currentProgress = clampf(progress->currentProgress + seconds / progress->durationForPage(value()),0,1);
        if (progress->currentProgress < 1) return;
        int next = value()+1;
        if (next >= numberOfPages && progress->resetsToInitialPageAfterEnd) next = 0;
        if (next >= numberOfPages || (progress->shouldAdvanceToPage && !progress->shouldAdvanceToPage(next))) {
            progress->pauseTimer();
            return;
        }
        Base::setValue(next);
        progress->reset(next);
        if (auto callback = onChange) callback(next);
    }
    void draw(const ElementContext& c, DrawList& out) const {
        Rect r = bounds();
        if (!internal::visible(r)) return;
        const bool automatic = backgroundStyle == BackgroundStyle::Automatic;
        const float amount = c.reducedMotion ? float(state_.pressed) : lift();
        if (drawTrack) drawTrack(c,out,r,state());
        else if (backgroundStyle == BackgroundStyle::Prominent || (automatic && amount > .001f)) {
            auto surface=state();
            surface.focused=false; // finish() owns the optional keyboard focus ring.
            glassEffect(c, out, r, Glass::regular().interactive(), {}, {}, surface, overlay, config.glass);
            if (automatic) {
                // Animate only the glass. Dots and hit targets remain stationary.
                auto& pill=(overlay ? out.glassOverlay : out.glassMain).back();
                pill.transparency=1-(1-pill.transparency)*amount;
                pill.shapes[0].scale*=lerpf(.91f,1.f,amount);
                if (surface.enabled && c.windowActive && config.glass.effectIsInteractive!=false)
                    pill.pressAmount=amount;
            }
        }
        const auto theme = themeFor(c);
        auto& rects = overlay ? out.uiOverlayRects : out.uiMainRects;
        const int first = firstPage();
        for (int i = first; i < first + visibleCount(); ++i) {
            auto slot = indicatorRect(i);
            auto s = state();
            s.selected = i == value();
            if (drawIndicator) { drawIndicator(c,out,slot,s,i); continue; }
            auto active = currentPageIndicatorTintColor.value_or(theme.textPrimary);
            auto idle = pageIndicatorTintColor.value_or(internal::opacity(theme.textPrimary,.28f));
            float fraction = clampf(1-std::abs(i - position()),0,1);
            auto color = ink(lerp4(idle, active, fraction));
            auto icon = s.selected ? currentPageIndicatorImage(i) : indicatorImage(i);
            if (!icon.empty()) putTextCmd(c,out,icon,slot.center().x,slot.center().y,slot.w*1.35f,
                                           FontWeight::Semibold, color, 1, overlay ? 2 : 1);
            else if (s.selected && progress && progress->isProgressVisible()) {
                float extension = std::max(0.f, (pitch() - slot.w)*.48f);
                auto bar = vertical() ? slot.inset(0,-extension) : slot.inset(-extension,0);
                rects.push_back(makeRectCmd(c,bar,slot.w/2,ink(idle)));
                float t = clampf(progress->currentProgress,0,1);
                if (t <= 0) continue;
                if (vertical()) { if (reversed()) bar.y += bar.h*(1-t); bar.h *= t; }
                else { if (reversed()) bar.x += bar.w*(1-t); bar.w *= t; }
                rects.push_back(makeRectCmd(c,bar,std::min(bar.w,bar.h)/2,ink(active)));
            } else rects.push_back(makeRectCmd(c,slot,slot.w/2,color));
        }
        finish(c,out,r);
    }
};

} // namespace lg::ios
