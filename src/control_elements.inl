// Included by elements.hpp
#pragma once
namespace lg {

using ControlPainter = std::function<void(const ElementContext&, DrawList&, Rect, ControlState)>;

// The material and its content are independent. Identity skips the surface
// while retaining the same bounds, input state and content.
struct GlassEffect {
    GlassStyleOverride style;
    bool identity = false;
    bool overlay = false;
    Vec4 clip{};
    float radius = -1;
    ControlPainter content;

    void draw(const ElementContext& ctx, DrawList& out, Rect r, ControlState state = {}) const {
        if (r.w <= 0 || r.h <= 0) return;
        if (!identity) {
            auto cmd = material(ctx, r, state);
            (overlay ? out.glassOverlay : out.glassMain).push_back(cmd);
        }
        if (content) content(ctx, out, r, state);
    }

    // One material per union. Beyond the shader limit, start a new union
    // so that no content disappears. Separate unions cannot bridge.
    void drawGroup(const ElementContext& ctx, DrawList& out, const std::vector<Rect>& frames,
                   float spacing, ControlState state = {}) const {
        auto& layer = overlay ? out.glassOverlay : out.glassMain;
        if (!identity) {
            unsigned count = 0;
            for (auto r : frames) {
                if (r.w <= 0 || r.h <= 0) continue;
                auto cmd = material(ctx, r, state);
                if (count == 0) {
                    cmd.mergeSmoothness = std::max(0.f, style.mergeSmoothness.value_or(spacing));
                    layer.push_back(cmd);
                } else {
                    auto& group = layer.back();
                    group.shapes[group.shapeCount++] = cmd.shapes[0];
                }
                count = (count + 1) % kMaxShapesPerGroup;
            }
        }
        if (content) for (auto r : frames)
            if (r.w > 0 && r.h > 0) content(ctx, out, r, state);
    }

  private:
    GlassCmdGPU material(const ElementContext& ctx, Rect r, ControlState state) const {
        const auto fallback = ctx.custom ? ctx.custom->globalGlass.variant : std::optional<GlassVariant>{};
        auto variant = style.variant.value_or(fallback.value_or(GlassVariant::Regular));
        bool active = state.enabled && ctx.windowActive;
        auto cmd = makeGlassCmd(ctx, r, resolveCornerRadius(radius, r.h), variant, {}, clip,
                                active && state.hovered, active && state.pressed, active && state.focused);
        applyGlassOverride(cmd, style, variant == GlassVariant::LensKnob && ctx.windowActive);
        if (active && style.effectIsInteractive == true) {
            cmd.hoverAmount = state.hovered;
            cmd.pressAmount = state.pressed;
        }
        return cmd;
    }
};

class GlassButton {
    ControlState state_{};
    bool captured_ = false;
    bool mixed_ = false, repeated_ = false;
    float untilRepeat_ = 0;
    void cancel() { captured_ = state_.hovered = state_.pressed = false; }
  public:
    enum class Behavior { Momentary, Toggle, Radio };
    enum class Value { Off, On, Mixed };
    enum class ImagePosition { Leading, Trailing, Above, Below, Only, Hidden, Overlap };
    struct KeyEquivalent {
        char key = 0;
        bool cmd = false, shift = false, alt = false, ctrl = false;
        uint32_t keyCode = 0;
        bool matches(const InputEvent& e) const {
            if (e.type != InputEvent::KeyDown || cmd != e.cmd || shift != e.shift ||
                alt != e.alt || ctrl != e.ctrl) return false;
            if (keyCode) return keyCode == e.keyCode;
            return key && std::tolower(static_cast<unsigned char>(key)) ==
                          std::tolower(static_cast<unsigned char>(e.ch));
        }
    };
    Behavior behavior = Behavior::Momentary;
    bool allowsMixedState = false;
    std::function<void(Value)> onChange;
    KeyEquivalent keyEquivalent;
    bool continuous = false;
    float repeatDelay = .45f, repeatInterval = .08f;
    bool bordered = true, borderOnlyOnHover = false, transparent = false;
    std::optional<Vec4> backgroundColor, borderColor;
    float borderWidth = 1;
    ImagePosition imagePosition = ImagePosition::Leading;
    float imageSize = 0, imageGap = 6; // Zero size inherits the title font size.
    std::optional<std::string> alternateTitle, alternateImage, mixedTitle, mixedImage;
    GlassButtonConfig config;
    Rect frame{};
    ControlPainter drawBackground, drawLabel, drawOverlay;
    std::function<bool(Rect, Vec2)> hitTest;
    std::function<void(GlassButtonConfig&, ControlState)> resolveStyle;

