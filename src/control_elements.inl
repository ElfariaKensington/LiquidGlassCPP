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

namespace detail {
// Painters lay out in the translated, unscaled frame. Only transform the
// commands they append, keeping parent clips and the glass shine in world space.
struct ControlContent {
    size_t mainGlass, overlayGlass, topGlass, mainRects, overlayRects, texts, images;
    size_t tints;
    explicit ControlContent(const DrawList& out)
        : mainGlass(out.glassMain.size()), overlayGlass(out.glassOverlay.size()),
          topGlass(out.glassTopLens.size()), mainRects(out.uiMainRects.size()), overlayRects(out.uiOverlayRects.size()),
          texts(out.texts.size()), images(out.images.size()), tints(out.textTints.size()) {}

    void transform(DrawList& out, Vec2 center, Vec2 scale, Vec4 parent = {},
                   const GlassCmdGPU* surface = nullptr, Vec2 offset = {}) const {
        const bool changed = scale.x != 1.f || scale.y != 1.f || offset.x != 0 || offset.y != 0;
        const bool clipped = parent.z > 0 && parent.w > 0;
        if (!changed && !clipped) return;
        auto point = [&](float& x, float& y) {
            x += offset.x + (x - center.x) * (scale.x - 1.f);
            y += offset.y + (y - center.y) * (scale.y - 1.f);
        };
        auto box = [&](auto& r) {
            point(r.x, r.y);
            r.w *= scale.x;
            r.h *= scale.y;
        };
        auto clip = [&](Vec4& c) {
            if (c == parent) return;
            if (c.z <= 0 || c.w <= 0) { c = parent; return; }
            point(c.x, c.y);
            c.z *= scale.x;
            c.w *= scale.y;
            if (!clipped) return;
            const float x = std::max(c.x, parent.x), y = std::max(c.y, parent.y);
            const float w = std::min(c.x + c.z, parent.x + parent.z) - x;
            const float h = std::min(c.y + c.w, parent.y + parent.w) - y;
            c = w > 0 && h > 0 ? Vec4{x,y,w,h} : Vec4{-10000,-10000,1,1};
        };
        for (size_t i = texts; i < out.texts.size(); ++i) {
            auto& t = out.texts[i];
            if (changed) {
                point(t.x, t.y);
                t.drawScaleY = (t.drawScaleY > .01f ? t.drawScaleY : t.drawScale) * scale.y;
                t.drawScale *= scale.x;
                t.snapToPixels = false;
            }
            clip(t.clipRect);
        }
        const float mean = .5f * (scale.x + scale.y);
        for (size_t i = tints; i < out.textTints.size(); ++i) {
            box(out.textTints[i].frame);
            out.textTints[i].radius *= mean;
        }
        auto rects = [&](auto& layer, size_t first) {
            for (size_t i = first; i < layer.size(); ++i) {
                auto& r = layer[i];
                box(r);
                r.radius = std::min(r.radius * mean, .5f * std::min(r.w, r.h));
                r.borderWidth *= mean;
                r.shadowBlur *= mean;
                r.shadowOffsetY *= scale.y;
                clip(r.clipRect);
            }
        };
        rects(out.uiMainRects, mainRects);
        rects(out.uiOverlayRects, overlayRects);
        for (size_t i = images; i < out.images.size(); ++i) {
            auto& img = out.images[i];
            auto& style = img.style;
            if (scale.x != scale.y && style.scale != ImageScale::Stretch) {
                if (style.source.w == 0)
                    style.source = {0,0,float(img.image.width()),float(img.image.height())};
                layoutImage(img.frame, style.source, style.scale);
                style.scale = ImageScale::Stretch;
            }
            box(img.frame);
            style.radius *= mean;
            clip(style.clipRect);
        }
        auto glass = [&](auto& layer, size_t first) {
            for (size_t i = first; i < layer.size(); ++i) {
                auto& g = layer[i];
                if (&g == surface) continue;
                for (unsigned j = 0; j < g.shapeCount && j < kMaxShapesPerGroup; ++j) {
                    auto& shape = g.shapes[j];
                    point(shape.cx, shape.cy);
                    shape.stretchX *= scale.x;
                    shape.stretchY *= scale.y;
                }
                clip(g.clipRect);
            }
        };
        glass(out.glassMain, mainGlass);
        glass(out.glassOverlay, overlayGlass);
        glass(out.glassTopLens, topGlass);
    }
};
} // namespace detail

enum class DragStretchStyle { Liquid, Classic };

namespace detail {
// Split a directional strain across the axes, including the perpendicular
// contraction. The two projections share one budget on a diagonal.
inline Vec2 directionalStretch(Vec2 direction, float axial, float contraction, float base = 1.f) {
    const float x = direction.x * direction.x, y = direction.y * direction.y;
    return {base + axial * x - contraction * y, base + axial * y - contraction * x};
}
} // namespace detail

