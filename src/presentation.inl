// Included by elements.hpp
#pragma once
namespace lg {

// Assign to View::layout. A zero column count adapts to the available width.
struct GridLayout {
    size_t columns = 0;
    float minWidth = 144, rowHeight = 100, columnGap = 12, rowGap = 12;
    size_t count(float width) const {
        float gap = std::max(0.f,columnGap);
        return columns ? columns : size_t(std::max(1.f,std::floor((width+gap)/(std::max(1.f,minWidth)+gap))));
    }
    float contentHeight(float width, size_t items) const {
        if (!items) return 0;
        auto rows = (items-1)/count(width)+1;
        return rows*std::max(0.f,rowHeight)+(rows-1)*std::max(0.f,rowGap);
    }
    std::vector<Rect> operator()(const View& view, Rect area, bool rtl) const {
        auto n = count(area.w);
        float gap = std::max(0.f,columnGap);
        float w = std::max(0.f,(area.w-gap*(n-1))/n);
        float h = std::max(0.f,rowHeight);
        std::vector<Rect> frames(view.children.size());
        for (size_t i=0; i<frames.size(); ++i) {
            auto col = rtl ? n-1-i%n : i%n;
            frames[i] = {area.x+col*(w+gap),area.y+(i/n)*(h+std::max(0.f,rowGap)),w,h};
        }
        return frames;
    }
};

// Configurable rubber-band drag, squash-and-stretch, and spring rebound settings
// shared by ModalSheet and AlertPresenter.
struct ElasticPanelMotion {
    Vec2 offsetGain{0.028f, 0.028f}; // Initial translation per pt of pointer drag
    Vec2 maxOffset{5.5f, 4.8f};      // Asymptotic rubber-band translation limit in pt
    float stretchGain = 0.00015f;    // Initial axial stretch per pt of pointer drag
    float maxStretch = 0.032f;       // Asymptotic axial stretch limit (e.g. 0.032 = +3.2%)
    float squashCoupling = 0.72f;    // Perpendicular squash ratio relative to axial stretch
    float dragResponse = 0.14f;      // Spring response in seconds while dragging
    float dragDamping = 0.86f;       // Spring damping ratio while dragging
    float releaseResponse = 0.22f;   // Spring response in seconds on release
    float releaseDamping = 0.62f;    // Spring damping ratio on release (lower = bouncier)
    DragStretchStyle dragStretchStyle = DragStretchStyle::Liquid;
};

// Rubber-band drag translation and volume-preserving squash-and-stretch with a
// bouncy spring return for modal alerts and floating sheets.
struct ElasticPanelDrag {
    bool captured = false;
    bool followsContent = false;
    Vec2 origin{};
    Vec2 pointer{};
    Spring2D offsetSpring{{0.f, 0.f}, 0.14f, 0.86f};
    Spring2D stretchSpring{{1.f, 1.f}, 0.14f, 0.86f};

    void reset() {
        captured = followsContent = false;
        origin = pointer = {};
        offsetSpring.snap({0.f, 0.f});
        stretchSpring.snap({1.f, 1.f});
    }
    void onPointerDown(Vec2 pt, const ElasticPanelMotion& cfg = {}) {
        followsContent = false;
        captured = true;
        origin = pointer = pt;
        offsetSpring.setTarget({0.f, 0.f});
        stretchSpring.setTarget(targetStretch(cfg));
    }
    // The child retains capture. Alert actions can lift the panel on contact,
    // while scrollable content waits for a drag.
    void followContent(Vec2 pt, bool liftOnPress = false) {
        onPointerUp();
        followsContent = true;
        captured = liftOnPress;
        origin = pointer = pt;
    }
    void onPointerMove(Vec2 pt, const ElasticPanelMotion& cfg = {}) {
        if (followsContent && !captured && std::hypot(pt.x-origin.x,pt.y-origin.y)>5.f)
            captured = true;
        if (!captured) return;
        pointer = pt;
        offsetSpring.setTarget(targetOffset(cfg));
        stretchSpring.setTarget(targetStretch(cfg));
    }
    void onPointerUp() {
        captured = followsContent = false;
        offsetSpring.setTarget({0.f, 0.f});
        stretchSpring.setTarget({1.f, 1.f});
    }
    void cancel() { onPointerUp(); }

