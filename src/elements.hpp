#pragma once
#include "renderer.hpp"
#include "customization.hpp"
#include "platform.hpp"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace lg {

// Shared optical and viewport context passed to Liquid Glass UI elements.
struct ElementContext {
    float vpW = 1280.0f;
    float vpH = 840.0f;
    float time = 0.0f;
    Vec2 mouse{0.0f, 0.0f};
    bool darkMode = false;
    bool windowActive = true;
    float optRefract = 1.0f;
    float optBevel = 1.0f;
    float optBlur = 1.0f;
    float optDispersion = 0.0f;
    float optSaturation = 1.0f;
    float optRim = 1.0f;
    float optShadow = 1.0f;
    float optFillAlpha = 1.0f;
    bool enableHoverHdrShine = true; // Independently toggle hover pointer-following HDR shine
    bool enablePressHdrShine = true; // Independently toggle mouse-down/touch HDR shine
    float hdrHoverShine = 0.16f;     // Refined default hover shine (0 = off, 1 = strong)
    float hdrPressShine = 0.24f;     // Refined default mouse-down/touch shine (0 = off, 1 = strong)
    float hdrMaxHeadroom = 1.26f;    // Subtle EDR ceiling in extended sRGB (1.0 = pure SDR)
    bool pointerDown = false;
    const AppCustomization* custom = nullptr;
};

// Exact canonical macOS 27 drag liquid-gel wobble (~1.3 Hz natural cadence).
// Symmetric horizontal stretch on speed (left or right), vertical ring-down on brake/stop.
struct LiquidGelWobble {
    Spring1D wobble{0.0f, 0.72f, 0.38f};
    float prevMouseX = 0.0f;
    bool hasPrev = false;
    float dragVelX = 0.0f;
    float prevAbsSpeed = 0.0f;

    void reset() {
        wobble.snap(0.0f);
        dragVelX = prevAbsSpeed = 0.0f;
        hasPrev = false;
    }

    void step(float dt, float mouseX, bool mouseDown, bool dragging) {
        dt = clampf(dt, 0.001f, 0.05f);
        if (!hasPrev) { prevMouseX = mouseX; hasPrev = true; }
        float instVx = (mouseX - prevMouseX) / std::max(0.004f, dt);
        prevMouseX = mouseX;
        dragVelX = lerpf(dragVelX, mouseDown ? instVx : 0.0f, 1.0f - std::exp(-dt * 10.0f));
        float absSpeed = std::fabs(dragVelX);
        float dSpeed = absSpeed - prevAbsSpeed;
        prevAbsSpeed = absSpeed;
        if (mouseDown && dragging) {
            wobble.target = clampf(absSpeed * 0.00042f, 0.0f, 0.22f);
            wobble.velocity += clampf(dSpeed * 0.0014f, -1.1f, 1.1f);
        } else {
            wobble.target = 0.0f;
        }
        wobble.step(dt);
    }

    void tickPop() {
        wobble.velocity += 1.9f; // crisp jelly pop on tick jump
    }
};

struct DefaultGelTracker {
    LiquidGelWobble phys;
    bool steppedExplicitly = false;
    std::chrono::steady_clock::time_point lastWall{};
    bool hasWall = false;
    bool anyActive = false;
};

inline DefaultGelTracker& defaultGelTracker() {
    static thread_local DefaultGelTracker st;
    return st;
}

inline LiquidGelWobble& defaultLiquidGel() {
    return defaultGelTracker().phys;
}

// Shared silky show/hide spring for all LiftLayer crystal LensKnob bubbles.
inline void stepLensBubbleSpring(Spring1D& lens, bool active, float dt) {
    lens.response = active ? 0.42f : 0.38f;
    lens.dampingRatio = 0.82f;
    lens.target = active ? 1.0f : 0.0f;
    lens.step(dt);
}

inline void stepDefaultLiquidGel(float dt, float mouseX, bool mouseDown, bool dragging) {
    auto& st = defaultGelTracker();
    st.steppedExplicitly = true;
    st.phys.step(dt, mouseX, mouseDown, dragging);
}

inline float defaultLiquidGelValue(const ElementContext& ctx, bool lensActive) {
    auto& st = defaultGelTracker();
    if (!st.steppedExplicitly) {
        auto now = std::chrono::steady_clock::now();
        if (!st.hasWall) {
            st.lastWall = now;
            st.hasWall = true;
            st.phys.prevMouseX = ctx.mouse.x;
            st.phys.hasPrev = true;
        }
        float dt = std::chrono::duration<float>(now - st.lastWall).count();
        if (dt >= 0.004f) {
            st.phys.step(dt, ctx.mouse.x, ctx.pointerDown, st.anyActive || lensActive);
            st.lastWall = now;
            st.anyActive = lensActive;
        } else if (lensActive) {
            st.anyActive = true;
        }
    }
    return st.phys.wobble.value;
}

inline GlassCmdGPU makeGlassCmd(const ElementContext& ctx, const Rect& r, float radius,
                                GlassVariant variant, Vec4 tint = {}, Vec4 clip = {},
                                float hoverAmt = 0.0f, float pressAmt = 0.0f,
                                float focusAmt = 0.0f, float scale = 1.0f,
                                float sx = 1.0f, float sy = 1.0f) {
    GlassVariant effVar = ctx.windowActive ? variant : GlassVariant::Inactive;
    GlassOpticalParams p = makeGlassParams(effVar, ctx.darkMode, tint);
    float maxR = std::min(r.w, r.h) * 0.5f;
    float effR = std::clamp(radius, 0.0f, maxR);
    bool isLens = (effVar == GlassVariant::LensKnob);

    float rScale = clampf(effR / 26.0f, 0.55f, 1.0f);
    if (!isLens) {
        p.refractionAmount   *= rScale * ctx.optRefract;
        p.refractionHeight   *= ctx.optBevel;
        p.blurMix             = clampf(p.blurMix * ctx.optBlur, 0.0f, 1.0f);
        p.dispersion          = p.dispersion + ctx.optDispersion;
        p.saturation         *= ctx.optSaturation;
        p.rimHighlightAmount *= ctx.optRim;
        p.shadowAlpha         = clampf(p.shadowAlpha * ctx.optShadow, 0.0f, 1.0f);
        p.fillColor.w         = clampf(p.fillColor.w * ctx.optFillAlpha, 0.0f, 0.95f);
    } else {
        p.refractionAmount   *= ctx.optRefract;
        p.dispersion         *= (1.0f + ctx.optDispersion * 0.35f);
    }

    GlassCmdGPU cmd{};
    cmd.shapeCount = 1;
    cmd.shapes[0] = {r.center().x, r.center().y, r.w * 0.5f, r.h * 0.5f, effR, scale, sx, sy};
    cmd.mergeSmoothness    = 0.0f;
    cmd.refractionAmount   = p.refractionAmount;
    cmd.refractionHeight   = p.refractionHeight;
    cmd.blurMix            = p.blurMix;
    cmd.saturation         = p.saturation;
    cmd.faceWhite          = p.faceWhite;
    cmd.faceBlack          = p.faceBlack;
    cmd.maxLuma            = p.maxLuma;
    cmd.rimHighlightAmount = p.rimHighlightAmount;
    cmd.rimSpreadRad       = p.rimSpreadRad;
    cmd.bleedAmount        = p.bleedAmount;
    cmd.dispersion         = p.dispersion;
    cmd.shadowOffsetY      = p.shadowOffsetY;
    cmd.shadowBlur         = p.shadowBlur;
    cmd.shadowAlpha        = p.shadowAlpha;
    cmd.fillColor          = p.fillColor;
    cmd.tintColor          = p.tintColor;
    cmd.pointerX           = ctx.mouse.x;
    cmd.pointerY           = ctx.mouse.y;
    cmd.hoverAmount        = hoverAmt;
    cmd.pressAmount        = pressAmt;
    cmd.focusAmount        = focusAmt;
    cmd.darkMode           = ctx.darkMode ? 1u : 0u;
    cmd.viewportW          = ctx.vpW;
    cmd.viewportH          = ctx.vpH;
    cmd.clipRect           = clip;
    cmd.hdrHoverShine      = ctx.enableHoverHdrShine ? std::max(0.0f, ctx.hdrHoverShine) : 0.0f;
    cmd.hdrPressShine      = ctx.enablePressHdrShine ? std::max(0.0f, ctx.hdrPressShine) : 0.0f;
    cmd.hdrMaxHeadroom     = std::max(1.0f, ctx.hdrMaxHeadroom);
    cmd.padHdr0            = 0.0f;
    if (ctx.custom) {
        applyGlassOverride(cmd, ctx.custom->globalGlass, isLens);
    }
    return cmd;
}

inline UIRectCmdGPU makeRectCmd(const ElementContext& ctx, const Rect& r, float radius,
                                Vec4 fill, Vec4 border = {}, float borderW = 0.0f,
                                Vec4 shadow = {}, float shadowBlur = 0.0f, float shadowOffY = 0.0f,
                                Vec4 clip = {}, float mode = 0.0f) {
    UIRectCmdGPU cmd{};
    cmd.x = r.x; cmd.y = r.y; cmd.w = r.w; cmd.h = r.h;
    cmd.radius = radius;
    cmd.borderWidth = borderW;
    cmd.shadowBlur = shadowBlur;
    cmd.shadowOffsetY = shadowOffY;
    cmd.fillColor = fill;
    cmd.borderColor = border;
    cmd.shadowColor = shadow;
    cmd.clipRect = clip;
    cmd.viewportW = ctx.vpW;
    cmd.viewportH = ctx.vpH;
    cmd.isCircleOrSoft = mode;
    return cmd;
}

inline void putTextCmd(const ElementContext& ctx, DrawList& out, const std::string& text,
                       float x, float y, float sizePt, FontWeight weight, Vec4 color,
                       int align = 0, int tier = 1, Vec4 clip = {}, float drawScale = 1.0f) {
    float fontScale = ctx.custom ? std::clamp(ctx.custom->theme.fontScale, 0.5f, 2.5f) : 1.0f;
    out.texts.push_back({text, x, y, sizePt * fontScale, weight, color, align, tier, clip, drawScale});
}

