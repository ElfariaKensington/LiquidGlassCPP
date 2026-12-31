#include <metal_stdlib>
using namespace metal;

struct BackdropUniforms {
    float viewportW;
    float viewportH;
    float time;
    float scrollY;
    uint  darkMode;
    uint  style;
    float sidebarWidth;
    float pad0;
};

struct GlassShapeGPU {
    float cx, cy;
    float hx, hy;
    float radius;
    float scale;
    float stretchX;
    float stretchY;
};

struct GlassCmdGPU {
    GlassShapeGPU shapes[8];
    uint  shapeCount;
    float mergeSmoothness;
    float refractionAmount;
    float refractionHeight;

    float blurMix;
    float saturation;
    float faceWhite;
    float faceBlack;

    float maxLuma;
    float rimHighlightAmount;
    float rimSpreadRad;
    float bleedAmount;

    float dispersion;
    float shadowOffsetY;
    float shadowBlur;
    float shadowAlpha;

    float4 fillColor;
    float4 tintColor;

    float pointerX;
    float pointerY;
    float hoverAmount;
    float pressAmount;

    float focusAmount;
    uint  darkMode;
    float viewportW;
    float viewportH;

    float4 clipRect;

    float hdrHoverShine;
    float hdrPressShine;
    float hdrMaxHeadroom;
    float hoverRimBias;
    uint menuSurface; float tabContact; uint toolbarSurface; float transparency;
    float hdrRestingExposure; float hdrRestingRimStrength; float hdrDisplayHeadroom; float hdrRestingSheenOpacity;
    float4 ambientRimTint;
    float lensContentScale;
    float lensAxisScale;
    float lensSoftness;
    float contactExposure;
};

struct UIRectCmdGPU {
    float x, y, w, h;
    float radius;
    float borderWidth;
    float shadowBlur;
    float shadowOffsetY;
    float4 fillColor;
    float4 borderColor;
    float4 shadowColor;
    float4 clipRect;
    float viewportW;
    float viewportH;
    float mode;
    float pad0;
};

struct FullscreenOut {
    float4 pos [[position]];
    float2 uv;
};

vertex FullscreenOut fullscreen_vert(uint vid [[vertex_id]]) {
    float2 pos[3] = { float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0) };
    FullscreenOut out;
    out.pos = float4(pos[vid], 0.0, 1.0);
    out.uv  = float2(pos[vid].x * 0.5 + 0.5, 0.5 - pos[vid].y * 0.5);
    return out;
}

// Flatten the transparent child window over the parent for refraction only.
// The popup render target already contains premultiplied color after blending.
fragment float4 popup_source_frag(FullscreenOut in [[stage_in]],
                                  texture2d<float> parent [[texture(0)]],
                                  texture2d<float> popup [[texture(1)]],
                                  constant float4& crop [[buffer(0)]]) {
    constexpr sampler s(filter::linear, address::clamp_to_edge);
    float4 front = popup.read(uint2(in.pos.xy));
    float4 back = parent.sample(s, crop.xy + in.uv * crop.zw);
    // Detached popups render above sharp main-window and desktop content; flatten
    // translucent source pixels to the matching light vibrancy tone at alpha=1.
    float3 backFlat = back.rgb + (1.0 - clamp(back.a, 0.0, 1.0)) * float3(0.86, 0.86, 0.88);
    return float4(front.rgb + (1.0 - front.a) * backFlat, 1.0);
}

// ============================================================================
// Apple macOS 27 Corner SDF:
// - True Euclidean Circle / Capsule (n = 2.0) when r >= min(b.x, b.y) - 0.5
// - Continuous Superellipse / Squircle (n = 2.45, smoothing 0.6) for rounded rects
// ============================================================================
static inline float sdSquircleBox(float2 p, float2 b, float r) {
    float minB = min(b.x, b.y);
    r = clamp(r, 0.0, minB);
    float2 q = abs(p) - (b - float2(r));
    float2 m = max(q, 0.0);
    float insideDist = min(max(q.x, q.y), 0.0);
    if (r >= minB - 0.5 || r <= 0.001) {
        return length(m) - r + insideDist;
    }
    float n = 2.45;
    float cornerDist = pow(pow(m.x, n) + pow(m.y, n), 1.0 / n) - r;
    return cornerDist + insideDist;
}

static inline float smin(float a, float b, float k) {
    if (k <= 0.001) return min(a, b);
    float h = max(k - abs(a - b), 0.0) / k;
    return min(a, b) - h * h * h * k * (1.0 / 6.0);
}

static inline float sdUpArrow(float2 p, float halfW, float h) {
    // Smooth macOS 27 bell-curve popover beak centered at (0,0), base at y = +h*0.5, tip at y = -h*0.5.
    p.x = abs(p.x);
    float2 a = float2(0.0, -h * 0.5);
    float2 b = float2(halfW, h * 0.5);
    float2 e = b - a;
    float2 pa = p - a;
    float t = clamp(dot(pa, e) / max(1e-4, dot(e, e)), 0.0, 1.0);
    float dEdge = length(pa - e * t);
    float side = (pa.x * e.y - pa.y * e.x);
    float dBase = p.y - h * 0.5;
    float d = (side < 0.0 && dBase < 0.0) ? -min(dEdge, -dBase) : (dBase > 0.0 && p.x < halfW ? dBase : dEdge);
    float tipR = min(4.0, h * 0.42);
    return d - tipR;
}

static inline float evalGlassGroupSDF(float2 pt, constant GlassCmdGPU& cmd) {
    float d = 1e6;
    uint count = min(cmd.shapeCount, 8u);
    for (uint i = 0; i < count; ++i) {
        GlassShapeGPU s = cmd.shapes[i];
        float2 local = pt - float2(s.cx, s.cy);
        float di;
        if (s.radius < -0.5) {
            // Popover tips use physical up/down/left/right (-1 through -4).
            bool sideways = s.radius < -2.5;
            if (sideways) local = local.yx;
            if (s.radius < (sideways ? -3.5 : -1.5)) local.y = -local.y;
            di = sdUpArrow(local, (sideways ? s.hy : s.hx) * s.scale,
                                  (sideways ? s.hx : s.hy) * s.scale);
        } else {
            float sx = max(0.5, s.scale * s.stretchX);
            float sy = max(0.5, s.scale * s.stretchY);
            float2 scaledHalf = float2(s.hx * sx, s.hy * sy);
            bool isCapsule = (s.radius >= min(s.hx, s.hy) - 0.5);
            float r = isCapsule ? min(scaledHalf.x, scaledHalf.y)
                                : min(s.radius * min(sx, sy), min(scaledHalf.x, scaledHalf.y));
            if (isCapsule && abs(s.hx-s.hy)<0.001 && abs(sx-sy)>0.0001) {
                di = (length(local / float2(sx,sy)) - s.hx) * min(sx,sy);
            } else if (cmd.toolbarSurface == 2u && isCapsule && r > 0.0 && scaledHalf.x > r) {
                // Blend the horizontal lip into the rounded cap over half a radius.
                float straight = scaledHalf.x - r;
                float x = abs(local.x) - straight;
                float blend = x > 0.0 ? 0.55 * r : min(straight, 0.70 * r);
                float shoulder = 1.0 - smoothstep(0.0, blend, abs(x));
                di = length(float2(max(x, 0.0), local.y)) - r + 0.26 * shoulder;
            } else {
                di = sdSquircleBox(local, scaledHalf, r);
            }
        }
        if (i == 0) d = di;
        else if (cmd.toolbarSurface == 7u && cmd.mergeSmoothness > 0.001) {
            // Search cancel: extend only the field towards the near
            // side of the button. The button keeps its exact ellipse.
            float reach = cmd.mergeSmoothness;
            float t = clamp(1.0 - di / reach, 0.0, 1.0);
            d = min(di, d - (reach / 3.0) * t * t * t);
        } else d = smin(d, di, cmd.mergeSmoothness);
    }
    return d;
}

static inline float2 evalGlassNormal(float2 pt, constant GlassCmdGPU& cmd) {
    const float eps = 0.35;
    float dx = evalGlassGroupSDF(pt + float2(eps, 0.0), cmd) - evalGlassGroupSDF(pt - float2(eps, 0.0), cmd);
    float dy = evalGlassGroupSDF(pt + float2(0.0, eps), cmd) - evalGlassGroupSDF(pt - float2(0.0, eps), cmd);
    float len = max(1e-5, length(float2(dx, dy)));
    return float2(dx, dy) / len;
}

// ============================================================================
// Pass 1: Backdrops
// 0 = Clean Native macOS 27 Window (#FFFFFF / #1E1E1E)
// 1 = Optical Calibration Grid (for inspecting refraction)
// 2 = Tahoe Wallpaper (rich photographic-style gradient)
// 3 = Warm Sunset Wallpaper
// ============================================================================
fragment float4 backdrop_frag(FullscreenOut in [[stage_in]],
                              constant BackdropUniforms& u [[buffer(0)]]) {
    if (u.style == 4u) {
        return float4(0.0, 0.0, 0.0, 0.0);
    }
    float2 pt = in.uv * float2(u.viewportW, u.viewportH);
    bool dark = (u.darkMode != 0u);

    if (u.style == 0u) {
        // Authentic macOS 27 Window Content Background (#FFFFFF Light / #1E1E1E Dark)
        // Plus subtle sidebar tint behind the translucent sidebar pane
        float3 winCol = dark ? float3(0.118, 0.118, 0.122) : float3(1.0, 1.0, 1.0);
        if (pt.x < u.sidebarWidth) {
            // Subtle wallpaper bleed behind the edge-to-edge sidebar
            float3 sbBase = dark ? float3(0.08, 0.10, 0.16) : float3(0.92, 0.94, 0.98);
            float w = smoothstep(0.0, 1.0, in.uv.y);
            winCol = mix(sbBase, dark ? float3(0.12, 0.09, 0.16) : float3(0.96, 0.93, 0.97), w);
        }
        return float4(winCol, 1.0);
    }

    if (u.style == 1u) {
        // Optical Calibration Stripes & Grid
        float2 sp = float2(pt.x, pt.y + u.scrollY);
        int idx = int(floor(sp.x / 22.0)) % 7;
        if (idx < 0) idx += 7;
        float3 pal[7] = {
            float3(0.96, 0.24, 0.28),
            float3(1.00, 0.60, 0.12),
            float3(0.18, 0.78, 0.42),
            float3(0.04, 0.53, 1.00),
            float3(0.62, 0.28, 0.96),
            dark ? float3(0.16, 0.17, 0.20) : float3(0.96, 0.97, 0.99),
            dark ? float3(0.07, 0.08, 0.10) : float3(0.12, 0.13, 0.16)
        };
        float3 col = pal[idx];
        float gy = abs(fract(sp.y / 22.0) - 0.5);
        float line = smoothstep(0.06, 0.025, gy);
        col = mix(col, float3(1.0), line * 0.50);
        return float4(col, 1.0);
    }

    // Style 2 (Tahoe Wallpaper) & Style 3 (Sunset)
    float t = u.time * 0.20;
    float2 uv = in.uv;
    float3 cBase, c1, c2, c3;
    if (u.style == 3u) {
        cBase = dark ? float3(0.10, 0.06, 0.12) : float3(0.98, 0.91, 0.86);
        c1    = dark ? float3(0.76, 0.22, 0.34) : float3(0.98, 0.46, 0.38);
        c2    = dark ? float3(0.84, 0.48, 0.16) : float3(1.00, 0.74, 0.30);
        c3    = dark ? float3(0.32, 0.22, 0.68) : float3(0.68, 0.48, 0.95);
    } else {
        cBase = dark ? float3(0.06, 0.09, 0.15) : float3(0.87, 0.93, 0.99);
        c1    = dark ? float3(0.06, 0.40, 0.86) : float3(0.24, 0.62, 0.98);
        c2    = dark ? float3(0.46, 0.20, 0.72) : float3(0.76, 0.56, 0.96);
        c3    = dark ? float3(0.06, 0.54, 0.48) : float3(0.32, 0.84, 0.70);
    }
    float3 col = cBase;
    col = mix(col, c1, smoothstep(0.75, 0.05, length(uv - float2(0.26 + 0.04 * sin(t), 0.25))) * 0.65);
    col = mix(col, c2, smoothstep(0.70, 0.05, length(uv - float2(0.78, 0.30 + 0.04 * cos(t)))) * 0.58);
    col = mix(col, c3, smoothstep(0.72, 0.05, length(uv - float2(0.45, 0.82))) * 0.55);
    return float4(col, 1.0);
}

// ============================================================================
// Pass 2: Dual-Kawase Blur Pyramid
// ============================================================================
struct BlurParams {
    float2 texelSize;
    float  offset;
    float  pad0;
};

fragment float4 kawase_down_frag(FullscreenOut in [[stage_in]],
                                 texture2d<float> src [[texture(0)]],
                                 constant BlurParams& bp [[buffer(0)]]) {
    constexpr sampler s(filter::linear, address::clamp_to_edge);
    float2 hp = bp.texelSize * bp.offset;
    float4 sum = src.sample(s, in.uv) * 4.0;
    sum += src.sample(s, in.uv - hp);
    sum += src.sample(s, in.uv + hp);
    sum += src.sample(s, in.uv + float2(hp.x, -hp.y));
    sum += src.sample(s, in.uv - float2(hp.x, -hp.y));
    return sum * 0.125;
}