// Reusable interactive Liquid Glass touch-down & drag physics for buttons and pills.
// Tracks capture, press bounce, rubber-band drag travel, and gelatinous stretch.
struct GlassInteractionState {
    bool captured = false;
    bool hovered = false;
    bool pressed = false;
    bool ticked = false;
    bool dragged = false;
    bool searchContact = false;
    float contactTime = 0;
    float contactInk(float dim) const {
        return captured && !dragged ? dim : 1.f;
    }
    void lightContact(GlassCmdGPU& cmd) const {
        if (!searchContact || effectivePress(true)<=.001f || cmd.hdrPressShine<=0 || cmd.darkMode) return;
        // A brief flash decays into a lower sustained exposure under the lens.
        float t=clampf((contactTime-.19f)/.34f,0,1);
        float peak=1.96f-.43f*t*t*(3-2*t);
        float rise=clampf((contactTime-.012f)/.070f,0,1);
        float exposure=1+(peak-1)*rise*rise*(3-2*rise)*effectivePress(true);
        cmd.contactExposure=toolbarGlassCeiling(cmd,exposure)-1;
        cmd.hdrPressShine=0;
        cmd.hdrHoverShine=0;
    }
    float symbolOpacity() const {
        return captured && !dragged ? 1.f-.78f*effectivePress(true) : 1.f;
    }
    Vec2 pressOrigin{};
    Vec2 pointer{};
    std::optional<Vec2> shinePoint;
    Spring1D hoverSpring{0.0f, 0.20f, 0.86f};
    Spring1D pressSpring{0.0f, 0.14f, 0.66f};
    Spring1D scaleSpring{1.0f, 0.22f, 0.62f};
    Spring2D offsetSpring{{0.0f, 0.0f}, 0.22f, 0.68f};
    Spring2D stretchSpring{{1.0f, 1.0f}, 0.22f, 0.68f};