    GlassButton() = default;
    explicit GlassButton(GlassButtonConfig settings) : config(std::move(settings)) {}
    Rect bounds() const {
        Rect r = frame;
        if (r.h <= 0) r.h = config.height;
        return r;
    }
    ControlState state() const { return state_; }
    Value value() const {
        return mixed_ && allowsMixedState ? Value::Mixed : state_.selected ? Value::On : Value::Off;
    }
    void setValue(Value v) {
        mixed_ = allowsMixedState && v == Value::Mixed;
        state_.selected = v == Value::On;
    }
    void setSelected(bool value) { setValue(value ? Value::On : Value::Off); }
    void setNextState() {
        setValue(value() == Value::On ? Value::Off :
                 value() == Value::Off && allowsMixedState ? Value::Mixed : Value::On);
    }
    void setEnabled(bool value) {
        if (!value) blur();
        state_.enabled = value;
    }
    void focus() { state_.focused = state_.enabled; }
    void blur() { state_.focused = false; cancel(); }
    bool performClick() {
        if (!state_.enabled || (!config.onClick && behavior == Behavior::Momentary)) return false;
        auto previous = value();
        if (behavior == Behavior::Toggle) setNextState();
        if (behavior == Behavior::Radio) setSelected(true);
        auto changed = onChange;
        auto action = config.onClick;
        if (previous != value() && changed) changed(value());
        if (action) action();
        return true;
    }
    bool performKeyEquivalent(const InputEvent& e) {
        return !captured_ && keyEquivalent.matches(e) && performClick();
    }
    // Coalesce missed repeats into one per tick. The callback may remove this button.
    void tick(float seconds) {
        if (!continuous || !state_.pressed || seconds <= 0 || repeatInterval <= 0) return;
        untilRepeat_ -= seconds;
        if (untilRepeat_ > 0) return;
        untilRepeat_ = repeatInterval - std::fmod(-untilRepeat_, repeatInterval);
        repeated_ = true;
        performClick();
    }
    bool input(const InputEvent& e) {
        if (!state_.enabled) return false;
        auto inside = [&] {
            auto r = bounds();
            Vec2 p{e.x, e.y};
            return r.w > 0 && r.h > 0 && (hitTest ? hitTest(r, p) : r.contains(p));
        };
        switch (e.type) {
        case InputEvent::FocusLost: blur(); return false;
        case InputEvent::Cancel: cancel(); return false;
        case InputEvent::PointerLeave:
            state_.hovered = state_.pressed = false;
            return captured_;
        case InputEvent::MouseMove:
            state_.hovered = inside();
            state_.pressed = captured_ && state_.hovered;
            return captured_;
        case InputEvent::MouseDown:
            if (!inside()) { blur(); return false; }
            focus();
            repeated_ = false;
            untilRepeat_ = std::max(0.f, repeatDelay);
            captured_ = state_.hovered = state_.pressed = true;
            return true;
        case InputEvent::MouseUp:
            if (!captured_) return false;
            captured_ = state_.pressed = false;
            state_.hovered = inside();
            if (state_.hovered && !repeated_) performClick();
            return true;
        case InputEvent::KeyDown:
            if (e.keyCode == KeyCode::Escape && captured_) { cancel(); return true; }
            if (performKeyEquivalent(e)) return true;
            return state_.focused && !captured_ && !e.cmd && !e.ctrl && !e.alt &&
                   (e.ch == ' ' || e.keyCode == KeyCode::Return || e.keyCode == KeyCode::KeypadEnter) &&
                   performClick();
        default: return false;
        }
    }