fragment float4 kawase_up_frag(FullscreenOut in [[stage_in]],
                               texture2d<float> src [[texture(0)]],
                               constant BlurParams& bp [[buffer(0)]]) {
    constexpr sampler s(filter::linear, address::clamp_to_edge);
    float2 hp = bp.texelSize * bp.offset;
    float4 sum = float4(0.0);
    sum += src.sample(s, in.uv + float2(-hp.x * 2.0, 0.0));
    sum += src.sample(s, in.uv + float2(-hp.x, hp.y)) * 2.0;
    sum += src.sample(s, in.uv + float2(0.0, hp.y * 2.0));
    sum += src.sample(s, in.uv + float2(hp.x, hp.y)) * 2.0;
    sum += src.sample(s, in.uv + float2(hp.x * 2.0, 0.0));
    sum += src.sample(s, in.uv + float2(hp.x, -hp.y)) * 2.0;
    sum += src.sample(s, in.uv + float2(0.0, -hp.y * 2.0));
    sum += src.sample(s, in.uv + float2(-hp.x, -hp.y)) * 2.0;
    return sum / 12.0;
}

// ============================================================================
// Pass 3: Refined macOS 27 Liquid Glass Shader
// ============================================================================
static inline float3 adjustSaturation(float3 c, float sat) {
    // Roll off vibrancy as a channel approaches the gamut boundary. A common
    // gain preserves hue and luma without clipping individual channels or HDR.
    float y = dot(c, float3(0.2126, 0.7152, 0.0722));
    float lo = min(c.r, min(c.g, c.b));
    float hi = max(c.r, max(c.g, c.b));
    float boost = max(0.0, sat - 1.0) / (1.0 + 4.0 * (hi - lo));
    float room = max(0.0, min(lo, 1.0 - hi)) / max(hi - lo, 0.001);
    return mix(float3(y, y, y), c, min(sat, 1.0) + min(boost, room));
}

static inline float3 virtualBackdropRgb(bool dark) {
    return dark ? float3(0.16, 0.16, 0.18) : float3(0.86, 0.86, 0.88);
}

static inline float3 flattenPremul(float4 c, float3 vbg) {
    return c.rgb + (1.0 - clamp(c.a, 0.0, 1.0)) * vbg;
}

static inline float4 sampleDualBlur4(texture2d<float> sharpTex,
                                     texture2d<float> blurMedTex,
                                     texture2d<float> blurHeavyTex,
                                     texture2d<float> localFrostTex,
                                     float2 uv,
                                     float blurMix,
                                     float locality = 0.0) {
    constexpr sampler s(filter::linear, address::clamp_to_edge);
    float2 cuv = clamp(uv, float2(0.001), float2(0.999));
    if (blurMix <= 0.001) return sharpTex.sample(s, cuv);
    float4 c1 = blurMedTex.sample(s, cuv);
    if (blurMix == 0.5) return c1;
    if (blurMix < 0.5) {
        float4 c0 = sharpTex.sample(s, cuv);
        return mix(c0, c1, blurMix * 2.0);
    }
    float4 c2 = (locality >= 1.0) ? localFrostTex.sample(s, cuv) : blurHeavyTex.sample(s, cuv);
    if (locality > 0.0 && locality < 1.0) c2 = mix(c2, localFrostTex.sample(s, cuv), locality);
    return mix(c1, c2, (blurMix - 0.5) * 2.0);
}

struct GlassFragOut {
    float4 color [[color(0), index(0)]];
    float4 erase [[color(0), index(1)]];
};

static inline GlassFragOut glassStraightOut(float4 straight) {
    GlassFragOut o;
    float a = clamp(straight.a, 0.0, 1.0);
    o.color = float4(straight.rgb * a, a);
    o.erase = float4(0.0, 0.0, 0.0, a);
    return o;
}

// Exact linear-transmission dual-source output for in-window glass over NSVisualEffectView:
// Since glassCol = K * (S_rgb + (1 - S_a) * vbg) + B, setting transmit = K * (1 - S_a)
// cancels vbg identically (wantPremul = K * S_rgb + B, wantA = 1 - transmit), so WindowServer
// computes wantPremul + transmit * D = K * (S_rgb + (1 - S_a) * D) + B for ANY live desktop D.
static inline GlassFragOut composeExactTranslucentGlass(float3 glassCol,
                                                        float bgA,
                                                        float transmitK,
                                                        float3 vbg,
                                                        float insideMask,
                                                        float4 outsideCol,
                                                        float transparency) {
    float transmit = clamp(transmitK * (1.0 - clamp(bgA, 0.0, 1.0)), 0.0, 1.0);
    float wantA = 1.0 - transmit;
    // If dark hairlines/troughs pull glassCol below transmit * vbg, increase wantA just enough to avoid clipping.
    float minRatio = min(glassCol.r / max(vbg.r, 0.05),
                         min(glassCol.g / max(vbg.g, 0.05), glassCol.b / max(vbg.b, 0.05)));
    float minAForDark = clamp(1.0 - minRatio, 0.0, 1.0);
    wantA = clamp(max(wantA, minAForDark), 0.0, 1.0);
    float3 wantPremul = max(float3(0.0), glassCol - (1.0 - wantA) * vbg);

    float keep = 1.0 - clamp(transparency, 0.0, 1.0);
    float4 outPremul = float4(outsideCol.rgb * outsideCol.a, outsideCol.a);
    float4 inPremul  = float4(wantPremul, wantA);
    GlassFragOut o;
    o.color = mix(outPremul, inPremul, insideMask) * keep;
    o.erase = float4(0.0, 0.0, 0.0, mix(outsideCol.a, 1.0, insideMask) * keep);
    return o;
}

// Separable Gaussian, truncated at three sigma. Pair adjacent taps using
// bilinear filtering. The Default toolbar radius is in points.
static inline float4 gaussianFrostRGBA(texture2d<float> tex, float2 uv, float2 axis, float2 viewport, float radiusPt) {
    constexpr sampler s(filter::linear, address::clamp_to_edge);
    float2 sizePx = float2(tex.get_width(), tex.get_height());
    float radius = 3.0 * radiusPt * dot(axis, sizePx / viewport);
    float4 sum = clamp(tex.sample(s, uv, level(0)), 0.0, 1.0);
    if (radius < 0.5) return sum;
    float exponent = -4.5 / (radius * radius);
    float total = 1.0;
    float2 strideUV = axis / sizePx;
    int last = int(ceil(radius));
    for (int i = 1; i <= last; i += 2) {
        float a = float(i);
        float b = a + 1.0;
        float wa = exp(exponent * a * a);
        float wb = i < last ? exp(exponent * b * b) : 0.0;
        float weight = wa + wb;
        float2 delta = strideUV * (a + wb / weight);
        float4 lo = clamp(tex.sample(s, uv - delta, level(0)), 0.0, 1.0);
        float4 hi = clamp(tex.sample(s, uv + delta, level(0)), 0.0, 1.0);
        sum += (lo + hi) * weight;
        total += 2.0 * weight;
    }
    return sum / total;
}

struct GlassPass { float4 sourceRect, darkBevel; };