    static float resisted(float travel, float limit) {
        if (!(limit > 0.f) || !std::isfinite(travel) || !std::isfinite(limit)) return 0.f;
        const float r = travel / limit;
        return travel / std::sqrt(1.f + r * r);
    }
    Vec2 targetOffset(const ElasticPanelMotion& cfg = {}) const {
        if (!captured) return {0.f, 0.f};
        const Vec2 d = pointer - origin;
        const float gx = std::max(0.f, cfg.offsetGain.x);
        const float gy = std::max(0.f, cfg.offsetGain.y);
        if (cfg.dragStretchStyle == DragStretchStyle::Liquid) {
            // Respect independent axis limits while sharing travel on diagonals.
            const float x = cfg.maxOffset.x > 0 ? d.x * gx : 0.f;
            const float y = cfg.maxOffset.y > 0 ? d.y * gy : 0.f;
            const float rx = cfg.maxOffset.x > 0 ? x / cfg.maxOffset.x : 0.f;
            const float ry = cfg.maxOffset.y > 0 ? y / cfg.maxOffset.y : 0.f;
            const float divisor = std::hypot(1.f, rx, ry);
            return std::isfinite(divisor) ? Vec2{x,y} / divisor : Vec2{};
        }
        return {resisted(d.x * gx, cfg.maxOffset.x), resisted(d.y * gy, cfg.maxOffset.y)};
    }
    Vec2 targetStretch(const ElasticPanelMotion& cfg = {}) const {
        if (!captured) return {1.f, 1.f};
        const Vec2 d = pointer - origin;
        const float gain = std::max(0.f, cfg.stretchGain);
        const float maxS = clampf(cfg.maxStretch, 0.f, 0.35f);
        const float squash = clampf(cfg.squashCoupling, 0.f, 1.5f);
        if (cfg.dragStretchStyle == DragStretchStyle::Liquid) {
            if (maxS == 0 || gain == 0) return {1,1};
            const float length = std::hypot(d.x, d.y);
            if (!std::isfinite(length)) return {1,1};
            const float strain = resisted(length * gain, maxS);
            // Transfer the initial lift into axial stretch within maxStretch.
            const float base = 1.f + .4f * (maxS - strain);
            const Vec2 direction = length > 0 ? d / length : Vec2{};
            Vec2 result = detail::directionalStretch(direction, strain, strain * squash, base);
            return {clampf(result.x, .65f, 1.35f), clampf(result.y, .65f, 1.35f)};
        }
        const float ax = resisted(std::abs(d.x) * gain, maxS);
        const float ay = resisted(std::abs(d.y) * gain, maxS);
        return {clampf(1.f + ax - ay * squash, 0.65f, 1.35f),
                clampf(1.f + ay - ax * squash, 0.65f, 1.35f)};
    }
    void step(float dt, bool enabled, bool reducedMotion = false, const ElasticPanelMotion& cfg = {}) {
        if (!enabled || reducedMotion) {
            reset();
            return;
        }
        const float resp = clampf(captured ? cfg.dragResponse : cfg.releaseResponse, 0.04f, 2.f);
        const float damp = clampf(captured ? cfg.dragDamping : cfg.releaseDamping, 0.10f, 2.f);
        offsetSpring.x.response = offsetSpring.y.response = resp;
        offsetSpring.x.dampingRatio = offsetSpring.y.dampingRatio = damp;
        stretchSpring.x.response = stretchSpring.y.response = resp;
        stretchSpring.x.dampingRatio = stretchSpring.y.dampingRatio = damp;
        offsetSpring.setTarget(targetOffset(cfg));
        stretchSpring.setTarget(targetStretch(cfg));
        if (dt > 0.f) {
            offsetSpring.step(dt);
            stretchSpring.step(dt);
        }
    }
    bool animating() const {
        return offsetSpring.x.moving() || offsetSpring.y.moving() ||
               stretchSpring.x.moving() || stretchSpring.y.moving();
    }
    Vec2 offset() const { return offsetSpring.value(); }
    Vec2 stretch() const { return stretchSpring.value(); }
};

namespace detail {
struct OverlaySurfaceStart {
    size_t glass = 0, rects = 0, texts = 0, images = 0;
    size_t textTints = 0;
    uint8_t basePriority = 0;
};

inline OverlaySurfaceStart beginOverlaySurface(const DrawList& out) {
    return {out.glassOverlay.size(), out.uiOverlayRects.size(), out.texts.size(), out.images.size(),
            out.textTints.size(),
            out.currentOverlayPriority()};
}

inline void finishOverlaySurface(DrawList& out, const OverlaySurfaceStart& start,
                                 Vec2 pivot, Vec2 offset, Vec2 stretch, float opacity) {
    const bool hasTransform = std::abs(offset.x) > 0.01f || std::abs(offset.y) > 0.01f ||
                              std::abs(stretch.x - 1.f) > 0.0003f || std::abs(stretch.y - 1.f) > 0.0003f;
    const bool hasFade = opacity < 0.999f;
    if (!hasTransform && !hasFade) return;

    const uint8_t minEscape = static_cast<uint8_t>(DrawList::OverlayLayer::Menu);
    auto escapes = [&](uint8_t prio) { return prio > start.basePriority && prio >= minEscape; };
    auto pt = [&](float x, float y) -> Vec2 {
        return {pivot.x + offset.x + (x - pivot.x) * stretch.x,
                pivot.y + offset.y + (y - pivot.y) * stretch.y};
    };
    auto rect = [&](Rect r) -> Rect {
        const Vec2 p = pt(r.x, r.y);
        return {p.x, p.y, r.w * stretch.x, r.h * stretch.y};
    };
    auto clip = [&](Vec4& c) {
        if (c.z > 0.f && c.w > 0.f) {
            const Rect r = rect({c.x, c.y, c.z, c.w});
            c = {r.x, r.y, r.w, r.h};
        }
    };
    const float meanScale = 0.5f * (stretch.x + stretch.y);

    for (size_t i = start.glass; i < out.glassOverlay.size(); ++i) {
        if (escapes(out.overlayPriorityAtGlass(i))) continue;
        auto& g = out.glassOverlay[i];
        if (hasTransform) {
            const uint32_t count = std::min<uint32_t>(g.shapeCount, kMaxShapesPerGroup);
            for (uint32_t s = 0; s < count; ++s) {
                const Vec2 c = pt(g.shapes[s].cx, g.shapes[s].cy);
                g.shapes[s].cx = c.x;
                g.shapes[s].cy = c.y;
                if (g.shapes[s].radius < -0.5f) {
                    g.shapes[s].hx *= stretch.x;
                    g.shapes[s].hy *= stretch.y;
                } else {
                    g.shapes[s].stretchX *= stretch.x;
                    g.shapes[s].stretchY *= stretch.y;
                }
            }
            if (g.hoverAmount > 0.001f || g.pressAmount > 0.001f || g.contactExposure != 0) {
                const Vec2 p = pt(g.pointerX, g.pointerY);
                g.pointerX = p.x;
                g.pointerY = p.y;
            }
            g.mergeSmoothness *= meanScale;
            g.shadowBlur *= meanScale;
            g.shadowOffsetY *= stretch.y;
            clip(g.clipRect);
        }
        if (hasFade) {
            g.transparency = clampf(1.f - (1.f - g.transparency) * opacity, 0.f, 1.f);
            g.shadowAlpha *= opacity;
        }
    }
    for (size_t i = start.rects; i < out.uiOverlayRects.size(); ++i) {
        if (escapes(out.overlayPriorityAtRect(i))) continue;
        auto& r = out.uiOverlayRects[i];
        if (hasTransform) {
            const Rect box = rect({r.x, r.y, r.w, r.h});
            r.x = box.x; r.y = box.y; r.w = box.w; r.h = box.h;
            if (r.radius > 0.f) r.radius = std::min(r.radius * meanScale, 0.5f * std::min(r.w, r.h));
            r.borderWidth *= meanScale;
            r.shadowBlur *= meanScale;
            r.shadowOffsetY *= stretch.y;
            clip(r.clipRect);
        }
        if (hasFade) {
            r.fillColor.w *= opacity;
            r.borderColor.w *= opacity;
            r.shadowColor.w *= opacity;
        }
    }
    for (size_t i = start.texts; i < out.texts.size(); ++i) {
        auto& t = out.texts[i];
        if (t.tier != 2 || escapes(out.overlayPriorityAtText(i))) continue;
        if (hasTransform) {
            const Vec2 p = pt(t.x, t.y);
            t.x = p.x; t.y = p.y;
            const float prevY = t.drawScaleY > 0.01f ? t.drawScaleY : t.drawScale;
            t.drawScale *= stretch.x;
            t.drawScaleY = prevY * stretch.y;
            t.snapToPixels = false;
            clip(t.clipRect);
        }
        if (hasFade) t.color.w *= opacity;
    }
    if (hasTransform && start.textTints < out.textTints.size()) {
        std::vector<bool> transformed(out.textTints.size() - start.textTints, false);
        for (size_t i = start.texts; i < out.texts.size(); ++i) {
            const auto& t = out.texts[i];
            if (t.tier != 2 || !t.tint || escapes(out.overlayPriorityAtText(i))) continue;
            const size_t idx = size_t(t.tint) - 1;
            if (idx >= start.textTints && idx < out.textTints.size() && !transformed[idx - start.textTints]) {
                transformed[idx - start.textTints] = true;
                auto& tt = out.textTints[idx];
                tt.frame = rect(tt.frame);
                tt.radius *= meanScale;
            }
        }
    }
    for (size_t i = start.images; i < out.images.size(); ++i) {
        auto& img = out.images[i];
        if (img.style.layer != ImageLayer::Overlay || escapes(out.overlayPriorityAtImage(i))) continue;
        if (hasTransform) {
            img.frame = rect(img.frame);
            img.style.radius *= meanScale;
            clip(img.style.clipRect);
        }
        if (hasFade) img.style.opacity *= opacity;
    }
}
} // namespace detail

// In-window alternative to a native WindowKind::Sheet. Route events here first.
// The host owns the content and can veto dismissal while validation is pending.
class ModalSheet {
    bool visible_ = false;
    bool closing_ = false;
    bool stepped_ = false;
    Rect frame_{};
    float openedAt_ = -1.f;
    float closedAt_ = -1.f;
    float closeStartP_ = 1.f;
    float lastP_ = 0.f;
    float lastTime_ = 0.f;
    float prevDrawTime_ = -1.f;
    ElasticPanelDrag drag_{};
public:
    Vec2 size{420,280};
    float margin = 16;
    bool dismissOnEscape = true, dismissOnOutsideClick = false;
    bool dimBackdrop = true;
    bool drawGlassBacking = true;
    bool interactiveMotion = true;
    ElasticPanelMotion elasticMotion{};
    float verticalAlignment = 0.50f;
    GlassStyleOverride style;
    ControlPainter content;
    std::function<bool(const InputEvent&)> onInput;
    std::function<bool()> shouldDismiss;
    std::function<void()> onDismiss;

