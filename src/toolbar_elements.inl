// Included by elements.hpp
#pragma once
namespace lg {
// The page begins at the lower edge of the floating controls. Keep the
// same origin for drawing, hit testing and viewport sizing.
inline constexpr float toolbarGlassUnderlap = 8.f;


// Metal supports an extra reflection pass. Other renderers use the regular scroll edge.
enum class ToolbarReflection { Disabled, Top, Side };

// Pass the actual chrome bounds. Only the refractive material extends into
// the page. Frost controls the blur independently of the optical footprint.
inline void drawToolbarBackdrop(const ElementContext& ctx, DrawList& out, Rect chrome,
                                bool refractive, float frost, Vec4 tint, float opacity = 1.f,
                                ToolbarReflection reflection = ToolbarReflection::Disabled) {
    if (chrome.w <= 0.f || chrome.h <= 0.f || opacity <= .002f) return;
#ifdef __APPLE__
    if (refractive && reflection != ToolbarReflection::Disabled) {
        const bool isVerticalRail = reflection == ToolbarReflection::Side;
        ToolbarReflectionCmdGPU cmd{};
        cmd.x = chrome.x;
        cmd.y = chrome.y;
        cmd.w = chrome.w;
        cmd.h = chrome.h;
        cmd.fadeBottom = isVerticalRail ? 0.f : 12.f;
        cmd.lipHeight = isVerticalRail ? 0.f : std::min(9.5f, chrome.h * 0.22f);
        cmd.frost = clampf(frost, 0.f, 24.f);
        cmd.opacity = clampf(opacity, 0.f, 1.f);
        cmd.refractionDepth = isVerticalRail ? 0.f : std::min(28.5f, chrome.h * 0.56f);
        cmd.dispersion = 0.145f;
        cmd.cornerRadius = 26.f;
        cmd.saturation = ctx.darkMode ? 1.38f : 1.82f;
        cmd.tintColor = tint;
        cmd.clipRect = Vec4{0.f, 0.f, 0.f, 0.f};
        cmd.viewportW = ctx.vpW;
        cmd.viewportH = ctx.vpH;
        cmd.darkMode = ctx.darkMode ? 1u : 0u;
        cmd.mode = isVerticalRail ? 1u : 0u;
        if (ctx.windowActive && !ctx.darkMode && ctx.displayHeadroom > 1.02f && ctx.hdrMaxHeadroom > 1.02f) {
            const float lin = std::min(ctx.displayHeadroom, 1.20f);
            cmd.hdrHeadroom = std::min(ctx.hdrMaxHeadroom, 1.055f * std::pow(lin, 1.f / 2.4f) - .055f);
        } else {
            cmd.hdrHeadroom = 1.0f;
        }
        out.toolbarReflections.push_back(cmd);
        return;
    }
#endif
    const float edge = refractive ? 26.f : 0.f;
    // The adjustable frost belongs to Liquid Glass. Default has its own
    // fixed Gaussian radius, independent of the saved Liquid Glass setting.
    const float radius = clampf(frost, 0.f, 24.f);
    const float blur = !refractive ? 1.f : radius <= 8.f ? radius / 16.f
                                                        : .5f + (radius - 8.f) / 32.f;
    chrome.h += edge;
    drawScrollEdgeEffect(ctx, out, chrome, edge, tint, blur, opacity);
    auto& surface = out.glassMain.back();
    if (refractive) {
        surface.refractionAmount = 2.25f;
        surface.dispersion = 0.f;
        surface.saturation = 1.98f;
        // Reference toolbar white is 244 nits over a 203-nit page.
        surface.hdrMaxHeadroom = toolbarGlassCeiling(surface, 1.20f);
    } else {
        surface.toolbarSurface = 1;
        surface.saturation = 1.f;
        surface.hdrMaxHeadroom = 1.f;
        surface.hdrDisplayHeadroom = 1.f;
        surface.hdrRestingExposure = 1.f;
        surface.hdrHoverShine = 0.f;
        surface.hdrPressShine = 0.f;
    }
}

// The host can paint a favicon or extension icon in uiMainRects / text tier 1.
// The final argument is the current opacity, including inactive-window fading.
using ToolbarArtwork = std::function<void(const ElementContext &, DrawList &, Rect, float)>;

inline ToolbarArtwork imageArtwork(Image image, ImageStyle style = {}) {
    return [image = std::move(image),style](const ElementContext&, DrawList& out, Rect box, float alpha) {
        auto resolved = style;
        resolved.opacity *= alpha;
        out.drawImage(image,box,resolved);
    };
}

inline Vec4 toolbarInk(const ElementContext &c, float opacity) {
    return Vec4::hex(c.darkMode ? 0xFFFFFF : 0, opacity);
}
// Keep host artwork on its original drawing tier. On focus loss, map the
// palette once per command so overlapping paths do not accumulate opacity.
inline void drawToolbarArtwork(const ElementContext &c, DrawList &out, const ToolbarArtwork &draw, Rect frame,
                               float opacity, float emphasis) {
    if (!draw) return;
    auto image = out.images.size();
    auto first = out.uiMainRects.size();
    auto label = out.texts.size();
    draw(c, out, frame, opacity);
    if (c.windowActive) return;
    for (; image < out.images.size(); ++image) {
        out.images[image].inactive = clampf(1-emphasis,0,1);
        out.images[image].dark = c.darkMode;
    }
    auto mute = [&](Vec4 &color) {
        float luma = .213f * color.x + .715f * color.y + .072f * color.z;
        float tone = c.darkMode ? .59f - .42f * luma : .645f + .285f * clampf((luma - .56f) / .44f, 0, 1);
        color = lerp4({tone, tone, tone, color.w}, color, emphasis);
    };
    for (; first < out.uiMainRects.size(); ++first) {
        mute(out.uiMainRects[first].fillColor);
        mute(out.uiMainRects[first].borderColor);
    }
    for (; label < out.texts.size(); ++label)
        mute(out.texts[label].color);
}
// Truncate at a UTF-8 boundary, using the backend that will draw the label.
inline std::string fitToolbarLabel(Renderer &renderer, const std::string &text, float width) {
    return renderer.fitText(text, width, 13, FontWeight::Regular);
}

struct ToolbarIcon {
    std::string symbol;
    float size = 16;
    ToolbarArtwork artwork;
    bool enabled = true;
    Vec2 opticalOffset{};
    float opacity = .875f;
    float highlightDiameter = 30;
    FontWeight weight = FontWeight::Regular;
    float hoverTint = .04f, pressedTint = .04f;
    std::optional<Vec4> foreground, highlightColor;
};

struct ToolbarPress {
    Spring1D lift{0, .22f, .85f};
    void tick(float dt, bool captured) {
        if (captured)
            lift.snap(1);
        else {
            lift.target = 0;
            lift.step(dt);
        }
    }
};

struct ToolbarTransform {
    Rect frame{};
    float scale = 1;
    bool interactive = true;
};

inline ToolbarTransform drawToolbarSurface(const ElementContext &c, DrawList &out, Rect frame, bool hovered = false,
                                           float press = 0, const GlassStyleOverride &glassStyle = {}) {
    if (frame.w <= 1 || frame.h <= 0) return {};
    bool interactive = glassStyle.effectIsInteractive.value_or(true) &&
                       (!c.custom || c.custom->globalGlass.effectIsInteractive.value_or(true));
    float lift = interactive && c.windowActive ? clampf(press, 0, 1) : 0;
    float hover = hovered ? 1.f : 0.f;
    // A held control grows about the group's center. At 2x each end
    // moves two pixels and adjacent symbols stay attached to the material.
    float scale = 1 + 2 * lift / frame.w;
    auto glass = makeGlassCmd(c, frame.inset(.5f, 0), frame.h / 2,
                              glassStyle.variant.value_or(GlassVariant::ControlPill), {}, {}, hover, lift, 0, 1,
                              scale, 1 + 2 * lift / frame.h);
    if (c.frostedToolbar && c.darkMode) {
        glass.toolbarSurface = 1;
        glass.fillColor = Vec4::hex(0x2a2a2d, .62f);
        glass.faceBlack = .05f;
        glass.faceWhite = .80f;
        glass.maxLuma = .46f;
        glass.bleedAmount = 0.f;
        glass.rimHighlightAmount = .17f * c.optRim;
        glass.shadowAlpha = .09f * c.optShadow;
        if (c.custom) applyGlassOverride(glass, c.custom->globalGlass);
    } else if (c.darkMode && c.blackBackdrop) {
        glass.toolbarSurface = 1;
        glass.faceBlack = .085f;
        glass.fillColor = Vec4::hex(0x484848, .22f);
        glass.rimHighlightAmount = .28f;
        if (c.custom) applyGlassOverride(glass, c.custom->globalGlass);
    }
    glass.shadowAlpha *= c.windowActive ? .28f : 0;
    glass.shadowOffsetY = 6;
    glass.shadowBlur = 6;
    // Keep the center legible while the rim reacts to pointer movement.
    if (!c.custom || !c.custom->globalGlass.hoverRimBias) glass.hoverRimBias = .97f;
    applyGlassOverride(glass, glassStyle);
    if (!interactive) glass.hoverAmount = glass.pressAmount = 0;
    if (c.windowActive) {
        out.glassMain.push_back(glass);
        detail::paintContactLens(c, out, glass, glass.pressAmount);
    } else {
        // Inactive toolbar groups flatten into neutral material. Keep a thin
        // perimeter and allow the window backdrop to show through.
        const bool black = c.darkMode && c.blackBackdrop && !c.frostedToolbar;
        Vec4 face = black        ? Vec4::hex(0x141414)
                    : c.darkMode ? Vec4::hex(0x454549, .65f)
                                 : Vec4::hex(0xdfdfdf, .47f);
        if (c.frostedToolbar && c.darkMode) face = Vec4::hex(0xffffff, .085f);
        out.uiMainRects.push_back(makeRectCmd(c, frame.inset(.25f), frame.h / 2 - .25f, face,
                                              toolbarInk(c, black        ? 0.f
                                                            : c.darkMode ? .07f
                                                                         : .175f),
                                              .5f, {}, 0, 0, {}, 9));
    }

    return {frame, scale, interactive};
}

inline void drawToolbarDivider(const ElementContext &c, DrawList &out, Rect r) {
    out.uiMainRects.push_back(makeRectCmd(c, r, 0, toolbarInk(c, .22f)));
}

// The returned center includes optical correction and the surface's press scale.
inline Vec2 drawToolbarIcon(const ElementContext &c, DrawList &out, Rect r, const ToolbarIcon &b,
                            bool hovered = false, bool pressed = false, ToolbarTransform transform = {}) {
    const auto [surface, scale, interactive] = transform;
    Rect frame = surface.w > 0 ? surface : r;
    float h = c.windowActive && hovered && b.enabled ? 1.f : 0.f;
    float p = c.windowActive && pressed && b.enabled ? 1.f : 0.f;
    float emphasis = c.windowActive && interactive && b.enabled ? clampf(h + p, 0, 1) : 0;
    float a = b.enabled ? 1.f : .32f;
    Vec2 pt = r.center() + b.opticalOffset;
    pt.x = frame.center().x + (pt.x - frame.center().x) * scale;
    float tint = interactive ? h * b.hoverTint + p * b.pressedTint : 0;
    if (!c.windowActive) tint = .042f * emphasis;
    if (tint > .001f) {
        float d = std::min(frame.h, b.highlightDiameter) * scale;
        if (!c.windowActive && b.highlightDiameter >= frame.h - 2) d = frame.h;
        if (r.w == frame.w) d = frame.h - 1;
        auto highlight = b.highlightColor.value_or(toolbarInk(c, 1));
        highlight.w *= tint * (c.darkMode ? 1.75f : 1.f);
        out.uiMainRects.push_back(makeRectCmd(c, {pt.x - d / 2, frame.center().y - d / 2, d, d}, d / 2,
                                              highlight));
    }
    if (b.artwork) {
        float d = b.size * scale;
        drawToolbarArtwork(c, out, b.artwork, {pt.x - d / 2, pt.y - d / 2, d, d}, a, emphasis);
    } else {
        float muted = c.darkMode ? .28f * b.opacity : .33f * b.opacity * b.opacity;
        float opacity = c.windowActive ? b.opacity : lerpf(muted, b.opacity, emphasis);
        auto ink = b.foreground.value_or(toolbarInk(c, 1));
        ink.w *= opacity * a;
        putTextCmd(c, out, b.symbol, pt.x, pt.y, b.size, b.weight, ink, 1, 1, {}, scale);
    }

    return pt;
}

struct BadgeStyle {
    Vec2 offset{10.4f, -18};
    float radius = 7.5f;
    std::optional<float> width, height, fontSize;
    Vec4 foreground = Vec4::hex(0xffffff);
    FontWeight weight = FontWeight::Bold;
};
inline void drawToolbarBadge(const ElementContext &c, DrawList &out, Vec2 pt, const std::string &label,
                             Vec4 color = Vec4::hex(0x344D5D), float emphasis = 0, float a = 1,
                             const BadgeStyle &style = {}) {
    if (label.empty()) return;
    bool small = c.darkMode && label.size() == 1;
    float w = small ? 12.f : std::max(18.f, 10.f + 7.f * label.size());
    w = style.width.value_or(w);
    Rect badge{pt.x + style.offset.x - w / 2, pt.y + style.offset.y, w, style.height.value_or(small ? 12.f : 15.f)};
    if (badge.w <= 0 || badge.h <= 0) return;
    Vec4 fill = c.windowActive || c.darkMode ? color : lerp4(Vec4::hex(0xa7a7a7), color, emphasis);
    fill.w *= a;
    out.uiMainRects.push_back(makeRectCmd(c, badge, style.radius, fill));
    Vec4 ink = style.foreground;
    ink.w *= a;
    putTextCmd(c, out, label, badge.center().x, badge.center().y - .5f, style.fontSize.value_or(small ? 8 : 10),
               style.weight, ink, 1);
}

inline void drawFloatingPanel(const ElementContext &c, DrawList &out, Rect box,
                              const GlassStyleOverride &panelStyle = {}) {
    auto cmd = makeGlassCmd(c, box, 24.f, panelStyle.variant.value_or(GlassVariant::Menu));
    cmd.menuSurface = 1u;
    cmd.shadowOffsetY = 6.f;
    cmd.shadowBlur = 18.f;
    cmd.shadowAlpha = (c.darkMode ? 0.24f : 0.095f) * c.optShadow;
    if (!c.darkMode) cmd.fillColor = c.materialStyle == MaterialStyle::Vibrant
        ? Vec4::rgba(1.f, 1.f, 1.f, clampf(.16f * c.optFillAlpha, 0.f, .95f))
        : Vec4::hex(0xfefefe, .88f);
    applyGlassOverride(cmd, panelStyle);
    out.beginOverlayGroup(DrawList::OverlayLayer::Panel);
    out.glassOverlay.push_back(cmd);
}

struct ToolTipStyle {
    float radius = 5, fontSize = 11;
    FontWeight weight = FontWeight::Regular;
    std::optional<Vec4> fill, foreground;
};
inline void drawToolTipLabel(const ElementContext &c, DrawList &out, Rect box, const std::string &label,
                             const ToolTipStyle &style = {}) {
    DrawList::ScopedOverlayGroup tipScope(out, DrawList::OverlayLayer::Tooltip);
    auto color = style.fill.value_or(Vec4::hex(c.darkMode ? 0x424245 : 0xe3e3e3, .97f));
    out.uiOverlayRects.push_back(makeRectCmd(c, box, style.radius, color));
    putTextCmd(c, out, label, box.center().x, box.center().y - .5f, style.fontSize, style.weight,
               style.foreground.value_or(toolbarInk(c, .82f)), 1, 2);
}

} // namespace lg
