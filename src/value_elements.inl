// Included by elements.hpp
#pragma once
namespace lg {
namespace detail {

// Share capture, rollback and keyboard dispatch across the three value controls.
// A host assignment is silent. Only edits send changes, including a rollback on cancel.
template<class D, class T, class Config> class ValueControl {
    D& control() { return static_cast<D&>(*this); }
    const D& control() const { return static_cast<const D&>(*this); }
    T current_{}, original_{};
    Animated<float> position_{0};
    bool animatingAssignment_ = false;
    Spring1D lift_;
    LiquidGelWobble gel_;
    // Follow the pointer with the same second order spring as the desktop
    // controls. Keep the visual overscroll separate from the model value.
    Spring1D glide_, edge_{0,.16f,.74f};
    bool tracking_ = false;

  protected:
    // Integrate fast springs in display-sized steps after a dropped frame.
    static void advanceSpring(Spring1D& spring, float seconds) {
        float dt = std::min(seconds,.1f);
        int n = std::max(1,int(std::ceil(dt*60.f)));
        for (int i=0;i<n;++i) spring.step(dt/n);
    }
    enum class Edit { Assign, Key, Begin, Drag, End, Cancel };
    void settle(Edit, T, bool&, bool&) {}
    float dragPosition(float target) const { return target; }
    float overrun() const { return 0; }
    float lift() const { return animated ? clampf(lift_.value,0,1) : float(state_.pressed); }
    float wobble() const { return gel_.wobble.value; }
    float edgeOffset() const { return tracking_ ? edge_.value : 0; }
    bool acceptsAlt() const { return false; }
    float axis(const InputEvent& e) const { return e.x; }
    bool commits() const { return true; }

  private:
    void update(T next, Edit edit, std::optional<bool> explicitMotion = {}) {
        auto old = value();
        current_ = control().normalize(next);
        float target = float(current_);
        if (edit == Edit::Drag) target = control().dragPosition(target);
        if (edit == Edit::Key || edit == Edit::Assign) tracking_ = false;
        if (tracking_) {
            if (edit == Edit::Begin) target = control().dragPosition(target);
            glide_.target = target;
            edge_.target = edit == Edit::Drag ? control().overrun() : 0;
            if constexpr (std::is_same_v<Config, SliderConfig>) {
                if (control().snaps() && current_!=old && edit==Edit::Drag) gel_.tickPop();
            }
        }
        bool animate = !tracking_ && explicitMotion.value_or(animated) &&
                       (edit == Edit::Assign || edit == Edit::Key || edit == Edit::End);
        if (!animate) {
            position_.snap(target);
            animatingAssignment_ = false;
        } else if (current_ != old || (edit == Edit::End && position_.value() != target)) {
            position_.animateTo(target, transition.value_or(Playback{
                config.spring.response, Animation::spring(1, config.spring.damping)}));
            animatingAssignment_ = !animated && position_.running();
        }
        if constexpr (std::is_same_v<Config, SwitchConfig>) {
            if (edit == Edit::Assign || edit == Edit::Key) control().fading_ = false;
            if (tracking_ && edit == Edit::Begin && !control().fading_) {
                control().trackTint_.snap(glide_.value);
                control().fading_ = true;
            }
        }
        if (edit == Edit::Assign) return;
        // Copy everything before dispatch. A callback may remove the control.
        auto result = current_;
        auto editing = onEditingChanged;
        auto changed = onChange;
        auto committed = onCommit;
        bool commit = edit == Edit::Key || (edit == Edit::End && control().commits());
        bool notify = continuous || edit == Edit::Key ? result != old : commit && result != original_;
        control().settle(edit, result, notify, commit);
        std::function<void()> action;
        if constexpr (requires { control().segmentAction(result); })
            if (commit) action = control().segmentAction(result);
        if (edit == Edit::Begin && editing) editing(true);
        if (notify && changed) changed(result);
        if (commit && committed) committed(result);
        if (action) action();
        if ((edit == Edit::End || edit == Edit::Cancel) && editing) editing(false);
    }
    void cancel() {
        state_.hovered = false;
        if (std::exchange(state_.pressed, false)) update(original_, Edit::Cancel);
    }

  protected:
    ControlState state_;
    float pointerX_ = 0, downX_ = 0;
    float position() const {
        if (tracking_) return glide_.value;
        return state_.pressed || ((animated || animatingAssignment_) && position_.running()) ? position_.value() : float(value());
    }
    Rect scaled(Rect r) const {
        float scale = state_.pressed ? config.spring.pressScale : state_.hovered ? config.spring.hoverScale : 1;
        return r.inset(r.w * (1 - scale) / 2, r.h * (1 - scale) / 2);
    }
    Vec4 ink(Vec4 c) const {
        if (!state_.enabled) c.w *= .42f;
        return c;
    }
    void finish(const ElementContext& c, DrawList& out, Rect r) const {
        if (drawLabel) drawLabel(c, out, r, state());
        if (c.showButtonFocusRings && showsFocusRing && state_.focused && c.windowActive)
            drawFocusRing(c, out, r.inset(-2));
    }
    void knob(const ElementContext& c, DrawList& out, Rect track, float x, float w, float h,
              Vec4 color, bool wobble, bool vertical = false) const {
        float t = lift();
        w = lerpf(w, config.lensWidth, t);
        h = lerpf(h, config.lensHeight, t);
        Rect r = scaled(vertical ? Rect{track.center().x - h / 2, x - w / 2, h, w}
                                 : Rect{x - w / 2, track.center().y - h / 2, w, h});
        if (r.w <= 0 || r.h <= 0) return;
        if (drawThumb) return drawThumb(c, out, r, state());
        if (crystalTracking) {
            // The opaque knob has to be back inside the rail when the
            // glass recedes, even if the pointer was pulled far past it.
            float edge = edgeOffset();
            if constexpr (std::is_same_v<Config,SwitchConfig>) edge *= t;
            if (vertical) r.y -= edge;
            else r.x += edge;
            float stretch = wobble ? gel_.wobble.value : 0;
            if constexpr (std::is_same_v<Config,SliderConfig>) {
                // A fast collision flattens the lens briefly. Holding at
                // the limit restores its resting proportions.
                float impact=clampf(edge_.velocity*edge/1500.f,0,1);
                stretch=stretch*.32f-.16f*impact;
            }
            return paintCrystalThumb(c,out,r,t,stretch,
                                     std::is_same_v<Config,SwitchConfig>,{},overlay,ink(color),
                                     &config.lensGlass,vertical);
        }
        if (t > .02f) {
            const auto& style = config.lensGlass;
            auto variant = style.variant.value_or(GlassVariant::LensKnob);
            float sx = 1 + (wobble ? clampf(gel_.wobble.value, -.16f, .24f) * t : 0);
            float sy = 1 / std::sqrt(sx);
            if (vertical) std::swap(sx, sy);
            auto cmd = makeGlassCmd(c, r, std::min(r.h, r.w) / 2, variant, {}, {}, state_.hovered, state_.pressed,
                                    c.showButtonFocusRings && showsFocusRing && state_.focused, 1, sx, sy);
            applyGlassOverride(cmd, style, variant == GlassVariant::LensKnob && c.windowActive);
            if (cmd.lensContentScale > 0) cmd.lensSoftness = 5.f * (1-t);
            detail::fadeBubble(cmd, t);
            (overlay && std::is_same_v<Config, SliderConfig> ? out.glassTopLens : out.glassOverlay).push_back(cmd);
        }
        if (t < .96f) {
            color.w *= 1 - t;
            auto& layer = (overlay || t > .02f) ? out.uiOverlayRects : out.uiMainRects;
            layer.push_back(makeRectCmd(c, r, std::min(r.h, r.w) / 2, ink(color), {}, 0,
                                        Vec4::hex(0, .12f * color.w), 3.5f, 1.f));
        }
    }

  public:
    Config config;
    Rect frame{};
    bool overlay = false;
    bool animated = false;
    bool crystalTracking = false;
    std::optional<Playback> transition; // Otherwise use the configured spring.
    bool showsFocusRing = true;
    std::function<bool(Rect, Vec2)> hitTest;
    ControlPainter drawTrack, drawThumb, drawLabel;
    // With continuous off, value() previews the drag and onChange waits for release.
    bool continuous = !std::is_same_v<Config, SwitchConfig>;
    // Keep captured drags on the value axis. Opt out to cancel outside releases.
    bool tracksOutside = true;
    std::function<void(T)> onChange, onCommit;
    std::function<void(bool)> onEditingChanged;

    T value() const { return control().normalize(current_); }
    void setValue(T v) {
        if (state_.pressed && control().normalize(v) != value()) original_ = control().normalize(v);
        update(v, Edit::Assign);
    }
    void setValue(T v, bool animate) {
        if (state_.pressed && control().normalize(v) != value()) original_ = control().normalize(v);
        update(v, Edit::Assign, animate);
    }
    ControlState state() const {
        auto s = state_;
        s.selected = control().selected();
        return s;
    }
    void focus() { state_.focused = state_.enabled; }
    void blur() { state_.focused = false; cancel(); }
    void setEnabled(bool enabled) {
        state_.enabled = enabled;
        if (!enabled) blur();
    }
    bool needsAnimation() const {
        if (!animated) return animatingAssignment_ && position_.running();
        // Once the lens has retracted its invisible gel need not keep
        // waking the window. The next gesture starts with a fresh tracker.
        return (tracking_ && (glide_.moving() || edge_.moving())) ||
               position_.running() || lift_.moving() || lift_.target != float(state_.pressed) ||
               (state_.pressed && (std::abs(gel_.dragVelX) > .01f || gel_.wobble.moving()));
    }
    void tick(float seconds, bool reducedMotion = false) {
        if (seconds <= 0) return;
        if ((animated || animatingAssignment_) && !reducedMotion) {
            position_.tick(seconds);
            if (!position_.running()) animatingAssignment_ = false;
            if (!animated) return;
            if (tracking_) {
                advanceSpring(glide_,seconds);
                advanceSpring(edge_,seconds);
                // Large value ranges can reach float precision before
                // Spring1D's absolute settling tolerance.
                float eps = 2.e-6f * std::max(1.f,std::abs(glide_.target));
                if (std::abs(glide_.value-glide_.target)<eps && std::abs(glide_.velocity)<eps*100)
                    glide_.snap(glide_.target);
                if (!state_.pressed && !glide_.moving() && !edge_.moving()) tracking_=false;
            }
            if constexpr (std::is_same_v<Config, SwitchConfig>) {
                if (crystalTracking) {
                    // A tap may begin and end between display frames. Let it
                    // lift during travel, but retract a drag on finger-up.
                    bool rising = state_.pressed || (tracking_ && !control().dragged_ &&
                        std::abs(glide_.target-glide_.value) > .48f);
                    lift_.target = rising;
                    lift_.response = rising ? .195f : .30f;
                    lift_.dampingRatio = rising ? .78f : .86f;
                    advanceSpring(lift_,seconds);
                } else stepLensBubbleSpring(lift_,state_.pressed || position_.running(),seconds);
            } else stepLensBubbleSpring(lift_,state_.pressed,seconds);
            gel_.step(seconds, pointerX_, state_.pressed, state_.pressed);
        } else {
            animatingAssignment_ = false;
            if (!state_.pressed) position_.snap(float(value()));
            glide_.snap(glide_.target);
            edge_.snap(0);
            if (!state_.pressed) tracking_=false;
            lift_.snap(state_.pressed);
            gel_.reset();
        }
    }
    bool input(const InputEvent& e) {
        using E = InputEvent;
        if (!state_.enabled) return false;
        bool held = state_.pressed;
        if (e.type == E::FocusLost || e.type == E::Cancel ||
            (held && e.type == E::KeyDown && e.keyCode == KeyCode::Escape)) {
            if (e.type == E::FocusLost) state_.focused = false;
            cancel();
            return held;
        }
        if (e.type == E::KeyDown) {
            if (held || !state_.focused || e.cmd || e.ctrl || (e.alt && !control().acceptsAlt())) return false;
            auto next = control().key(e);
            if (!next) return false;
            update(*next, Edit::Key);
            return true;
        }
        if (e.type == E::PointerLeave) { state_.hovered = false; return held; }
        if (e.type != E::MouseDown && e.type != E::MouseMove && e.type != E::MouseUp) return false;
        Rect r = control().bounds();
        pointerX_ = control().axis(e);
        state_.hovered = r.w > 0 && r.h > 0 && (hitTest ? hitTest(r, {e.x,e.y}) : r.contains({e.x,e.y}));
        bool begin = e.type == E::MouseDown, end = e.type == E::MouseUp;
        if (begin) {
            if (held) return true;
            if (!state_.hovered || !control().accepts(e.x)) { blur(); return false; }
            original_ = value();
            downX_ = pointerX_;
            focus();
            gel_.reset();
            if (crystalTracking && animated) {
                glide_ = Spring1D(position(),config.spring.response,config.spring.damping);
                tracking_ = true;
                edge_.snap(0);
                if constexpr (std::is_same_v<Config, SwitchConfig>) {
                    // Overscroll should never outrun the knob on a reversal.
                    edge_.response=glide_.response;
                    edge_.dampingRatio=glide_.dampingRatio;
                }
                gel_.step(1.f/60,pointerX_,true,true);
            }
        } else if (!held) return false;
        if (end && !state_.hovered && !tracksOutside) {
            cancel();
            return true;
        }
        state_.pressed = !end;
        update(control().pointer(e, original_), begin ? Edit::Begin : end ? Edit::End : Edit::Drag);
        return true;
    }
};

inline int arrowDirection(uint32_t key) {
    if (key == KeyCode::RightArrow || key == KeyCode::UpArrow) return 1;
    if (key == KeyCode::LeftArrow || key == KeyCode::DownArrow) return -1;
    return 0;
}

} // namespace detail

class Slider : public detail::ValueControl<Slider, float, SliderConfig> {
    friend class detail::ValueControl<Slider, float, SliderConfig>;
    Spring1D minimumPulse_{0,.27f,.53f}, maximumPulse_{0,.27f,.53f};
    float low_ = 0, high_ = 1, step_ = 0, grab_ = 0;
    bool accepts(float) const { return enabledHigh() > enabledLow(); }
    bool acceptsAlt() const { return altIncrement > 0; }
    bool selected() const { return false; }
    float enabledLow() const {
        return trackConfiguration && trackConfiguration->enabledRange ?
            clampf(trackConfiguration->enabledRange->first, low_, high_) : low_;
    }
    float enabledHigh() const {
        return trackConfiguration && trackConfiguration->enabledRange ?
            clampf(trackConfiguration->enabledRange->second, enabledLow(), high_) : high_;
    }
    bool snaps() const {
        return trackConfiguration ? trackConfiguration->allowsTickValuesOnly : snapToTicks;
    }
    float normalize(float x) const {
        if (snaps() && tickCount() > 0) return closestTickValue(x);
        if (x <= enabledLow()) return enabledLow();
        if (x >= enabledHigh()) return enabledHigh();
        if (step_ > 0) x = low_ + std::round((x - low_) / step_) * step_;
        return clampf(x, enabledLow(), enabledHigh());
    }
    float imageSpace(bool minimum) const {
        const auto& image = minimum ? minimumValueImage : maximumValueImage;
        return image.empty() ? 0.f : std::min(std::max(0.f, imageSize + imagePadding),
                                             std::max(0.f, vertical ? frame.h : frame.w) * .4f);
    }
    float length() const { return (vertical ? frame.h : frame.w) - imageSpace(true) - imageSpace(false); }
    float axis(const InputEvent& e) const {
        return (vertical ? frame.bottom() - e.y : rightToLeft ? frame.right() - e.x : e.x - frame.x) - imageSpace(true);
    }
    float half() const {
        return sliderStyle == Style::Thumbless ? 0 : clampf(config.thumbWidth / 2, 0, length() / 2);
    }
    float center(float v) const {
        float t = high_ > low_ ? clampf((v - low_) / (high_ - low_), 0, 1) : 0;
        return lerpf(half(), length() - half(), t);
    }
    float screen(float offset) const {
        offset += imageSpace(true);
        return vertical ? frame.bottom() - offset : rightToLeft ? frame.right() - offset : frame.x + offset;
    }
    float overrun() const {
        if (sliderStyle==Style::Thumbless) return 0;
        float p = pointerX_-grab_;
        float extra = p-clampf(p,center(enabledLow()),center(enabledHigh()));
        float pull = GlassInteractionState::resisted(extra*.42f,14.f);
        return !vertical && rightToLeft ? -pull : pull;
    }
    float pointer(const InputEvent& e, float original) {
        if (e.type == InputEvent::MouseDown) {
            grab_ = axis(e) - center(original);
            if (std::abs(grab_) > half()) grab_ = 0;
        }
        float pad = length() > 2 * half() ? half() : 0;
        float t = (axis(e) - grab_ - pad) / std::max(.001f, length() - 2 * pad);
        // Screen-to-local conversion can leave a few ULPs at a limit,
        // especially after grabbing a thumb with a fractional centre.
        if (crystalTracking && t<=1.e-6f) return low_;
        if (crystalTracking && t>=1-1.e-6f) return high_;
        return lerpf(low_, high_, clampf(t, 0, 1));
    }
    std::optional<float> key(const InputEvent& e) const {
        if (e.keyCode == KeyCode::Home) return low_;
        if (e.keyCode == KeyCode::End) return high_;
        int dir = detail::arrowDirection(e.keyCode);
        if (!dir) return {};
        if (!vertical && rightToLeft && (e.keyCode == KeyCode::LeftArrow || e.keyCode == KeyCode::RightArrow))
            dir = -dir;
        if (e.alt) return value() + dir * altIncrement;
        if (snaps() && trackConfiguration && tickCount()) {
            float v = value(), next = v;
            for (const auto& tick : trackConfiguration->ticks) {
                if (tick.position < enabledLow() || tick.position > enabledHigh()) continue;
                if ((tick.position - v)*dir > 0 && (next == v || (tick.position - next)*dir < 0))
                    next = tick.position;
            }
            return next;
        }
        if (!trackConfiguration && snapToTicks && ticks > 1) return value() + dir * (high_ - low_) / (ticks - 1);
        if (step_ > 0 && dir < 0 && value() == high_)
            return low_ + (std::ceil((high_ - low_) / step_) - 1) * step_;
        return value() + dir * (step_ > 0 ? step_ : (high_ - low_) / 100);
    }