    void reset() {
        captured = hovered = pressed = false;
        pressOrigin = pointer = {};
        shinePoint.reset();
    }
    void onPointerDown(Vec2 pt) {
        dragged = false;
        contactTime = 0;
        searchContact=false;
        captured = hovered = pressed = true;
        pressOrigin = pointer = pt;
        shinePoint = pt;
    }
    void onPointerMove(Vec2 pt, bool inside, Rect bounds = {}) {
        if (captured && std::hypot(pt.x-pressOrigin.x,pt.y-pressOrigin.y)>5.f) dragged=true;
        if (inside || captured) {
            shinePoint = pt;
        } else if (hovered && bounds.w > 0 && bounds.h > 0 && bounds.contains(pointer)) {
            // Only a fading, uncaptured hover stays at its exit point.
            shinePoint = GlassShineAnchor::exitPoint(pointer, pt, bounds);
        }
        pointer = pt;
        hovered = inside;
        pressed = captured && inside;
    }
    bool onPointerUp(Vec2 pt, bool inside, Rect bounds = {}) {
        onPointerMove(pt, inside, bounds);
        bool commit = captured && inside;
        captured = pressed = false;
        return commit;
    }
    void applyShinePoint(GlassCmdGPU& cmd) const {
        if (!shinePoint) return;
        detail::placeGlassShine(cmd, *shinePoint);
    }
    // Capture owns the elastic motion. Leaving the hit area only disarms the action.
    static float resisted(float travel, float limit) {
        float ratio = travel / limit;
        return travel / std::sqrt(1.0f + ratio * ratio);
    }
    static constexpr float liquidTravel = 10.f;
    static constexpr float liquidPressScale = 1.2f;
    Vec2 targetOffset(DragStretchStyle style = DragStretchStyle::Liquid) const {
        if (!captured) return {0.0f, 0.0f};
        Vec2 d = pointer - pressOrigin;
        // A single travel budget keeps diagonal pulls on the same orbit.
        if (style == DragStretchStyle::Liquid)
            return d * (liquidTravel / std::hypot(32.f, d.x, d.y));
        return {resisted(d.x * 0.14f, 4.5f), resisted(d.y * 0.14f, 3.5f)};
    }
    static Vec2 liquidStretch(Vec2 offset) {
        return detail::directionalStretch(offset / liquidTravel, .15f, .09f);
    }
    Vec2 targetStretch(DragStretchStyle style = DragStretchStyle::Liquid) const {
        if (!captured) return {1.0f, 1.0f};
        if (style == DragStretchStyle::Liquid)
            return liquidStretch(targetOffset(style));
        Vec2 d = pointer - pressOrigin;
        float ax = resisted(std::abs(d.x) * 0.0022f, 0.06f);
        float ay = resisted(std::abs(d.y) * 0.0022f, 0.06f);
        return {clampf(1.0f + ax - ay * 0.5f, 0.94f, 1.07f),
                clampf(1.0f + ay - ax * 0.5f, 0.94f, 1.07f)};
    }
    void step(float dt, bool enabled, bool reducedMotion = false,
              float pressScale = liquidPressScale, float hoverScale = 1.015f,
              DragStretchStyle style = DragStretchStyle::Liquid) {
        ticked = true;
        if (searchContact && captured && dt>0) contactTime=std::min(.55f,contactTime+dt);
        bool effHover = enabled && hovered;
        bool effPress = enabled && captured;
        hoverSpring.target = effHover ? 1.0f : 0.0f;
        pressSpring.target = effPress ? 1.0f : 0.0f;
        if (reducedMotion) {
            hoverSpring.snap(hoverSpring.target);
            pressSpring.snap(pressSpring.target);
            scaleSpring.snap(1.0f);
            offsetSpring.snap({0.0f, 0.0f});
            stretchSpring.snap({1.0f, 1.0f});
            return;
        }
        scaleSpring.target = effPress ? pressScale : (effHover ? hoverScale : 1.0f);
        const Vec2 offset = enabled ? targetOffset(style) : Vec2{};
        offsetSpring.setTarget(offset);
        stretchSpring.setTarget(style == DragStretchStyle::Liquid
            ? liquidStretch(offset)
            : enabled ? targetStretch(style) : Vec2{1.f, 1.f});
        if (dt > 0.0f) {
            hoverSpring.step(dt);
            pressSpring.step(dt);
            scaleSpring.step(dt);
            offsetSpring.step(dt);
            stretchSpring.step(dt);
        }
    }
    void stepControl(float dt, bool enabled, bool reducedMotion, DragStretchStyle style,
                     bool liftOnHover = true) {
        step(dt, enabled, reducedMotion, style == DragStretchStyle::Classic ? .955f : liquidPressScale,
             liftOnHover ? 1.015f : 1.f, style);
    }
    bool moving() const {
        return (searchContact && captured && contactTime<.55f) ||
               hoverSpring.moving() || pressSpring.moving() || scaleSpring.moving() ||
               offsetSpring.x.moving() || offsetSpring.y.moving() ||
               stretchSpring.x.moving() || stretchSpring.y.moving();
    }
    float effectiveHover(bool active) const {
        if (!active) return 0.0f;
        return ticked ? clampf(hoverSpring.value, 0.0f, 1.0f) : (hovered ? 1.0f : 0.0f);
    }
    float effectivePress(bool active) const {
        if (!active) return 0.0f;
        return ticked ? clampf(pressSpring.value, 0.0f, 1.0f) : (captured ? 1.0f : 0.0f);
    }
    float effectiveScale(bool active, bool motion, DragStretchStyle style = DragStretchStyle::Liquid) const {
        if (!active || !motion) return 1.0f;
        if (ticked) return clampf(scaleSpring.value, .85f, 1.25f);
        if (!captured) return 1.f;
        return style == DragStretchStyle::Classic ? .965f : liquidPressScale;
    }
    Vec2 effectiveOffset(bool active, bool motion, DragStretchStyle style = DragStretchStyle::Liquid) const {
        if (!active || !motion) return {0.0f, 0.0f};
        return ticked ? offsetSpring.value() : targetOffset(style);
    }
    Vec2 effectiveStretch(bool active, bool motion, DragStretchStyle style = DragStretchStyle::Liquid) const {
        if (!active || !motion) return {1.0f, 1.0f};
        return ticked ? stretchSpring.value() : targetStretch(style);
    }
    struct Pose {
        Vec2 offset{};
        float scale = 1;
        Vec2 stretch{1,1};
        Vec2 contentScale() const { return stretch * scale; }
    };
    void applyPose(GlassCmdGPU& cmd, const Pose& pose, bool active) const {
        cmd.hoverAmount = effectiveHover(active);
        cmd.pressAmount = effectivePress(active);
        auto& shape = cmd.shapes[0];
        shape.scale = pose.scale;
        shape.stretchX = pose.stretch.x;
        shape.stretchY = pose.stretch.y;
        applyShinePoint(cmd);
    }
    Pose pose(Rect bounds, bool active, DragStretchStyle style, bool touch = false, bool searchMotion = false, bool originalTouch = false) const {
        if (!active) return {};
        Pose p{effectiveOffset(true, true, style), effectiveScale(true, true, style),
               effectiveStretch(true, true, style)};
        if (style == DragStretchStyle::Classic) return p;
        // Limit growth in points as well as percent. A long field should
        // still stretch vertically without expanding across adjacent items.
        const float longest = std::max({1.f, bounds.w, bounds.h});
        // The circular touch targets (dial pad, search and close) keep
        // their content attached as they travel and squash in both axes.
        if (touch && longest<=96 && std::abs(bounds.w-bounds.h)<2) {
            if (originalTouch) {
                float gain = longest>72 ? .69f : longest>55 ? 1.25f : 1.60f;
                p.scale = 1 + (p.scale-1)*gain;
                p.offset = p.offset * (longest>72 ? 1.7f : 1.35f);
                return p;
            }
            if (searchContact && searchMotion && (captured || pressSpring.moving() || scaleSpring.moving())) {
                // Both the magnifier and the smaller close control expand
                // by sixteen points. Keep the whole glyph on the same ellipse.
                p.scale=1+(p.scale-1)*80.f/longest;
                p.offset=p.offset*(longest>55 ? 1.15f : 1.42f);
                p.stretch=detail::directionalStretch(p.offset/11.f,.112f,.135f);
                return p;
            }
            float gain = longest>72 ? .86f : longest>55 ? 1.25f : 1.60f;
            p.scale = 1 + (p.scale-1)*gain;
            p.offset = p.offset * (longest>72 ? 2.45f : searchMotion ? 1.35f : longest>55 ? 1.66f : 2.26f);
            if (longest>72) {
                // A large round key narrows across the pull while its face
                // and label elongate together along the drag direction.
                if (p.stretch.x<1) p.stretch.x=1-(1-p.stretch.x)*1.95f;
                if (p.stretch.y<1) p.stretch.y=1-(1-p.stretch.y)*1.95f;
            }
            return p;
        }
        p.scale = 1.f + (p.scale - 1.f) * std::min(1.f, 30.f / longest);
        auto limit = [](float factor, float extent) {
            return 1.f + (factor - 1.f) * (40.f / std::max(40.f, extent));
        };
        p.stretch = {limit(p.stretch.x, bounds.w), limit(p.stretch.y, bounds.h)};
        return p;
    }
    Pose buttonPose(Rect bounds, bool active, DragStretchStyle style, bool searchMotion = false,
                    bool originalTouch = false) const {
        auto p = pose(bounds, active, style, true, searchMotion, originalTouch);
        if (style == DragStretchStyle::Liquid && !searchMotion && !originalTouch) {
            // Keep the press lift and contact light independent of drag travel.
            constexpr float gain = .8f;
            p.offset = p.offset * gain;
            p.stretch = Vec2{1,1} + (p.stretch - Vec2{1,1}) * gain;
        }
        return p;
    }
};