// --- Glass Surface ---
inline void drawGlassSurface(const ElementContext& ctx, DrawList& out, const Rect& r, float radius,
                             GlassVariant variant, Vec4 tint = {}, Vec4 clip = {},
                             bool overlay = false, float hoverAmt = 0.0f, float pressAmt = 0.0f, float scale = 1.0f) {
    auto cmd = makeGlassCmd(ctx, r, radius, variant, tint, clip, hoverAmt, pressAmt, 0.0f, scale);
    if (overlay) out.glassOverlay.push_back(cmd);
    else         out.glassMain.push_back(cmd);
}

// --- Capsule Liquid Glass Button ---
inline void drawGlassButton(const ElementContext& ctx, DrawList& out, const Rect& r,
                            const std::string& label, const std::string& sfIcon,
                            GlassVariant variant, Vec4 tint, Vec4 textColor,
                            Vec4 clip = {}, bool overlay = false,
                            float hoverAmt = 0.0f, float pressAmt = 0.0f, float scale = 1.0f) {
    float radius = r.h * 0.5f;
    drawGlassSurface(ctx, out, r, radius, variant, tint, clip, overlay, hoverAmt, pressAmt, scale);
    int tier = overlay ? 2 : 1;
    if (!sfIcon.empty()) {
        putTextCmd(ctx, out, sfIcon, r.x + 17.0f, r.center().y, 13.0f, FontWeight::Medium, textColor, 1, tier, clip);
        putTextCmd(ctx, out, label,  r.x + 29.0f, r.center().y, 13.0f, FontWeight::Semibold, textColor, 0, tier, clip);
    } else {
        putTextCmd(ctx, out, label,  r.center().x, r.center().y, 13.0f, FontWeight::Medium, textColor, 1, tier, clip);
    }
}

// --- Native Content-Area Push Button (macOS 27 3 Rg: 24pt tall, 6pt corners) ---
inline void drawPushButton(const ElementContext& ctx, DrawList& out, const Rect& r,
                           const std::string& label, Vec4 bg, Vec4 textColor,
                           Vec4 clip = {}, bool overlay = false, float cornerRadius = 6.0f) {
    auto rc = makeRectCmd(ctx, r, cornerRadius, bg, {}, 0.0f, {}, 0.0f, 0.0f, clip);
    if (overlay) out.uiOverlayRects.push_back(rc);
    else         out.uiMainRects.push_back(rc);
    putTextCmd(ctx, out, label, r.center().x, r.center().y, 13.0f, FontWeight::Medium, textColor, 1, overlay ? 2 : 1, clip);
}

// --- Native Pop-up Dropdown Button (macOS 27 3 Rg: 24pt, corners 6, #000@8% / #FFF@14%, plain chevron) ---
inline void drawPopUpButton(const ElementContext& ctx, DrawList& out, const ThemeColors& tc,
                            const Rect& r, const std::string& selectedLabel, bool pressed = false,
                            Vec4 clip = {}) {
    out.uiMainRects.push_back(makeRectCmd(ctx, r, 6.0f, pressed ? tc.borderedClicked : tc.borderedIdle,
                                          {}, 0.0f, {}, 0.0f, 0.0f, clip));
    putTextCmd(ctx, out, selectedLabel, r.x + 12.0f, r.center().y, 13.0f, FontWeight::Medium, tc.textPrimary, 0, 1, clip);
    putTextCmd(ctx, out, "sf:chevron.up.chevron.down", r.right() - 13.0f, r.center().y, 10.5f,
               FontWeight::Semibold, tc.textPrimary, 1, 1, clip);
}

// --- Native Popover Trigger Button (macOS 27 3 Rg: 24pt, corners 6, #000@8% / #FFF@14%) ---
inline void drawPopoverButton(const ElementContext& ctx, DrawList& out, const ThemeColors& tc,
                              const Rect& r, bool isOpen, bool pressed = false, Vec4 clip = {}) {
    drawPushButton(ctx, out, r, isOpen ? "Close Popover" : "Open Popover",
                   pressed ? tc.borderedClicked : tc.borderedIdle, tc.textPrimary, clip, false, 6.0f);
}

// --- Crystal Lens Switch (uses canonical default LiquidGelWobble) ---
inline void drawLensSwitch(const ElementContext& ctx, DrawList& out, const ThemeColors& tc,
                           const Rect& sr, float animT, float lensT, Vec4 clip = {}) {
    float t = clampf(animT, 0.0f, 1.0f);
    Vec4 col = {lerpf(tc.controlOffIdle.x, tc.systemGreen.x, t), lerpf(tc.controlOffIdle.y, tc.systemGreen.y, t),
                lerpf(tc.controlOffIdle.z, tc.systemGreen.z, t), lerpf(tc.controlOffIdle.w, tc.systemGreen.w, t)};
    out.uiMainRects.push_back(makeRectCmd(ctx, sr, sr.h * 0.5f, col, {}, 0.0f, {}, 0.0f, 0.0f, clip));
    float lt = clampf(lensT, 0.0f, 1.0f);
    float effWob = defaultLiquidGelValue(ctx, lt > 0.08f);
    float knobW = lerpf(32.0f, 50.0f, lt);
    float knobH = lerpf(20.0f, 31.0f, lt);
    float kcx = lerpf(sr.x + 2.0f + 16.0f, sr.right() - 2.0f - 16.0f, t);
    Rect knobR = {kcx - knobW * 0.5f, sr.center().y - knobH * 0.5f, knobW, knobH};
    if (lt > 0.02f) {
        float wob = clampf(effWob, -0.14f, 0.22f);
        float vx = (lt > 0.08f) ? (1.0f + wob * lt) : 1.0f;
        float vy = 1.0f / std::sqrt(std::max(0.75f, vx));
        GlassCmdGPU lc = makeGlassCmd(ctx, knobR, knobH * 0.5f, GlassVariant::LensKnob, {}, clip,
                                      0.0f, 0.0f, 0.0f, 1.0f, vx, vy);
        lc.refractionAmount = 6.0f * ctx.optRefract * lt;
        lc.refractionHeight = 4.8f;
        lc.dispersion *= lt;
        lc.rimHighlightAmount *= lt;
        lc.shadowAlpha *= lt;
        out.glassOverlay.push_back(lc);
    }
    if (lt < 0.96f) {
        float wa = 1.0f - lt;
        auto& dst = (lt > 0.02f) ? out.uiOverlayRects : out.uiMainRects;
        dst.push_back(makeRectCmd(ctx, knobR, knobH * 0.5f, Vec4::rgba(1, 1, 1, wa),
                                  {}, 0.0f, Vec4::rgba(0, 0, 0, 0.12f * wa), 6.0f, 0.5f, clip));
    }
}

// Maps pointer X into [0, 1] matching drawLensSlider's flush-inset knob travel range.
inline float sliderValueFromX(const Rect& tr, float x) {
    float halfKnob = std::min(14.0f, tr.w * 0.5f);
    float travel = tr.w - halfKnob * 2.0f;
    if (travel <= 1.0f) return clampf((x - tr.x) / std::max(1.0f, tr.w), 0.0f, 1.0f);
    return clampf((x - (tr.x + halfKnob)) / travel, 0.0f, 1.0f);
}

// --- Crystal Lens Slider (uses canonical default LiquidGelWobble) ---
inline void drawLensSlider(const ElementContext& ctx, DrawList& out, const ThemeColors& tc,
                           const Rect& tr, float normT, float lensT,
                           int ticks = 0, bool centered = false, Vec4 clip = {}) {
    out.uiMainRects.push_back(makeRectCmd(ctx, tr, tr.h * 0.5f,
                                          ctx.darkMode ? Vec4::rgba(1, 1, 1, 0.16f) : Vec4::rgba(0, 0, 0, 0.12f),
                                          {}, 0.0f, {}, 0.0f, 0.0f, clip));
    float t = clampf(normT, 0.0f, 1.0f);
    float halfKnob = std::min(14.0f, tr.w * 0.5f);
    float minX = tr.x + halfKnob;
    float maxX = tr.right() - halfKnob;
    float kx = lerpf(minX, maxX, t);

    if (centered) {
        float mid = tr.x + tr.w * 0.5f;
        float fw = std::fabs(kx - mid);
        if (fw > 0.25f) {
            out.uiMainRects.push_back(makeRectCmd(ctx, {std::min(mid, kx), tr.y, fw, tr.h},
                                                  tr.h * 0.5f, tc.accentBlue, {}, 0.0f, {}, 0.0f, 0.0f, clip));
        }
    } else if (t > 0.001f) {
        float fillW = (t >= 0.999f) ? tr.w : (kx - tr.x);
        out.uiMainRects.push_back(makeRectCmd(ctx, {tr.x, tr.y, fillW, tr.h},
                                              tr.h * 0.5f, tc.accentBlue, {}, 0.0f, {}, 0.0f, 0.0f, clip));
    }
    if (ticks > 1) {
        for (int i = 0; i < ticks; ++i) {
            float u = (float)i / (float)(ticks - 1);
            float tx = lerpf(minX, maxX, u);
            out.uiMainRects.push_back(makeRectCmd(ctx, {tx - 1.0f, tr.y + tr.h + 4.0f, 2.0f, 5.0f},
                                                  1.0f, tc.separator, {}, 0.0f, {}, 0.0f, 0.0f, clip));
        }
    }
    float lt = clampf(lensT, 0.0f, 1.0f);
    float effWob = defaultLiquidGelValue(ctx, lt > 0.08f);
    float lw = lerpf(28.0f, 44.0f, lt), lh = lerpf(18.0f, 28.0f, lt);
    Rect knobR = {kx - lw * 0.5f, tr.center().y - lh * 0.5f, lw, lh};
    if (lt > 0.02f) {
        float wob = clampf(effWob, -0.16f, 0.24f);
        float vx = (lt > 0.08f) ? (1.0f + wob * lt) : 1.0f;
        float vy = 1.0f / std::sqrt(std::max(0.75f, vx));
        GlassCmdGPU lc = makeGlassCmd(ctx, knobR, lh * 0.5f, GlassVariant::LensKnob, {}, clip,
                                      0.0f, 0.0f, 0.0f, 1.0f, vx, vy);
        lc.refractionAmount *= lt;
        lc.dispersion *= lt;
        lc.rimHighlightAmount *= lt;
        lc.shadowAlpha *= lt;
        out.glassOverlay.push_back(lc);
    }
    if (lt < 0.96f) {
        float wa = 1.0f - lt;
        auto& dst = (lt > 0.02f) ? out.uiOverlayRects : out.uiMainRects;
        dst.push_back(makeRectCmd(ctx, knobR, lh * 0.5f, Vec4::rgba(1, 1, 1, wa),
                                  Vec4::rgba(0, 0, 0, 0.10f * wa), 0.5f,
                                  Vec4::rgba(0, 0, 0, 0.16f * wa), 5.0f, 1.5f, clip));
    }
}