  public:
    bool needsAnimation() const {
        return ValueControl::needsAnimation() || minimumPulse_.moving() || maximumPulse_.moving();
    }
    void tick(float seconds,bool reducedMotion=false) {
        ValueControl::tick(seconds,reducedMotion);
        if (!crystalTracking || !animated || reducedMotion || sliderStyle==Style::Thumbless) {
            minimumPulse_.snap(0);
            maximumPulse_.snap(0);
            return;
        }
        // Contact begins at the actual limit, before any elastic overtravel.
        bool held=state_.pressed && high_>low_;
        minimumPulse_.target=held && value()<=low_ && !minimumValueImage.empty();
        maximumPulse_.target=held && value()>=high_ && !maximumValueImage.empty();
        if (seconds>0) {
            advanceSpring(minimumPulse_,seconds);
            advanceSpring(maximumPulse_,seconds);
        }
    }
    enum class Style { Default, Thumbless };
    Style sliderStyle = Style::Default;
    bool rightToLeft = false;
    std::string minimumValueImage, maximumValueImage;
    std::optional<Vec4> minimumValueImageTintColor, maximumValueImageTintColor;
    float imageSize = 17, imagePadding = 8;
    struct TrackConfiguration {
        struct Tick {
            float position;
            std::string title, image;
        };
        bool allowsTickValuesOnly = true;
        float neutralValue = 0;
        std::optional<std::pair<float,float>> enabledRange;
        std::vector<Tick> ticks;
        static TrackConfiguration evenlySpaced(int count, float low = 0, float high = 1) {
            TrackConfiguration result;
            for (int i = 0; i < count; ++i)
                result.ticks.push_back({lerpf(low, high, count == 1 ? .5f : float(i)/(count-1)), {}, {}});
            return result;
        }
    };
    // Positions, the neutral point and enabled endpoints are in the same units as value().
    std::optional<TrackConfiguration> trackConfiguration;
    std::function<void(const ElementContext&, DrawList&, Rect, ControlState, int)> drawTick;
    int tickCount() const { return trackConfiguration ? int(trackConfiguration->ticks.size()) : ticks; }
    Rect trackRect() const {
        Rect r = bounds();
        float h = std::max(0.f, config.trackHeight);
        if (sliderStyle == Style::Thumbless && state_.pressed) h *= 1.65f;
        float start = std::min(screen(0), screen(length()));
        return vertical ? Rect{r.center().x - h / 2, start, h, length()}
                        : Rect{start, r.center().y - h / 2, length(), h};
    }
    Rect thumbRect(float value) const {
        if (sliderStyle == Style::Thumbless) return {};
        auto track = trackRect();
        float x = screen(center(value)), w = config.thumbWidth, h = config.thumbHeight;
        return vertical ? Rect{track.center().x - h/2, x - w/2, h, w}
                        : Rect{x - w/2, track.center().y - h/2, w, h};
    }
    Rect valueImageRect(bool minimum) const {
        if (imageSpace(minimum) <= 0) return {};
        auto r = bounds();
        float d = std::min(std::max(0.f, imageSize), imageSpace(minimum));
        if (vertical) return {r.center().x - d/2, minimum ? r.bottom() - d : r.y, d, d};
        return {minimum != rightToLeft ? r.x : r.right() - d, r.center().y - d/2, d, d};
    }
    enum class TickPosition { Before, After }; // Above/below, or left/right for vertical tracks.
    TickPosition tickPosition = TickPosition::After;
    int ticks = 0;
    bool vertical = false, snapToTicks = false;
    float altIncrement = 0;
    std::optional<float> neutralValue;
    float minimum() const { return low_; }
    float maximum() const { return high_; }
    float tickValue(int i) const {
        if (trackConfiguration) {
            if (i < 0 || i >= tickCount()) return low_;
            return clampf(trackConfiguration->ticks[i].position, low_, high_);
        }
        if (ticks <= 0) return low_;
        return lerpf(low_, high_, ticks == 1 ? .5f : clampf(float(i) / (ticks - 1), 0, 1));
    }
    float closestTickValue(float v) const {
        if (trackConfiguration) {
            float closest = clampf(v, enabledLow(), enabledHigh()), distance = INFINITY;
            for (const auto& tick : trackConfiguration->ticks) {
                if (tick.position < enabledLow() || tick.position > enabledHigh()) continue;
                float d = std::abs(tick.position - v);
                if (d < distance || (d == distance && tick.position > closest)) {
                    closest = tick.position;
                    distance = d;
                }
            }
            return closest;
        }
        if (ticks <= 0 || high_ <= low_) return clampf(v, low_, high_);
        float t = clampf((v - low_) / (high_ - low_), 0, 1);
        return tickValue(int(std::round(t * (ticks - 1))));
    }
    Rect tickRect(int i) const {
        if (i < 0 || i >= tickCount()) return {};
        auto track = trackRect();
        float x = screen(center(tickValue(i)));
        bool before = tickPosition == TickPosition::Before;
        if (vertical) return {before ? track.x - 9 : track.right() + 4, x - 1, 5, 2};
        return {x - 1, before ? track.y - 9 : track.bottom() + 4, 2, 5};
    }
    int tickAt(Vec2 point) const {
        for (int i = 0; i < tickCount(); ++i)
            if (tickRect(i).contains(point)) return i;
        return -1;
    }
    void setRange(float min, float max, float step = 0) {
        float old = value();
        low_ = min;
        high_ = std::max(min, max);
        step_ = std::max(0.f, step);
        setValue(old);
    }
    Rect bounds() const {
        float size = std::max(config.thumbHeight, config.trackHeight);
        if (vertical) return {frame.x, frame.y, frame.w > 0 ? frame.w : size, frame.h};
        return {frame.x, frame.y, frame.w, frame.h > 0 ? frame.h : size};
    }
    void draw(const ElementContext& c, DrawList& out) const {
        auto r = bounds();
        if (r.w <= 0 || r.h <= 0) return;
        auto theme = themeFor(c);
        Rect track = trackRect();
        float displayed = clampf(position(), enabledLow(), enabledHigh());
        float x = screen(center(displayed));
        // Stretch the painted rail without changing layout or pointer mapping.
        float lowEnd=screen(0), highEnd=screen(length());
        float lowPull=0, highPull=0;
        bool elastic=crystalTracking && sliderStyle!=Style::Thumbless && !drawTrack && !drawThumb;
        if (elastic) {
            float pull=edgeOffset()*(vertical ? -.87f : .87f);
            float direction=highEnd>=lowEnd ? 1.f : -1.f;
            if (pull*direction<0 && enabledLow()==low_) lowPull=pull;
            if (pull*direction>0 && enabledHigh()==high_) highPull=pull;
            lowEnd+=lowPull;
            highEnd+=highPull;
            float inset=.19f*config.trackHeight*clampf(std::abs(lowPull+highPull)/11.f,0,1);
            track=vertical ? track.inset(inset,0) : track.inset(0,inset);
            if (vertical) {
                track.y=std::min(lowEnd,highEnd);
                track.h=std::abs(highEnd-lowEnd);
            } else {
                track.x=std::min(lowEnd,highEnd);
                track.w=std::abs(highEnd-lowEnd);
            }
        }
        auto& rects = overlay ? out.uiOverlayRects : out.uiMainRects;
        for (bool minimum : {true,false}) {
            auto slot = valueImageRect(minimum);
            float pulse=minimum ? minimumPulse_.value : maximumPulse_.value;
            float shift=(minimum ? lowPull : highPull)*.17f;
            if (vertical) slot.y+=shift;
            else slot.x+=shift;
            if (slot.w > 0) putTextCmd(c, out, minimum ? minimumValueImage : maximumValueImage,
                slot.center().x, slot.center().y, slot.w, FontWeight::Regular,
                ink((minimum ? minimumValueImageTintColor : maximumValueImageTintColor).value_or(theme.textSecondary)),
                1, overlay ? 2 : 1, {}, 1+.22f*pulse);
        }
        if (drawTrack) drawTrack(c, out, track, state());
        else {
            float radius = resolveCornerRadius(config.trackRadius, std::min(track.w, track.h));
            auto bg = config.trackColor.value_or(toolbarInk(c, c.darkMode ? .16f : .12f));
            rects.push_back(makeRectCmd(c, track, radius, ink(bg)));
            auto neutral = trackConfiguration ? std::optional<float>(trackConfiguration->neutralValue) : neutralValue;
            float start = neutral ? screen(center(*neutral)) : lowEnd;
            if (neutral || displayed > low_) {
                float end = !neutral && displayed >= high_ ? highEnd : x;
                // Carry the fill through the rounded cap over the last few
                // points of travel, avoiding a half-thumb jump at either end.
                if (elastic && !neutral && high_>low_) {
                    float reach=std::min(9.f,(length()-2*half())*.25f);
                    if (reach>0) {
                        auto weight=[&](float v) {
                            float t=clampf(1-std::abs(screen(center(v))-x)/reach,0,1);
                            return t*t*(3-2*t);
                        };
                        end=lerpf(end,lowEnd,weight(low_));
                        end=lerpf(end,highEnd,weight(high_));
                    }
                }
                float first = std::min(start, end), span = std::abs(end - start);
                Rect fill = vertical ? Rect{track.x, first, track.w, span} : Rect{first, track.y, span, track.h};
                if (span > 0) rects.push_back(makeRectCmd(c, fill, radius,
                    ink(config.fillColor.value_or(theme.accentBlue))));
            }
            if (trackConfiguration && trackConfiguration->enabledRange) {
                for (auto [from,to] : {std::pair{0.f, enabledLow() > low_ ? center(enabledLow()) : 0.f},
                                      std::pair{enabledHigh() < high_ ? center(enabledHigh()) : length(), length()}}) {
                    if (to <= from) continue;
                    float p = std::min(screen(from), screen(to));
                    Rect disabled = vertical ? Rect{track.x,p,track.w,to-from} : Rect{p,track.y,to-from,track.h};
                    rects.push_back(makeRectCmd(c, disabled, radius, toolbarInk(c,.16f)));
                }
            }
            for (int i = 0; i < tickCount(); ++i) {
                auto s = state();
                s.enabled &= tickValue(i) >= enabledLow() && tickValue(i) <= enabledHigh();
                auto mark = tickRect(i);
                float t=high_>low_ ? (tickValue(i)-low_)/(high_-low_) : 0;
                float shift=.48f*lerpf(lowPull,highPull,t);
                if (vertical) mark.y+=shift;
                else mark.x+=shift;
                if (drawTick) { drawTick(c, out, mark, s, i); continue; }
                auto color = config.tickColor.value_or(theme.textSecondary);
                if (!s.enabled) color.w *= .42f;
                rects.push_back(makeRectCmd(c, mark, 1, trackConfiguration ? color : ink(config.tickColor.value_or(theme.separator))));
                if (!trackConfiguration) continue;
                const auto& tick = trackConfiguration->ticks[i];
                float side = tickPosition == TickPosition::Before ? -1.f : 1.f;
                auto p = mark.center() + (vertical ? Vec2{side*11,0} : Vec2{0,side*11});
                if (!tick.image.empty()) putTextCmd(c, out, tick.image, p.x, p.y, 12, FontWeight::Regular,
                                                   color, 1, overlay ? 2 : 1);
                if (!tick.title.empty()) {
                    if (!tick.image.empty()) p = p + (vertical ? Vec2{side*13,0} : Vec2{0,side*13});
                    putTextCmd(c, out, tick.title, p.x, p.y, 11, FontWeight::Regular,
                               color, vertical ? (side < 0 ? 2 : 0) : 1, overlay ? 2 : 1);
                }
            }
        }
        if (sliderStyle != Style::Thumbless)
            knob(c, out, track, x, config.thumbWidth, config.thumbHeight,
                 config.thumbColor.value_or(Vec4::hex(0xffffff)), config.enableGelWobble, vertical);
        finish(c, out, r);
    }
};

class Switch : public detail::ValueControl<Switch, bool, SwitchConfig> {
    friend class detail::ValueControl<Switch, bool, SwitchConfig>;
    bool accepts(float) const { return true; }
    bool commits() const { return dragged_ || state_.hovered; }
    bool selected() const { return value(); }
    bool normalize(bool x) const { return x; }
    bool dragged_ = false;
    bool fading_ = false;
    Spring1D trackTint_{0,.50f,.95f};
    float thumbPad(Rect r) const { return std::min(r.w / 2, config.knobWidth / 2 + 2); }
    float dragPosition(float target) const {
        if (!dragged_) return target;
        const auto r = bounds();
        const float pad = thumbPad(r), travel = r.w - 2 * pad;
        return travel > 0 ? clampf((pointerX_ - r.x - pad) / travel, 0, 1) : target;
    }
    float overrun() const {
        if (!dragged_) return 0;
        auto r=bounds();
        float pad=thumbPad(r);
        float extra=pointerX_-clampf(pointerX_,r.x+pad,r.right()-pad);
        return GlassInteractionState::resisted(extra*.55f,10.f);
    }
    bool pointer(const InputEvent& e, bool original) {
        if (e.type == InputEvent::MouseDown) dragged_ = false;
        if (std::abs(e.x - downX_) > 3) dragged_ = true;
        if (dragged_) return e.x >= bounds().center().x;
        return e.type == InputEvent::MouseUp && state_.hovered ? !original : original;
    }
    std::optional<bool> key(const InputEvent& e) const {
        if (e.ch == ' ' || e.keyCode == KeyCode::Return || e.keyCode == KeyCode::KeypadEnter) return !value();
        int dir = detail::arrowDirection(e.keyCode);
        if (dir) return dir > 0;
        return {};
    }