fragment GlassFragOut glass_frag(FullscreenOut in [[stage_in]],
                                 texture2d<float> sharpTex     [[texture(0)]],
                                 texture2d<float> blurMedTex   [[texture(1)]],
                                 texture2d<float> blurHeavyTex [[texture(2)]],
                                 texture2d<float> localFrostTex [[texture(3)]],
                                 constant GlassCmdGPU& cmd     [[buffer(0)]],
                                 constant GlassPass& pass      [[buffer(1)]]) {
    float4 sourceRect = pass.sourceRect;
    float2 viewport = float2(cmd.viewportW, cmd.viewportH);
    float2 pt = in.uv * viewport;

    float2 sourceUV = in.uv;
    bool isDetachedPopup = (sourceRect.z > 0.0 && sourceRect.w > 0.0);
    if (isDetachedPopup) {
        viewport = sourceRect.zw;
        sourceUV = (pt + sourceRect.xy) / viewport;
    }

    if (cmd.clipRect.z > 0.0 && cmd.clipRect.w > 0.0) {
        if (pt.x < cmd.clipRect.x || pt.x > cmd.clipRect.x + cmd.clipRect.z ||
            pt.y < cmd.clipRect.y || pt.y > cmd.clipRect.y + cmd.clipRect.w) {
            discard_fragment();
        }
    }

    // Default toolbar only. Apply its tint once, after both SDR passes.
    if (cmd.refractionHeight < -2.5) {
        float4 frost4 = gaussianFrostRGBA(blurMedTex, sourceUV, float2(0.0, 1.0), viewport, 18.0 * cmd.blurMix);
        if (frost4.a >= 0.995 || isDetachedPopup) {
            float3 vbg = virtualBackdropRgb(cmd.darkMode != 0u);
            float3 src = (frost4.a >= 0.995) ? frost4.rgb : flattenPremul(frost4, vbg);
            float3 frost = mix(src, cmd.fillColor.rgb, cmd.fillColor.a);
            return glassStraightOut(float4(clamp(frost, 0.0, 1.0), 1.0 - cmd.transparency));
        }
        bool darkMode = (cmd.darkMode != 0u);
        float3 vbg = virtualBackdropRgb(darkMode);
        float3 eff = flattenPremul(frost4, vbg);
        float3 glassCol = clamp(mix(eff, cmd.fillColor.rgb, cmd.fillColor.a), 0.0, 1.0);
        return composeExactTranslucentGlass(glassCol, frost4.a, 1.0 - cmd.fillColor.a, vbg, 1.0, float4(0.0), cmd.transparency);
    }
    if (cmd.refractionHeight < -1.5) {
        float4 horizontal = gaussianFrostRGBA(sharpTex, sourceUV, float2(1.0, 0.0), viewport, 18.0 * cmd.blurMix);
        GlassFragOut o;
        o.color = horizontal;
        o.erase = float4(0.0, 0.0, 0.0, 1.0);
        return o;
    }

    // The recessed track samples the composed toolbar underneath it.
    if (cmd.refractionHeight < -0.5) {
        float d = evalGlassGroupSDF(pt, cmd);
        float coverage = 1.0 - smoothstep(-0.5, 0.5, d);
        float4 track = cmd.fillColor;
        if (cmd.refractionAmount > 0.0 && coverage > 0.0) {
            float2 normal = evalGlassNormal(pt, cmd);
            float rim = 1.0 - smoothstep(0.0, 12.0, -d);
            float2 offset = normal * (rim * cmd.refractionAmount) / viewport;
            float4 through4 = sampleDualBlur4(sharpTex, blurMedTex, blurHeavyTex, localFrostTex, sourceUV - offset, cmd.blurMix);
            bool darkMode = (cmd.darkMode != 0u);
            float3 vbg = virtualBackdropRgb(darkMode);
            float3 through = (through4.a >= 0.995) ? through4.rgb : flattenPremul(through4, vbg);
            float fillA = track.a;
            track.rgb = mix(through, track.rgb, fillA);
            track.rgb += normal.y * rim * 0.012;
            // Keep the brighter specular line on the lip, away from the labels.
            float lip = 1.0 - smoothstep(0.0, 1.25, -d);
            track.rgb += (cmd.hdrMaxHeadroom - 1.0) * lip * 0.67 * (1.0 - normal.y);
            track.rgb = clamp(track.rgb, 0.0, cmd.hdrMaxHeadroom);
            if (through4.a < 0.995 && !isDetachedPopup) {
                return composeExactTranslucentGlass(track.rgb, through4.a, 1.0 - fillA, vbg, coverage, float4(0.0), cmd.transparency);
            }
            track.a = 1.0;
        }
        return glassStraightOut(float4(track.rgb, track.a * coverage * (1.0 - cmd.transparency)));
    }

    // Reflect each axis independently, including corners wider than the source.
    if (cmd.toolbarSurface == 6u && cmd.shapeCount == 2u) {
        float2 outer = abs(pt - float2(cmd.shapes[0].cx, cmd.shapes[0].cy)) - float2(cmd.shapes[0].hx, cmd.shapes[0].hy);
        float2 center = float2(cmd.shapes[1].cx, cmd.shapes[1].cy);
        float2 extent = max(float2(cmd.shapes[1].hx, cmd.shapes[1].hy), float2(0.001, 0.001));
        float2 inner = abs(pt - center) - extent;
        if (max(outer.x, outer.y) > 0.0 || max(inner.x, inner.y) <= 0.0) discard_fragment();
        float2 tile = (pt - center + extent) / (4.0 * extent);
        float2 folded = center + extent * (1.0 - 4.0 * abs(fract(tile) - 0.5));
        float2 uv = sourceUV + (folded - pt) / viewport;
        float4 sample = sampleDualBlur4(sharpTex, blurMedTex, blurHeavyTex, localFrostTex, uv, cmd.blurMix);
        float keep = 1.0 - cmd.transparency;
        GlassFragOut result;
        result.color = sample * keep;
        result.erase = float4(0.0, 0.0, 0.0, sample.a * keep);
        return result;
    }

    if (cmd.refractionHeight < 0.5 && cmd.shapeCount == 1u) {
        float xMin = cmd.shapes[0].cx - cmd.shapes[0].hx;
        float xMax = cmd.shapes[0].cx + cmd.shapes[0].hx;
        float yTop = cmd.shapes[0].cy - cmd.shapes[0].hy;
        float yBot = cmd.shapes[0].cy + cmd.shapes[0].hy;
        if (pt.x < xMin || pt.x > xMax || pt.y < yTop || pt.y > yBot) discard_fragment();
        float edgeH = cmd.shapes[0].radius;
        float topFade = 1.0;
        if (edgeH > 0.5) {
            float solidEnd = max(yTop, yBot - edgeH);
            float u = clamp((pt.y - solidEnd) / max(1.0, yBot - solidEnd), 0.0, 1.0);
            // Physical bottom, left or right scroll-edge fade. Keep the
            // existing top toolbar's lens and coverage exactly as before.
            if (cmd.toolbarSurface == 3u) u = clamp(1.0 - (pt.y - yTop) / edgeH, 0.0, 1.0);
            if (cmd.toolbarSurface == 4u) u = clamp(1.0 - (xMax - pt.x) / edgeH, 0.0, 1.0);
            if (cmd.toolbarSurface == 5u) u = clamp(1.0 - (pt.x - xMin) / edgeH, 0.0, 1.0);
            topFade = 1.0 - u * u * u * (u * (u * 6.0 - 15.0) + 10.0);
        }
        if (topFade < 0.002) discard_fragment();
        float effBlur = cmd.blurMix * topFade;
        float2 uv = sourceUV;
        bool lens = edgeH > 0.5 && cmd.refractionAmount > 0.0;
        float seam = yBot - edgeH;
        float frostFade = 1.0 - smoothstep(seam - 2.0, yBot, pt.y);
        if (lens) {
            effBlur = cmd.blurMix * frostFade;
            float lower = 1.0 - smoothstep(0.0, 13.0, abs(pt.y - seam));
            uv.y += 0.65 * lower * cmd.refractionAmount / viewport.y;
        }
        float4 bCol4 = sampleDualBlur4(sharpTex, blurMedTex, blurHeavyTex, localFrostTex, uv, effBlur);
        // The curved upper lip reflects the content behind the tab track.
        // Its source runs from 41pt back to 18pt over the first 8pt.
        float lipY = pt.y - yTop;
        if (lens && lipY < 9.0) {
            float t = clamp(1.0 - lipY / 8.0, 0.0, 1.0);
            float reflectedY = 18.0 + t * (6.0 + 17.0 * t);
            float2 reflectionUV = sourceUV;
            reflectionUV.y += (reflectedY - lipY) / viewport.y;
            float reflection = 1.0 - smoothstep(7.5, 9.0, lipY);
            // Preserve the narrow reflection at low frost and diffuse it fully at maximum.
            float lipBlur = effBlur * mix(0.65, 1.0, smoothstep(0.5, 1.0, effBlur));
            bCol4 = mix(bCol4, sampleDualBlur4(sharpTex, blurMedTex, blurHeavyTex, localFrostTex, reflectionUV, lipBlur), reflection);
        }
        bool darkMode = (cmd.darkMode != 0u);
        float3 vbg = virtualBackdropRgb(darkMode);
        float3 bCol = (bCol4.a >= 0.995) ? bCol4.rgb : flattenPremul(bCol4, vbg);
        bCol = adjustSaturation(bCol, mix(1.0, cmd.saturation, topFade));
        if (lens) bCol = max(bCol, 0.0);
        bCol = mix(bCol, bCol * (cmd.faceWhite - cmd.faceBlack) + cmd.faceBlack, topFade);
        float veil = lens ? 0.12 * frostFade * smoothstep(0.0, 0.06, cmd.fillColor.a) : 0.0;
        bCol = mix(bCol, cmd.fillColor.rgb, cmd.fillColor.a * topFade);
        bCol = mix(bCol, darkMode ? float3(0.10) : float3(1.0), veil);
        float white = lens ? mix(1.0, cmd.hdrMaxHeadroom, topFade) : 1.0;
        bCol = clamp(bCol, 0.0, white);
        if (bCol4.a < 0.995 && !isDetachedPopup) {
            float kFace = mix(1.0, max(0.0, cmd.faceWhite - cmd.faceBlack), topFade);
            float kTot = kFace * (1.0 - cmd.fillColor.a * topFade) * (1.0 - veil);
            return composeExactTranslucentGlass(bCol, bCol4.a, kTot, vbg, (lens ? 1.0 : topFade), float4(0.0), cmd.transparency);
        }
        return glassStraightOut(float4(bCol, (lens ? 1.0 : topFade) * (1.0 - cmd.transparency)));
    }

    float d = evalGlassGroupSDF(pt, cmd);
    float maxOutside = max(cmd.shadowBlur * 2.2 + abs(cmd.shadowOffsetY) + 8.0, 10.0);
    if (d > maxOutside) discard_fragment();

    bool dark = (cmd.darkMode != 0u);
    // At 2x, resolve the silhouette and its adjoining half-point stroke
    // separately. A fixed one-point fade blends away the contact line.
    bool controlPill = !dark && cmd.shapeCount == 1u && cmd.blurMix >= 0.25 && cmd.blurMix <= 0.45;
    bool popover = cmd.shapeCount == 2u && cmd.shapes[1].radius < -0.5;
    bool menu = cmd.menuSurface != 0u;
    bool floatingPanel = cmd.menuSurface == 2u;
    bool toolbarButton = cmd.toolbarSurface == 2u;
    // Keep the stronger white reflection local to bright toolbar backgrounds.
    float brightButton = 0.0;
    float backdropLuma = 0.0;
    // On wide strips, let the highlight fall off toward neighboring buttons.
    float localPress = cmd.pressAmount;
    float wide = 0.0;
    float roundButton = 0.0;
    if (toolbarButton && localPress > 0.0 && cmd.hdrPressShine > 0.0005) {
        float halfHeight = max(1.0, cmd.shapes[0].hy);
        float aspect = cmd.shapes[0].hx / halfHeight;
        wide = smoothstep(2.05, 3.8, aspect);
        if (!dark) {
            roundButton = 1.0 - smoothstep(1.0, 1.11, aspect);
            float dx = (pt.x - cmd.pointerX) / (4.05 * halfHeight);
            localPress *= mix(1.0, 0.45 * exp(-dx * dx), wide);
        }
    }
    // Give single interactive controls the same press lighting without changing their silhouette.
    bool pressedControl = localPress > 0.0 && cmd.shapeCount == 1u && !menu;
    if ((toolbarButton || pressedControl) && !dark) {
        constexpr sampler bgSampler(filter::linear, address::clamp_to_edge);
        float4 bg4 = blurMedTex.sample(bgSampler, sourceUV);
        float3 bg = (bg4.a >= 0.995) ? bg4.rgb : flattenPremul(bg4, virtualBackdropRgb(false));
        backdropLuma = dot(bg, float3(0.2126, 0.7152, 0.0722));
        brightButton = smoothstep(0.78, 0.96, backdropLuma);
    }
    bool selectedTab = cmd.tabContact > 0.0;
    bool cancelSurface = cmd.toolbarSurface == 7u;
    float aa = (controlPill || popover || menu || selectedTab || cancelSurface) ? clamp(0.50 * fwidth(pt.x), 0.18, 0.50) : 0.50;

    // 1. Outside Elevation Shadow + EXACT 0.5pt (1-Retina-px) Outer Hairline + Focus Ring
    float4 outsideCol = float4(0.0);
    if (d > -aa) {
        if (cmd.shadowAlpha > 0.001 && cmd.shadowBlur > 0.1) {
            float shadowFactor;
            if (floatingPanel) {
                // Integrate both edges at corners. A tighter contact shadow follows
                // the original curved silhouette without the elevation offset.
                GlassShapeGPU panel = cmd.shapes[0];
                float2 extent = float2(panel.hx, panel.hy) * panel.scale * float2(panel.stretchX, panel.stretchY);
                float2 q = abs(pt - float2(panel.cx, panel.cy) - float2(0.0, cmd.shadowOffsetY)) - extent;
                float2 z = clamp(2.0 * q / cmd.shadowBlur, -6.0, 6.0);
                float2 coverage = 0.5 - 0.5 * tanh(0.797885 * z * (1.0 + 0.044715 * z * z));
                shadowFactor = coverage.x * coverage.y + 0.22 * exp(-max(0.0, d) / 2.5);
            } else {
                float dShadow = evalGlassGroupSDF(pt - float2(0.0, cmd.shadowOffsetY), cmd);
                // Integrated Gaussian across the shifted edge for smooth, natural macOS elevation
                // on all glass surfaces (panels, popovers, menus, buttons, and modal sheets).
                // Clamp z so tanh() never overflows exp() to NaN on Metal fast-math GPUs.
                float z = clamp(2.0 * dShadow / cmd.shadowBlur, -6.0, 6.0);
                shadowFactor = 0.5 - 0.5 * tanh(0.797885 * z * (1.0 + 0.044715 * z * z));
            }
            float shA = cmd.shadowAlpha * shadowFactor * smoothstep(-aa, aa, d);
            outsideCol = float4(0.0, 0.0, 0.0, shA);
        }

        // Outer contact hairline: ZERO dark ring on Dark Mode pills/cards (prevents double-border!).
        // On Light Mode pills (blurMix ~0.36), match measured 2x Retina ControlPill: soft top/bottom hairline
        // letting specular white rim shine through inside the held bubble, crisp curved side caps!
        float2 nOut = evalGlassNormal(pt, cmd);
        // On light material the side wall is denser than the horizontal lip.
        float capWeight = pow(abs(nOut.x), 2.4);
        if (controlPill) outsideCol.a *= max(0.0, nOut.y);
        float contactAlpha = (dark || cmd.bleedAmount < -0.5) ? 0.0 :
            (controlPill ? 0.078 + 0.173 * capWeight + 0.002 * max(0.0, nOut.y) : 0.135);
        float contactWidth = 0.55;
        float contactCenter = 0.25;
        if (cmd.blurMix < 0.01) {
            float lensFade = clamp(cmd.rimHighlightAmount / (dark ? 0.34 : 0.48), 0.0, 1.0);
            if (dark) {
                contactAlpha = 0.34 * lensFade;
                contactWidth = 0.45;
                contactCenter = 0.20;
            } else {
                // Exact 2x Retina measured outer silhouette (normalized to 191 bg):
                // TOP 0.16, BOTTOM 0.19, +/-45 deg 0.21..0.25, +/-30 deg 0.27..0.31, L/R caps 0.335!
                contactAlpha = (0.158 + 0.172 * pow(abs(nOut.x), 2.4) + 0.030 * max(0.0, nOut.y)) * lensFade;
                contactWidth = 0.52;
                contactCenter = 0.06;
            }
        }
        if (selectedTab) {
            outsideCol.a *= max(0.0, nOut.y);
            contactAlpha = (dark ? 0.94 * capWeight : (0.014 * max(0.0, nOut.y) + 0.045 * capWeight)) * cmd.tabContact;
            contactWidth = 0.50;
        }
        if (toolbarButton && !dark) {
            float horizontal = nOut.y * nOut.y;
            contactAlpha *= mix(0.78, 0.12 + 0.58 * max(nOut.y, 0.0), horizontal);
            contactAlpha += brightButton * (0.036 * capWeight + 0.031 * max(-nOut.y, 0.0) - 0.014 * max(nOut.y, 0.0));
            contactAlpha *= 1.0 - 0.40 * localPress;
        }
        if ((menu || popover) && contactAlpha > 0.001) {
            contactAlpha = 0.12 + 0.16 * capWeight;
            contactWidth = 0.55;
        }
        if (contactAlpha > 0.001) {
            float contactRing = smoothstep(contactWidth, 0.08, abs(d - contactCenter)) * contactAlpha;
            outsideCol.a = clamp(outsideCol.a + contactRing * smoothstep(-0.12, 0.16, d), 0.0, 1.0);
        }

        // macOS 27 dual-layer Focus Ring (3.5pt outside #0088FF@50%)
        if (cmd.focusAmount > 0.01 && d > 0.0 && d < 4.5) {
            float3 blue = dark ? float3(0.0, 0.57, 1.0) : float3(0.0, 0.53, 1.0);
            float ring = smoothstep(4.0, 3.3, d) * smoothstep(0.0, 0.4, d) * 0.42 * cmd.focusAmount;
            outsideCol.rgb = mix(outsideCol.rgb, blue, ring / max(1e-4, outsideCol.a + ring));
            outsideCol.a = clamp(outsideCol.a + ring, 0.0, 1.0);
        }
    }

    if (d > aa) {
        if (outsideCol.a < 0.002) discard_fragment();
        outsideCol.a *= 1.0 - cmd.transparency; return glassStraightOut(outsideCol);
    }

    // 2. Inside Liquid Glass Body
    float insideMask = smoothstep(aa, -aa, d);
    float2 n = evalGlassNormal(pt, cmd);
    float distIn = max(0.0, -d);
    float H = max(1.0, cmd.refractionHeight);
    float u = clamp(distIn / H, 0.0, 1.0);
    bool isLens = (cmd.blurMix < 0.01);

    // ------------------------------------------------------------------------
    // Dedicated macOS 27.3 LiftLayer Crystal Lens path (Toolbar Segmented Bubble,
    // held Switch knob, held Slider knob). Matches live CAFilter pipeline:
    //   glassBackground (innerRefract, ringShadow) +
    //   CASDFGlassDisplacementEffect (curvature=1 meniscus) +
    //   glassForeground (aberrationAngle=-15 deg spectral rim) +
    //   CASDFKeyFillHighlightEffect (thin specular rim on horizontal & side caps).
    // ------------------------------------------------------------------------
    if (isLens) {
        float lensFade = clamp(cmd.rimHighlightAmount / (dark ? 0.34 : 0.48), 0.0, 1.0);
        float hPt = (cmd.shapeCount >= 1u) ? (cmd.shapes[0].hy * 2.0) : 45.5;
        float sH = clamp(hPt / 45.5, 0.42, 1.25);
        constexpr sampler lensSamp(filter::linear, address::clamp_to_edge);

        // Pass A (Apple @0 glassBackground): tight outer meniscus bevel (height = 0.10*h ~ 4.55pt on Window)
        // Keeps underlying ControlPill top/bottom borders (d=4.75pt) & left curve (d=7.25pt) intact & continuous!
        float s = 1.0 - u;
        float edgeSlope = s * s * sqrt(max(0.0, s));
        float bevelSlope = edgeSlope;
        float2 refractPt = -n * bevelSlope * cmd.refractionAmount;
        float2 fromCenter = float2(0.0);

        if (cmd.shapeCount == 1u) {
            fromCenter = pt - float2(cmd.shapes[0].cx, cmd.shapes[0].cy);
            if (cmd.lensContentScale > 0.0) {
                // Inverse mapping along the rail must stay monotone. Ease
                // compression out towards the tips without sampling past
                // the lens and folding a second copy of the rail into view.
                float2 extent = float2(cmd.shapes[0].hx * cmd.shapes[0].stretchX, cmd.shapes[0].hy * cmd.shapes[0].stretchY);
                extent *= cmd.shapes[0].scale;
                bool alongX = extent.x >= extent.y;
                float axial = alongX ? fromCenter.x : fromCenter.y;
                float z = clamp(axial / max(1.0, max(extent.x, extent.y)), -1.0, 1.0);
                float longitudinal = cmd.lensAxisScale > 0.0 ? cmd.lensAxisScale : cmd.lensContentScale;
                float k = min(0.48, 1.0 / longitudinal - 1.0);
                float along = k * (1.0 - z*z);
                float across = (1.0 / cmd.lensContentScale - 1.0) * smoothstep(0.0, H, distIn);
                float2 warp = alongX ? float2(along, across) : float2(across, along);
                // Spread refraction over the curved end, with no secondary
                // reflection of the text in the last few pixels.
                float cap = alongX ? abs(n.x) : abs(n.y);
                // Round buttons bend around their entire perimeter. Blend
                // continuously into the long-bar profile during a squash.
                float roundness = smoothstep(0.58, 0.94, min(extent.x,extent.y) / max(1.0,max(extent.x,extent.y)));
                cap += (1.0-cap)*roundness;
                warp += (float2(across,across)-warp)*roundness;
                float shoulder = max(0.0, 1.0 - distIn / (2.65*H));
                float bend = shoulder * sqrt(shoulder) * cap * 0.79;
                refractPt = fromCenter * warp * lensFade - n * bend * cmd.refractionAmount;
                bevelSlope = bend;
            } else {
                float magMask = smoothstep(5.2 * sH, 10.5 * sH, distIn);
                refractPt -= fromCenter * 0.042 * lensFade * magMask;
            }
        }
        float2 baseUV = sourceUV + refractPt / viewport;

        // Physical Cauchy chromatic dispersion across the curved bevel (radial + normal split
        // so both horizontal and vertical high-contrast strokes separate into crisp RGB fringes
        // while uniform white stays energy-conserving white).
        float dispBandU = clamp(distIn / max(1.0, H * 1.45), 0.0, 1.0);
        float ds = 1.0 - dispBandU;
        float dispScale = cmd.dispersion * (max(bevelSlope, edgeSlope) * 1.25 + ds * ds * 0.45) * lensFade;
        float3 vbg = virtualBackdropRgb(dark);
        float4 c0Raw = sharpTex.sample(lensSamp, clamp(baseUV, float2(0.0005), float2(0.9995)));
        float lensBgA = clamp(c0Raw.a, 0.0, 1.0);
        float3 glassCol;
        if (dispScale > 0.02) {
            float2 radDir = (length(fromCenter) > 1.0) ? normalize(fromCenter) : float2(0.0);
            float2 dispDir = normalize(-n * 0.82 - radDir * 0.36);
            float2 dUV = (dispDir * dispScale) / viewport;
            float3 cM2 = flattenPremul(sharpTex.sample(lensSamp, clamp(baseUV - dUV * 1.05, float2(0.0005), float2(0.9995))), vbg);
            float3 cM1 = flattenPremul(sharpTex.sample(lensSamp, clamp(baseUV - dUV * 0.50, float2(0.0005), float2(0.9995))), vbg);
            float3 c0  = flattenPremul(c0Raw, vbg);
            float3 cP1 = flattenPremul(sharpTex.sample(lensSamp, clamp(baseUV + dUV * 0.50, float2(0.0005), float2(0.9995))), vbg);
            float3 cP2 = flattenPremul(sharpTex.sample(lensSamp, clamp(baseUV + dUV * 1.05, float2(0.0005), float2(0.9995))), vbg);
            glassCol.r = cP2.r * 0.62 + cP1.r * 0.34 + c0.r * 0.04;
            glassCol.g = cM1.g * 0.14 + c0.g * 0.72 + cP1.g * 0.14;
            glassCol.b = c0.b * 0.04 + cM1.b * 0.34 + cM2.b * 0.62;
        } else {
            glassCol = flattenPremul(c0Raw, vbg);
        }

        // Pass B (Apple @1 displacementMap secondary curved-cap meniscus echo):
        // Reflects subtle pill hairlines (d~7.5pt -> d~5.0pt on curved L/R caps, creating native concentric double arc)
        // while strictly gating out high-contrast text edges so dragged glyphs never double-ghost!
        float echoBand = pow(abs(n.x), 1.4) * exp(-pow((distIn - 5.1 * sH) / (1.8 * sH), 2.0)) * lensFade;
        if (cmd.lensContentScale <= 0.0 && echoBand > 0.01) {
            float2 echoUV = clamp(sourceUV - n * (2.5 * sH) / viewport, float2(0.0005), float2(0.9995));
            float2 eDisp = (-n * 0.42 * cmd.dispersion) / viewport;
            float3 echoCol = float3(
                flattenPremul(sharpTex.sample(lensSamp, clamp(echoUV + eDisp, float2(0.0005), float2(0.9995))), vbg).r,
                flattenPremul(sharpTex.sample(lensSamp, echoUV), vbg).g,
                flattenPremul(sharpTex.sample(lensSamp, clamp(echoUV - eDisp, float2(0.0005), float2(0.9995))), vbg).b
            );
            float baseL = dot(glassCol, float3(0.2126, 0.7152, 0.0722));
            float echoL = dot(echoCol,  float3(0.2126, 0.7152, 0.0722));
            float contrastGate = smoothstep(0.36, 0.16, abs(echoL - baseL));
            glassCol = mix(glassCol, echoCol, echoBand * contrastGate * 0.55);
        }

        // A brief soft transition between the opaque thumb and the
        // clear lens. Use the same refracted coordinates on both sides.
        if (cmd.lensSoftness > 0.05) {
            float2 stepUV = cmd.lensSoftness / viewport;
            float3 soft = glassCol * 4.0;
            for (int j = -1; j <= 1; ++j) {
                for (int i = -1; i <= 1; ++i) {
                    if (i == 0 && j == 0) continue;
                    float2 uv = clamp(baseUV + float2(float(i),float(j))*stepUV, float2(0.0,0.0), float2(1.0,1.0));
                    soft += flattenPremul(sharpTex.sample(lensSamp, uv), vbg) * ((i == 0 || j == 0) ? 2.0 : 1.0);
                }
            }
            glassCol = soft / 16.0;
        }
        // Refract the underlying HDR highlight without clipping it during SDR rim shading.
        float3 highlight = max(glassCol - 1.0, float3(0.0,0.0,0.0));
        glassCol -= highlight;
        float dispChroma = ds * ds * clamp(cmd.dispersion / 2.4, 0.0, 1.5) * lensFade;
        glassCol = adjustSaturation(glassCol, mix(1.0, cmd.saturation + dispChroma * 0.45, lensFade));
        glassCol = mix(glassCol, cmd.fillColor.rgb, cmd.fillColor.a * lensFade);

        // 1. Apple glassBackground ringShadow (upper/shoulder crescent) + recessed curved side-cap meniscus depth
        //    Exact 2x Retina ratios on unclipped 191 bg:
        //    TOP d=11pt: -4.8% (182/191), BOTTOM d=8..15pt: +1.0% (193/191), L/R d=2..6pt: -4.8% (182/191) -> 0% at 11pt!
        float ringOff = 9.2 * sH;
        float dRing = evalGlassGroupSDF(pt - float2(0.0, ringOff), cmd);
        float ringBand = exp(-pow((dRing + 1.8 * sH) / (3.6 * sH), 2.0));
        float innerLipMask = smoothstep(4.2 * sH, 7.6 * sH, distIn);
        float sideWall = pow(abs(n.x), 2.2) * smoothstep(0.5 * sH, 2.0 * sH, distIn)
                       * (1.0 - smoothstep(4.8 * sH, 10.8 * sH, distIn));

        if (!dark) {
            float shade = (ringBand * innerLipMask * 0.048 + sideWall * 0.036) * lensFade;
            glassCol *= (1.0 - shade);
            // Tight dark inner thickness right at d=0..0.55pt on curved L/R caps (leaves d>=1.0pt bright & airy!)
            float innerDarkWall = exp(-distIn / (0.38 * sH)) * (0.04 + 0.24 * pow(abs(n.x), 1.9)) * lensFade;
            glassCol *= (1.0 - innerDarkWall);

            if (cmd.shapeCount == 1u) {
                float yNorm = clamp((pt.y - (cmd.shapes[0].cy - cmd.shapes[0].hy)) / max(1.0, hPt), 0.0, 1.0);
                float botLift = smoothstep(0.54, 0.88, yNorm) * innerLipMask * lensFade;
                glassCol += float3(0.010 * botLift);
            }
        } else {
            glassCol *= (1.0 - ringBand * innerLipMask * 0.16 * lensFade);
            glassCol += float3(0.025) * sideWall * lensFade;
            if (cmd.shapeCount == 1u) {
                float yNorm = clamp((pt.y - (cmd.shapes[0].cy - cmd.shapes[0].hy)) / max(1.0, hPt), 0.0, 1.0);
                float lowerBounce = smoothstep(0.58, 0.96, yNorm) * exp(-max(0.0, distIn - 1.2) / (5.2 * sH)) * lensFade;
                glassCol += float3(0.055 * lowerBounce);
            }
        }

        // 2. Crisp TOP/BOTTOM specular rim ONLY (measured 2x Retina: +5..8% at d=1.0pt on top/bottom,
        //    fading by pow(|n.y|, 2.6) so curved L/R caps keep rich crystal-glass darkness instead of chalky white!)
        float crispEdge = exp(-pow((distIn - 0.95 * sH) / (0.48 * sH), 2.0)) * lensFade;
        if (!dark) {
            float tbSpec = pow(abs(n.y), 1.95);
            float crispRim = exp(-pow((distIn - 0.55) / 0.55, 2.0)) * lensFade;
            float lTL = max(0.0, dot(n, normalize(float2(-0.68, -0.73))));
            float lBR = max(0.0, dot(n, normalize(float2( 0.68,  0.73))));
            float lRimMod = 0.42 + 0.34 * abs(n.y) + 0.28 * pow(lTL, 2.2) + 0.22 * pow(lBR, 2.4);
            float lRimGain = clamp(cmd.rimHighlightAmount, 0.0, 2.0) * 0.88;
            glassCol = clamp(glassCol + float3(0.11 * crispEdge * tbSpec) + float3(0.97, 0.99, 1.0) * (crispRim * lRimGain * lRimMod), 0.0, 1.0);
            // Tiny cool dispersion tail just inside flat top/bottom specular rim (measured y=39, y=124: RB=-3..-4)
            float tbTail = exp(-pow((distIn - 1.55 * sH) / (0.48 * sH), 2.0)) * pow(abs(n.y), 3.2) * lensFade;
            glassCol *= (1.0 - tbTail * float3(0.010, 0.004, -0.012));
        }

        // 3. Exact 2x Retina Apple glassForeground quadrupole prismatic rim (inputAberrationAngle = -15 deg)
        //    Peak radius shifts cleanly from 1.1pt at L/R apex -> 1.55pt at +/-30 deg -> 2.05pt at +/-45..60 deg!
        float ca = 0.9659258;  // cos(-15 deg)
        float sa = -0.2588190; // sin(-15 deg)
        float2 nr = float2(n.x * ca - n.y * sa, n.x * sa + n.y * ca);
        float quad = 2.0 * nr.x * nr.y; // + TL/BR warm amber-gold, - TR/BL/L/R cool aqua-cyan

        float ax = abs(n.x);
        float capMask = smoothstep(0.16, 0.56, ax);
        float warmCenter = mix(2.05, 1.40, smoothstep(0.55, 0.92, ax)) * sH;
        float warmWidth  = mix(0.88, 0.68, smoothstep(0.55, 0.92, ax)) * sH;
        float coolCenter = mix(2.10, 2.25, smoothstep(0.50, 0.85, ax)) * sH;
        float coolWidth  = mix(0.92, 1.05, smoothstep(0.50, 0.85, ax)) * sH;

        float warmBand = exp(-pow((distIn - warmCenter) / warmWidth, 2.0)) * capMask;
        float coolBand = exp(-pow((distIn - coolCenter) / coolWidth, 2.0)) * capMask;
        // Sharp horizontal apex aqua-cyan line right at d=1.1pt on LEFT (y~cy) & RIGHT (y~cy):
        // measured 2x Retina: d=1.0pt (138,169,182)/191 -> R=-27%, G=-10%, B=-4%!
        float apexBand = exp(-pow((distIn - 1.12 * sH) / (0.58 * sH), 2.0));
        float apexMask = pow(ax, 5.0) * exp(-pow((n.y - (-0.06 * sign(n.x))) / 0.24, 2.0));

        // Subtle outer magenta optical-coat pinch at d=0.55pt on curved shoulders (measured G dips -3% vs R,B)
        float coatPinch = exp(-pow((distIn - 0.58 * sH) / (0.36 * sH), 2.0)) * smoothstep(0.35, 0.85, ax) * lensFade;

        // Faint complementary secondary fringe on upper shoulders (TR/TL d=4.8pt)
        float upperSub = smoothstep(0.10, -0.45, n.y);
        float subBand  = exp(-pow((distIn - 4.75 * sH) / (1.15 * sH), 2.0)) * capMask * 0.14 * upperSub;

        float dispVis = clamp(cmd.dispersion / 2.4, 0.0, 1.6) * lensFade;
        if (cmd.lensContentScale > 0.0) dispVis *= 0.65;
        float warmW = (max(0.0,  quad) * warmBand + max(0.0, -quad) * subBand) * dispVis;
        float coolW = (max(0.0, -quad) * coolBand + max(0.0,  quad) * subBand) * dispVis;
        float apexW = apexMask * apexBand * dispVis;

        if (!dark) {
            // Exact multiplicative 2x Retina absorption ratios (invariant across 255 white, 191 gray, and color!):
            float lowerGain = 0.86 + 0.24 * smoothstep(-0.55, 0.55, n.y);
            float3 absWarm = warmW * lowerGain * float3(0.010, 0.028, 0.148);
            float3 absCool = coolW * lowerGain * float3(0.125, 0.032, 0.012);
            float3 absApex = apexW * float3(0.225, 0.062, 0.018);
            glassCol *= (1.0 - clamp(absWarm + absCool + absApex, 0.0, 0.42));
            glassCol.g *= (1.0 - coatPinch * 0.026 * clamp(cmd.dispersion / 2.4, 0.0, 1.6));
        } else {
            glassCol += float3(0.135, 0.090, 0.018) * warmW;
            glassCol += float3(0.018, 0.110, 0.160) * (coolW + apexW * 0.75);
            float crispDark = exp(-pow((distIn - 0.50) / 0.52, 2.0)) * lensFade;
            float dTL = max(0.0, dot(n, normalize(float2(-0.68, -0.73))));
            float dBR = max(0.0, dot(n, normalize(float2( 0.68,  0.73))));
            float rimMod = 0.44 + 0.32 * abs(n.y) + 0.24 * pow(dTL, 2.4) + 0.18 * pow(dBR, 2.6);
            glassCol += float3(0.96, 0.98, 1.0) * (crispDark * clamp(cmd.rimHighlightAmount, 0.0, 2.0) * rimMod);
        }

        glassCol = clamp(glassCol, 0.0, 1.0) + highlight;
        float effInside = insideMask * smoothstep(0.0, 0.22, lensFade);
        if (lensBgA < 0.995 && !isDetachedPopup) {
            float lensTransmitK = 1.0 - clamp(cmd.fillColor.a * lensFade, 0.0, 1.0);
            return composeExactTranslucentGlass(glassCol, lensBgA, lensTransmitK, vbg, effInside, outsideCol, cmd.transparency);
        }
        float4 outCol;
        outCol.a = effInside + outsideCol.a * (1.0 - effInside);
        if (outCol.a > 1e-4) {
            outCol.rgb = (glassCol * effInside + outsideCol.rgb * outsideCol.a * (1.0 - effInside)) / outCol.a;
        } else {
            outCol = float4(0.0);
        }
        outCol.a *= 1.0 - cmd.transparency; return glassStraightOut(outCol);
    }

    float bevelSlope = (cmd.blurMix < 0.05) ? pow(1.0 - u, 2.35) : pow(1.0 - u, 1.80);

    float pressGate = (cmd.hdrPressShine > 0.0005) ? 1.0 : 0.0;
    float interactBoost = 1.0 + localPress * pressGate * 0.22 + cmd.hoverAmount * 0.04;
    float2 refractPt = -n * bevelSlope * cmd.refractionAmount * interactBoost;
    float2 refractUV = refractPt / viewport;

    // Optional chromatic dispersion along bevel normal (0.0 by default matching live macOS 27)
    float dispScale = cmd.dispersion * bevelSlope * (1.0 + localPress * pressGate * 0.35);
    float2 dispUV = (-n * dispScale) / viewport;

    // Heavy frosted glass (blurMix > 0.99) stays 100% deep blur everywhere;
    // glassy menus/popovers (blurMix ~ 0.97) stay creamy inside with subtle refractive rim lensing.
    float rimBlurFloor = (cmd.blurMix > 0.99) ? 1.0 : ((menu || popover || cmd.blurMix > 0.75) ? 0.84 : 0.32);
    float localBlur = cmd.blurMix * mix(rimBlurFloor, 1.0, smoothstep(0.0, 0.75, u));

    // Compact controls gather color locally. Keep the wider scatter on
    // sheets, menus and popovers so text underneath cannot show through.
    float span = min(cmd.shapes[0].hx, cmd.shapes[0].hy);
    float locality = (menu || popover) ? 0.0 : 1.0 - smoothstep(26.0, 94.0, span);

    // With zero dispersion the three color channels have identical UVs.
    float3 vbg = virtualBackdropRgb(dark);
    float4 refracted4 = sampleDualBlur4(sharpTex, blurMedTex, blurHeavyTex, localFrostTex, sourceUV + refractUV, localBlur, locality);
    float glassBgA = clamp(refracted4.a, 0.0, 1.0);
    float3 refracted = (glassBgA >= 0.995) ? refracted4.rgb : flattenPremul(refracted4, vbg);
    if (cmd.dispersion != 0.0) {
        float4 colR4 = sampleDualBlur4(sharpTex, blurMedTex, blurHeavyTex, localFrostTex, sourceUV + refractUV + dispUV, localBlur, locality);
        float4 colB4 = sampleDualBlur4(sharpTex, blurMedTex, blurHeavyTex, localFrostTex, sourceUV + refractUV - dispUV, localBlur, locality);
        float3 colR = (colR4.a >= 0.995) ? colR4.rgb : flattenPremul(colR4, vbg);
        float3 colB = (colB4.a >= 0.995) ? colB4.rgb : flattenPremul(colB4, vbg);
        refracted.r = colR.r;
        refracted.b = colB.b;
    }

    // Gather a short outward reflection only in the bevel. Let the material
    // apply saturation once, and keep the negative outline sentinel out of it.
    float bleed = clamp(cmd.bleedAmount, 0.0, 1.0);
    float3 outwardCol = refracted;
    if (bleed > 0.001) {
        float reach = clamp(H * 0.60, 3.0, 9.0);
        float bleedBand = exp(-distIn / (0.5 * reach));
        float4 out4 = sampleDualBlur4(sharpTex, blurMedTex, blurHeavyTex, localFrostTex, sourceUV + n * (reach / viewport), 0.5);
        outwardCol = (out4.a >= 0.995) ? out4.rgb : flattenPremul(out4, vbg);
        refracted = mix(refracted, outwardCol, bleedBand * bleed * 0.36);
    }

#if LG_VIBRANT_MATERIAL
    // Lift the blurred backdrop without increasing opacity.
    if (menu && !dark && cmd.blurMix < 0.995) {
        refracted = clamp(pow(max(refracted, float3(0.0)), float3(0.68)) * 1.14 + 0.05, 0.0, 1.0);
    }

#endif
    // Face color matrix
    float3 glassCol = adjustSaturation(refracted, cmd.saturation);
    float effFaceBlack = cmd.faceBlack;
    if (!dark && !menu && !popover && effFaceBlack > 0.001) {
        float bgLuma = dot(sampleDualBlur4(sharpTex, blurMedTex, blurHeavyTex, localFrostTex, sourceUV, 1.0, locality).rgb, float3(0.2126, 0.7152, 0.0722));
        effFaceBlack *= mix(0.14, 1.0, smoothstep(0.06, 0.46, bgLuma));
    }
    glassCol = glassCol * (cmd.faceWhite - effFaceBlack) + effFaceBlack;

    // SDR luminance compression
    float luma = dot(glassCol, float3(0.2126, 0.7152, 0.0722));
    // Fade out the artificial inner shade on untinted diffuse white.
    // Use the weakest channel so bright colors keep their original contrast.
    float faceShade = 1.0;
    if (!dark && !menu && !popover && cmd.tintColor.a <= 0.001 && cmd.maxLuma >= 0.99 && cmd.faceWhite >= 1.0 &&
        (cmd.fillColor.a <= 0.001 || min(cmd.fillColor.r, min(cmd.fillColor.g, cmd.fillColor.b)) >= 0.999)) {
        faceShade -= smoothstep(0.96, 0.998, min(refracted.r, min(refracted.g, refracted.b)));
    }
    if (luma > cmd.maxLuma) {
        glassCol *= mix(1.0, cmd.maxLuma / max(1e-4, luma), 0.75 * faceShade);
    }

    // Standard panels lift luminance while vibrant panels preserve transmission.
#if LG_VIBRANT_MATERIAL
    glassCol = mix(glassCol, cmd.fillColor.rgb, cmd.fillColor.a);
#else
    if ((menu || popover) && !dark && cmd.fillColor.a > 0.001) {
        float fillLuma = dot(cmd.fillColor.rgb, float3(0.2126, 0.7152, 0.0722));
        float curLuma  = dot(glassCol, float3(0.2126, 0.7152, 0.0722));
        float targetLuma = mix(curLuma, fillLuma, cmd.fillColor.a);
        float3 lifted = clamp(glassCol + (targetLuma - curLuma), 0.0, 1.0);
        glassCol = mix(mix(glassCol, cmd.fillColor.rgb, cmd.fillColor.a), lifted, 0.50);
    } else {
        glassCol = mix(glassCol, cmd.fillColor.rgb, cmd.fillColor.a);
    }
#endif

    // Vibrant tintColor (rich vibrant fill preserving specular rim!)
    if (cmd.tintColor.a > 0.001) {
        glassCol = mix(glassCol, cmd.tintColor.rgb, cmd.tintColor.a * 0.88);
    }

    // 3. True macOS 27 Continuous Uniform Optical Specular Rim (matched directly to ref_topbar.png & ref_cards.png!)
    // Clean, uninterrupted ~0.85pt rim all around perimeter (strongest along top/bottom + subtle diagonal corner glint!)
    float2 diagKey = normalize(float2(-0.707, -0.707));
    float2 ptrVec = float2(cmd.pointerX, cmd.pointerY) - pt;
    float ptrDist = length(ptrVec);
    float2 ptrDir = ptrVec / max(1.0, ptrDist);
    float hGate = (cmd.hdrHoverShine > 0.0005) ? 1.0 : 0.0;
    float pGate = (cmd.hdrPressShine > 0.0005) ? 1.0 : 0.0;
    float2 effLightDir = normalize(mix(diagKey, ptrDir, cmd.hoverAmount * 0.14 * hGate + localPress * 0.30 * pGate));

    float ndlTL = max(0.0, dot(n,  effLightDir));
    float ndlBR = max(0.0, dot(n, -diagKey));
    float topBotBias = 0.34 + 0.28 * abs(n.y) + 0.08 * max(0.0, -n.y); // delicate glassy rim, never a harsh white stroke!
    float cornerGlint = pow(ndlTL, 2.8) * 0.36 + pow(ndlBR, 3.0) * 0.26;

    // Single seamless specular edge right on the glass silhouette (d = -0.22pt) + soft 4.5pt luminous caustic bevel glow!
    float lipDistance = floatingPanel ? (distIn - 0.36) / 0.62 : (distIn - 0.22) / 0.50;
    if (toolbarButton) lipDistance = dark ? (distIn - 0.36) / 0.47 : (distIn - 0.46) / 0.48;
    float crispRim = exp(-lipDistance * lipDistance);
    float bevelGlow = dark
        ? (exp(-distIn / pass.darkBevel.x) * (pass.darkBevel.y + pass.darkBevel.z * abs(n.y)))
        : (exp(-distIn / 1.5) * (0.05 + 0.08 * max(0.0, -n.y)));

    float spec = cmd.rimHighlightAmount * (
        crispRim * (topBotBias + cornerGlint * 0.75) +
        bevelGlow
    );
    // Boost specular rim around pressed glass (scaled cleanly by hdrPressShine so press shine can be turned off!)
    if (controlPill) spec *= 1.0 - n.x * n.x;
    if ((popover || menu) && !dark) spec *= (0.48 + 0.52 * abs(n.y));
    float pressShineGain = clamp(cmd.hdrPressShine / 0.25, 0.0, 1.35);
    float hoverShineGain = clamp(cmd.hdrHoverShine / 0.20, 0.0, 1.35);
    float pressMask = (cmd.shapeCount > 1u)
        ? (smoothstep(76.0, 28.0, ptrDist) * localPress)
        : (exp(-(ptrDist * ptrDist) / (120.0 * 120.0)) * localPress);
    float pressRimBoost = 1.0 + pressMask * 0.55 * pressShineGain;
    // Reflections modulate a white glint. Neutrals stay neutral and the
    // brightest channel of each reflected hue keeps the original glint.
    float rimPeak = max(outwardCol.r, max(outwardCol.g, outwardCol.b));
    float3 rimTint = 1.0 + (outwardCol - rimPeak) * (0.46 * bleed / max(1.0, rimPeak));
    float envWeight = clamp(cmd.ambientRimTint.a, 0.0, 1.0);
    float3 envRim = float3(1.0, 1.0, 1.0);
    if (envWeight > 0.001) {
        float3 envCol = clamp(cmd.ambientRimTint.rgb, 0.0, 1.0);
        envRim = 1.0 + envCol - max(envCol.r, max(envCol.g, envCol.b));
        rimTint = mix(rimTint, envRim, envWeight * (dark ? 0.64 : 0.40));
    }
    if (dark && (selectedTab || (cmd.toolbarSurface != 0u && !cancelSurface))) {
        // Horizontal highlights taper off before the vertical cap.
        float lip = distIn / (toolbarButton ? 0.84 : 0.85);
        spec = cmd.rimHighlightAmount * (exp(-lip * lip) + 0.30 * exp(-distIn / 2.7))
             * (selectedTab ? n.y * n.y : 0.16 + 0.84 * n.y * n.y);
    }
    float lipWeight = 1.0;
    if (toolbarButton) {
        // The specular band fades before the side wall, even along the straight lip.
        GlassShapeGPU button = cmd.shapes[0];
        float inset = button.hx - abs(pt.x - button.cx) / (button.scale * button.stretchX);
        float endFade = smoothstep(0.30, 1.56, inset / button.hy);
        lipWeight = dark ? mix(0.65, 1.0, endFade * endFade) : endFade;
        float vertical = (pt.y - cmd.shapes[0].cy) / cmd.shapes[0].hy;
        if (dark) {
            // A dim shoulder above the center and a brighter lower bevel.
            glassCol += 0.008 * vertical;
            spec *= 0.95;
        } else {
            float lower = max(n.y, 0.0);
            spec *= mix(0.89, 0.32 * (1.0 - lower), localPress);
        }
    }
    glassCol += lipWeight * rimTint * spec * pressRimBoost * (dark ? 0.72 : 0.86);
    if (envWeight > 0.001) {
        float envRimFloor = envWeight * (dark ? 0.14 : 0.06)
                          * (crispRim * (0.45 + 0.55 * abs(n.y)) + bevelGlow * 0.45);
        glassCol += lipWeight * envRim * envRimFloor * cmd.rimHighlightAmount;
    }

    // Subtle vertical glass trough for frosted pills / cards (isLens returned early above)
    if (selectedTab) {
        // Preserve the translucent face and lift only the two horizontal lips.
        glassCol += (dark ? 0.004 : 0.006) * abs(n.y) * exp(-distIn / 5.0);
    } else if (menu && !dark) {
        // Keep the center neutral, with a shallow trough just inside the rim.
        float shoulder = (distIn - 9.0) / 9.0;
        glassCol -= 0.020 * exp(-shoulder * shoulder) * (0.8 + 0.2 * max(0.0, -n.y));
    } else if (popover && !dark) {
        float depth = distIn / max(1.0, H);
        float upper = max(0.0, -n.y);
        float shoulder = (depth - 0.92) / 0.76;
        float shade = 0.017 * upper * exp(-shoulder * shoulder)
                    + 0.014 * n.x * n.x * exp(-depth * 1.4);
        glassCol -= float3(shade);
    } else if (cmd.shapeCount == 1u && !dark) {
        float h = max(1.0, cmd.shapes[0].hy * 2.0);
        float yNorm = clamp((pt.y - (cmd.shapes[0].cy - cmd.shapes[0].hy)) / h, 0.0, 1.0);
        float lipMask = controlPill ? smoothstep(0.35, 2.9, distIn) : smoothstep(2.2, 5.0, distIn);
        float trough = exp(-pow((yNorm - 0.28) / 0.24, 2.0)) * 0.022 + (1.0 - smoothstep(0.55, 0.90, yNorm)) * 0.004;
        // Continue the inner shade around the curved ends instead of a
        // saturated white halo. Preserve the thin highlight along the top.
        if (controlPill) {
            float side = n.x * n.x;
            float wall = exp(-distIn / 4.5) * side;
            lipMask += (1.0 - lipMask) * side * 0.68;
            trough += wall * 0.035 + 0.005 * smoothstep(0.36, 0.75, yNorm);
        }
        glassCol -= float3(trough * lipMask * faceShade);
    } else {
        float botShade = smoothstep(2.4, 0.0, distIn) * max(0.0, n.y) * (dark ? 0.025 : 0.015);
        glassCol -= float3(botShade);
    }

    // 4. Interactive Pointer-Following HDR/EDR Shining (independently controllable for hover & mouse-down touch)
    glassCol = clamp(glassCol, 0.0, 1.0);
    // Attenuate the HDR edge independently of the face and pointer halo.
    const float hdrRimScale = 0.75;
    float effHoverAmt = cmd.hoverAmount * (cmd.hdrHoverShine > 0.0005 ? 1.0 : 0.0);
    float effPressAmt = localPress * (cmd.hdrPressShine > 0.0005 ? 1.0 : 0.0);
    if (effHoverAmt > 0.005 || effPressAmt > 0.005) {
        float hoverMask = exp(-(ptrDist * ptrDist) / (68.0 * 68.0)) * effHoverAmt;
        float touchCore = exp(-(ptrDist * ptrDist) / (54.0 * 54.0)) * effPressAmt;
        float touchHalo = exp(-(ptrDist * ptrDist) / (96.0 * 96.0)) * effPressAmt;
        if (toolbarButton && !dark) {
            // The lower bevel gathers the press highlight across the group.
            float depth = (pt.y - cmd.shapes[0].cy) / cmd.shapes[0].hy;
            touchCore = mix(touchCore, effPressAmt, 0.6) * smoothstep(-1.0, -0.3, depth);
        }
        if (toolbarButton) {
            // Cover compact capsules at peak intensity, retaining local falloff on long strips.
            touchCore = mix(effPressAmt, touchCore, wide);
            touchHalo = mix(effPressAmt, touchHalo, wide);
        }

        // Subtle SDR-visible hue lift gated independently by hover/press shine controls
        float3 hueDir = normalize(glassCol + float3(0.08));
        float3 litCol = clamp(glassCol * (dark ? 1.18 : 1.22) + hueDir * (dark ? 0.07 : 0.09) + float3(0.02), 0.0, 1.0);
        float sdrMix = clamp(pressMask * (dark ? 0.28 : 0.38) * min(1.0, pressShineGain)
                           + hoverMask * 0.09 * min(1.0, hoverShineGain), 0.0, 0.55);
        glassCol = mix(glassCol, litCol, sdrMix);

        // Nearest-edge traveling specular rim & bevel flare following the pointer along the glass edge
        float rimEdge   = hdrRimScale * (crispRim * 1.15 + exp(-distIn / 3.0) * 0.24);
        float hoverRim  = rimEdge * exp(-(ptrDist * ptrDist) / (80.0 * 80.0)) * effHoverAmt;
        float touchRim  = rimEdge * exp(-(ptrDist * ptrDist) / (98.0 * 98.0)) * effPressAmt;

        if (toolbarButton && !dark) {
            // The press lifts the face while the existing bevel stays visible.
            touchRim *= 0.12 * max(0.0, -n.y);
        }

        // Extended Dynamic Range (EDR > 1.0) shine scaled linearly by library hdrHoverShine / hdrPressShine
        float darkBody = dark ? 0.30 : 1.00;
        float3 hdrHover = (float3(0.16, 0.17, 0.19) * (hoverMask * (dark ? 0.36 : 1.0) * (1.0 - cmd.hoverRimBias))
                         + float3(0.28, 0.30, 0.34) * hoverRim) * cmd.hdrHoverShine;
        constexpr float3 coreTint = float3(0.46, 0.49, 0.54);
        constexpr float3 haloTint = float3(0.18, 0.20, 0.23);
        float3 hdrTouch = (coreTint * (touchCore * darkBody)
                         + haloTint * (touchHalo * darkBody)
                         + float3(0.68, 0.72, 0.78) * touchRim) * cmd.hdrPressShine;
        if (dark) hdrTouch *= 1.3;
        if (!dark && (toolbarButton || pressedControl)) {
            // Keep the calibrated press brightness where the core and halo peak together.
            float peakLuma = dot(coreTint + haloTint, float3(0.2126, 0.7152, 0.0722));
            float deficit = clamp(0.99 - backdropLuma, 0.0, 0.04);
            float faceGain = (0.90 + brightButton * (0.96 + 13.0 * deficit)) / peakLuma;
            faceGain *= 1.0 - 0.60 * roundButton * (1.0 - brightButton) + 0.28 * wide * brightButton;
            if (toolbarButton) {
                // Fade out the extra pressure light before it overlaps the resting reflection.
                float face = mix(1.0, smoothstep(0.0, 3.0, distIn), wide);
                faceGain = mix(1.14 - 0.88 * brightButton, faceGain, face);
            }
            hdrTouch *= faceGain;
        }
        float maxHeadroom = max(1.0, cmd.hdrMaxHeadroom);
        glassCol = clamp(glassCol + hdrHover + hdrTouch, 0.0, maxHeadroom);
    }

    // A resting sheen adds extended-range light to the glass specular rim and lower caustic bevel.
    // The exposure is linear, while the material buffer uses extended sRGB.
    float restingLinear = min(cmd.hdrRestingExposure, cmd.hdrDisplayHeadroom);
    if (restingLinear > 1.02 && cmd.hdrMaxHeadroom > 1.0 && cmd.focusAmount < 0.005) {
        float encodedExposure = 1.055 * pow(restingLinear, 1.0 / 2.4) - 0.055;
        float ceiling = min(encodedExposure, cmd.hdrMaxHeadroom);
        float bodyOpacity = clamp(cmd.hdrRestingSheenOpacity, 0.0, 1.0);
        glassCol = mix(glassCol, max(glassCol, float3(ceiling)), bodyOpacity);
        float strength = clamp(cmd.hdrRestingRimStrength, 0.0, 1.0);
        float botDir = max(0.0, n.y);
        float topDir = max(0.0, -n.y);
        float rimMask = selectedTab
            ? crispRim * (0.62 * topDir + 0.85 * botDir)
            : crispRim * (0.14 * topDir + 0.85 * botDir);
        float botBevel = selectedTab
            ? exp(-distIn / 2.4) * (0.16 * topDir * topDir + 0.24 * botDir * botDir)
            : exp(-distIn / 2.2) * (botDir * botDir) * 0.22;
        float lowerBody = 0.0;
        if (controlPill && !dark && cmd.shapeCount == 1u) {
            float h = max(1.0, cmd.shapes[0].hy * 2.0);
            float yNorm = clamp((pt.y - (cmd.shapes[0].cy - cmd.shapes[0].hy)) / h, 0.0, 1.0);
            lowerBody = selectedTab
                ? smoothstep(0.24, 0.46, abs(yNorm - 0.5)) * (1.0 - n.x * n.x * 0.75) * 0.10
                : smoothstep(0.72, 0.96, yNorm) * (1.0 - n.x * n.x * 0.80) * 0.08;
        }
        if (toolbarButton) {
            strength *= lipWeight * n.y * n.y * n.y * n.y;
            if (!dark) strength *= 1.0 + (1.35 - 2.35 * localPress) * botDir;
        }
        // Keep midtone controls on the original exposure curve.
        float headroom = max(0.0, ceiling - 1.0);
        float rimGain = toolbarButton && !dark ? min(0.095, headroom) : headroom;
        float emission = rimGain * (hdrRimScale * (rimMask + botBevel) + lowerBody) * strength;
        if (toolbarButton && brightButton > 0.0) {
            // Preserve the narrow specular peak above diffuse white on pale chrome.
            float shoulder = 1.0 - smoothstep(0.15, 0.94, lipWeight);
            float edge = (distIn - 0.28 - 0.20 * shoulder) / (0.53 - 0.10 * shoulder);
            float peak = exp(-edge * edge) * n.y * n.y;
            peak *= 0.39 + 0.52 * lipWeight + 0.09 * smoothstep(0.92, 1.0, lipWeight);
            peak *= smoothstep(0.02, 0.25, distIn);
            float depth = (pt.y - cmd.shapes[0].cy) / cmd.shapes[0].hy;
            float deficit = clamp(0.99 - backdropLuma, 0.0, 0.04);
            float diffuse = (0.177 + 0.072 * depth + 5.5 * deficit) * (1.0 - peak);
            float gain = brightButton * min(1.0, cmd.hdrRestingRimStrength / 0.16);
            float reflection = headroom * (diffuse + hdrRimScale * (0.91 + 3.8 * deficit) * peak);
            emission = mix(emission, reflection, gain);
        }
        glassCol += min(float3(emission), max(float3(0.0), float3(ceiling) - glassCol));
    }

    // Keep the touch highlight inside the moving button even when its
    // distance field is united with a longer, unlit search field or tab bar.
    if (cmd.contactExposure > 0.0 && cmd.shapeCount > 0u) {
        uint k = min(cmd.shapeCount,8u)-1u;
        float2 centre = float2(cmd.shapes[k].cx,cmd.shapes[k].cy);
        float2 radii = float2(cmd.shapes[k].hx*cmd.shapes[k].stretchX,cmd.shapes[k].hy*cmd.shapes[k].stretchY)*cmd.shapes[k].scale;
        float inset = (1.0-length((pt-centre)/max(radii,float2(0.5,0.5)))) * min(radii.x,radii.y);
        float weight = cancelSurface ? smoothstep(-aa,aa,inset) : smoothstep(-1.0,2.1,inset);
        float2 anchor = float2(cmd.pointerX,cmd.pointerY);
        float2 bounds = max(radii,float2(0.5,0.5));
        float2 delta = (pt-anchor)/bounds;
        float travel = min(1.0,length((anchor-centre)/bounds));
        weight *= 1.0 - 0.42*travel*(1.0-exp(-1.6*dot(delta,delta)));
        glassCol += (float3(1.0,1.0,1.0)-glassCol) * (0.25*weight*min(1.0,cmd.contactExposure*4.0));
        glassCol += float3(1.0,1.0,1.0) * (weight*cmd.contactExposure);
    } else if (cmd.contactExposure < 0.0 && cmd.shapeCount > 0u) {
        float2 delta = (pt - float2(cmd.pointerX,cmd.pointerY)) / float2(63.0,32.0);
        float inside = cmd.shapes[0].hx*cmd.shapes[0].scale - abs(pt.x - cmd.shapes[0].cx);
        float mask = smoothstep(0.0,5.0,inside);
        float light = (0.50 + 0.50*exp(-dot(delta,delta))) * (-cmd.contactExposure);
        glassCol += float3(1.0,1.0,1.0) * (mask*light);
    }
    if (glassBgA < 0.995 && !isDetachedPopup) {
        float transmitK = clamp(max(0.0, cmd.faceWhite - cmd.faceBlack)
                                * (1.0 - clamp(cmd.fillColor.a, 0.0, 1.0))
                                * (1.0 - clamp(cmd.tintColor.a * 0.88, 0.0, 1.0)), 0.0, 1.0);
        return composeExactTranslucentGlass(glassCol, glassBgA, transmitK, vbg, insideMask, outsideCol, cmd.transparency);
    }

    float4 insideCol = float4(glassCol, 1.0);
    float4 outCol;
    outCol.a = insideMask + outsideCol.a * (1.0 - insideMask);
    if (outCol.a > 1e-4) {
        outCol.rgb = (insideCol.rgb * insideMask + outsideCol.rgb * outsideCol.a * (1.0 - insideMask)) / outCol.a;
    } else {
        outCol = float4(0.0);
    }
    outCol.a *= 1.0 - cmd.transparency; return glassStraightOut(outCol);
}