// A single feedback-only surface for custom content. Hit testing always
// uses the original frame, even while the material is displaced or stretched.
// Use GlassButton for activation, and GlassEffect for passive decoration.
class InteractiveGlass {
    GlassInteractionState motion_;
    bool enabled_ = true;
public:
    GlassEffect effect;
    bool touchSizing = false;
    DragStretchStyle dragStretchStyle = DragStretchStyle::Liquid;
    Rect frame{};
    std::function<bool(Rect, Vec2)> hitTest;

    Rect bounds() const { return frame; }
    ControlState state() const {
        return {.hovered=motion_.hovered, .pressed=motion_.pressed, .enabled=enabled_};
    }
    void setEnabled(bool enabled) {
        enabled_ = enabled;
        if (!enabled) motion_.reset();
    }
    bool needsAnimation() const { return motion_.moving(); }
    void tick(float seconds, bool reducedMotion = false) {
        motion_.stepControl(seconds, enabled_, reducedMotion, dragStretchStyle);
    }
    bool input(const InputEvent& e) {
        using E = InputEvent;
        if (!enabled_) return false;
        if (e.type == E::Cancel || e.type == E::FocusLost ||
            (e.type == E::KeyDown && e.keyCode == KeyCode::Escape)) {
            const bool held = motion_.captured;
            motion_.reset();
            return held;
        }
        if (e.type != E::MouseMove && e.type != E::MouseDown &&
            e.type != E::MouseUp && e.type != E::PointerLeave) return false;
        const Vec2 p{e.x, e.y};
        const bool inside = e.type != E::PointerLeave && frame.w > 0 && frame.h > 0 &&
            (hitTest ? hitTest(frame, p) : frame.contains(p));
        const Rect edge = hitTest ? Rect{} : frame;
        if (e.type == E::MouseDown) {
            if (inside) motion_.onPointerDown(p);
            return inside;
        }
        const bool held = motion_.captured;
        if (e.type == E::MouseUp) motion_.onPointerUp(p, inside, edge);
        else motion_.onPointerMove(p, inside, edge);
        return held;
    }
    void draw(const ElementContext& ctx, DrawList& out) const {
        if (frame.w <= 0 || frame.h <= 0) return;
        const bool active = enabled_ && ctx.windowActive &&
            effect.style.effectIsInteractive.value_or(!ctx.custom || ctx.custom->globalGlass.effectIsInteractive != false);
        const auto pose = motion_.pose(frame, active && !ctx.reducedMotion, dragStretchStyle,touchSizing);
        Rect r{frame.x + pose.offset.x, frame.y + pose.offset.y, frame.w, frame.h};
        detail::ControlContent content(out);
        auto& layer = effect.overlay ? out.glassOverlay : out.glassMain;
        const auto first = layer.size();
        effect.draw(ctx, out, r, state());
        if (dragStretchStyle == DragStretchStyle::Liquid)
            content.transform(out, r.center(), pose.contentScale(), effect.clip,
                              effect.identity || first == layer.size() ? nullptr : &layer[first]);
        if (effect.identity || first == layer.size()) return;
        motion_.applyPose(layer[first],pose,active);
    }
};

inline Vec4 capsuleFill(const ElementContext& ctx, bool enabled, bool pressed) {
    if (ctx.materialStyle == MaterialStyle::Vibrant) {
        return ctx.darkMode
            ? Vec4::rgba(.24f, .24f, .28f, enabled ? (pressed ? .56f : .42f) : .22f)
            : Vec4::rgba(1.f, 1.f, 1.f, enabled ? (pressed ? .36f : .62f) : .34f);
    }
    const float alpha = clampf((ctx.darkMode ? .045f : .15f) * ctx.optFillAlpha, 0.f, .95f);
    return Vec4::hex(0xffffff, enabled ? (pressed ? clampf(alpha * 1.35f, 0.f, .95f) : alpha) : alpha * .65f);
}

class GlassButton {
    ControlState state_{};
    bool captured_ = false;
    bool mixed_ = false, repeated_ = false;
    float untilRepeat_ = 0;
    GlassInteractionState interaction_{};
    void cancel() {
        captured_ = state_.hovered = state_.pressed = false;
        interaction_.reset();
    }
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
    bool overlay = false; // Draw into overlay glass/rects and tier-2 text when hosted in sheets/popovers.
    bool interactiveMotion = true; // Touch-down bounce + elastic drag pull/stretch.
    DragStretchStyle dragStretchStyle = DragStretchStyle::Liquid;
    bool touchSizing = false;
    bool originalTouch = false; // Original motion and symbol dimming on a single glass surface.
    bool searchMotion = false; // Search controls keep their own lift and HDR envelope.
    bool contactLens = false; // Kept for source compatibility. Buttons draw a single surface.
    bool nativeGlassCapsule = false; // Authentic macOS 27 .glass capsule (steady hover, crisp rim/shadow, press darken).
    bool emphasized = false; // Accent-tinted primary .glass capsule when nativeGlassCapsule is true.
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
    bool needsAnimation() const { return needsPressAnimation(continuous); }
    void tick(float seconds, bool reducedMotion = false) { stepPress(seconds, reducedMotion, continuous); }
    bool input(const InputEvent& e) { return routePress(e,[this] { return performClick(); }); }