// --- Toolbar Segmented Liquid Glass Pill with Exact Calibrated macOS 27 LiftLayer Crystal Lens ---
// Uses exact 2x Retina LiftLayer ratios (h=45pt, refract=0.148*h, bevelHeight=0.102*h) so the
// underlying 36pt ControlPill top/bottom edges stay continuous and crisp right inside the bubble.
inline void drawToolbarSegmented(const ElementContext& ctx, DrawList& out, const ThemeColors& tc,
                                 const Rect& r, const std::vector<std::string>& labels,
                                 int activeIdx, float animPos, float lensT,
                                 bool showHoverOnContainer = false) {
    if (labels.empty()) return;
    float hoverContainer = (showHoverOnContainer && r.contains(ctx.mouse)) ? 0.35f : 0.0f;
    out.glassOverlay.push_back(makeGlassCmd(ctx, r, r.h * 0.5f, GlassVariant::ControlPill,
                                            {}, {}, hoverContainer, 0.0f));
    float sw = (r.w - 8.0f) / (float)labels.size();
    float lt = clampf(lensT, 0.0f, 1.0f);
    Rect thumbR = {r.x + 4.0f + animPos * sw, r.y + 4.0f, sw, r.h - 8.0f};
    if (lt < 0.95f) {
        float a = (1.0f - lt) * (ctx.darkMode ? 0.14f : 0.065f);
        out.uiOverlayRects.push_back(makeRectCmd(ctx, thumbR, thumbR.h * 0.5f,
                                                 ctx.darkMode ? Vec4::rgba(1, 1, 1, a) : Vec4::rgba(0, 0, 0, a)));
    }
    for (int i = 0; i < (int)labels.size(); ++i) {
        Rect sr = {r.x + 4.0f + i * sw, r.y + 4.0f, sw, r.h - 8.0f};
        bool sel = (activeIdx == i);
        putTextCmd(ctx, out, labels[i], sr.center().x, sr.center().y, 13.0f,
                   sel ? FontWeight::Semibold : FontWeight::Medium, tc.textPrimary, 1, 2);
    }
    if (lt > 0.02f) {
        // Exact 2x Retina measured native macOS 27.3 LiftLayer: 45.0pt body, 0.148*h refract, 0.102*h bevel height
        float targetW = std::max(72.0f, sw + 21.5f);
        float lw = lerpf(sw, targetW, lt);
        float lh = lerpf(r.h - 8.0f, 45.0f, lt);
        float wob = clampf(defaultLiquidGelValue(ctx, lt > 0.08f), -0.14f, 0.20f);
        float vx = 1.0f + wob * lt;
        float vy = 1.0f / std::sqrt(std::max(0.75f, vx));
        Rect lR = {thumbR.center().x - lw * 0.5f, r.center().y - lh * 0.5f, lw, lh};
        GlassCmdGPU lc = makeGlassCmd(ctx, lR, lh * 0.5f, GlassVariant::LensKnob,
                                      {}, {}, 0.0f, 0.0f, 0.0f, 1.0f, vx, vy);
        lc.refractionAmount   = lh * 0.148f * ctx.optRefract * lt;
        lc.refractionHeight   = lh * 0.102f;
        lc.rimHighlightAmount *= lt;
        lc.dispersion         *= lt;
        lc.shadowAlpha        *= lt;
        lc.shadowOffsetY      = lh * 0.12f;
        lc.shadowBlur         = lh * 0.24f;
        lc.bleedAmount        = 0.0f;
        out.glassTopLens.push_back(lc);
    }
}

// --- Glass & Native Segmented Controls ---
inline void drawGlassSegmented(const ElementContext& ctx, DrawList& out, const ThemeColors& tc,
                               const Rect& r, const std::vector<std::string>& labels,
                               int selectedIdx, float animPos, Vec4 clip = {}) {
    if (labels.empty()) return;
    out.glassMain.push_back(makeGlassCmd(ctx, r, r.h * 0.5f, GlassVariant::ControlPill, {}, clip));
    float sw = (r.w - 8.0f) / (float)labels.size();
    out.uiMainRects.push_back(makeRectCmd(ctx, {r.x + 4.0f + animPos * sw, r.y + 4.0f, sw, r.h - 8.0f},
                                          (r.h - 8.0f) * 0.5f, tc.accentBlue, {}, 0.0f, {}, 0.0f, 0.0f, clip));
    for (int i = 0; i < (int)labels.size(); ++i) {
        Rect sr = {r.x + 4.0f + i * sw, r.y + 4.0f, sw, r.h - 8.0f};
        putTextCmd(ctx, out, labels[i], sr.center().x, sr.center().y, 12.5f, FontWeight::Medium,
                   (selectedIdx == i) ? Vec4::rgba(1, 1, 1, 1) : tc.textPrimary, 1, 1, clip);
    }
}

inline void drawNativeSegmented(const ElementContext& ctx, DrawList& out, const ThemeColors& tc,
                                const Rect& r, const std::vector<std::string>& labels,
                                int selectedIdx, float animPos, Vec4 clip = {}, bool overlay = false) {
    if (labels.empty()) return;
    auto& dst = overlay ? out.uiOverlayRects : out.uiMainRects;
    int tier = overlay ? 2 : 1;
    dst.push_back(makeRectCmd(ctx, r, 7.0f, tc.borderedIdle, {}, 0.0f, {}, 0.0f, 0.0f, clip));
    float sw = r.w / (float)labels.size();
    dst.push_back(makeRectCmd(ctx, {r.x + animPos * sw, r.y, sw, r.h}, 7.0f, tc.accentBlue, {}, 0.0f, {}, 0.0f, 0.0f, clip));
    for (int i = 0; i < (int)labels.size(); ++i) {
        Rect sr = {r.x + i * sw, r.y, sw, r.h};
        putTextCmd(ctx, out, labels[i], sr.center().x, sr.center().y, 12.0f, FontWeight::Medium,
                   (selectedIdx == i) ? Vec4::rgba(1, 1, 1, 1) : tc.textPrimary, 1, tier, clip);
    }
}

// --- Reusable macOS-Native Single-Line Text Editor State (selection, word/line navigation,
//     Cmd+A/C/X/V/Z, Option/Cmd delete, Cocoa Ctrl bindings, click/drag/double/triple-click) ---
enum class TextEditAction {
    None = 0,
    Handled = 1,
    Submitted = 2,
    Cancelled = 3,
};

struct TextEditState {
    std::string text;
    size_t caret = 0;
    size_t selAnchor = 0;
    float scrollX = 0.0f;
    float lastEditTime = -10.0f;
    bool mouseSelecting = false;

    // Cached layout metrics updated automatically by drawTextField / drawGlassSearchBar
    float lastTextOriginX = 0.0f;
    float lastTextAreaW = 0.0f;
    std::string cachedMeasureText;
    float cachedMeasureSize = 0.0f;
    int cachedMeasureWeight = -1;
    std::vector<size_t> charBoundaries{0};
    std::vector<float> charXs{0.0f};

    // Undo / redo history
    struct Snapshot { std::string text; size_t caret; size_t anchor; };
    std::vector<Snapshot> undoStack;
    std::vector<Snapshot> redoStack;
    bool typingBurst = false;

    TextEditState() = default;
    explicit TextEditState(std::string initial) : text(std::move(initial)) {
        caret = selAnchor = text.size();
    }

    void setText(const std::string& s, bool selectAll = false) {
        text = s;
        if (selectAll) { selAnchor = 0; caret = text.size(); }
        else           { selAnchor = caret = text.size(); }
        scrollX = 0.0f;
        typingBurst = false;
    }

    bool empty() const { return text.empty(); }
    bool hasSelection() const { return caret != selAnchor; }
    size_t selMin() const { return std::min(caret, selAnchor); }
    size_t selMax() const { return std::max(caret, selAnchor); }
    std::string selectedText() const {
        return hasSelection() ? text.substr(selMin(), selMax() - selMin()) : std::string{};
    }

    void clampOffsets() {
        caret = std::min(caret, text.size());
        selAnchor = std::min(selAnchor, text.size());
        while (caret > 0 && caret < text.size() && ((unsigned char)text[caret] & 0xC0) == 0x80) --caret;
        while (selAnchor > 0 && selAnchor < text.size() && ((unsigned char)text[selAnchor] & 0xC0) == 0x80) --selAnchor;
    }

    static bool isWordByte(unsigned char c) {
        return std::isalnum(c) != 0 || c == '_' || c >= 0x80;
    }

    size_t prevChar(size_t p) const {
        if (p == 0) return 0;
        --p;
        while (p > 0 && ((unsigned char)text[p] & 0xC0) == 0x80) --p;
        return p;
    }

    size_t nextChar(size_t p) const {
        if (p >= text.size()) return text.size();
        ++p;
        while (p < text.size() && ((unsigned char)text[p] & 0xC0) == 0x80) ++p;
        return p;
    }

    size_t prevWord(size_t p) const {
        while (p > 0 && !isWordByte((unsigned char)text[prevChar(p)])) p = prevChar(p);
        while (p > 0 &&  isWordByte((unsigned char)text[prevChar(p)])) p = prevChar(p);
        return p;
    }

    size_t nextWord(size_t p) const {
        while (p < text.size() && !isWordByte((unsigned char)text[p])) p = nextChar(p);
        while (p < text.size() &&  isWordByte((unsigned char)text[p])) p = nextChar(p);
        return p;
    }