// ============================================================================
// Pass 4: Crisp SDF UI Primitives (Exact macOS 27 Content Area & Focus Rings)
// ============================================================================
fragment float4 ui_rect_frag(FullscreenOut in [[stage_in]],
                             constant UIRectCmdGPU& u [[buffer(0)]]) {
    float2 pt = in.uv * float2(u.viewportW, u.viewportH);

    if (u.clipRect.z > 0.0 && u.clipRect.w > 0.0) {
        if (pt.x < u.clipRect.x || pt.x > u.clipRect.x + u.clipRect.z ||
            pt.y < u.clipRect.y || pt.y > u.clipRect.y + u.clipRect.w) {
            discard_fragment();
        }
    }

    // Mode 2: Scroll Edge Effect vertical fade
    if (u.mode > 1.5 && u.mode < 2.5) {
        if (pt.x < u.x || pt.x > u.x + u.w || pt.y < u.y || pt.y > u.y + u.h) discard_fragment();
        float t = clamp((pt.y - u.y) / max(1.0, u.h), 0.0, 1.0);
        return float4(u.fillColor.rgb, pow(1.0 - t, 1.8) * u.fillColor.a);
    }

    // Focus expands from the outside of the capsule.
    if (u.mode > 10.5) {
        float2 q = abs(pt - float2(u.x + u.w * 0.5, u.y + u.h * 0.5));
        float radius = u.h * 0.5;
        float edge = length(float2(max(0.0, q.x - u.w * 0.5 + radius), q.y)) - radius;
        float aa = clamp(0.65 * fwidth(pt.x), 0.22, 0.65);
        float band = smoothstep(-0.45 - aa, -0.45 + aa, edge) * (1.0 - smoothstep(3.0 - aa, 3.0 + aa, edge));
        return float4(u.fillColor.rgb, u.fillColor.a * band);
    }

    // Modes 8 and 9 draw active and inactive capsules with an outer contact line.
    if (u.mode > 7.5 && u.mode < 9.5) {
        float2 q = abs(pt - float2(u.x + u.w * 0.5, u.y + u.h * 0.5));
        float radius = u.h * 0.5;
        float dx = max(0.0, q.x - u.w * 0.5 + radius);
        float edge = length(float2(dx, q.y)) - radius;
        float aa = clamp(0.5 * fwidth(pt.x), 0.18, 0.5);
        float face = 1.0 - smoothstep(-aa, aa, edge);
        float shell = 1.0 - smoothstep(0.5 - aa, 0.5 + aa, edge);
        float side = clamp(dx / max(1.0, radius), 0.0, 1.0);
        float stroke = (shell - face) * u.borderColor.a * (u.mode > 8.5 ? 0.67 + 0.33 * side * side : 0.33 + 0.67 * side * side);
        float alpha = face * u.fillColor.a + stroke;
        float3 color = (u.fillColor.rgb * face * u.fillColor.a + u.borderColor.rgb * stroke) / max(alpha, 0.0001);
        return float4(color, alpha);
    }

    // Circular window controls. Normalize to a 14 pt disc for custom diameters.
    if (u.mode > 3.5) {
        float2 q = (pt - float2(u.x, u.y)) * (14.0 / u.w) - float2(7.0, 7.0);
        float edge = length(q) - 7.0;
        if (edge > 0.55) discard_fragment();
        float3 rgb = u.fillColor.rgb;
        rgb = mix(rgb, u.borderColor.rgb, smoothstep(-4.75, 4.5, q.y));
        float rim = smoothstep(-1.1, -0.10, edge);
        // Inactive discs catch light above and below, with stronger side edges.
        bool inactiveDisc = u.mode > 9.5;
        float side = abs(q.x) / 7.0;
        float shade = inactiveDisc ? 0.06 + 0.35 * side * side : 0.20 + 0.075 * side;
        rgb *= 1.0 - rim * shade;
        if (u.borderWidth > 0.0) {
            float lip = smoothstep(-1.6 * u.borderWidth, -0.25 * u.borderWidth, edge);
            float top = max(0.0, -q.y / 7.0);
            rgb += lip * (0.03 + 0.44 * top * top + 0.26 * max(0.0, q.y / 7.0));
        }
        float ink = 10.0;
        if (inactiveDisc) {
            rgb *= 1.0 + 0.018 * smoothstep(4.5, 6.5, abs(q.y));
        } else if (u.mode > 6.5) {
            ink = max(max(abs(q.x), abs(q.y)) - 3.1, (1.7 - abs(q.x + q.y)) * 0.707);
        } else if (u.mode > 5.5) {
            ink = max(abs(q.x) - 3.7, abs(q.y) - 0.72);
        } else if (u.mode > 4.5) {
            float2 v = abs(float2(q.x + q.y, q.x - q.y)) * 0.707;
            ink = max(max(v.x, v.y) - 3.85, min(v.x, v.y) - 0.7);
        }
        rgb *= 0.32 + 0.68 * smoothstep(-0.36, 0.36, ink);
        return float4(rgb, u.fillColor.a * (1.0 - smoothstep(-0.57, 0.57, edge)));
    }

    // Mode 3: Vibrant Wallpaper Showcase Card (behind Glass Materials & Morphing!)
    if (u.mode > 2.5) {
        float2 center = float2(u.x + u.w * 0.5, u.y + u.h * 0.5);
        float2 halfExt = float2(u.w * 0.5, u.h * 0.5);
        float d = sdSquircleBox(pt - center, halfExt, u.radius);
        if (d > 1.0) discard_fragment();
        float mask = smoothstep(0.6, -0.6, d);
        float2 luv = (pt - float2(u.x, u.y)) / max(float2(1.0), float2(u.w, u.h));
        // Rich macOS-style abstract wallpaper inside the showcase stage
        float3 col = mix(float3(0.08, 0.38, 0.92), float3(0.86, 0.24, 0.52), luv.x);
        col = mix(col, float3(0.14, 0.80, 0.58), smoothstep(0.85, 0.10, length(luv - float2(0.18, 0.82))) * 0.78);
        col = mix(col, float3(1.00, 0.64, 0.16), smoothstep(0.70, 0.08, length(luv - float2(0.84, 0.22))) * 0.72);
        col = mix(col, float3(0.42, 0.18, 0.88), smoothstep(0.65, 0.10, length(luv - float2(0.54, 0.50))) * 0.55);
        // Subtle diagonal optical stripes so bevel refraction is immediately crisp & legible
        float stripe = sin((luv.x * 18.0 + luv.y * 6.0) * 3.14159) * 0.5 + 0.5;
        col = mix(col, float3(1.0), smoothstep(0.86, 0.96, stripe) * 0.22);
        return float4(col, mask);
    }

    float2 center = float2(u.x + u.w * 0.5, u.y + u.h * 0.5);
    float2 halfExt = float2(u.w * 0.5, u.h * 0.5);
    float d = sdSquircleBox(pt - center, halfExt, u.radius);

    float maxOut = max(u.shadowBlur * 2.0 + abs(u.shadowOffsetY) + 4.5, u.borderWidth + 2.0);
    if (d > maxOut) discard_fragment();

    // Mode 1: macOS 27 Outside Focus Ring (3.5pt outside + 1pt inside)
    if (u.mode > 0.5 && u.mode < 1.5) {
        float outerR = smoothstep(3.9, 3.2, d) * smoothstep(-0.2, 0.3, d);
        float innerR = smoothstep(0.2, -0.2, d) * smoothstep(-1.3, -0.8, d);
        float a = max(outerR, innerR) * u.fillColor.a;
        if (a < 0.002) discard_fragment();
        return float4(u.fillColor.rgb, a);
    }

    float aa = u.mode < -0.5 ? clamp(0.55 * fwidth(pt.x), 0.18, 0.55) : 0.55;
    float4 col = float4(0.0);

    if (u.shadowColor.a > 0.001 && u.shadowBlur > 0.0) {
        float ds = sdSquircleBox(pt - center - float2(0.0, u.shadowOffsetY), halfExt, u.radius);
        float sf = exp(-max(0.0, ds) / max(1.0, u.shadowBlur * 0.55)) * smoothstep(u.shadowBlur * 2.0, 0.0, max(0.0, ds));
        col = float4(u.shadowColor.rgb, u.shadowColor.a * sf);
    }

    float fillMask = smoothstep(aa, -aa, d);
    if (u.fillColor.a > 0.001) {
        float fa = u.fillColor.a * fillMask;
        float outA = fa + col.a * (1.0 - fa);
        if (outA > 1e-4) {
            col.rgb = (u.fillColor.rgb * fa + col.rgb * col.a * (1.0 - fa)) / outA;
            col.a = outA;
        }
    }

    if (u.borderWidth > 0.0 && u.borderColor.a > 0.001) {
        float bMask = smoothstep(aa, -aa, d) * smoothstep(-u.borderWidth - aa, -u.borderWidth + aa, d);
        float ba = u.borderColor.a * bMask;
        float outA = ba + col.a * (1.0 - ba);
        if (outA > 1e-4) {
            col.rgb = (u.borderColor.rgb * ba + col.rgb * col.a * (1.0 - ba)) / outA;
            col.a = outA;
        }
    }

    if (col.a < 0.002) discard_fragment();
    return col;
}