    bool isOpen() const { return visible_; }
    bool isRendered() const { return visible_ || closing_; }
    bool animating() const { return (visible_ && lastP_ < 0.999f) || closing_ || (interactiveMotion && drag_.animating()); }
    Rect frame() const { return frame_; }
    Vec2 dragOffset() const { return drag_.offset(); }
    Vec2 dragStretch() const { return drag_.stretch(); }
    void tick(float seconds, bool reducedMotion = false) {
        drag_.step(seconds, interactiveMotion, reducedMotion, elasticMotion);
        stepped_ = true;
    }
    void open() {
        if (!visible_) {
            openedAt_ = -1.f;
            prevDrawTime_ = -1.f;
            closing_ = false;
            stepped_ = false;
            drag_.reset();
        }
        visible_ = true;
    }
    bool dismiss() {
        if (!visible_ || (shouldDismiss && !shouldDismiss())) return false;
        visible_ = false;
        closing_ = true;
        closeStartP_ = std::max(0.05f, lastP_);
        closedAt_ = lastTime_;
        openedAt_ = -1.f;
        drag_.cancel();
        if (auto notify = onDismiss) notify();
        return true;
    }
    bool input(const InputEvent& e) {
        if (!visible_) return false;
        using E = InputEvent;
        const bool lifecycle = e.type == E::FocusLost || e.type == E::FocusGained || e.type == E::Cancel;
        if (e.type == E::FocusLost || e.type == E::Cancel) drag_.cancel();
        const Vec2 point{e.x,e.y};
        if (drag_.captured || drag_.followsContent) {
            const bool owned = !drag_.followsContent;
            if (e.type == E::MouseMove) drag_.onPointerMove(point, elasticMotion);
            if (e.type == E::MouseUp) drag_.onPointerUp();
            if (owned && (e.type == E::MouseMove || e.type == E::MouseUp)) return true;
        }
        if (onInput && onInput(e)) {
            if (visible_ && interactiveMotion && e.type == E::MouseDown && frame_.contains(point))
                drag_.followContent(point);
            return !lifecycle;
        }
        if ((e.type == E::KeyDown && e.keyCode == KeyCode::Escape && dismissOnEscape) ||
            ((e.type == E::MouseDown || e.type == E::ContextMenu || e.type == E::MiddleMouseDown) &&
             dismissOnOutsideClick && !frame_.contains({e.x,e.y}))) dismiss();
        else if (interactiveMotion && e.type == E::MouseDown && frame_.contains({e.x, e.y})) {
            drag_.onPointerDown({e.x, e.y}, elasticMotion);
        }
        return !lifecycle;
    }
    void draw(const ElementContext& ctx, DrawList& out) {
        const float dt = (prevDrawTime_ >= 0.f && ctx.time >= prevDrawTime_)
            ? std::min(0.1f, ctx.time - prevDrawTime_) : 0.f;
        prevDrawTime_ = ctx.time;
        lastTime_ = ctx.time;
        if (!visible_ && !closing_) return;
        if (!stepped_) drag_.step(dt, interactiveMotion, ctx.reducedMotion, elasticMotion);
        stepped_ = false;
        float pad = std::max(0.f,margin);
        float w = clampf(size.x,0,std::max(0.f,ctx.vpW-2*pad));
        float h = clampf(size.y,0,std::max(0.f,ctx.vpH-2*pad));
        if (w<=0 || h<=0) { closing_ = false; drag_.reset(); return; }
        float p = 1.f;
        if (visible_) {
            if (openedAt_ < 0.f) openedAt_ = ctx.time;
            constexpr float openDuration = 0.22f;
            float u = clampf((ctx.time - openedAt_) / openDuration, 0.f, 1.f);
            float inv = 1.f - u;
            p = 1.f - inv * inv * inv;
            lastP_ = p;
        } else {
            constexpr float closeDuration = 0.20f;
            float u = clampf((ctx.time - closedAt_) / closeDuration, 0.f, 1.f);
            if (u >= 1.f) {
                closing_ = false;
                lastP_ = 0.f;
                frame_ = {};
                drag_.reset();
                return;
            }
            float inv = 1.f - u;
            float ease = 1.f - inv * inv * inv;
            p = closeStartP_ * (1.f - ease);
            lastP_ = p;
        }
        const float targetY = std::max(pad, std::round((ctx.vpH - h) * clampf(verticalAlignment, 0.f, 1.f)));
        const float y = std::round(targetY - 18.f * (1.f - p));
        frame_ = {std::round((ctx.vpW - w) * .5f), y, w, h};
        DrawList::ScopedOverlayGroup sheetScope(out, DrawList::OverlayLayer::Panel);
        if (dimBackdrop) {
            const float scrimAlpha = (ctx.darkMode ? 0.42f : 0.28f) * p;
            out.uiOverlayRects.push_back(makeRectCmd(ctx, {0.f, 0.f, ctx.vpW, ctx.vpH}, 0.f,
                                                     Vec4::rgba(0.f, 0.f, 0.f, scrimAlpha)));
        }
        const auto surfaceStart = detail::beginOverlaySurface(out);
        if (drawGlassBacking) {
            drawFloatingPanel(ctx, out, frame_, style);
        } else {
            out.beginOverlayGroup(DrawList::OverlayLayer::Panel);
        }
        if (content) content(ctx,out,frame_,{});
        detail::finishOverlaySurface(out, surfaceStart, frame_.center(),
                                     interactiveMotion ? drag_.offset() : Vec2{0.f, 0.f},
                                     interactiveMotion ? drag_.stretch() : Vec2{1.f, 1.f}, p);
    }
};
} // namespace lg