    void selectWordAt(size_t p) {
        clampOffsets();
        if (text.empty()) { selAnchor = caret = 0; return; }
        size_t idx = (p >= text.size()) ? prevChar(text.size()) : p;
        unsigned char c = (unsigned char)text[idx];
        if (isWordByte(c)) {
            size_t a = idx;
            while (a > 0 && isWordByte((unsigned char)text[prevChar(a)])) a = prevChar(a);
            size_t b = nextChar(idx);
            while (b < text.size() && isWordByte((unsigned char)text[b])) b = nextChar(b);
            selAnchor = a;
            caret = b;
        } else if (std::isspace(c)) {
            size_t a = idx;
            while (a > 0 && std::isspace((unsigned char)text[prevChar(a)])) a = prevChar(a);
            size_t b = nextChar(idx);
            while (b < text.size() && std::isspace((unsigned char)text[b])) b = nextChar(b);
            selAnchor = a;
            caret = b;
        } else {
            selAnchor = idx;
            caret = nextChar(idx);
        }
    }

    void selectAll(float nowTime = 0.0f) {
        selAnchor = 0;
        caret = text.size();
        lastEditTime = nowTime;
        typingBurst = false;
    }

    void pushUndo() {
        if (!undoStack.empty() && undoStack.back().text == text && undoStack.back().caret == caret) return;
        undoStack.push_back({text, caret, selAnchor});
        if (undoStack.size() > 64) undoStack.erase(undoStack.begin());
        redoStack.clear();
    }

    void deleteSelectionRaw() {
        if (!hasSelection()) return;
        size_t a = selMin(), b = selMax();
        text.erase(a, b - a);
        caret = selAnchor = a;
    }

    void clear(float nowTime = 0.0f) {
        if (text.empty()) return;
        pushUndo();
        text.clear();
        caret = selAnchor = 0;
        scrollX = 0.0f;
        lastEditTime = nowTime;
        typingBurst = false;
    }

    void updateLayoutCache(MetalRenderer& renderer, float textOriginX, float textAreaW,
                           float fontSize, FontWeight weight) {
        lastTextOriginX = textOriginX;
        lastTextAreaW = std::max(1.0f, textAreaW);
        int wInt = (int)weight;
        if (cachedMeasureText == text && std::fabs(cachedMeasureSize - fontSize) < 0.05f &&
            cachedMeasureWeight == wInt) {
            return;
        }
        cachedMeasureText = text;
        cachedMeasureSize = fontSize;
        cachedMeasureWeight = wInt;
        charBoundaries.clear();
        charXs.clear();
        charBoundaries.push_back(0);
        charXs.push_back(0.0f);
        size_t p = 0;
        while (p < text.size()) {
            p = nextChar(p);
            charBoundaries.push_back(p);
            charXs.push_back(renderer.measureTextWidth(text.substr(0, p), fontSize, weight));
        }
    }

    float xAtByte(size_t bytePos) const {
        if (charBoundaries.empty() || charXs.empty()) return 0.0f;
        auto it = std::lower_bound(charBoundaries.begin(), charBoundaries.end(), bytePos);
        if (it == charBoundaries.end()) return charXs.back();
        size_t idx = (size_t)(it - charBoundaries.begin());
        return charXs[std::min(idx, charXs.size() - 1)];
    }

    size_t byteAtLocalX(float localX) const {
        if (charBoundaries.size() <= 1) return 0;
        if (localX <= 0.0f) return 0;
        for (size_t i = 0; i + 1 < charXs.size(); ++i) {
            float mid = (charXs[i] + charXs[i + 1]) * 0.5f;
            if (localX < mid) return charBoundaries[i];
        }
        return charBoundaries.back();
    }

    void handleMouseDown(float mouseX, int clickCount, bool shiftHeld, float nowTime) {
        clampOffsets();
        float localX = mouseX - lastTextOriginX + scrollX;
        size_t pos = byteAtLocalX(localX);
        if (clickCount >= 3) {
            selectAll(nowTime);
            mouseSelecting = false;
        } else if (clickCount == 2) {
            selectWordAt(pos);
            mouseSelecting = false;
        } else {
            caret = pos;
            if (!shiftHeld) selAnchor = pos;
            mouseSelecting = true;
        }
        lastEditTime = nowTime;
        typingBurst = false;
    }

    void handleMouseDrag(float mouseX, float nowTime) {
        if (!mouseSelecting) return;
        clampOffsets();
        float localX = mouseX - lastTextOriginX + scrollX;
        caret = byteAtLocalX(localX);
        lastEditTime = nowTime;
    }

    void handleMouseUp() {
        mouseSelecting = false;
    }

    static std::string filterPrintableUTF8(const std::string& raw, bool replaceNewlinesWithSpace) {
        std::string out;
        out.reserve(raw.size());
        size_t i = 0;
        while (i < raw.size()) {
            unsigned char b0 = (unsigned char)raw[i];
            if (b0 < 0x80) {
                if (b0 == '\r' || b0 == '\n') {
                    if (replaceNewlinesWithSpace) out.push_back(' ');
                    if (b0 == '\r' && i + 1 < raw.size() && raw[i + 1] == '\n') ++i;
                } else if (b0 >= 0x20 && b0 != 0x7F) {
                    out.push_back((char)b0);
                }
                ++i;
            } else {
                size_t len = 1;
                uint32_t cp = 0;
                if ((b0 & 0xE0) == 0xC0 && i + 1 < raw.size()) {
                    len = 2;
                    cp = ((b0 & 0x1F) << 6) | ((unsigned char)raw[i + 1] & 0x3F);
                } else if ((b0 & 0xF0) == 0xE0 && i + 2 < raw.size()) {
                    len = 3;
                    cp = ((b0 & 0x0F) << 12) | (((unsigned char)raw[i + 1] & 0x3F) << 6) |
                         ((unsigned char)raw[i + 2] & 0x3F);
                } else if ((b0 & 0xF8) == 0xF0 && i + 3 < raw.size()) {
                    len = 4;
                    cp = ((b0 & 0x07) << 18) | (((unsigned char)raw[i + 1] & 0x3F) << 12) |
                         (((unsigned char)raw[i + 2] & 0x3F) << 6) | ((unsigned char)raw[i + 3] & 0x3F);
                }
                // Filter out macOS NSEvent function-key private-use codepoints (U+F700..U+F8FF)
                if (!(cp >= 0xF700 && cp <= 0xF8FF)) {
                    out.append(raw, i, len);
                }
                i += len;
            }
        }
        return out;
    }

    TextEditAction handleKey(const InputEvent& ev, float nowTime) {
        clampOffsets();
        char low = (ev.ch >= 'A' && ev.ch <= 'Z') ? (char)(ev.ch - 'A' + 'a') : ev.ch;

        if (ev.keyCode == 53) { // Escape
            typingBurst = false;
            return TextEditAction::Cancelled;
        }
        if (ev.keyCode == 36 || ev.keyCode == 76) { // Return / Enter
            typingBurst = false;
            return TextEditAction::Submitted;
        }

        // Standard primary editing shortcuts (Cmd on macOS, Ctrl or Cmd on Windows/Linux)
#if defined(__APPLE__)
        const bool primaryMod = ev.cmd && !ev.ctrl;
        const bool wordMod    = ev.alt;
        const bool lineMod    = ev.cmd;
#else
        const bool primaryMod = (ev.ctrl || ev.cmd) && !ev.alt;
        const bool wordMod    = ev.ctrl || ev.alt;
        const bool lineMod    = ev.cmd;
#endif
        if (primaryMod) {
            if (low == 'a' && !ev.alt) {
                selectAll(nowTime);
                return TextEditAction::Handled;
            }
            if (low == 'c' && !ev.alt) {
                if (hasSelection()) setClipboardText(selectedText());
                return TextEditAction::Handled;
            }
            if (low == 'x' && !ev.alt) {
                if (hasSelection()) {
                    setClipboardText(selectedText());
                    pushUndo();
                    deleteSelectionRaw();
                    lastEditTime = nowTime;
                    typingBurst = false;
                }
                return TextEditAction::Handled;
            }
            if (low == 'v' && !ev.alt) {
                std::string clip = filterPrintableUTF8(getClipboardText(), true);
                if (!clip.empty() || hasSelection()) {
                    pushUndo();
                    deleteSelectionRaw();
                    text.insert(caret, clip);
                    caret += clip.size();
                    selAnchor = caret;
                    lastEditTime = nowTime;
                    typingBurst = false;
                }
                return TextEditAction::Handled;
            }
            if (low == 'y' && !ev.alt && !ev.shift) { // Windows/Linux Ctrl+Y Redo
                if (!redoStack.empty()) {
                    undoStack.push_back({text, caret, selAnchor});
                    auto s = redoStack.back();
                    redoStack.pop_back();
                    text = std::move(s.text);
                    caret = s.caret;
                    selAnchor = s.anchor;
                    clampOffsets();
                    lastEditTime = nowTime;
                    typingBurst = false;
                }
                return TextEditAction::Handled;
            }
            if (low == 'z' && !ev.alt) {
                if (ev.shift) { // Redo (Cmd/Ctrl+Shift+Z)
                    if (!redoStack.empty()) {
                        undoStack.push_back({text, caret, selAnchor});
                        auto s = redoStack.back();
                        redoStack.pop_back();
                        text = std::move(s.text);
                        caret = s.caret;
                        selAnchor = s.anchor;
                        clampOffsets();
                        lastEditTime = nowTime;
                        typingBurst = false;
                    }
                } else { // Undo (Cmd/Ctrl+Z)
                    if (!undoStack.empty()) {
                        redoStack.push_back({text, caret, selAnchor});
                        auto s = undoStack.back();
                        undoStack.pop_back();
                        text = std::move(s.text);
                        caret = s.caret;
                        selAnchor = s.anchor;
                        clampOffsets();
                        lastEditTime = nowTime;
                        typingBurst = false;
                    }
                }
                return TextEditAction::Handled;
            }
        }

        // Cursor & selection movement: Left(123), Right(124), Down(125), Up(126), Home(115), End(119)
        auto moveTo = [&](size_t target, bool extend) {
            caret = std::min(target, text.size());
            if (!extend) selAnchor = caret;
            lastEditTime = nowTime;
            typingBurst = false;
        };

        if (ev.keyCode == 123) { // Left Arrow
            if (lineMod)                        moveTo(0, ev.shift);
            else if (wordMod)                   moveTo(prevWord(caret), ev.shift);
            else if (!ev.shift && hasSelection()) moveTo(selMin(), false);
            else                                moveTo(prevChar(caret), ev.shift);
            return TextEditAction::Handled;
        }
        if (ev.keyCode == 124) { // Right Arrow
            if (lineMod)                        moveTo(text.size(), ev.shift);
            else if (wordMod)                   moveTo(nextWord(caret), ev.shift);
            else if (!ev.shift && hasSelection()) moveTo(selMax(), false);
            else                                moveTo(nextChar(caret), ev.shift);
            return TextEditAction::Handled;
        }
        if (ev.keyCode == 126 || ev.keyCode == 115) { // Up Arrow / Home -> start of line
            moveTo(0, ev.shift);
            return TextEditAction::Handled;
        }
        if (ev.keyCode == 125 || ev.keyCode == 119) { // Down Arrow / End -> end of line
            moveTo(text.size(), ev.shift);
            return TextEditAction::Handled;
        }

#if defined(__APPLE__)
        // Standard macOS Cocoa/Emacs Ctrl bindings (on Windows/Linux Ctrl+A/C/X/V/Z are primary shortcuts above)
        if (ev.ctrl && !ev.cmd && !ev.alt) {
            if (low == 'a') { moveTo(0, ev.shift); return TextEditAction::Handled; }
            if (low == 'e') { moveTo(text.size(), ev.shift); return TextEditAction::Handled; }
            if (low == 'b') { moveTo(prevChar(caret), ev.shift); return TextEditAction::Handled; }
            if (low == 'f') { moveTo(nextChar(caret), ev.shift); return TextEditAction::Handled; }
            if (low == 'k') { // Delete to end of line
                if (caret < text.size()) {
                    pushUndo();
                    setClipboardText(text.substr(caret));
                    text.erase(caret);
                    selAnchor = caret;
                    lastEditTime = nowTime;
                    typingBurst = false;
                }
                return TextEditAction::Handled;
            }
            if (low == 'u') { // Delete to start of line
                if (caret > 0) {
                    pushUndo();
                    text.erase(0, caret);
                    caret = selAnchor = 0;
                    lastEditTime = nowTime;
                    typingBurst = false;
                }
                return TextEditAction::Handled;
            }
            if (low == 'w') { // Delete word left
                size_t p = prevWord(caret);
                if (p < caret) {
                    pushUndo();
                    text.erase(p, caret - p);
                    caret = selAnchor = p;
                    lastEditTime = nowTime;
                    typingBurst = false;
                }
                return TextEditAction::Handled;
            }
            if (low == 'h' || low == 'd') {
                // Fall through to backspace / forward delete below
            } else {
                return TextEditAction::None;
            }
        }
#endif

        // Backspace (51 or macOS Ctrl+H)
        if (ev.keyCode == 51 || (ev.ctrl && !ev.cmd && low == 'h')) {
            if (hasSelection()) {
                pushUndo();
                deleteSelectionRaw();
            } else if (caret > 0) {
                pushUndo();
                size_t from = lineMod ? 0 : (wordMod ? prevWord(caret) : prevChar(caret));
                text.erase(from, caret - from);
                caret = selAnchor = from;
            }
            lastEditTime = nowTime;
            typingBurst = false;
            return TextEditAction::Handled;
        }

        // Forward Delete (117 or macOS Ctrl+D)
        if (ev.keyCode == 117 || (ev.ctrl && !ev.cmd && low == 'd')) {
            if (hasSelection()) {
                pushUndo();
                deleteSelectionRaw();
            } else if (caret < text.size()) {
                pushUndo();
                size_t to = lineMod ? text.size() : (wordMod ? nextWord(caret) : nextChar(caret));
                text.erase(caret, to - caret);
                selAnchor = caret;
            }
            lastEditTime = nowTime;
            typingBurst = false;
            return TextEditAction::Handled;
        }

        // Printable text insertion
        if (!ev.cmd && !ev.ctrl) {
            std::string raw = !ev.text.empty() ? ev.text : (ev.ch ? std::string(1, ev.ch) : std::string{});
            std::string ins = filterPrintableUTF8(raw, false);
            if (!ins.empty()) {
                if (!typingBurst || hasSelection() || ins == " ") {
                    pushUndo();
                }
                deleteSelectionRaw();
                text.insert(caret, ins);
                caret += ins.size();
                selAnchor = caret;
                lastEditTime = nowTime;
                typingBurst = (ins != " ");
                return TextEditAction::Handled;
            }
        }
        return TextEditAction::None;
    }
};