// ============================================================================
// Pass 5: Crisp 2x Retina CoreText Quad Shader
// ============================================================================
struct TextVertexIn {
    float2 pos   [[attribute(0)]];
    float2 uv    [[attribute(1)]];
    float4 color [[attribute(2)]];
};

struct TextVertOut {
    float4 pos [[position]];
    float2 uv;
    float4 color;
};

struct TextUniforms {
    float viewportW;
    float viewportH;
};

vertex TextVertOut text_vert(TextVertexIn in [[stage_in]],
                             constant TextUniforms& u [[buffer(1)]]) {
    TextVertOut out;
    float nx = (in.pos.x / u.viewportW) * 2.0 - 1.0;
    float ny = 1.0 - (in.pos.y / u.viewportH) * 2.0;
    out.pos = float4(nx, ny, 0.0, 1.0);
    out.uv = in.uv;
    out.color = in.color;
    return out;
}

struct TextTint {
    float4 frame, color, parameters;
};

static inline float4 textInk(TextVertOut in, constant TextTint& tint) {
    if (tint.frame.z <= 0.0) return in.color;
    float2 halfSize = tint.frame.zw * 0.5;
    float2 local = in.pos.xy * tint.parameters.y - tint.frame.xy - halfSize;
    float d = sdSquircleBox(local, halfSize, tint.parameters.x);
    return mix(in.color, tint.color, 1.0 - smoothstep(-1.0, 1.0, d));
}