  public:
    bool needsAnimation() const {
        return ValueControl::needsAnimation() || (fading_ && trackTint_.moving());
    }
    void tick(float seconds, bool reducedMotion = false) {
        ValueControl::tick(seconds,reducedMotion);
        if (!fading_ || seconds<=0) return;
        if (reducedMotion || !animated || !crystalTracking) {
            fading_=false;
            return;
        }
        // A held switch keeps its previous colour through the middle.
        // On release or cancellation, fade to the committed model value.
        float t=position();
        if (!state_.pressed) trackTint_.target=float(value());
        else if (t>.76f) trackTint_.target=1;
        else if (t<.22f) trackTint_.target=0;
        advanceSpring(trackTint_,seconds);
        if (!state_.pressed && !trackTint_.moving() && t==float(value())) fading_=false;
    }
    Rect bounds() const {
        return {frame.x, frame.y, frame.w > 0 ? frame.w : config.trackWidth,
                frame.h > 0 ? frame.h : config.trackHeight};
    }
    void draw(const ElementContext& c, DrawList& out) const {
        Rect r = bounds();
        if (r.w <= 0 || r.h <= 0) return;
        float t = clampf(position(), 0, 1);
        auto theme = themeFor(c);
        auto color = detail::switchTrackColor(config.offTrackColor.value_or(theme.controlOffIdle),
                                              config.onTrackColor.value_or(theme.systemGreen),
                                              fading_ ? trackTint_.value : t);
        auto& rects = overlay ? out.uiOverlayRects : out.uiMainRects;
        if (drawTrack) drawTrack(c, out, r, state());
        else rects.push_back(makeRectCmd(c, r, resolveCornerRadius(config.trackRadius, r.h), ink(color)));
        float labelAlpha=crystalTracking ? clampf(1.f-1.6f*lift(),0,1) : 1;
        if (config.showOnOffLabels && labelAlpha>0) {
            if (t > 0.15f) {
                const float barH = std::max(6.f, r.h * 0.38f);
                const float barX = r.x + std::max(7.f, (r.w - config.knobWidth) * 0.45f);
                rects.push_back(makeRectCmd(
                    c, {barX - 0.75f, r.center().y - barH * 0.5f, 1.5f, barH}, 0.75f,
                    Vec4::rgba(1.f, 1.f, 1.f, 0.85f * t * labelAlpha)));
            }
            if (t < 0.85f) {
                const float ringD = std::max(6.f, r.h * 0.36f);
                const float ringX = r.right() - std::max(7.f, (r.w - config.knobWidth) * 0.45f);
                rects.push_back(makeRectCmd(
                    c, {ringX - ringD * 0.5f, r.center().y - ringD * 0.5f, ringD, ringD}, ringD * 0.5f,
                    {}, Vec4::rgba(c.darkMode ? 1.f : 0.f, c.darkMode ? 1.f : 0.f, c.darkMode ? 1.f : 0.f,
                                   (c.darkMode ? 0.42f : 0.28f) * (1.f - t) * labelAlpha), 1.35f));
            }
        }
        float pad = thumbPad(r);
        knob(c, out, r, lerpf(r.x + pad, r.right() - pad, t), config.knobWidth, config.knobHeight,
             config.knobColor.value_or(Vec4::hex(0xffffff)), true);
        finish(c, out, r);
    }
};

class SegmentedControl : public detail::ValueControl<SegmentedControl, int, SegmentedControlConfig> {
    friend class detail::ValueControl<SegmentedControl, int, SegmentedControlConfig>;
  public:
    enum class TrackingMode { SelectOne, SelectAny, Momentary };
    enum class Distribution { FillEqually, Fit, Fill, FillProportionally };
    enum class Alignment { Leading, Center, Trailing };
    TrackingMode trackingMode = TrackingMode::SelectOne;
    bool allowsEmptySelection = false;
    Distribution distribution = Distribution::FillEqually;
    std::vector<std::string> labels;
    // Return the intrinsic width in points, including padding, for non-equal layouts.
    std::function<float(size_t)> measureSegment;
    std::function<void(const ElementContext&, DrawList&, Rect, ControlState, int)> drawSegment;