  protected:
    float touchSymbolOpacity() const {
        if (originalTouch) return .30f;
        return searchMotion ? interaction_.contactInk(.55f) : .10f+.90f*interaction_.symbolOpacity();
    }
    bool isLifted() const { return captured_ || interaction_.pressSpring.value>.01f ||
                                   interaction_.scaleSpring.value>1.025f; }
    bool needsPressAnimation(bool repeat) const {
        return interaction_.moving() || (repeat && state_.pressed && repeatInterval > 0);
    }
    bool matchesShortcut(const InputEvent& e) const { return !captured_ && keyEquivalent.matches(e); }
    // Coalesce missed repeats into one per tick. The callback may remove this button.
    void stepPress(float seconds, bool reducedMotion, bool repeat) {
        interaction_.hovered = state_.hovered;
        interaction_.pressed = state_.pressed;
        interaction_.captured = captured_;
        interaction_.searchContact=touchSizing && searchMotion;
        interaction_.stepControl(seconds, state_.enabled, reducedMotion, dragStretchStyle, !nativeGlassCapsule);
        if (!repeat || !state_.pressed || seconds <= 0 || repeatInterval <= 0) return;
        untilRepeat_ -= seconds;
        if (untilRepeat_ > 0) return;
        untilRepeat_ = repeatInterval - std::fmod(-untilRepeat_, repeatInterval);
        repeated_ = true;
        performClick();
    }
    template<class Activate> bool routePress(const InputEvent& e, Activate activate) {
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
            interaction_.onPointerMove({e.x, e.y}, false, hitTest ? Rect{} : bounds());
            return captured_;
        case InputEvent::MouseMove: {
            bool in = inside();
            state_.hovered = in;
            state_.pressed = captured_ && in;
            interaction_.onPointerMove({e.x, e.y}, in, hitTest ? Rect{} : bounds());
            return captured_;
        }
        case InputEvent::MouseDown:
            if (!inside()) { blur(); return false; }
            focus();
            repeated_ = false;
            untilRepeat_ = std::max(0.f, repeatDelay);
            captured_ = state_.hovered = state_.pressed = true;
            interaction_.onPointerDown({e.x, e.y});
            return true;
        case InputEvent::MouseUp: {
            if (!captured_) return false;
            bool in = inside();
            captured_ = state_.pressed = false;
            state_.hovered = in;
            interaction_.onPointerUp({e.x, e.y}, in, hitTest ? Rect{} : bounds());
            if (state_.hovered && !repeated_) activate();
            return true;
        }
        case InputEvent::KeyDown:
            if (e.keyCode == KeyCode::Escape && captured_) { cancel(); return true; }
            if (matchesShortcut(e)) return activate();
            return state_.focused && !captured_ && !e.cmd && !e.ctrl && !e.alt &&
                   (e.ch == ' ' || e.keyCode == KeyCode::Return || e.keyCode == KeyCode::KeypadEnter) &&
                   activate();
        default: return false;
        }
    }

  public:
    void draw(const ElementContext& ctx, DrawList& out, Vec4 clip = {}) const {
        auto r = bounds();
        if (transparent || r.w <= 0 || r.h <= 0) return;
        auto state = state_;
        if (!ctx.windowActive) state.focused = state.pressed = false;
        state.focused &= ctx.showButtonFocusRings;
        auto cfg = config;
        if (value() == Value::Mixed) {
            if (mixedTitle) cfg.label = *mixedTitle;
            if (mixedImage) cfg.icon = *mixedImage;
        } else if (state.selected || (behavior == Behavior::Momentary && state.pressed)) {
            if (alternateTitle) cfg.label = *alternateTitle;
            if (alternateImage) cfg.icon = *alternateImage;
        }
        if (resolveStyle) resolveStyle(cfg, state);
        const bool active = state.enabled && ctx.windowActive &&
            cfg.glass.effectIsInteractive.value_or(!ctx.custom || ctx.custom->globalGlass.effectIsInteractive != false);
        const bool liquid = dragStretchStyle == DragStretchStyle::Liquid;
        const bool motion = active && interactiveMotion && !ctx.reducedMotion;
        const auto pose = touchSizing
            ? interaction_.buttonPose(r, motion, dragStretchStyle, searchMotion, originalTouch)
            : interaction_.pose(r, motion, dragStretchStyle);
        const float scale = nativeGlassCapsule && !liquid
            ? (motion && captured_ ? .985f : 1.f) : pose.scale;
        const Vec2 stretch = pose.stretch;
        Rect visualR{r.x + pose.offset.x, r.y + pose.offset.y, r.w, r.h};
        detail::ControlContent content(out);
        auto theme = themeFor(ctx);
        auto& rectLayer = overlay ? out.uiOverlayRects : out.uiMainRects;
        int tier = overlay ? 2 : 1;
        auto& glassLayer = overlay ? out.glassOverlay : out.glassMain;
        const size_t firstGlass = glassLayer.size();
        bool paintedGlass = false;
        if (drawBackground) drawBackground(ctx, out, visualR, state);
        else if (bordered && (!borderOnlyOnHover || state.hovered)) {
            if (!backgroundColor) {
                GlassEffect effect;
                effect.style = cfg.glass;
                effect.overlay = overlay;
                effect.clip = clip;
                effect.radius = cfg.cornerRadius;
                if (nativeGlassCapsule) {
                    const bool dark = ctx.darkMode;
                    const bool pressed = active && state.pressed;
                    if (!effect.style.variant)
                        effect.style.variant = emphasized ? GlassVariant::Tinted : GlassVariant::ControlPill;
                    if (emphasized) {
                        Vec4 accent = pressed ? theme.accentBlueClicked : theme.accentBlue;
                        accent.w = state.enabled ? (dark ? 0.88f : 0.90f) : 0.44f;
                        if (!effect.style.tintColor) effect.style.tintColor = accent;
                        if (!effect.style.fillColor) effect.style.fillColor = accent;
                    } else {
                        if (!effect.style.fillColor) {
                            effect.style.fillColor = capsuleFill(ctx, state.enabled, pressed);
                        }
                        if (pressed) {
                            if (effect.style.tintColor && effect.style.tintColor->w > 0.001f) {
                                effect.style.tintColor->w = std::min(1.0f, effect.style.tintColor->w * 1.65f);
                            } else {
                                effect.style.tintColor = dark ? Vec4::rgba(1.0f, 1.0f, 1.0f, 0.11f)
                                                              : Vec4::rgba(0.0f, 0.0f, 0.0f, 0.095f);
                            }
                        } else if (!state.enabled && effect.style.tintColor) {
                            effect.style.tintColor->w *= 0.45f;
                        }
                    }
                    if (!effect.style.rimHighlightAmount)
                        effect.style.rimHighlightAmount = state.enabled ? (dark ? 0.48f : 0.56f) : (dark ? 0.22f : 0.26f);
                    if (!effect.style.bleedAmount)
                        effect.style.bleedAmount = state.enabled ? (dark ? 0.42f : 0.16f) : (dark ? 0.20f : 0.09f);
                    if (!effect.style.shadowOffsetY) effect.style.shadowOffsetY = dark ? 1.5f : 1.0f;
                    if (!effect.style.shadowBlur) effect.style.shadowBlur = dark ? 5.0f : 4.0f;
                    if (!effect.style.shadowAlpha) {
                        effect.style.shadowAlpha = state.enabled
                            ? (pressed ? (dark ? 0.08f : 0.02f) : (dark ? 0.12f : 0.04f))
                            : (dark ? 0.04f : 0.015f);
                    }
                } else {
                    if (!effect.style.variant) effect.style.variant = GlassVariant::ControlPill;
                }
                auto surface = state;
                if (touchSizing) surface.focused = false; // The button overlay draws the keyboard outline.
                effect.draw(ctx, out, visualR, surface);
                if (glassLayer.size() > firstGlass) {
                    paintedGlass = true;
                    auto& cmd = glassLayer.back();
                    const bool hasAccentTint = emphasized ||
                        effect.style.variant == GlassVariant::Tinted ||
                        (cfg.glass.tintColor && cfg.glass.tintColor->w > 0.001f);
                    applyGlassButtonMaterial(ctx, cmd, &cfg.glass, hasAccentTint);
                    if (motion && searchMotion) interaction_.lightContact(cmd);
                    if (!nativeGlassCapsule) {
                        cmd.hoverAmount = interaction_.effectiveHover(active);
                        cmd.pressAmount = interaction_.effectivePress(active);
                    } else if (active && captured_) {
                        cmd.pressAmount = 1.f;
                    }
                    if (cmd.shapeCount > 0) {
                        auto& shape = cmd.shapes[0];
                        shape.scale = scale;
                        shape.stretchX = stretch.x;
                        shape.stretchY = stretch.y;
                        if (shape.radius >= std::min(shape.hx, shape.hy) - .5f &&
                            shape.stretchX > 0 && shape.stretchY > 0)
                            shape.radius = std::min(shape.hx * shape.stretchX, shape.hy * shape.stretchY) /
                                           std::min(shape.stretchX, shape.stretchY);
                    }
                    interaction_.applyShinePoint(cmd);
                }
            }
            if (backgroundColor || borderColor) {
                float radius = resolveCornerRadius(cfg.glass.cornerRadius.value_or(cfg.cornerRadius), visualR.h);
                rectLayer.push_back(makeRectCmd(ctx, visualR, radius, backgroundColor.value_or(Vec4{}),
                    borderColor.value_or(Vec4{}), borderColor ? std::max(0.f, borderWidth) : 0, {}, 0, 0, clip));
            }
        }
        if (drawLabel) drawLabel(ctx, out, visualR, state);
        else {
            Vec4 defaultInk = (nativeGlassCapsule && emphasized) ? Vec4::hex(0xffffff) : theme.textPrimary;
            Vec4 color = cfg.labelColor.value_or(defaultInk);
            if (!state.enabled || !ctx.windowActive) color.w *= .42f;
            else if (nativeGlassCapsule && state.pressed) color.w *= .78f;
            Vec4 textClip{visualR.x, visualR.y, visualR.w, visualR.h};
            if (!liquid && clip.z > 0.f && clip.w > 0.f) {
                float cx0 = std::max(textClip.x, clip.x);
                float cy0 = std::max(textClip.y, clip.y);
                float cx1 = std::min(textClip.x + textClip.z, clip.x + clip.z);
                float cy1 = std::min(textClip.y + textClip.w, clip.y + clip.w);
                textClip = {cx0, cy0, std::max(0.f, cx1 - cx0), std::max(0.f, cy1 - cy0)};
            }
            using P = ImagePosition;
            bool image = !cfg.icon.empty() && imagePosition != P::Hidden;
            bool title = !cfg.label.empty() && imagePosition != P::Only;
            float size = imageSize > 0 ? imageSize : cfg.fontSize;
            Vec2 icon = visualR.center(), text = icon;
            int align = 1;
            if (image && title) {
                if (imagePosition == P::Leading || imagePosition == P::Trailing) {
                    bool leading = imagePosition == P::Leading;
                    float edge = leading ? visualR.x + cfg.padX : visualR.right() - cfg.padX;
                    icon.x = edge + (leading ? size : -size) / 2;
                    text.x = edge + (leading ? 1 : -1) * (size + imageGap);
                    align = leading ? 0 : 2;
                } else if (imagePosition == P::Above || imagePosition == P::Below) {
                    float side = imagePosition == P::Above ? 1 : -1;
                    icon.y -= side * (cfg.fontSize + imageGap) / 2;
                    text.y += side * (size + imageGap) / 2;
                }
            }
            if (image) putTextCmd(ctx, out, cfg.icon, icon.x, icon.y, size, cfg.fontWeight, color, 1, tier, textClip, liquid ? 1.f : scale);
            if (title) putTextCmd(ctx, out, cfg.label, text.x, text.y, cfg.fontSize, cfg.fontWeight, color, align, tier, textClip, liquid ? 1.f : scale);
        }
        if (drawOverlay) drawOverlay(ctx, out, visualR, state);
        else if (state.focused) {
            float radius = resolveCornerRadius(cfg.glass.cornerRadius.value_or(cfg.cornerRadius), visualR.h);
            rectLayer.push_back(makeRectCmd(ctx, visualR.inset(-2), radius + 2, {}, theme.accentBlue, 2, {}, 0, 0, clip));
        }
        if (liquid)
            content.transform(out, visualR.center(), pose.contentScale(), clip,
                              paintedGlass ? &glassLayer[firstGlass] : nullptr);
    }
};