fragment float4 color_text_frag(TextVertOut in [[stage_in]], texture2d<float> line [[texture(0)]],
                                constant TextTint& tint [[buffer(0)]]) {
    constexpr sampler s(filter::linear, address::clamp_to_edge);
    float4 pixel = line.sample(s, in.uv);
    if (pixel.a < 0.005) discard_fragment();
    float3 rgb = pixel.rgb / pixel.a;
    float4 ink = textInk(in, tint);
    return float4(all(rgb > 0.995) ? ink.rgb : rgb, ink.a * pixel.a);
}

fragment float4 text_frag(TextVertOut in [[stage_in]],
                          texture2d<float> atlas [[texture(0)]],
                          constant TextTint& tint [[buffer(0)]]) {
    constexpr sampler s(filter::linear, address::clamp_to_edge);
    float a = atlas.sample(s, in.uv).r;
    if (a < 0.005) discard_fragment();
    float4 ink = textInk(in, tint);
    return float4(ink.rgb, ink.a * a);
}

struct ImageUniforms {
    float4 imageFrame, imageUV, imageTint, imageViewport, imageLimits, imageClip;
};

fragment float4 image_frag(FullscreenOut in [[stage_in]], texture2d<float> pixels [[texture(0)]],
                           constant ImageUniforms& u [[buffer(0)]]) {
    constexpr sampler s(filter::linear, address::clamp_to_edge);
    float2 pt = in.uv * u.imageViewport.xy;
    float2 pos = pt - u.imageFrame.xy;
    float2 sizePt = u.imageFrame.zw;
    float coverage = 1.0;
    if (u.imageViewport.z > 0.0) {
        float radius = u.imageViewport.z;
        float2 q = abs(pos - sizePt*0.5) - sizePt*0.5 + radius;
        float dist = length(max(q, float2(0.0,0.0))) + min(max(q.x,q.y),0.0) - radius;
        coverage = clamp(0.5 - dist / max(fwidth(dist),0.0001),0.0,1.0);
    }
    if (pos.x < 0.0 || pos.y < 0.0 || pos.x >= sizePt.x || pos.y >= sizePt.y) discard_fragment();
    if (u.imageClip.z > 0.0 && u.imageClip.w > 0.0 &&
        (pt.x < u.imageClip.x || pt.y < u.imageClip.y ||
         pt.x >= u.imageClip.x + u.imageClip.z || pt.y >= u.imageClip.y + u.imageClip.w)) discard_fragment();
    float2 coord = clamp(u.imageUV.xy + pos / sizePt * u.imageUV.zw, u.imageLimits.xy, u.imageLimits.zw);
    float4 color = pixels.sample(s,coord);
    // Filter premultiplied texels, then supply straight alpha to the UI blend state.
    float3 rgb = color.rgb / max(color.a,0.00001) * u.imageTint.rgb;
    if (u.imageViewport.w != 0.0) {
        float luma = dot(rgb,float3(0.213,0.715,0.072));
        float tone = u.imageViewport.w < 0.0 ? 0.59 - 0.42*luma
                   : 0.645 + 0.285*clamp((luma-0.56)/0.44,0.0,1.0);
        rgb = mix(rgb,float3(tone,tone,tone),abs(u.imageViewport.w));
    }
    return float4(rgb,color.a * u.imageTint.a * coverage);
}