// Internal helper rendering scrollable text, Apple Blue selection highlight, and blinking caret
inline void drawEditableTextContent(const ElementContext& ctx, DrawList& out, MetalRenderer& renderer,
                                    const ThemeColors& tc, const Rect& r, TextEditState& state,
                                    const std::string& placeholder, bool focused,
                                    float textOriginX, float fontSize, FontWeight valueWeight,
                                    Vec4 valueCol, Vec4 placeholderCol, Vec4 innerClip, int tier,
                                    bool overlay) {
    state.clampOffsets();
    state.updateLayoutCache(renderer, textOriginX, innerClip.z, fontSize, valueWeight);

    float totalW = state.charXs.empty() ? 0.0f : state.charXs.back();
    float viewW = std::max(8.0f, innerClip.z - 4.0f);
    if (focused) {
        float caretLocal = state.xAtByte(state.caret);
        if (caretLocal - state.scrollX > viewW) state.scrollX = caretLocal - viewW;
        if (caretLocal - state.scrollX < 0.0f)  state.scrollX = caretLocal;
    }
    state.scrollX = clampf(state.scrollX, 0.0f, std::max(0.0f, totalW - viewW));

    auto& dstRects = overlay ? out.uiOverlayRects : out.uiMainRects;
    float drawX = textOriginX - state.scrollX;

    // Selection highlight behind text (exact translucent Apple Blue)
    if (focused && state.hasSelection()) {
        float x0 = drawX + state.xAtByte(state.selMin());
        float x1 = drawX + state.xAtByte(state.selMax());
        float selH = clampf(r.h - 10.0f, 15.0f, 20.0f);
        Vec4 selCol = Vec4::rgba(tc.accentBlue.x, tc.accentBlue.y, tc.accentBlue.z,
                                 ctx.darkMode ? 0.44f : 0.26f);
        dstRects.push_back(makeRectCmd(ctx, {x0 - 1.0f, r.center().y - selH * 0.5f,
                                             std::max(3.0f, x1 - x0 + 2.0f), selH},
                                       4.0f, selCol, {}, 0.0f, {}, 0.0f, 0.0f, innerClip));
    }

    putTextCmd(ctx, out, state.text.empty() ? placeholder : state.text,
               drawX, r.center().y, fontSize,
               state.text.empty() ? FontWeight::Regular : valueWeight,
               state.text.empty() ? placeholderCol : valueCol, 0, tier, innerClip);

    // Caret (solid immediately after key/mouse edit, then crisp macOS blink; hidden while selection active)
    if (focused && !state.hasSelection()) {
        float sinceEdit = ctx.time - state.lastEditTime;
        bool visible = (sinceEdit >= 0.0f && sinceEdit < 0.55f) || (std::fmod(std::max(0.0f, sinceEdit), 1.0f) < 0.55f);
        if (visible) {
            float caretH = clampf(r.h - 12.0f, 13.0f, 18.0f);
            float caretX = drawX + state.xAtByte(state.caret);
            caretX = clampf(caretX, innerClip.x, innerClip.x + innerClip.z - 2.0f);
            dstRects.push_back(makeRectCmd(ctx, {caretX, r.center().y - caretH * 0.5f, 2.0f, caretH},
                                           1.0f, tc.accentBlue, {}, 0.0f, {}, 0.0f, 0.0f, innerClip));
        }
    }
}

// --- Toolbar Liquid Glass Search Bar (XL 36pt capsule, HDR touch shine, full TextEditState editing) ---
inline Rect drawGlassSearchBar(const ElementContext& ctx, DrawList& out, MetalRenderer& renderer,
                               const ThemeColors& tc, const Rect& r, TextEditState& state,
                               bool focused, float focusAmt, const std::string& placeholder = "Search",
                               bool overlay = true, const SearchBarConfig* cfg = nullptr,
                               float hoverAmt = -1.0f, float pressAmt = -1.0f, float scale = -1.0f) {
    float cr = (cfg && cfg->cornerRadius >= 0.0f) ? resolveCornerRadius(cfg->cornerRadius, r.h) : (r.h * 0.5f);
    float fontSize = cfg ? cfg->fontSize : 13.5f;
    std::string icon = cfg ? cfg->icon : "sf:magnifyingglass";
    std::string ph = (cfg && !cfg->placeholder.empty()) ? cfg->placeholder : placeholder;
    bool inBar = r.contains(ctx.mouse);
    float effHover = (hoverAmt >= 0.0f) ? clampf(hoverAmt, 0.0f, 1.0f) : (inBar ? 1.0f : 0.0f);
    float effPress = (pressAmt >= 0.0f) ? clampf(pressAmt, 0.0f, 1.0f) : ((inBar && ctx.pointerDown) ? 1.0f : 0.0f);
    float effScale = (scale > 0.0f) ? scale
                                    : ((effPress > 0.01f) ? lerpf(1.0f, 1.032f, effPress)
                                                          : lerpf(1.0f, 1.012f, effHover));
    GlassCmdGPU g = makeGlassCmd(ctx, r, cr, GlassVariant::ControlPill, {}, {},
                                 effHover, effPress, clampf(focusAmt, 0.0f, 1.0f), effScale);
    if (cfg) applyGlassOverride(g, cfg->glass, false);
    if (overlay) out.glassOverlay.push_back(g);
    else         out.glassMain.push_back(g);

    int tier = overlay ? 2 : 1;
    Vec4 icCol = (cfg && cfg->iconColor) ? *cfg->iconColor : tc.textSecondary;
    Vec4 phCol = (cfg && cfg->placeholderColor) ? *cfg->placeholderColor : tc.textSecondary;
    Vec4 txCol = (cfg && cfg->textColor) ? *cfg->textColor : tc.textPrimary;
    float textOriginX = r.x + 33.0f;
    float rightPad = state.text.empty() ? 12.0f : 31.0f;
    Vec4 innerClip = {textOriginX - 2.0f, r.y, std::max(4.0f, r.right() - rightPad - (textOriginX - 2.0f)), r.h};

    putTextCmd(ctx, out, icon, r.x + 19.0f, r.center().y, fontSize, FontWeight::Medium, icCol, 1, tier);
    drawEditableTextContent(ctx, out, renderer, tc, r, state, ph, focused,
                            textOriginX, fontSize, FontWeight::Regular, txCol, phCol, innerClip, tier, overlay);

    Rect clrR{};
    bool showClear = cfg ? cfg->showClearButton : true;
    if (showClear && !state.text.empty()) {
        clrR = {r.right() - 25.0f, r.center().y - 9.0f, 18.0f, 18.0f};
        bool clrHov = clrR.inset(-3.0f).contains(ctx.mouse);
        auto& dst = overlay ? out.uiOverlayRects : out.uiMainRects;
        dst.push_back(makeRectCmd(ctx, clrR, 9.0f, clrHov ? tc.borderedClicked : tc.borderedIdle));
        putTextCmd(ctx, out, "×", clrR.center().x, clrR.center().y - 0.5f, 12.0f, FontWeight::Bold,
                   clrHov ? tc.textPrimary : tc.textSecondary, 1, tier);
    }
    return clrR;
}