    void draw(const ElementContext& ctx, DrawList& out) const {
        auto r = bounds();
        if (transparent || r.w <= 0 || r.h <= 0) return;
        auto state = state_;
        if (!ctx.windowActive) state.focused = state.pressed = false;
        auto cfg = config;
        if (value() == Value::Mixed) {
            if (mixedTitle) cfg.label = *mixedTitle;
            if (mixedImage) cfg.icon = *mixedImage;
        } else if (state.selected || (behavior == Behavior::Momentary && state.pressed)) {
            if (alternateTitle) cfg.label = *alternateTitle;
            if (alternateImage) cfg.icon = *alternateImage;
        }
        if (resolveStyle) resolveStyle(cfg, state);
        if (drawBackground) drawBackground(ctx, out, r, state);
        else if (bordered && (!borderOnlyOnHover || state.hovered)) {
            if (!backgroundColor) {
                GlassEffect effect;
                effect.style = cfg.glass;
                if (!effect.style.variant) effect.style.variant = GlassVariant::ControlPill;
                effect.radius = cfg.cornerRadius;
                effect.draw(toolbarGlassContext(ctx), out, r, state);
            }
            if (backgroundColor || borderColor) {
                float radius = resolveCornerRadius(cfg.glass.cornerRadius.value_or(cfg.cornerRadius), r.h);
                out.uiMainRects.push_back(makeRectCmd(ctx, r, radius, backgroundColor.value_or(Vec4{}),
                    borderColor.value_or(Vec4{}), borderColor ? std::max(0.f, borderWidth) : 0));
            }
        }
        auto theme = themeFor(ctx);
        if (drawLabel) drawLabel(ctx, out, r, state);
        else {
            Vec4 color = cfg.labelColor.value_or(theme.textPrimary);
            if (!state.enabled || !ctx.windowActive) color.w *= .42f;
            Vec4 clip{r.x, r.y, r.w, r.h};
            using P = ImagePosition;
            bool image = !cfg.icon.empty() && imagePosition != P::Hidden;
            bool title = !cfg.label.empty() && imagePosition != P::Only;
            float size = imageSize > 0 ? imageSize : cfg.fontSize;
            Vec2 icon = r.center(), text = icon;
            int align = 1;
            if (image && title) {
                if (imagePosition == P::Leading || imagePosition == P::Trailing) {
                    bool leading = imagePosition == P::Leading;
                    float edge = leading ? r.x + cfg.padX : r.right() - cfg.padX;
                    icon.x = edge + (leading ? size : -size) / 2;
                    text.x = edge + (leading ? 1 : -1) * (size + imageGap);
                    align = leading ? 0 : 2;
                } else if (imagePosition == P::Above || imagePosition == P::Below) {
                    float side = imagePosition == P::Above ? 1 : -1;
                    icon.y -= side * (cfg.fontSize + imageGap) / 2;
                    text.y += side * (size + imageGap) / 2;
                }
            }
            if (image) putTextCmd(ctx, out, cfg.icon, icon.x, icon.y, size, cfg.fontWeight, color, 1, 1, clip);
            if (title) putTextCmd(ctx, out, cfg.label, text.x, text.y, cfg.fontSize, cfg.fontWeight, color, align, 1, clip);
        }
        if (drawOverlay) drawOverlay(ctx, out, r, state);
        else if (state.focused) {
            float radius = resolveCornerRadius(cfg.glass.cornerRadius.value_or(cfg.cornerRadius), r.h);
            out.uiMainRects.push_back(makeRectCmd(ctx, r.inset(-2), radius + 2, {}, theme.accentBlue, 2));
        }
    }
};
} // namespace lg