// Shared helper to paint the identical luminous macOS 27 .glass capsule surface
// (used by Settings capsule PopUpButtons so buttons and popups share one optical material).
inline void drawNativeGlassCapsuleBezel(const ElementContext& ctx, DrawList& out, Rect r,
                                        ControlState state, bool overlay = true, Vec4 clip = {}) {
    if (r.w <= 0 || r.h <= 0) return;
    const bool dark = ctx.darkMode;
    const bool active = state.enabled && ctx.windowActive;
    const bool pressed = active && state.pressed;
    GlassEffect effect;
    effect.overlay = overlay;
    effect.clip = clip;
    effect.radius = -1.0f;
    effect.style.variant = GlassVariant::ControlPill;
    effect.style.fillColor = capsuleFill(ctx, state.enabled, pressed);
    if (pressed) {
        effect.style.tintColor = dark ? Vec4::rgba(1.0f, 1.0f, 1.0f, 0.11f)
                                      : Vec4::rgba(0.0f, 0.0f, 0.0f, 0.095f);
    }
    if (ctx.materialStyle == MaterialStyle::Vibrant) {
        effect.style.rimHighlightAmount = state.enabled ? (dark ? 0.48f : 0.56f) : (dark ? 0.22f : 0.26f);
        effect.style.bleedAmount = state.enabled ? (dark ? 0.42f : 0.16f) : (dark ? 0.20f : 0.09f);
        effect.style.shadowOffsetY = dark ? 1.5f : 1.0f;
        effect.style.shadowBlur = dark ? 5.0f : 4.0f;
        effect.style.shadowAlpha = state.enabled
            ? (pressed ? (dark ? 0.08f : 0.02f) : (dark ? 0.12f : 0.04f))
            : (dark ? 0.04f : 0.015f);
    }
    auto& layer = overlay ? out.glassOverlay : out.glassMain;
    const size_t before = layer.size();
    effect.draw(ctx, out, r, state);
    if (layer.size() > before) {
        applyGlassButtonMaterial(ctx, layer.back(), &effect.style, false);
    }
}