// Backward-compatible string overload for drawGlassSearchBar
inline Rect drawGlassSearchBar(const ElementContext& ctx, DrawList& out, MetalRenderer& renderer,
                               const ThemeColors& tc, const Rect& r, const std::string& text,
                               bool focused, float focusAmt, const std::string& placeholder = "Search",
                               bool overlay = true, const SearchBarConfig* cfg = nullptr,
                               float hoverAmt = -1.0f, float pressAmt = -1.0f, float scale = -1.0f) {
    TextEditState tmp(text);
    return drawGlassSearchBar(ctx, out, renderer, tc, r, tmp, focused, focusAmt, placeholder,
                              overlay, cfg, hoverAmt, pressAmt, scale);
}

// --- Liquid Glass Text Field (frosted squircle glass well, HDR hover/touch shine,
//     dual-layer macOS 27 focus ring, full TextEditState selection/navigation, inline clear button) ---
inline Rect drawTextField(const ElementContext& ctx, DrawList& out, MetalRenderer& renderer,
                          const ThemeColors& tc, const Rect& r, TextEditState& state,
                          const std::string& placeholder, bool focused, Vec4 clip = {},
                          float focusAmt = -1.0f, float cornerRadius = -1.0f,
                          float hoverAmt = -1.0f, float pressAmt = -1.0f, float scale = -1.0f,
                          bool overlay = false, const std::string& leadingIcon = "") {
    float fa = (focusAmt >= 0.0f) ? clampf(focusAmt, 0.0f, 1.0f) : (focused ? 1.0f : 0.0f);
    float cr = (cornerRadius >= 0.0f) ? resolveCornerRadius(cornerRadius, r.h)
                                      : std::min(10.0f, r.h * 0.34f);

    bool inField = r.contains(ctx.mouse);
    float effHover = (hoverAmt >= 0.0f) ? clampf(hoverAmt, 0.0f, 1.0f) : (inField ? 1.0f : 0.0f);
    float effPress = (pressAmt >= 0.0f) ? clampf(pressAmt, 0.0f, 1.0f) : ((inField && ctx.pointerDown) ? 1.0f : 0.0f);
    float effScale = (scale > 0.0f) ? scale
                                    : ((effPress > 0.01f) ? lerpf(1.0f, 1.022f, effPress)
                                                          : lerpf(1.0f, 1.008f, effHover));

    // Tactile frosted Liquid Glass input surface with smooth specular rim & HDR touch shine
    GlassCmdGPU g = makeGlassCmd(ctx, r, cr, GlassVariant::ControlPill, {}, clip,
                                 effHover, effPress, fa, effScale);
    g.refractionAmount   = std::min(11.0f, cr * 0.95f) * ctx.optRefract;
    g.refractionHeight   = std::min(7.5f, cr * 0.65f) * ctx.optBevel;
    g.blurMix            = clampf(0.46f * ctx.optBlur, 0.0f, 1.0f);
    g.rimHighlightAmount = (ctx.darkMode ? 0.46f : 0.68f) * ctx.optRim;
    g.shadowOffsetY      = 2.0f;
    g.shadowBlur         = 9.0f;
    g.shadowAlpha        = (ctx.darkMode ? 0.26f : 0.07f) * ctx.optShadow;
    g.fillColor          = ctx.darkMode
                               ? Vec4::rgba(0.18f, 0.19f, 0.22f, lerpf(0.46f, 0.62f, fa))
                               : Vec4::rgba(1.00f, 1.00f, 1.00f, lerpf(0.62f, 0.84f, fa));
    if (overlay) out.glassOverlay.push_back(g);
    else         out.glassMain.push_back(g);

    auto& dstRects = overlay ? out.uiOverlayRects : out.uiMainRects;
    int tier = overlay ? 2 : 1;

    // Subtle crisp hairline frame (transitions smoothly to inner Apple Blue focus accent)
    Vec4 idleBorder = ctx.darkMode ? Vec4::rgba(1.0f, 1.0f, 1.0f, lerpf(0.11f, 0.18f, effHover))
                                   : Vec4::rgba(0.0f, 0.0f, 0.0f, lerpf(0.09f, 0.15f, effHover));
    Vec4 focusBorder = Vec4::rgba(tc.accentBlue.x, tc.accentBlue.y, tc.accentBlue.z, 0.58f);
    Vec4 strokeCol{
        lerpf(idleBorder.x, focusBorder.x, fa),
        lerpf(idleBorder.y, focusBorder.y, fa),
        lerpf(idleBorder.z, focusBorder.z, fa),
        lerpf(idleBorder.w, focusBorder.w, fa)
    };
    dstRects.push_back(makeRectCmd(ctx, r, cr, Vec4::rgba(0, 0, 0, 0), strokeCol, 1.0f,
                                   {}, 0.0f, 0.0f, clip));

    float leftPad = leadingIcon.empty() ? 11.0f : 31.0f;
    float rightPad = state.text.empty() ? 10.0f : 29.0f;
    if (!leadingIcon.empty()) {
        Vec4 icCol = focused ? tc.accentBlue : tc.textSecondary;
        putTextCmd(ctx, out, leadingIcon, r.x + 17.0f, r.center().y, 12.5f, FontWeight::Medium, icCol, 1, tier, clip);
    }

    // Intersect field inner clip with caller clip so long text stays neatly bounded
    Vec4 innerClip = {r.x + leftPad - 2.0f, r.y, std::max(4.0f, r.w - leftPad - rightPad + 2.0f), r.h};
    if (clip.z > 0.0f && clip.w > 0.0f) {
        float x0 = std::max(innerClip.x, clip.x);
        float y0 = std::max(innerClip.y, clip.y);
        float x1 = std::min(innerClip.x + innerClip.z, clip.x + clip.z);
        float y1 = std::min(innerClip.y + innerClip.w, clip.y + clip.w);
        innerClip = {x0, y0, std::max(1.0f, x1 - x0), std::max(1.0f, y1 - y0)};
    }

    float fontSize = (r.h <= 22.0f) ? 11.5f : 13.0f;
    drawEditableTextContent(ctx, out, renderer, tc, r, state, placeholder, focused,
                            r.x + leftPad, fontSize, FontWeight::Medium,
                            tc.textPrimary, tc.textTertiary, innerClip, tier, overlay);

    Rect clrR{};
    if (!state.text.empty() && r.w >= 72.0f) {
        float cs = std::min(16.0f, std::max(13.0f, r.h - 12.0f));
        clrR = {r.right() - cs - 7.0f, r.center().y - cs * 0.5f, cs, cs};
        bool clrHov = clrR.inset(-3.0f).contains(ctx.mouse);
        dstRects.push_back(makeRectCmd(ctx, clrR, cs * 0.5f, clrHov ? tc.borderedClicked : tc.borderedIdle,
                                       {}, 0.0f, {}, 0.0f, 0.0f, clip));
        putTextCmd(ctx, out, "×", clrR.center().x, clrR.center().y - 0.5f, 11.0f,
                   FontWeight::Bold, clrHov ? tc.textPrimary : tc.textSecondary, 1, tier, clip);
    }
    return clrR;
}

// Backward-compatible string overload for drawTextField
inline Rect drawTextField(const ElementContext& ctx, DrawList& out, MetalRenderer& renderer,
                          const ThemeColors& tc, const Rect& r, const std::string& text,
                          const std::string& placeholder, bool focused, Vec4 clip = {},
                          float focusAmt = -1.0f, float cornerRadius = -1.0f,
                          float hoverAmt = -1.0f, float pressAmt = -1.0f, float scale = -1.0f,
                          bool overlay = false, const std::string& leadingIcon = "") {
    TextEditState tmp(text);
    return drawTextField(ctx, out, renderer, tc, r, tmp, placeholder, focused, clip,
                         focusAmt, cornerRadius, hoverAmt, pressAmt, scale, overlay, leadingIcon);
}

// --- Checkbox & Radio Button ---
inline void drawCheckbox(const ElementContext& ctx, DrawList& out, const ThemeColors& tc,
                         float x, float y, bool checked, const std::string& label, Vec4 clip = {}) {
    Rect br = {x, y, 16.0f, 16.0f};
    out.uiMainRects.push_back(makeRectCmd(ctx, br, 4.5f, checked ? tc.accentBlue : tc.borderedIdle,
                                          checked ? Vec4{} : tc.fieldBorder, checked ? 0.0f : 1.0f,
                                          {}, 0.0f, 0.0f, clip));
    if (checked) putTextCmd(ctx, out, "✓", br.center().x, br.center().y, 11.0f, FontWeight::Bold, Vec4::rgba(1, 1, 1, 1), 1, 1, clip);
    putTextCmd(ctx, out, label, br.right() + 8.0f, br.center().y, 13.0f, FontWeight::Regular, tc.textPrimary, 0, 1, clip);
}

inline void drawRadioButton(const ElementContext& ctx, DrawList& out, const ThemeColors& tc,
                            float x, float y, bool selected, const std::string& label, Vec4 clip = {}) {
    Rect br = {x, y, 16.0f, 16.0f};
    out.uiMainRects.push_back(makeRectCmd(ctx, br, 8.0f, selected ? tc.accentBlue : tc.borderedIdle,
                                          selected ? Vec4{} : tc.fieldBorder, selected ? 0.0f : 1.0f,
                                          {}, 0.0f, 0.0f, clip));
    if (selected) out.uiMainRects.push_back(makeRectCmd(ctx, {br.x + 5.0f, br.y + 5.0f, 6.0f, 6.0f}, 3.0f, Vec4::rgba(1, 1, 1, 1), {}, 0.0f, {}, 0.0f, 0.0f, clip));
    putTextCmd(ctx, out, label, br.right() + 8.0f, br.center().y, 13.0f, FontWeight::Regular, tc.textPrimary, 0, 1, clip);
}