// Toolbar reflection and progressive scroll-edge blur.
struct ToolbarReflVertOut {
    float4 pos [[position]];
    float2 uv;
};

struct ToolbarReflectionCmd {
    float x, y, w, h;
    float fadeBottom;
    float lipHeight;
    float frost;
    float opacity;

    float refractionDepth;
    float dispersion;
    float cornerRadius;
    float saturation;

    float4 tintColor;
    float4 clipRect;

    float viewportW;
    float viewportH;
    uint darkMode;
    uint mode; // 0 = horizontal top toolbar glass, 1 = vertical rail glass

    float hdrHeadroom;
    float pad0, pad1, pad2;
};

vertex ToolbarReflVertOut toolbar_refl_vert(uint vid [[vertex_id]]) {
    float2 p[3] = { float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0) };
    ToolbarReflVertOut out;
    out.pos = float4(p[vid], 0.0, 1.0);
    out.uv = float2(p[vid].x * 0.5 + 0.5, 0.5 - p[vid].y * 0.5);
    return out;
}

static inline float4 sampleGaussian9(
    texture2d<float> tex,
    sampler linSamp,
    float2 uv,
    float2 uvMin,
    float2 uvMax,
    float2 invVp,
    float radiusPt)
{
    float2 dx = float2(radiusPt, 0.0) * invVp;
    float2 dy = float2(0.0, radiusPt) * invVp;
    return tex.sample(linSamp, uv) * 0.25
         + (tex.sample(linSamp, clamp(uv + dx, uvMin, uvMax))
          + tex.sample(linSamp, clamp(uv - dx, uvMin, uvMax))
          + tex.sample(linSamp, clamp(uv + dy, uvMin, uvMax))
          + tex.sample(linSamp, clamp(uv - dy, uvMin, uvMax))) * 0.125
         + (tex.sample(linSamp, clamp(uv + dx + dy, uvMin, uvMax))
          + tex.sample(linSamp, clamp(uv - dx + dy, uvMin, uvMax))
          + tex.sample(linSamp, clamp(uv + dx - dy, uvMin, uvMax))
          + tex.sample(linSamp, clamp(uv - dx - dy, uvMin, uvMax))) * 0.0625;
}