// Content-area push button: compact rounded rectangle, steady on hover,
// smooth darken & label dim while pressed inside bounds, with pointer-capture drag disarm.
class PushButton {
    ControlState state_;
    bool captured_ = false;
  public:
    Rect frame{};
    std::string label;
    PushButtonConfig config;
    bool overlay = false;
    bool emphasized = false; // Accent blue primary action button when true
    std::function<void()> onClick;

    Rect bounds() const {
        Rect r = frame;
        if (r.h <= 0) r.h = config.height;
        return r;
    }
    ControlState state() const { return state_; }
    void setEnabled(bool enabled) {
        state_.enabled = enabled;
        if (!enabled) { captured_ = state_.hovered = state_.pressed = state_.focused = false; }
    }
    void blur() { captured_ = state_.hovered = state_.pressed = state_.focused = false; }

    bool input(const InputEvent& e) {
        if (!state_.enabled) return false;
        auto inside = [&] { auto r = bounds(); return r.w > 0 && r.h > 0 && r.contains({e.x, e.y}); };
        switch (e.type) {
        case InputEvent::FocusLost:
        case InputEvent::Cancel:
            blur();
            return false;
        case InputEvent::PointerLeave:
            state_.hovered = state_.pressed = false;
            return captured_;
        case InputEvent::MouseMove: {
            bool in = inside();
            state_.hovered = in;
            state_.pressed = captured_ && in;
            return captured_;
        }
        case InputEvent::MouseDown:
            if (!inside()) { state_.focused = false; return false; }
            captured_ = state_.hovered = state_.pressed = state_.focused = true;
            return true;
        case InputEvent::MouseUp: {
            if (!captured_) return false;
            bool in = inside();
            captured_ = state_.pressed = false;
            state_.hovered = in;
            if (in && onClick) onClick();
            return true;
        }
        case InputEvent::KeyDown:
            if (e.keyCode == KeyCode::Escape && captured_) { captured_ = state_.pressed = false; return true; }
            if (state_.focused && !captured_ && !e.cmd && !e.ctrl && !e.alt &&
                (e.ch == ' ' || e.keyCode == KeyCode::Return || e.keyCode == KeyCode::KeypadEnter)) {
                if (onClick) onClick();
                return true;
            }
            return false;
        default: return false;
        }
    }