// --- Multi-Shape SDF Liquid Morphing Container (NSGlassEffectContainerView) ---
inline void drawMorphContainer(const ElementContext& ctx, DrawList& out,
                               const std::vector<GlassShapeGPU>& shapes, float mergeSmoothness,
                               GlassVariant variant, Vec4 tint = {}, Vec4 clip = {}) {
    if (shapes.empty()) return;
    const auto& s0 = shapes[0];
    GlassCmdGPU cmd = makeGlassCmd(ctx, {s0.cx - s0.hx, s0.cy - s0.hy, s0.hx * 2.0f, s0.hy * 2.0f},
                                   s0.radius, variant, tint, clip);
    uint32_t n = std::min<uint32_t>((uint32_t)shapes.size(), (uint32_t)kMaxShapesPerGroup);
    cmd.shapeCount = n;
    cmd.mergeSmoothness = mergeSmoothness;
    for (uint32_t i = 0; i < n; ++i) cmd.shapes[i] = shapes[i];
    out.glassMain.push_back(cmd);
}

// --- Liquid Glass Pop-up Menu (aligned directly OVER Pop-up button, 24pt rows, 14/9pt concentric) ---
inline Rect computePopUpMenuRect(const Rect& popBtn, int itemCount, int selectedIdx,
                                 float vpH, float menuW = 214.0f, float topMinY = 58.0f) {
    float rowH = 24.0f;
    float padM = 5.0f;
    float menuH = padM * 2.0f + std::max(1, itemCount) * rowH;
    int sel = std::clamp(selectedIdx, 0, std::max(0, itemCount - 1));
    float menuY = clampf(popBtn.y - padM - sel * rowH, topMinY, std::max(topMinY, vpH - menuH - 12.0f));
    return {popBtn.x - 10.0f, menuY, std::max(menuW, popBtn.w + 18.0f), menuH};
}

inline void drawGlassMenu(const ElementContext& ctx, DrawList& out, const ThemeColors& tc,
                          const Rect& mR, const std::vector<std::string>& labels,
                          const std::vector<std::string>& shortcuts,
                          int selectedIdx, int hoveredIdx) {
    out.glassOverlay.push_back(makeGlassCmd(ctx, mR, 14.0f, GlassVariant::Menu));
    float padM = 5.0f;
    float rowH = labels.empty() ? 24.0f : (mR.h - padM * 2.0f) / (float)labels.size();
    int act = (hoveredIdx >= 0) ? hoveredIdx : selectedIdx;
    for (int i = 0; i < (int)labels.size(); ++i) {
        Rect ir = {mR.x + padM, mR.y + padM + i * rowH, mR.w - padM * 2.0f, rowH};
        bool hi = (i == act);
        if (hi) out.uiOverlayRects.push_back(makeRectCmd(ctx, ir, 9.0f, tc.accentBlue)); // concentric: 14 - 5 = 9pt
        Vec4 tCol = hi ? Vec4::rgba(1, 1, 1, 1) : tc.textPrimary;
        Vec4 kCol = hi ? Vec4::rgba(1, 1, 1, 0.82f) : tc.textTertiary;
        if (selectedIdx == i) putTextCmd(ctx, out, "✓", ir.x + 11.0f, ir.center().y, 11.5f, FontWeight::Bold, tCol, 1, 2);
        putTextCmd(ctx, out, labels[i], ir.x + 22.0f, ir.center().y, 13.0f, FontWeight::Regular, tCol, 0, 2);
        if (i < (int)shortcuts.size() && !shortcuts[i].empty()) {
            putTextCmd(ctx, out, shortcuts[i], ir.right() - 8.0f, ir.center().y, 11.5f, FontWeight::Regular, kCol, 2, 2);
        }
    }
}

// --- Native macOS 27 NSPopover Spring & Anchor-Scaled Transform ---
inline void stepPopoverSpring(Spring1D& anim, bool open, float dt) {
    // Crisp bouncy bloom on open (0.27s / 0.56 damping), fast clean retract on close (0.14s / 0.95).
    anim.response = open ? 0.27f : 0.14f;
    anim.dampingRatio = open ? 0.56f : 0.95f;
    anim.target = open ? 1.0f : 0.0f;
    anim.step(dt);
}

struct PopoverTransform {
    Vec2 anchor{};
    float scale = 1.0f;
    float opacity = 1.0f;

    Vec2 pt(float px, float py) const {
        return {anchor.x + (px - anchor.x) * scale, anchor.y + (py - anchor.y) * scale};
    }
    Rect rect(const Rect& r) const {
        Vec2 tl = pt(r.x, r.y);
        return {tl.x, tl.y, r.w * scale, r.h * scale};
    }
    Vec4 fade(const Vec4& c) const {
        return {c.x, c.y, c.z, c.w * opacity};
    }
};

inline PopoverTransform makePopoverTransform(Vec2 anchor, float animT) {
    return {anchor, lerpf(0.62f, 1.0f, animT), clampf(animT * 1.45f, 0.0f, 1.0f)};
}

// --- Liquid Glass SDF-Beak Popover ---
inline PopoverTransform drawGlassPopoverFrame(const ElementContext& ctx, DrawList& out,
                                              const Rect& box, Vec2 anchor, float animT) {
    PopoverTransform xf = makePopoverTransform(anchor, animT);
    if (animT <= 0.02f) return xf;
    Rect pR = xf.rect(box);
    GlassCmdGPU pc = makeGlassCmd(ctx, pR, 20.0f * xf.scale, GlassVariant::Menu);
    pc.shadowAlpha *= xf.opacity;
    pc.fillColor.w *= xf.opacity;
    pc.shapeCount = 2;
    pc.mergeSmoothness = 4.0f * xf.scale;
    Vec2 beak = xf.pt(anchor.x, box.y - 3.5f);
    pc.shapes[1] = {beak.x, beak.y, 9.5f * xf.scale, 9.0f * xf.scale, -1.0f, 1.0f, 1.0f, 1.0f};
    out.glassOverlay.push_back(pc);
    return xf;
}

// --- Canonical Sidebar Surface (macOS 27 Edge-to-Edge Docked & macOS 26 Full-Height Floating) ---
// Respects SidebarConfig insets, side (Left/Right), corner radius, divider, and surfaceGlass override.
inline Rect drawSidebarSurface(const ElementContext& ctx, DrawList& out, const ThemeColors& tc,
                               float width, float visibleT, bool floating, float windowCornerRadius = 26.0f,
                               const SidebarConfig* cfg = nullptr) {
    if (visibleT <= 0.01f) return {0, 0, 0, 0};
    bool rightSide = (cfg && cfg->side == SidebarConfig::Side::Right);
    if (!floating) {
        float visW = width * visibleT;
        float sbX = rightSide ? (ctx.vpW - visW) : (-width * (1.0f - visibleT));
        Rect sbR = {sbX, 0.0f, width, ctx.vpH};
        Vec4 sbClip = rightSide ? Vec4{ctx.vpW - visW, 0.0f, visW, ctx.vpH}
                                : Vec4{0.0f, 0.0f, visW, ctx.vpH};
        float r = (cfg && cfg->dockedCornerRadius) ? *cfg->dockedCornerRadius : 0.0f;
        GlassCmdGPU sbGlass = makeGlassCmd(ctx, sbR, r, GlassVariant::Menu, {}, sbClip);
        sbGlass.refractionAmount = 0.0f;
        sbGlass.blurMix = 1.0f;
        sbGlass.fillColor = tc.sidebarBg;
        sbGlass.shadowAlpha = 0.0f;
        sbGlass.rimHighlightAmount = 0.0f;
        if (cfg) applyGlassOverride(sbGlass, cfg->surfaceGlass, false);
        out.glassChrome.push_back(sbGlass);
        Vec4 divCol = (cfg && cfg->dividerColor) ? *cfg->dividerColor : tc.separator;
        float divW = cfg ? cfg->dividerWidth : 0.5f;
        float divX = rightSide ? sbR.x : (sbR.right() - divW);
        out.uiOverlayRects.push_back(makeRectCmd(ctx, {divX, 0.0f, divW, ctx.vpH}, 0.0f, divCol, {}, 0.0f, {}, 0.0f, 0.0f, sbClip));
        return sbR;
    }
    // macOS 26 Floating Liquid Glass Sidebar (matched to native Finder floating sidebar):
    // 10pt inset, 18pt concentric corners, delicate translucent off-white/smoked frost, whisper-soft shadow.
    float fInsetL = (cfg && cfg->insetLeft)   ? *cfg->insetLeft   : 10.0f;
    float fInsetR = (cfg && cfg->insetRight)  ? *cfg->insetRight  : 10.0f;
    float fInsetT = (cfg && cfg->insetTop)    ? *cfg->insetTop    : 10.0f;
    float fInsetB = (cfg && cfg->insetBottom) ? *cfg->insetBottom : 10.0f;
    float slide = (width + (rightSide ? fInsetR : fInsetL) + 20.0f) * (1.0f - visibleT);
    float sbX = rightSide ? (ctx.vpW - fInsetR - width + slide) : (fInsetL - slide);
    Rect sbR = {sbX, fInsetT, width, std::max(80.0f, ctx.vpH - fInsetT - fInsetB)};
    float cr = std::max(18.0f, concentricRadius(windowCornerRadius, std::min(fInsetL, fInsetT), 16.0f));
    GlassCmdGPU sbGlass = makeGlassCmd(ctx, sbR, cr, GlassVariant::Regular);
    sbGlass.refractionAmount   = 14.0f;
    sbGlass.refractionHeight   = 12.0f;
    sbGlass.blurMix            = 0.96f;
    sbGlass.saturation         = ctx.darkMode ? 1.18f : 1.08f;
    sbGlass.faceBlack          = ctx.darkMode ? 0.04f : 0.16f;
    sbGlass.rimHighlightAmount = ctx.darkMode ? 0.42f : 0.48f;
    sbGlass.fillColor          = ctx.darkMode ? Vec4::rgba(0.155f, 0.160f, 0.175f, 0.86f)
                                              : Vec4::rgba(0.968f, 0.970f, 0.976f, 0.86f);
    sbGlass.shadowOffsetY      = 4.0f;
    sbGlass.shadowBlur         = 22.0f;
    sbGlass.shadowAlpha        = ctx.darkMode ? 0.36f : 0.09f;
    sbGlass.bleedAmount        = -1.0f; // suppress harsh outer dark ring; draw clean 0.6pt hairline below
    if (cfg) applyGlassOverride(sbGlass, cfg->surfaceGlass, false);
    out.glassOverlay.push_back(sbGlass);
    out.uiOverlayRects.push_back(makeRectCmd(ctx, sbR, cr, {},
                                             ctx.darkMode ? Vec4::rgba(1, 1, 1, 0.10f) : Vec4::rgba(0, 0, 0, 0.055f),
                                             0.6f));
    return sbR;
}