  private:
    struct Segment {
        float width = 0;
        bool enabled = true, selected = false;
        int tag = 0;
        Alignment alignment = Alignment::Center;
        Vec2 contentOffset{};
        std::string image;
        std::function<void()> action;
    };
    std::vector<Segment> options_;
    const Segment& option(size_t i) const {
        static const Segment defaults;
        return i < options_.size() ? options_[i] : defaults;
    }
    Segment& edit(size_t i) {
        options_.resize(labels.size());
        return options_[i];
    }
    int normalize(int x) const {
        return labels.empty() || (allowsEmptySelection && x < 0) ? -1 : std::min(int(labels.size())-1, std::max(0,x));
    }
    bool selected() const {
        for (size_t i = 0; i < labels.size(); ++i)
            if (isSegmentSelected(i)) return true;
        return false;
    }
    // Fixed widths reserve space first. Compress overfull groups proportionally.
    std::vector<Rect> layout() const {
        Rect r = bounds();
        std::vector<Rect> slots(labels.size());
        float fixed = 0, natural = 0;
        size_t flexible = 0;
        for (size_t i = 0; i < labels.size(); ++i) {
            if (option(i).width > 0) {
                fixed += option(i).width;
                continue;
            }
            ++flexible;
            float w = 1;
            if (distribution != Distribution::FillEqually)
                w = measureSegment ? measureSegment(i) : 16.f + 7.f * labels[i].size();
            natural += slots[i].w = std::max(0.f, w);
        }
        float free = std::max(0.f, r.w - fixed);
        float x = r.x;
        for (size_t i = 0; i < slots.size(); ++i) {
            float w = option(i).width;
            if (w > 0) {
                if (fixed > r.w) w *= std::max(0.f, r.w) / fixed;
            } else if (distribution == Distribution::FillEqually || natural == 0)
                w = free / flexible;
            else if (distribution == Distribution::FillProportionally || natural > free)
                w = slots[i].w * free / natural;
            else
                w = slots[i].w + (distribution == Distribution::Fill ? (free - natural) / flexible : 0);
            slots[i] = {x, r.y, w, r.h};
            x += w;
        }
        return slots;
    }
    static int hit(const std::vector<Rect>& slots, float x, bool clampToEnds = false) {
        int last = -1;
        for (size_t i = 0; i < slots.size(); ++i) {
            if (slots[i].w <= 0) continue;
            if (!clampToEnds && x < slots[i].x) return -1;
            if (x < slots[i].right()) return int(i);
            last = int(i);
        }
        // A fixed-width layout can compress the trailing flexible slots to zero.
        return last >= 0 && (clampToEnds || x == slots[last].right()) ? last : -1;
    }
    int candidate_ = -1;
    bool navigating_ = false;
    bool dragging_ = false;
    bool accepts(float x) const { return isSegmentEnabled(hit(layout(), x)); }
    bool commits() const { return candidate_ >= 0; }
    float dragPosition(float target) const {
        if (!crystalTracking || trackingMode!=TrackingMode::SelectOne || !dragging_ || candidate_<0)
            return target;
        auto slots=layout();
        for (size_t i=1;i<slots.size();++i) {
            float a=slots[i-1].center().x, b=slots[i].center().x;
            if (b>a && pointerX_<=b) return float(i-1)+clampf((pointerX_-a)/(b-a),0,1);
        }
        return float(slots.size()-1);
    }
    int pointer(const InputEvent& e, int original) {
        if (e.type == InputEvent::MouseDown || !tracksOutside || trackingMode != TrackingMode::SelectOne)
            dragging_ = false;
        else if (std::abs(e.x - downX_) > 3) dragging_ = true;
        candidate_ = state_.hovered || dragging_ ? hit(layout(), e.x, dragging_) : -1;
        if (!isSegmentEnabled(candidate_)) candidate_ = -1;
        return candidate_ >= 0 ? candidate_ : original;
    }
    // In SelectAny and Momentary, value() is the keyboard cursor. Only activate
    // on an enabled release or Space/Return. Repeated activations are significant.
    void settle(Edit phase, int i, bool& notify, bool& commit) {
        if (trackingMode == TrackingMode::SelectOne) return;
        if (phase == Edit::Key && navigating_) commit = false;
        notify = commit;
        if (commit && trackingMode == TrackingMode::SelectAny) edit(i).selected = !option(i).selected;
    }
    std::optional<int> key(const InputEvent& e) {
        int dir = detail::arrowDirection(e.keyCode), i = value();
        navigating_ = false;
        if (e.ch == ' ' || e.keyCode == KeyCode::Return || e.keyCode == KeyCode::KeypadEnter) {
            if (isSegmentEnabled(i)) return i;
            return {};
        }
        if (e.keyCode == KeyCode::Home) { dir = 1; i = -1; }
        if (e.keyCode == KeyCode::End) { dir = -1; i = int(labels.size()); }
        if (!dir) return {};
        navigating_ = true;
        for (i += dir; i >= 0 && i < int(labels.size()); i += dir)
            if (isSegmentEnabled(i)) return i;
        return {};
    }
    void paintThumb(const ElementContext& c, DrawList& out, Rect slot, ControlState s) const {
        if (slot.w <= 0) return;
        s.focused &= c.showButtonFocusRings && showsFocusRing;
        Rect thumb = scaled(slot.inset(std::min({2.f, slot.w / 4, slot.h / 4})));
        if (drawThumb) drawThumb(c, out, thumb, s);
        else if (crystalTracking && config.useGlassThumb && trackingMode==TrackingMode::SelectOne &&
                 config.thumbGlass.variant.value_or(GlassVariant::LensKnob)==GlassVariant::LensKnob) {
            float t=lift();
            auto color=config.activeColor.value_or(toolbarInk(c,c.darkMode?.15f:.07f));
            color.w *= 1-t;
            auto& dst=overlay ? out.uiOverlayRects : out.uiMainRects;
            if (color.w>.001f) dst.push_back(makeRectCmd(c,thumb,resolveCornerRadius(config.thumbRadius,thumb.h),ink(color)));
            detail::paintSelectionLens(c,out,thumb,{std::max(56.f,slot.w+13.5f),slot.h+9.f},t,wobble(),
                                       state_.enabled?1.f:.42f,&config.thumbGlass);
        } else if (config.useGlassThumb) {
            GlassEffect effect;
            effect.overlay = overlay;
            effect.radius = config.thumbRadius;
            effect.style = config.thumbGlass;
            if (config.activeColor) effect.style.fillColor = ink(*config.activeColor);
            if (crystalTracking) s.focused = false;
            effect.draw(c, out, thumb, s);
        } else {
            (overlay ? out.uiOverlayRects : out.uiMainRects).push_back(makeRectCmd(c, thumb, resolveCornerRadius(config.thumbRadius, thumb.h),
                                                  ink(config.activeColor.value_or(themeFor(c).accentBlue))));
        }
    }