    void draw(const ElementContext& ctx, DrawList& out, Vec4 clip = {}) const {
        Rect r = bounds();
        if (r.w <= 0 || r.h <= 0) return;
        auto s = state_;
        if (!ctx.windowActive) s.focused = s.pressed = false;
        auto tc = themeFor(ctx);
        Vec4 idle = emphasized ? tc.accentBlue : (ctx.darkMode ? Vec4::rgba(1, 1, 1, .14f) : Vec4::rgba(0, 0, 0, .065f));
        Vec4 fg = emphasized ? Vec4::hex(0xffffff) : tc.textPrimary;
        auto cfg = config;
        if (emphasized) {
            if (!cfg.pressedColor) cfg.pressedColor = tc.accentBlueClicked;
            if (!cfg.borderColor) cfg.borderColor = Vec4{};
            cfg.borderWidth = 0.f;
        }
        drawPushButton(ctx, out, r, label, idle, fg, clip, overlay, cfg.cornerRadius, &cfg, s);
    }
};

// Stateful macOS checkbox with optional tick/untick transition animation (`config.animate`).
class Checkbox {
    ControlState state_;
    bool captured_ = false;
    bool checked_ = false;
    float anim_ = 0.f;
  public:
    Rect frame{};
    std::string label;
    CheckboxRadioConfig config;
    bool overlay = false;
    bool mixed = false;
    std::function<void(bool)> onChange;

    bool checked() const { return checked_; }
    float animationProgress() const { return anim_; }
    bool isAnimating() const {
        if (!config.animate) return false;
        const float target = (checked_ || mixed) ? 1.f : 0.f;
        return std::abs(anim_ - target) > 0.001f;
    }
    void setChecked(bool v, bool snap = false) {
        checked_ = v;
        if (snap || !config.animate) anim_ = (checked_ || mixed) ? 1.f : 0.f;
    }
    void tick(float dt) {
        stepCheckboxAnim(anim_, checked_ || mixed, dt, config.animationDuration, config.animate);
    }
    ControlState state() const { return state_; }
    void setEnabled(bool enabled) {
        state_.enabled = enabled;
        if (!enabled) captured_ = state_.hovered = state_.pressed = state_.focused = false;
    }
    bool input(const InputEvent& e) {
        if (!state_.enabled) return false;
        auto inside = [&] { return frame.w > 0 && frame.h > 0 && frame.contains({e.x, e.y}); };
        switch (e.type) {
        case InputEvent::FocusLost:
        case InputEvent::Cancel:
            captured_ = state_.hovered = state_.pressed = state_.focused = false;
            return false;
        case InputEvent::MouseMove: {
            bool in = inside();
            state_.hovered = in;
            state_.pressed = captured_ && in;
            return captured_;
        }
        case InputEvent::MouseDown:
            if (!inside()) { state_.focused = false; return false; }
            captured_ = state_.hovered = state_.pressed = state_.focused = true;
            return true;
        case InputEvent::MouseUp: {
            if (!captured_) return false;
            bool in = inside();
            captured_ = state_.pressed = false;
            state_.hovered = in;
            if (in) {
                mixed = false;
                checked_ = !checked_;
                if (!config.animate) anim_ = checked_ ? 1.f : 0.f;
                if (onChange) onChange(checked_);
            }
            return true;
        }
        default: return false;
        }
    }
    void draw(const ElementContext& ctx, DrawList& out, Vec4 clip = {}) const {
        if (frame.w <= 0 || frame.h <= 0) return;
        float t = config.animate ? (anim_ * anim_ * (3.f - 2.f * anim_)) : ((checked_ || mixed) ? 1.f : 0.f);
        auto tc = themeFor(ctx);
        drawCheckbox(ctx, out, tc, frame.x, frame.y + (frame.h - config.size) * .5f, checked_, label, clip,
                     &config, state_, mixed, overlay, t);
    }
};
} // namespace lg