static inline float4 sampleProgressiveBlur(
    texture2d<float> sharpTex,
    texture2d<float> medTex,
    texture2d<float> heavyTex,
    sampler linSamp,
    float2 pt,
    float2 invVp,
    float2 clampMinPt,
    float2 clampMaxPt,
    float blurPt)
{
    float2 cPt = clamp(pt, clampMinPt, clampMaxPt);
    float2 uv = cPt * invVp;

    if (blurPt <= 0.08) {
        return sharpTex.sample(linSamp, uv);
    }

    float2 uvMin = clampMinPt * invVp;
    float2 uvMax = clampMaxPt * invVp;

    if (blurPt <= 3.6) {
        float4 g9 = sampleGaussian9(sharpTex, linSamp, uv, uvMin, uvMax, invVp, min(blurPt * 0.55, 1.25));
        if (blurPt <= 0.9) {
            float4 s0 = sharpTex.sample(linSamp, uv);
            return mix(s0, g9, smoothstep(0.08, 0.90, blurPt));
        }
        float4 med = medTex.sample(linSamp, uv);
        return mix(g9, med, smoothstep(0.90, 3.60, blurPt));
    }

    float4 med = medTex.sample(linSamp, uv);
    if (blurPt <= 5.0) return med;

    float4 hvy = heavyTex.sample(linSamp, uv);
    if (blurPt <= 11.5) {
        return mix(med, hvy, smoothstep(5.0, 11.5, blurPt));
    }

    // Wide frost (12..24pt): smooth 9-tap spread over QuarterB so heavy frost softens continuously.
    float extraR = clamp((blurPt - 11.5) * 0.85, 0.0, 9.5);
    float4 ultra = sampleGaussian9(heavyTex, linSamp, uv, uvMin, uvMax, invVp, extraR);
    return mix(hvy, ultra, smoothstep(11.5, 20.0, blurPt));
}

fragment float4 toolbar_refl_frag(
    ToolbarReflVertOut in [[stage_in]],
    constant ToolbarReflectionCmd& cmd [[buffer(0)]],
    texture2d<float> sharpTex [[texture(0)]],
    texture2d<float> medTex [[texture(1)]],
    texture2d<float> heavyTex [[texture(2)]])
{
    constexpr sampler linSamp(filter::linear, address::clamp_to_edge);

    float2 vp = float2(max(cmd.viewportW, 1.0), max(cmd.viewportH, 1.0));
    float2 invVp = 1.0 / vp;
    float2 P = in.uv * vp;

    if (cmd.clipRect.z > 0.0 && cmd.clipRect.w > 0.0) {
        if (P.x < cmd.clipRect.x || P.y < cmd.clipRect.y ||
            P.x > cmd.clipRect.x + cmd.clipRect.z || P.y > cmd.clipRect.y + cmd.clipRect.w) {
            discard_fragment();
        }
    }

    float lx = P.x - cmd.x;
    float rx = (cmd.x + cmd.w) - P.x;
    float ly = P.y - cmd.y;
    float totalH = cmd.h + max(cmd.fadeBottom, 0.0);

    if (lx < 0.0 || rx < 0.0 || ly < 0.0 || ly > totalH || cmd.opacity <= 0.001) {
        discard_fragment();
    }

    float2 clampMinPt = float2(cmd.x + 0.5, 0.5);
    float2 clampMaxPt = float2(cmd.x + cmd.w - 0.5, vp.y - 0.5);

    // Broadband optical crown-glass spectral weights (exact sum = (1, 1, 1) -> zero neutral tint)
    const float lambdas[5] = { -1.0, -0.5, 0.0, 0.5, 1.0 };
    const float3 weights[5] = {
        float3(0.36, 0.10, 0.00),
        float3(0.32, 0.28, 0.04),
        float3(0.20, 0.36, 0.20),
        float3(0.10, 0.20, 0.36),
        float3(0.02, 0.06, 0.40)
    };

    // Mode 1: Vertical glass rail
    if (cmd.mode == 1u) {
        float edgeR = clamp(cmd.cornerRadius, 8.0, min(cmd.w * 0.45, 24.0));
        float uL = clamp(1.0 - lx / edgeR, 0.0, 1.0);
        float uR = clamp(1.0 - rx / edgeR, 0.0, 1.0);
        float dx = (pow(uL, 2.0) - pow(uR, 2.0)) * 9.0;
        float blurPt = cmd.frost * 0.85;

        float3 accumRgb = float3(0.0);
        float accumA = 0.0;
        float2 D = float2(dx, 0.0);
        float dispMag = abs(dx);
        float2 dispVec = (dispMag > 0.001) ? float2((dx / dispMag) * min(dispMag * 0.095, 2.0), 0.0) : float2(0.0);
        for (int i = 0; i < 5; ++i) {
            float2 sp = P + D + dispVec * lambdas[i];
            float4 s4 = sampleProgressiveBlur(sharpTex, medTex, heavyTex, linSamp, sp, invVp, clampMinPt, clampMaxPt, blurPt);
            accumRgb += s4.rgb * weights[i];
            accumA += s4.a * 0.20;
        }
        float4 orig4 = sharpTex.sample(linSamp, in.uv);
        if (accumA >= 0.995 && orig4.a >= 0.995) {
            accumRgb = max(float3(0.0), adjustSaturation(accumRgb, cmd.saturation));
            accumRgb = mix(accumRgb, cmd.tintColor.rgb, clamp(cmd.tintColor.a, 0.0, 1.0));
            return float4(mix(orig4.rgb, accumRgb, clamp(cmd.opacity, 0.0, 1.0)), 1.0);
        }
        float a = clamp(accumA, 0.0, 1.0);
        float3 rgb = (a > 1e-4) ? (accumRgb / a) : float3(0.0);
        rgb = max(float3(0.0), adjustSaturation(rgb, cmd.saturation));
        float tintA = clamp(cmd.tintColor.a, 0.0, 1.0);
        float3 premul = cmd.tintColor.rgb * tintA + (rgb * a) * (1.0 - tintA);
        float outA = tintA + a * (1.0 - tintA);
        return mix(orig4, float4(premul, outA), clamp(cmd.opacity, 0.0, 1.0));
    }

    // Mode 0: Horizontal Top Toolbar Liquid Glass Reflection
    float lipH = max(cmd.lipHeight, 1.0);
    float fadeB = max(cmd.fadeBottom, 1.0);

    // Smooth bottom scroll-edge fade envelope: 1.0 across toolbar, fading monotonically to 0 at h + fadeBottom
    float edgeMask = 1.0 - smoothstep(cmd.h - 8.0, cmd.h + fadeB, ly);
    if (edgeMask <= 0.001) {
        discard_fragment();
    }

    // 1. Curved top refractive meniscus lip (ly in [0, lipH]):
    // Smooth C1 turnaround at ly = lipH; bends rays downward from y_src = lipH..lipH+refractionDepth
    // producing a vertical reflection with convex compression.
    float dFold = ly - lipH;
    float uTop = clamp(-dFold / lipH, 0.0, 1.0);
    float lipPull = cmd.refractionDepth * (0.95 * uTop + 0.05 * uTop * uTop);
    float yFolded = (dFold < 0.0)
        ? (lipH + lipPull)
        : (lipH + sqrt(dFold * dFold + 2.25) - 1.5);
    float foldBlend = 1.0 - smoothstep(lipH + 4.0, lipH + 24.0, ly);
    float ySrc = ly + (yFolded - ly) * foldBlend;
    float dy = ySrc - ly;

    // 2. Curved left/right window-corner horizontal refraction
    float cornerR = max(cmd.cornerRadius, 1.0);
    float uLeft = clamp(1.0 - lx / cornerR, 0.0, 1.0);
    float uRight = clamp(1.0 - rx / cornerR, 0.0, 1.0);
    float dx = (pow(uLeft, 2.15) - pow(uRight, 2.15)) * 10.5 * edgeMask * (0.45 + 0.55 * uTop);

    float2 D = float2(dx, dy);

    // 3. Progressive glass blur profile:
    //  - Crystal-clear liquid glass at frost = 0
    //  - Smoothly softens both the reflected lip and toolbar body as user frost rises (0..24pt)
    //  - Always tapers cleanly to 0pt sharp content by h + fadeBottom
    float blurPt = cmd.frost * 0.88 * edgeMask;

    // 4. 5-band optical crown-glass chromatic dispersion
    float dispScale = clamp(cmd.dispersion, 0.0, 0.35) / 0.145;
    float dispMag = length(D);
    // Longitudinal dispersion along the refraction vector (gently capped for organic glass fringes)
    float2 dispLongBase = (dispMag > 0.001)
        ? (D / dispMag) * min(dispMag * 0.080 * dispScale, 1.95 * dispScale)
        : float2(0.0);

    // Lateral prism dispersion across the steep curved top meniscus (cyan left / warm red right)
    float lipSlope = pow(uTop, 1.35);
    float dispLatBase = -1.35 * lipSlope * dispScale;

    float3 accum = float3(0.0);
    float accumA = 0.0;
    bool needsDispersion = (dispScale > 0.001) && (dispMag > 0.6 || lipSlope > 0.01);
    if (needsDispersion) {
        for (int i = 0; i < 5; ++i) {
            float lam = lambdas[i];
            float2 dispOffset = dispLongBase * lam + float2(dispLatBase * lam, 0.0);
            float2 sp = P + D + dispOffset;
            float4 s4 = sampleProgressiveBlur(sharpTex, medTex, heavyTex, linSamp, sp, invVp, clampMinPt, clampMaxPt, blurPt);
            accum += s4.rgb * weights[i];
            accumA += s4.a * 0.20;
        }
    } else {
        float4 s4 = sampleProgressiveBlur(sharpTex, medTex, heavyTex, linSamp, P + D, invVp, clampMinPt, clampMaxPt, blurPt);
        accum = s4.rgb;
        accumA = s4.a;
    }

    float4 sharpOrig4 = sharpTex.sample(linSamp, in.uv);
    float bodySat = mix(cmd.saturation, 1.12, lipSlope);
    float vibScale = mix(1.0, bodySat, edgeMask);
    float topGlint = pow(1.0 - clamp(ly / 2.4, 0.0, 1.0), 2.0);
    float tintStrength = clamp(cmd.tintColor.a, 0.0, 1.0);
    float tintAlpha = tintStrength * edgeMask;
    float finalMix = clamp(cmd.opacity * edgeMask, 0.0, 1.0);
    float ceiling = max(cmd.hdrHeadroom, 1.0);

    if (accumA < 0.995 || sharpOrig4.a < 0.995) {
        float a = clamp(accumA, 0.0, 1.0);
        float3 rgb = (a > 1e-4) ? (accum / a) : float3(0.0);
        rgb = max(float3(0.0), adjustSaturation(rgb, vibScale));
        float3 premul = rgb * a;
        premul = cmd.tintColor.rgb * tintAlpha + premul * (1.0 - tintAlpha);
        float outA = tintAlpha + a * (1.0 - tintAlpha);
        float4 res = mix(sharpOrig4, float4(premul, outA), finalMix);
        return float4(min(res.rgb, float3(ceiling)), clamp(res.a, 0.0, 1.0));
    }

    // 5. Vibrancy preservation: rich body glow, restrained optical crown-glass dispersion in the curved lip
    accum = max(float3(0.0), adjustSaturation(accum, vibScale));

    // 6. Subtle top-edge luminous bevel glint & adaptive light/dark tint
    if (cmd.darkMode == 0u) {
        float lightLift = (0.018 * (1.0 - smoothstep(0.0, cmd.h, ly)) * step(0.001, tintStrength)
                         + 0.030 * topGlint) * edgeMask;
        accum = mix(accum, float3(1.0), clamp(lightLift, 0.0, 0.10));
    } else {
        accum += float3(0.045 * topGlint * edgeMask);
    }

    accum = mix(accum, cmd.tintColor.rgb, tintAlpha);

    float3 result = mix(sharpOrig4.rgb, accum, finalMix);
    if (cmd.darkMode == 0u && ceiling > 1.001) {
        result *= mix(1.0, ceiling, finalMix);
    }
    return float4(min(result, float3(ceiling)), 1.0);
}