  public:
    size_t numberOfSegments() const { return labels.size(); }
    bool insertSegment(size_t index, std::string title, std::string image = {}, std::function<void()> action = {}) {
        if (index > labels.size()) return false;
        if (state_.pressed) input(InputEvent::signal(InputEvent::Cancel));
        int selected = value();
        options_.resize(labels.size());
        Segment item;
        item.image = std::move(image);
        item.action = std::move(action);
        options_.insert(options_.begin() + index, std::move(item));
        labels.insert(labels.begin() + index, std::move(title));
        setValue(selected >= int(index) ? selected + 1 : selected, false);
        return true;
    }
    bool removeSegment(size_t index) {
        if (index >= labels.size()) return false;
        if (state_.pressed) input(InputEvent::signal(InputEvent::Cancel));
        int selected = value();
        options_.resize(labels.size());
        options_.erase(options_.begin() + index);
        labels.erase(labels.begin() + index);
        if (allowsEmptySelection && selected == int(index)) selected = -1;
        setValue(selected > int(index) ? selected - 1 : selected, false);
        return true;
    }
    void removeAllSegments() {
        if (state_.pressed) input(InputEvent::signal(InputEvent::Cancel));
        options_.clear();
        labels.clear();
        setValue(-1, false);
    }
    void setSegmentAction(size_t i, std::function<void()> action) {
        if (i < labels.size()) edit(i).action = std::move(action);
    }
    std::function<void()> segmentAction(size_t i) const { return option(i).action; }
    void setSegmentImage(size_t i, std::string image) {
        if (i < labels.size()) edit(i).image = std::move(image);
    }
    const std::string& segmentImage(size_t i) const { return option(i).image; }
    void setContentOffset(size_t i, Vec2 offset) { if (i < labels.size()) edit(i).contentOffset = offset; }
    Vec2 contentOffset(size_t i) const { return option(i).contentOffset; }
    void setSegmentEnabled(size_t i, bool active) {
        if (i >= labels.size()) return;
        edit(i).enabled = active;
        if (!active && state_.pressed && value() == int(i)) input(InputEvent::signal(InputEvent::Cancel));
    }
    bool isSegmentEnabled(size_t i) const { return i < labels.size() && option(i).enabled; }
    void setSegmentSelected(size_t i, bool active) {
        if (i >= labels.size()) return;
        if (trackingMode == TrackingMode::SelectAny) edit(i).selected = active;
        if (trackingMode == TrackingMode::SelectOne) {
            if (active) setValue(int(i));
            else if (allowsEmptySelection && value()==int(i)) setValue(-1,false);
        }
    }
    bool isSegmentSelected(size_t i) const {
        if (i >= labels.size()) return false;
        if (trackingMode == TrackingMode::SelectOne) return value() == int(i);
        bool preview = state_.pressed && state_.hovered && candidate_ == int(i);
        return trackingMode == TrackingMode::Momentary ? preview : option(i).selected != preview;
    }
    float segmentWidth(size_t i) const { return option(i).width; }
    void setSegmentWidth(size_t i, float width) {
        if (i < labels.size()) edit(i).width = std::max(0.f, width);
    }
    void setSegmentAlignment(size_t i, Alignment a) {
        if (i < labels.size()) edit(i).alignment = a;
    }
    Alignment segmentAlignment(size_t i) const { return option(i).alignment; }
    void setSegmentTag(size_t i, int tag) {
        if (i < labels.size()) edit(i).tag = tag;
    }
    int segmentTag(size_t i) const { return option(i).tag; }
    bool selectSegmentWithTag(int tag) {
        if (trackingMode == TrackingMode::Momentary) return false;
        for (size_t i = 0; i < labels.size(); ++i)
            if (isSegmentEnabled(i) && segmentTag(i) == tag) {
                setSegmentSelected(i, true);
                return true;
            }
        return false;
    }
    Rect segmentRect(size_t i) const { return i < labels.size() ? layout()[i] : Rect{}; }
    Rect bounds() const {
        return {frame.x, frame.y, frame.w, frame.h > 0 ? frame.h : config.height};
    }
    void draw(const ElementContext& c, DrawList& out) const {
        auto r = bounds();
        if (labels.empty() || r.w <= 0 || r.h <= 0) return;
        auto slots = layout();
        auto theme = themeFor(c);
        auto group = state();
        if (drawTrack) drawTrack(c, out, r, group);
        else {
            GlassEffect track;
            track.overlay = overlay;
            track.radius = config.outerRadius;
            track.style = config.trackGlass;
            if (config.trackColor) track.style.fillColor = ink(*config.trackColor);
            auto trackState=group;
            // The control draws its own focus outline. Do not outline the glass again.
            if (crystalTracking) trackState.hovered=trackState.pressed=false;
            trackState.focused &= !crystalTracking && c.showButtonFocusRings && showsFocusRing;
            track.draw(c, out, r, trackState);
            for (size_t i = 1; i < labels.size(); ++i) {
                if (isSegmentSelected(i) || isSegmentSelected(i - 1) || slots[i].w <= 0) continue;
                Rect line{slots[i].x - .5f, r.y + r.h / 4, 1, r.h / 2};
                (overlay ? out.uiOverlayRects : out.uiMainRects).push_back(
                    makeRectCmd(c, line, .5f, ink(config.separatorColor.value_or(theme.separator))));
            }
        }
        if (trackingMode == TrackingMode::SelectOne && value() >= 0) {
            float x = clampf(position(), 0, float(labels.size() - 1));
            size_t i = size_t(x);
            auto next = std::min(i + 1, slots.size() - 1);
            paintThumb(c, out, Interpolate<Rect>{}(slots[i], slots[next], x - i), group);
        }
        int hovered = hit(slots, pointerX_);
        for (int i = 0; i < int(labels.size()); ++i) {
            Rect slot = slots[i];
            if (slot.w <= 0) continue;
            auto s = group;
            s.selected = isSegmentSelected(i);
            s.enabled &= isSegmentEnabled(i);
            s.hovered &= hovered == i;
            s.pressed &= s.hovered && s.enabled;
            s.focused &= i == value();
            if (trackingMode != TrackingMode::SelectOne) {
                if (s.selected) paintThumb(c, out, slot, s);
                if (c.showButtonFocusRings && showsFocusRing && s.focused && c.windowActive)
                    drawFocusRing(c, out, slot.inset(1));
            }
            if (drawSegment) drawSegment(c, out, slot, s, i);
            else {
                auto color = s.selected ? config.activeTextColor.value_or(config.useGlassThumb ?
                    theme.textPrimary : Vec4::hex(0xffffff)) : config.textColor.value_or(theme.textPrimary);
                if (!s.enabled) color.w *= .42f;
                auto a = segmentAlignment(i);
                float pad = std::min(8.f, slot.w / 2);
                float x = a == Alignment::Leading ? slot.x + pad :
                          a == Alignment::Trailing ? slot.right() - pad : slot.center().x;
                auto offset = contentOffset(i);
                const auto& image = segmentImage(i);
                putTextCmd(c, out, image.empty() ? labels[i] : image, x + offset.x, slot.center().y + offset.y,
                           image.empty() ? 12.5f : 16.f, FontWeight::Medium,
                           color, int(a), overlay ? 2 : 1, {slot.x, slot.y, slot.w, slot.h});
            }
        }
        if (trackingMode == TrackingMode::SelectOne) finish(c, out, r);
        else if (drawLabel) drawLabel(c, out, r, group);
    }
};
} // namespace lg