// --- Sidebar-Owned Hide/Show Toggle Button Geometry (smoothly animated across hide/show & docked/floating) ---
inline Rect computeSidebarToggleRect(float vpW, float sidebarWidth, float visibleT, float floatingT,
                                     float toolbarY = 10.0f, const SidebarConfig* cfg = nullptr) {
    SidebarToggleButtonConfig defTb{};
    const SidebarToggleButtonConfig& tb = cfg ? cfg->toggleButton : defTb;
    if (!tb.visible) return {0, 0, 0, 0};
    float sz = tb.size;
    float vt = clampf(visibleT, 0.0f, 1.0f);
    float ft = clampf(floatingT, 0.0f, 1.0f);
    float fInsetL = (cfg && cfg->insetLeft)  ? *cfg->insetLeft  : 10.0f;
    float fInsetR = (cfg && cfg->insetRight) ? *cfg->insetRight : 10.0f;
    float fInsetT = (cfg && cfg->insetTop)   ? *cfg->insetTop   : 10.0f;
    bool rightSide = (cfg && cfg->side == SidebarConfig::Side::Right);

    switch (tb.placement) {
        case SidebarToggleButtonConfig::Placement::Custom:
            return tb.customRect;
        case SidebarToggleButtonConfig::Placement::ToolbarRight:
            return {vpW - 140.0f, toolbarY, sz, sz};
        case SidebarToggleButtonConfig::Placement::ToolbarLeft: {
            float shownX = rightSide ? 98.0f : lerpf(sidebarWidth + 12.0f, fInsetL + sidebarWidth + 12.0f, ft);
            float hiddenX = 98.0f;
            return {lerpf(hiddenX, shownX, vt), toolbarY, sz, sz};
        }
        case SidebarToggleButtonConfig::Placement::InsideSidebarTopLeft: {
            float shownX = rightSide ? lerpf(vpW - sidebarWidth + 10.0f, vpW - fInsetR - sidebarWidth + 10.0f, ft)
                                     : lerpf(10.0f, fInsetL + 10.0f, ft);
            float shownY = lerpf(toolbarY, fInsetT + 6.0f, ft);
            float hiddenX = rightSide ? (vpW - sz - 12.0f) : 98.0f;
            return {lerpf(hiddenX, shownX, vt), lerpf(toolbarY, shownY, vt), sz, sz};
        }
        case SidebarToggleButtonConfig::Placement::InsideSidebarTopRight:
        default: {
            // Belongs inside the sidebar's top-right when shown; smoothly glides to next to traffic lights when hidden!
            float shownDockedX   = rightSide ? (vpW - sz - 10.0f) : (sidebarWidth - sz - 10.0f);
            float shownFloatingX = rightSide ? (vpW - fInsetR - sz - 8.0f) : (fInsetL + sidebarWidth - sz - 8.0f);
            float shownX  = lerpf(shownDockedX, shownFloatingX, ft);
            float shownY  = lerpf(toolbarY, fInsetT + 6.0f, ft);
            float hiddenX = rightSide ? (vpW - sz - 12.0f) : 98.0f;
            return {lerpf(hiddenX, shownX, vt), lerpf(toolbarY, shownY, vt), sz, sz};
        }
    }
}

// --- Draw Sidebar-Owned Toggle Button (honors SidebarToggleButtonConfig icon, glass override, customRender) ---
inline Rect drawSidebarToggleButton(const ElementContext& ctx, DrawList& out, const ThemeColors& tc,
                                    float sidebarWidth, float visibleT, float floatingT,
                                    float toolbarY = 10.0f, const SidebarConfig* cfg = nullptr,
                                    float hoverAmt = -1.0f, float pressAmt = -1.0f, float scale = -1.0f) {
    SidebarToggleButtonConfig defTb{};
    const SidebarToggleButtonConfig& tb = cfg ? cfg->toggleButton : defTb;
    if (!tb.visible) return {0, 0, 0, 0};
    Rect r = computeSidebarToggleRect(ctx.vpW, sidebarWidth, visibleT, floatingT, toolbarY, cfg);
    bool inBtn = r.contains(ctx.mouse);
    float effHover = (hoverAmt >= 0.0f) ? clampf(hoverAmt, 0.0f, 1.0f) : (inBtn ? 1.0f : 0.0f);
    float effPress = (pressAmt >= 0.0f) ? clampf(pressAmt, 0.0f, 1.0f) : ((inBtn && ctx.pointerDown) ? 1.0f : 0.0f);
    float effScale = (scale > 0.0f) ? scale
                                    : ((effPress > 0.01f) ? lerpf(1.0f, 1.042f, effPress)
                                                          : lerpf(1.0f, 1.016f, effHover));
    float cr = resolveCornerRadius(tb.cornerRadius, r.h);
    GlassCmdGPU g = makeGlassCmd(ctx, r, cr, GlassVariant::ControlPill, {}, {},
                                 effHover, effPress, 0.0f, effScale);
    applyGlassOverride(g, tb.glass, false);
    out.glassOverlay.push_back(g);

    if (tb.customRender) {
        SidebarCustomContext sc{out, r, {}, 2, ctx.darkMode, floatingT > 0.5f, false, inBtn, effPress > 0.5f};
        tb.customRender(sc);
    } else {
        Vec4 icCol = tb.iconColor ? *tb.iconColor : tc.textPrimary;
        putTextCmd(ctx, out, tb.icon, r.center().x, r.center().y, tb.iconSize,
                   FontWeight::Medium, icCol, 1, 2);
    }
    return r;
}

// --- Window Titlebar & macOS Traffic Lights (honors WindowConfig & TrafficLightsConfig) ---
inline void drawWindowTitlebar(const ElementContext& ctx, DrawList& out, float vpW, float scrollY,
                               bool darkMode, const WindowConfig& wc) {
    if (wc.titlebarBlur && scrollY > 3.0f) {
        float fade = clampf((scrollY - 3.0f) / 36.0f, 0.0f, 1.0f);
        GlassCmdGPU bar = makeGlassCmd(ctx, {0.0f, 0.0f, vpW, wc.titlebarHeight}, 0.0f, GlassVariant::Regular);
        bar.refractionHeight = 0.0f;
        bar.blurMix = 0.85f * fade;
        bar.fillColor = darkMode ? Vec4::rgba(0.10f, 0.11f, 0.15f, 0.42f * fade)
                                 : Vec4::rgba(1.00f, 1.00f, 1.00f, 0.52f * fade);
        applyGlassOverride(bar, wc.titlebarGlass);
        out.glassChrome.push_back(bar);
    }
    if (wc.customTitlebarContent) {
        SidebarCustomContext cctx{out, {0.0f, 0.0f, vpW, wc.titlebarHeight}, {}, 2, darkMode};
        wc.customTitlebarContent(cctx);
    }
}

inline int hitTestTrafficLights(Vec2 p, float x0, float y0, const TrafficLightsConfig* cfg = nullptr) {
    TrafficLightsConfig def{};
    const TrafficLightsConfig& c = cfg ? *cfg : def;
    if (!c.visible) return -1;
    bool enabled[3] = {c.showClose, c.showMinimize, c.showZoom};
    float step = c.spacing > 0.0f ? c.spacing : 23.0f;
    float d = c.diameter > 0.0f ? c.diameter : 14.0f;
    for (int i = 0; i < 3; ++i) {
        if (!enabled[i]) continue;
        Rect tr = {x0 + i * step, y0, d, d};
        if (tr.inset(-3.0f).contains(p)) return i;
    }
    return -1;
}

inline void drawTrafficLights(const ElementContext& ctx, DrawList& out, float x0, float y0, bool hovered,
                              const TrafficLightsConfig* cfg = nullptr, bool windowActive = true) {
    TrafficLightsConfig def{};
    const TrafficLightsConfig& c = cfg ? *cfg : def;
    if (!c.visible) return;
    bool enabled[3] = {c.showClose, c.showMinimize, c.showZoom};
    Vec4 inactiveCol = c.inactiveColor.value_or(Vec4::rgba(0.55f, 0.55f, 0.58f, 0.55f));
    Vec4 cols[3] = {
        windowActive ? c.closeColor.value_or(Vec4::hex(0xFF5F57)) : inactiveCol,
        windowActive ? c.minimizeColor.value_or(Vec4::hex(0xFEBC2E)) : inactiveCol,
        windowActive ? c.zoomColor.value_or(Vec4::hex(0x28C840)) : inactiveCol
    };
    const char* gl[3] = {"×", "−", "+"};
    float step = c.spacing > 0.0f ? c.spacing : 23.0f;
    float d = c.diameter > 0.0f ? c.diameter : 14.0f;
    for (int i = 0; i < 3; ++i) {
        if (!enabled[i]) continue;
        Rect tr = {x0 + i * step, y0, d, d};
        out.uiOverlayRects.push_back(makeRectCmd(ctx, tr, d * 0.5f, cols[i], Vec4::rgba(0, 0, 0, 0.12f), 0.5f));
        if (hovered && c.showGlyphsOnHover) {
            putTextCmd(ctx, out, gl[i], tr.center().x, tr.center().y - 0.5f, d * 0.75f,
                       FontWeight::Bold, Vec4::rgba(0, 0, 0, 0.58f), 1, 2);
        }
    }
}

} // namespace lg
