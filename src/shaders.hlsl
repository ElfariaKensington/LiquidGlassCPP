// ============================================================================
// LiquidGlassCPP — Exact 1:1 Direct3D 11 HLSL (Shader Model 5.0) Shader Port
// Matches src/shaders.metal optics, Dual-Kawase blur, LensKnob dispersion,
// HDR/EDR pointer-following shine, and SDF UI primitives bit-for-bit.
// ============================================================================

struct FullscreenOut {
    float4 pos : SV_Position;
    float2 uv  : TEXCOORD0;
};

FullscreenOut fullscreen_vert(uint vid : SV_VertexID) {
    float2 p[3] = { float2(-1.0, -1.0), float2(3.0, -1.0), float2(-1.0, 3.0) };
    FullscreenOut o;
    o.pos = float4(p[vid], 0.0, 1.0);
    o.uv  = float2(p[vid].x * 0.5 + 0.5, 0.5 - p[vid].y * 0.5);
    return o;
}

SamplerState linearClamp : register(s0);

// ============================================================================
// SDF Primitives (exact port of shaders.metal)
// ============================================================================
float sdSquircleBox(float2 p, float2 b, float r) {
    float minB = min(b.x, b.y);
    float rc = clamp(r, 0.0, minB);
    float2 q = abs(p) - (b - float2(rc, rc));
    float2 o = max(q, 0.0);
    float outside = (rc > 0.001 && rc < minB - 0.5)
        ? pow(pow(o.x, 2.45) + pow(o.y, 2.45), 1.0 / 2.45)
        : length(o);
    return outside + min(max(q.x, q.y), 0.0) - rc;
}

float smin(float a, float b, float k) {
    if (k <= 0.001) return min(a, b);
    float h = max(k - abs(a - b), 0.0) / k;
    return min(a, b) - h * h * h * k * (1.0 / 6.0);
}

// ============================================================================
// Pass 1: Backdrop Shader
// ============================================================================
cbuffer BackdropUniforms : register(b0) {
    float bp_viewportW;
    float bp_viewportH;
    float bp_time;
    float bp_scrollY;
    uint  bp_darkMode;
    uint  bp_style;
    float bp_sidebarWidth;
    float bp_pad0;
};

float4 backdrop_frag(FullscreenOut inp) : SV_Target {
    float2 pt = inp.uv * float2(bp_viewportW, bp_viewportH);
    bool dark = (bp_darkMode != 0u);

    if (bp_style == 4u) {
        float3 blurFallback = dark ? float3(0.110, 0.110, 0.118) : float3(0.875, 0.875, 0.882);
        return float4(blurFallback, 1.0);
    }

    if (bp_style == 0u) {
        float3 winBg = dark ? float3(0.118, 0.118, 0.118) : float3(1.000, 1.000, 1.000);
        if (bp_sidebarWidth > 1.0 && pt.x < bp_sidebarWidth) {
            winBg = dark ? float3(0.155, 0.155, 0.165) : float3(0.955, 0.957, 0.965);
        }
        return float4(winBg, 1.0);
    }

    if (bp_style == 1u) {
        float2 sp = float2(pt.x, pt.y + bp_scrollY);
        int idx = ((int)floor(sp.x / 22.0)) % 7;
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
        float gy = abs(frac(sp.y / 22.0) - 0.5);
        float ln = smoothstep(0.06, 0.025, gy);
        col = lerp(col, float3(1.0, 1.0, 1.0), ln * 0.50);
        return float4(col, 1.0);
    }

    float t = bp_time * 0.20;
    float2 uv = inp.uv;
    float3 cBase, c1, c2, c3;
    if (bp_style == 3u) {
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
    col = lerp(col, c1, smoothstep(0.75, 0.05, length(uv - float2(0.26 + 0.04 * sin(t), 0.25))) * 0.65);
    col = lerp(col, c2, smoothstep(0.70, 0.05, length(uv - float2(0.78, 0.30 + 0.04 * cos(t)))) * 0.58);
    col = lerp(col, c3, smoothstep(0.72, 0.05, length(uv - float2(0.45, 0.82))) * 0.55);
    return float4(col, 1.0);
}

// ============================================================================
// Pass 2: Dual-Kawase Blur Pyramid
// ============================================================================
cbuffer BlurParams : register(b0) {
    float2 blur_texelSize;
    float  blur_offset;
    float  blur_pad0;
};

Texture2D<float4> srcTex : register(t0);

float4 kawase_down_frag(FullscreenOut inp) : SV_Target {
    float2 hp = blur_texelSize * blur_offset;
    float4 sum = srcTex.Sample(linearClamp, inp.uv) * 4.0;
    sum += srcTex.Sample(linearClamp, inp.uv - hp);
    sum += srcTex.Sample(linearClamp, inp.uv + hp);
    sum += srcTex.Sample(linearClamp, inp.uv + float2(hp.x, -hp.y));
    sum += srcTex.Sample(linearClamp, inp.uv - float2(hp.x, -hp.y));
    return sum * 0.125;
}

float4 kawase_up_frag(FullscreenOut inp) : SV_Target {
    float2 hp = blur_texelSize * blur_offset;
    float4 sum = float4(0.0, 0.0, 0.0, 0.0);
    sum += srcTex.Sample(linearClamp, inp.uv + float2(-hp.x * 2.0, 0.0));
    sum += srcTex.Sample(linearClamp, inp.uv + float2(-hp.x,  hp.y)) * 2.0;
    sum += srcTex.Sample(linearClamp, inp.uv + float2(0.0,  hp.y * 2.0));
    sum += srcTex.Sample(linearClamp, inp.uv + float2( hp.x,  hp.y)) * 2.0;
    sum += srcTex.Sample(linearClamp, inp.uv + float2( hp.x * 2.0, 0.0));
    sum += srcTex.Sample(linearClamp, inp.uv + float2( hp.x, -hp.y)) * 2.0;
    sum += srcTex.Sample(linearClamp, inp.uv + float2(0.0, -hp.y * 2.0));
    sum += srcTex.Sample(linearClamp, inp.uv + float2(-hp.x, -hp.y)) * 2.0;
    return sum / 12.0;
}

// ============================================================================
// Pass 3: Liquid Glass Optical Shader (1:1 port of glass_frag)
// ============================================================================
struct GlassShapeGPU {
    float cx, cy;
    float hx, hy;
    float radius;
    float scale;
    float stretchX;
    float stretchY;
};

cbuffer GlassCmdGPU : register(b0) {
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

Texture2D<float4> sharpTex     : register(t0);
Texture2D<float4> blurMedTex   : register(t1);
Texture2D<float4> blurHeavyTex : register(t2);
Texture2D<float4> localFrostTex : register(t3);

float evalGlassGroupSDF(float2 pt) {
    float d = 1e6;
    [loop]
    for (uint i = 0u; i < 8u; ++i) {
        if (i >= shapeCount) break;
        GlassShapeGPU s = shapes[i];
        float sx = max(0.2, s.scale * s.stretchX);
        float sy = max(0.2, s.scale * s.stretchY);
        float2 p = pt - float2(s.cx, s.cy);
        float di;
        if (s.radius < -0.5) {
            bool sideways = s.radius < -2.5;
            float hw = sideways ? s.hy * sy : s.hx * sx;
            float hh = sideways ? s.hx * sx : s.hy * sy;
            float2 q = sideways ? float2(abs(p.y), s.radius < -3.5 ? -p.x : p.x)
                               : float2(abs(p.x), s.radius < -1.5 ? -p.y : p.y);
            float2 a = float2(0.0, -hh * 0.5);
            float2 b = float2(hw, hh * 0.5);
            float2 e = b - a;
            float2 pa = q - a;
            float t = clamp(dot(pa, e) / max(1e-4, dot(e, e)), 0.0, 1.0);
            float dEdge = length(pa - e * t);
            float side = pa.x * e.y - pa.y * e.x;
            float dBase = q.y - hh * 0.5;
            float raw = (side < 0.0 && dBase < 0.0) ? -min(dEdge, -dBase) : (dBase > 0.0 && q.x < hw ? dBase : dEdge);
            di = raw - min(4.0, hh * 0.42);
        } else if (s.radius >= s.hx-0.5 && abs(s.hx-s.hy)<0.001 && abs(sx-sy)>0.0001) {
            di = (length(p / float2(sx,sy)) - s.hx) * min(sx,sy);
        } else {
            float2 b = float2(s.hx * sx, s.hy * sy);
            float r  = min(s.radius * min(sx, sy), min(b.x, b.y));
            di = sdSquircleBox(p, b, r);
        }
        if (i == 0u) d = di;
        else if (toolbarSurface == 7u && mergeSmoothness > 0.001) {
            // Search cancel: extend only the field towards the near
            // side of the button. The button keeps its exact ellipse.
            float reach = mergeSmoothness;
            float t = clamp(1.0 - di / reach, 0.0, 1.0);
            d = min(di, d - (reach / 3.0) * t * t * t);
        } else d = smin(d, di, mergeSmoothness);
    }
    return d;
}

float2 evalGlassNormal(float2 pt) {
    const float eps = 0.75;
    float dx = evalGlassGroupSDF(pt + float2(eps, 0.0)) - evalGlassGroupSDF(pt - float2(eps, 0.0));
    float dy = evalGlassGroupSDF(pt + float2(0.0, eps)) - evalGlassGroupSDF(pt - float2(0.0, eps));
    float2 g = float2(dx, dy);
    float len = length(g);
    return (len > 1e-5) ? (g / len) : float2(0.0, -1.0);
}

float3 adjustSaturation(float3 c, float sat) {
    // Roll off vibrancy as a channel approaches the gamut boundary. A common
    // gain preserves hue and luma without clipping individual channels or HDR.
    float y = dot(c, float3(0.2126, 0.7152, 0.0722));
    float lo = min(c.r, min(c.g, c.b));
    float hi = max(c.r, max(c.g, c.b));
    float boost = max(0.0, sat - 1.0) / (1.0 + 4.0 * (hi - lo));
    float room = max(0.0, min(lo, 1.0 - hi)) / max(hi - lo, 0.001);
    return lerp(float3(y, y, y), c, min(sat, 1.0) + min(boost, room));
}

float3 sampleDualBlur(float2 uv, float bMix, float locality) {
    float2 cuv = clamp(uv, float2(0.001, 0.001), float2(0.999, 0.999));
    if (bMix <= 0.001) return sharpTex.Sample(linearClamp, cuv).rgb;
    float3 c1 = blurMedTex.Sample(linearClamp, cuv).rgb;
    if (bMix == 0.5) return c1;
    if (bMix < 0.5) {
        float3 c0 = sharpTex.Sample(linearClamp, cuv).rgb;
        return lerp(c0, c1, bMix * 2.0);
    }
    float3 c2 = (locality >= 1.0) ? localFrostTex.Sample(linearClamp, cuv).rgb : blurHeavyTex.Sample(linearClamp, cuv).rgb;
    if (locality > 0.0 && locality < 1.0) c2 = lerp(c2, localFrostTex.Sample(linearClamp, cuv).rgb, locality);
    return lerp(c1, c2, (bMix - 0.5) * 2.0);
}

float3 sampleDualBlur(float2 uv, float bMix) {
    return sampleDualBlur(uv, bMix, 0.0);
}

// Separable Gaussian, truncated at three sigma. Pair adjacent taps using
// bilinear filtering. The Default toolbar radius is in points.
float3 gaussianFrost(Texture2D<float4> tex, float2 uv, float2 axis, float2 viewport, float radiusPt) {
    uint w, h;
    tex.GetDimensions(w, h);
    float2 sizePx = float2(w, h);
    float radius = 3.0 * radiusPt * dot(axis, sizePx / viewport);
    float3 sum = clamp(tex.SampleLevel(linearClamp, uv, 0).rgb, 0.0, 1.0);
    if (radius < 0.5) return sum;
    float exponent = -4.5 / (radius * radius);
    float total = 1.0;
    float2 strideUV = axis / sizePx;
    int last = int(ceil(radius));
    [loop] for (int i = 1; i <= last; i += 2) {
        float a = float(i);
        float b = a + 1.0;
        float wa = exp(exponent * a * a);
        float wb = i < last ? exp(exponent * b * b) : 0.0;
        float weight = wa + wb;
        float2 delta = strideUV * (a + wb / weight);
        float3 lo = clamp(tex.SampleLevel(linearClamp, uv - delta, 0).rgb, 0.0, 1.0);
        float3 hi = clamp(tex.SampleLevel(linearClamp, uv + delta, 0).rgb, 0.0, 1.0);
        sum += (lo + hi) * weight;
        total += 2.0 * weight;
    }
    return sum / total;
}

float4 glass_frag(FullscreenOut inp) : SV_Target {
    float2 viewport = float2(viewportW, viewportH);
    float2 pt = inp.uv * viewport;

    if (clipRect.z > 0.0 && clipRect.w > 0.0) {
        if (pt.x < clipRect.x || pt.x > clipRect.x + clipRect.z ||
            pt.y < clipRect.y || pt.y > clipRect.y + clipRect.w) {
            discard;
        }
    }

    // Default toolbar only. Apply its tint once, after both SDR passes.
    if (refractionHeight < -2.5) {
        float3 frost = gaussianFrost(blurMedTex, inp.uv, float2(0.0, 1.0), viewport, 18.0 * blurMix);
        frost = lerp(frost, fillColor.rgb, fillColor.a);
        return float4(clamp(frost, 0.0, 1.0), 1.0 - transparency);
    }
    if (refractionHeight < -1.5) {
        float3 horizontal = gaussianFrost(sharpTex, inp.uv, float2(1.0, 0.0), viewport, 18.0 * blurMix);
        return float4(horizontal, 1.0);
    }

    // The recessed track samples the composed toolbar underneath it.
    if (refractionHeight < -0.5) {
        float d = evalGlassGroupSDF(pt);
        float coverage = 1.0 - smoothstep(-0.5, 0.5, d);
        float4 track = fillColor;
        if (refractionAmount > 0.0 && coverage > 0.0) {
            float2 normal = evalGlassNormal(pt);
            float rim = 1.0 - smoothstep(0.0, 12.0, -d);
            float2 offset = normal * (rim * refractionAmount) / viewport;
            float3 through = sampleDualBlur(inp.uv - offset, blurMix);
            track.rgb = lerp(through, track.rgb, track.a);
            track.rgb += normal.y * rim * 0.012;
            // Keep the brighter specular line on the lip, away from the labels.
            float lip = 1.0 - smoothstep(0.0, 1.25, -d);
            track.rgb += (hdrMaxHeadroom - 1.0) * lip * 0.67 * (1.0 - normal.y);
            track.rgb = clamp(track.rgb, 0.0, hdrMaxHeadroom);
            track.a = 1.0;
        }
        return float4(track.rgb, track.a * coverage * (1.0 - transparency));
    }

    // Reflect each axis independently, including corners wider than the source.
    if (toolbarSurface == 6u && shapeCount == 2u) {
        float2 outer = abs(pt - float2(shapes[0].cx, shapes[0].cy)) - float2(shapes[0].hx, shapes[0].hy);
        float2 center = float2(shapes[1].cx, shapes[1].cy);
        float2 extent = max(float2(shapes[1].hx, shapes[1].hy), float2(0.001, 0.001));
        float2 inner = abs(pt - center) - extent;
        if (max(outer.x, outer.y) > 0.0 || max(inner.x, inner.y) <= 0.0) discard;
        float2 tile = (pt - center + extent) / (4.0 * extent);
        float2 folded = center + extent * (1.0 - 4.0 * abs(frac(tile) - 0.5));
        return float4(sampleDualBlur(folded / viewport, blurMix), 1.0 - transparency);
    }

    if (refractionHeight < 0.5 && shapeCount == 1u) {
        float xMin = shapes[0].cx - shapes[0].hx;
        float xMax = shapes[0].cx + shapes[0].hx;
        float yTop = shapes[0].cy - shapes[0].hy;
        float yBot = shapes[0].cy + shapes[0].hy;
        if (pt.x < xMin || pt.x > xMax || pt.y < yTop || pt.y > yBot) discard;
        float edgeH = shapes[0].radius;
        float topFade = 1.0;
        if (edgeH > 0.5) {
            float solidEnd = max(yTop, yBot - edgeH);
            float u = saturate((pt.y - solidEnd) / max(1.0, yBot - solidEnd));
            // Physical bottom, left or right scroll-edge fade. Keep the
            // existing top toolbar's lens and coverage exactly as before.
            if (toolbarSurface == 3u) u = clamp(1.0 - (pt.y - yTop) / edgeH, 0.0, 1.0);
            if (toolbarSurface == 4u) u = clamp(1.0 - (xMax - pt.x) / edgeH, 0.0, 1.0);
            if (toolbarSurface == 5u) u = clamp(1.0 - (pt.x - xMin) / edgeH, 0.0, 1.0);
            topFade = 1.0 - u * u * u * (u * (u * 6.0 - 15.0) + 10.0);
        }
        if (topFade < 0.002) discard;
        float effBlur = blurMix * topFade;
        float2 uv = inp.uv;
        float3 bCol;
        bool lens = edgeH > 0.5 && refractionAmount > 0.0;
        float seam = yBot - edgeH;
        float frostFade = 1.0 - smoothstep(seam - 2.0, yBot, pt.y);
        if (lens) {
            effBlur = blurMix * frostFade;
            float lower = 1.0 - smoothstep(0.0, 13.0, abs(pt.y - seam));
            uv.y += 0.65 * lower * refractionAmount / viewport.y;
        }
        bCol = sampleDualBlur(uv, effBlur);
        // The curved upper lip reflects the page behind the tab track.
        // Its source runs from 41pt back to 18pt over the first 8pt.
        float lipY = pt.y - yTop;
        if (lens && lipY < 9.0) {
            float t = clamp(1.0 - lipY / 8.0, 0.0, 1.0);
            float reflectedY = 18.0 + t * (6.0 + 17.0 * t);
            float2 reflectionUV = inp.uv;
            reflectionUV.y += (reflectedY - lipY) / viewport.y;
            float reflection = 1.0 - smoothstep(7.5, 9.0, lipY);
            // Preserve the narrow reflection at low frost and diffuse it fully at maximum.
            float lipBlur = effBlur * lerp(0.65, 1.0, smoothstep(0.5, 1.0, effBlur));
            bCol = lerp(bCol, sampleDualBlur(reflectionUV, lipBlur), reflection);
        }
        bCol = adjustSaturation(bCol, lerp(1.0, saturation, topFade));
        if (lens) bCol = max(bCol, 0.0);
        bCol = lerp(bCol, bCol * (faceWhite - faceBlack) + faceBlack, topFade);
        float veil = lens ? 0.12 * frostFade * smoothstep(0.0, 0.06, fillColor.a) : 0.0;
        bCol = lerp(bCol, fillColor.rgb, fillColor.a * topFade);
        bCol = lerp(bCol, darkMode != 0u ? float3(0.10, 0.10, 0.10) : float3(1.0, 1.0, 1.0), veil);
        float white = lens ? lerp(1.0, hdrMaxHeadroom, topFade) : 1.0;
        return float4(clamp(bCol * white, 0.0, white), (lens ? 1.0 : topFade) * (1.0 - transparency));
    }

    float d = evalGlassGroupSDF(pt);
    float maxOutside = max(shadowBlur * 2.2 + abs(shadowOffsetY) + 8.0, 10.0);
    if (d > maxOutside) discard;

    bool dark = (darkMode != 0u);
    // At 2x, resolve the silhouette and its adjoining half-point stroke
    // separately. A fixed one-point fade blends away the contact line.
    bool controlPill = !dark && shapeCount == 1u && blurMix >= 0.25 && blurMix <= 0.45;
    bool popover = shapeCount == 2u && shapes[1].radius < -0.5;
    bool menu = menuSurface != 0u;
    bool floatingPanel = menuSurface == 2u;
    bool selectedTab = tabContact > 0.0;
    bool cancelSurface = toolbarSurface == 7u;
    float aa = (controlPill || popover || menu || selectedTab || cancelSurface) ? clamp(0.50 * fwidth(pt.x), 0.18, 0.50) : 0.50;

    float4 outsideCol = float4(0.0, 0.0, 0.0, 0.0);
    if (d > -aa) {
        if (shadowAlpha > 0.001 && shadowBlur > 0.1) {
            float shadowFactor;
            if (floatingPanel) {
                // Integrate both edges at corners. A tighter contact shadow follows
                // the original curved silhouette without the elevation offset.
                GlassShapeGPU panel = shapes[0];
                float2 extent = float2(panel.hx, panel.hy) * panel.scale * float2(panel.stretchX, panel.stretchY);
                float2 q = abs(pt - float2(panel.cx, panel.cy) - float2(0.0, shadowOffsetY)) - extent;
                float2 z = clamp(2.0 * q / shadowBlur, -6.0, 6.0);
                float2 coverage = 0.5 - 0.5 * tanh(0.797885 * z * (1.0 + 0.044715 * z * z));
                shadowFactor = coverage.x * coverage.y + 0.22 * exp(-max(0.0, d) / 2.5);
            } else {
                float dShadow = evalGlassGroupSDF(pt - float2(0.0, shadowOffsetY));
                // Integrated Gaussian across the offset silhouette, with a continuous
                // falloff around the entire shape.
                float z = clamp(2.0 * dShadow / shadowBlur, -6.0, 6.0);
                shadowFactor = 0.5 - 0.5 * tanh(0.797885 * z * (1.0 + 0.044715 * z * z));
            }
            float shA = shadowAlpha * shadowFactor * smoothstep(-aa, aa, d);
            outsideCol = float4(0.0, 0.0, 0.0, shA);
        }

        float2 nOut = evalGlassNormal(pt);
        // On light material the side wall is denser than the horizontal lip.
        float capWeight = pow(abs(nOut.x), 2.4);
        
        float contactAlpha = (dark || bleedAmount < -0.5) ? 0.0 :
            (controlPill ? 0.045 + 0.085 * capWeight : 0.135);
        float contactWidth = 0.55;
        float contactCenter = 0.25;
        if (blurMix < 0.01) {
            float lensFade = clamp(rimHighlightAmount / (dark ? 0.34 : 0.48), 0.0, 1.0);
            if (dark) {
                contactAlpha = 0.34 * lensFade;
                contactWidth = 0.45;
                contactCenter = 0.20;
            } else {
                contactAlpha = (0.158 + 0.172 * pow(max(0.0, abs(nOut.x)), 2.4) + 0.030 * max(0.0, nOut.y)) * lensFade;
                contactWidth = 0.52;
                contactCenter = 0.06;
            }
        }
        if (selectedTab) {
            contactAlpha = (dark ? 0.94 * capWeight : (0.014 * max(0.0, nOut.y) + 0.045 * capWeight)) * tabContact;
            contactWidth = 0.50;
        }
        if ((menu || popover) && contactAlpha > 0.001) {
            contactAlpha = 0.12 + 0.16 * capWeight;
            contactWidth = 0.55;
        }
        if (contactAlpha > 0.001) {
            float contactRing = smoothstep(contactWidth, 0.08, abs(d - contactCenter)) * contactAlpha;
            outsideCol.a = clamp(outsideCol.a + contactRing * smoothstep(-0.12, 0.16, d), 0.0, 1.0);
        }

        if (focusAmount > 0.01 && d > 0.0 && d < 4.5) {
            float3 blue = dark ? float3(0.0, 0.57, 1.0) : float3(0.0, 0.53, 1.0);
            float ring = smoothstep(4.0, 3.3, d) * smoothstep(0.0, 0.4, d) * 0.42 * focusAmount;
            outsideCol.rgb = lerp(outsideCol.rgb, blue, ring / max(1e-4, outsideCol.a + ring));
            outsideCol.a = clamp(outsideCol.a + ring, 0.0, 1.0);
        }
    }

    if (d > aa) {
        if (outsideCol.a < 0.002) discard;
        outsideCol.a *= 1.0 - transparency; return outsideCol;
    }

    float insideMask = smoothstep(aa, -aa, d);
    float2 n = evalGlassNormal(pt);
    float distIn = max(0.0, -d);
    float H = max(2.0, refractionHeight);
    float u = clamp(distIn / H, 0.0, 1.0);

    bool isLens = (blurMix < 0.01);
    if (isLens) {
        float lensFade = clamp(rimHighlightAmount / (dark ? 0.34 : 0.48), 0.0, 1.0);
        float hPt = (shapeCount >= 1u) ? (shapes[0].hy * 2.0) : 45.5;
        float sH = clamp(hPt / 45.5, 0.42, 1.25);

        float s = 1.0 - u;
        float edgeSlope = s * s * sqrt(max(0.0, s));
        float bevelSlope = edgeSlope;
        float2 refractPt = -n * bevelSlope * refractionAmount;
        float2 fromCenter = float2(0.0, 0.0);

        if (shapeCount == 1u) {
            fromCenter = pt - float2(shapes[0].cx, shapes[0].cy);
            if (lensContentScale > 0.0) {
                // Inverse mapping along the rail must stay monotone. Ease
                // compression out towards the tips without sampling past
                // the lens and folding a second copy of the rail into view.
                float2 extent = float2(shapes[0].hx * shapes[0].stretchX, shapes[0].hy * shapes[0].stretchY);
                extent *= shapes[0].scale;
                bool alongX = extent.x >= extent.y;
                float axial = alongX ? fromCenter.x : fromCenter.y;
                float z = clamp(axial / max(1.0, max(extent.x, extent.y)), -1.0, 1.0);
                float longitudinal = lensAxisScale > 0.0 ? lensAxisScale : lensContentScale;
                float k = min(0.48, 1.0 / longitudinal - 1.0);
                float along = k * (1.0 - z*z);
                float across = (1.0 / lensContentScale - 1.0) * smoothstep(0.0, H, distIn);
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
                refractPt = fromCenter * warp * lensFade - n * bend * refractionAmount;
                bevelSlope = bend;
            } else {
                float magMask = smoothstep(5.2 * sH, 10.5 * sH, distIn);
                refractPt -= fromCenter * 0.042 * lensFade * magMask;
            }
        }
        float2 baseUV = inp.uv + refractPt / viewport;

        float dispBandU = clamp(distIn / max(1.0, H * 1.45), 0.0, 1.0);
        float ds = 1.0 - dispBandU;
        float dispScale = dispersion * (max(bevelSlope, edgeSlope) * 1.25 + ds * ds * 0.45) * lensFade;
        float3 glassCol;
        if (dispScale > 0.02) {
            float2 radDir = (length(fromCenter) > 1.0) ? normalize(fromCenter) : float2(0.0, 0.0);
            float2 dispDir = normalize(-n * 0.82 - radDir * 0.36);
            float2 dUV = (dispDir * dispScale) / viewport;
            float3 s0 = sharpTex.Sample(linearClamp, clamp(baseUV + dUV * 1.05, float2(0.0005, 0.0005), float2(0.9995, 0.9995))).rgb;
            float3 s1 = sharpTex.Sample(linearClamp, clamp(baseUV + dUV * 0.50, float2(0.0005, 0.0005), float2(0.9995, 0.9995))).rgb;
            float3 s2 = sharpTex.Sample(linearClamp, clamp(baseUV,              float2(0.0005, 0.0005), float2(0.9995, 0.9995))).rgb;
            float3 s3 = sharpTex.Sample(linearClamp, clamp(baseUV - dUV * 0.50, float2(0.0005, 0.0005), float2(0.9995, 0.9995))).rgb;
            float3 s4 = sharpTex.Sample(linearClamp, clamp(baseUV - dUV * 1.05, float2(0.0005, 0.0005), float2(0.9995, 0.9995))).rgb;
            glassCol = float3(
                s0.r * 0.62 + s1.r * 0.34 + s2.r * 0.04,
                s1.g * 0.14 + s2.g * 0.72 + s3.g * 0.14,
                s2.b * 0.04 + s3.b * 0.34 + s4.b * 0.62
            );
        } else {
            glassCol = sharpTex.Sample(linearClamp, clamp(baseUV, float2(0.0005, 0.0005), float2(0.9995, 0.9995))).rgb;
        }

        float echoBand = pow(max(0.0, abs(n.x)), 1.4) * exp(-pow((distIn - 5.1 * sH) / (1.8 * sH), 2.0)) * lensFade;
        if (lensContentScale <= 0.0 && echoBand > 0.01) {
            float2 echoUV = clamp(inp.uv - n * (2.5 * sH) / viewport, float2(0.0005, 0.0005), float2(0.9995, 0.9995));
            float2 eDisp = (-n * 0.42 * dispersion) / viewport;
            float3 echoCol = float3(
                sharpTex.Sample(linearClamp, clamp(echoUV + eDisp, float2(0.0005, 0.0005), float2(0.9995, 0.9995))).r,
                sharpTex.Sample(linearClamp, echoUV).g,
                sharpTex.Sample(linearClamp, clamp(echoUV - eDisp, float2(0.0005, 0.0005), float2(0.9995, 0.9995))).b
            );
            float baseL = dot(glassCol, float3(0.2126, 0.7152, 0.0722));
            float echoL = dot(echoCol,  float3(0.2126, 0.7152, 0.0722));
            float contrastGate = smoothstep(0.36, 0.16, abs(echoL - baseL));
            glassCol = lerp(glassCol, echoCol, echoBand * contrastGate * 0.55);
        }

        // A brief soft transition between the opaque thumb and the
        // clear lens. Use the same refracted coordinates on both sides.
        if (lensSoftness > 0.05) {
            float2 stepUV = lensSoftness / viewport;
            float3 soft = glassCol * 4.0;
            for (int j = -1; j <= 1; ++j) {
                for (int i = -1; i <= 1; ++i) {
                    if (i == 0 && j == 0) continue;
                    float2 uv = clamp(baseUV + float2(float(i),float(j))*stepUV, float2(0.0,0.0), float2(1.0,1.0));
                    soft += sharpTex.Sample(linearClamp, uv).rgb * ((i == 0 || j == 0) ? 2.0 : 1.0);
                }
            }
            glassCol = soft / 16.0;
        }
        // Refract the underlying HDR highlight without clipping it during SDR rim shading.
        float3 highlight = max(glassCol - 1.0, float3(0.0,0.0,0.0));
        glassCol -= highlight;
        float dispChroma = ds * ds * clamp(dispersion / 2.4, 0.0, 1.5) * lensFade;
        glassCol = adjustSaturation(glassCol, lerp(1.0, saturation + dispChroma * 0.45, lensFade));
        glassCol = lerp(glassCol, fillColor.rgb, fillColor.a * lensFade);

        float ringOff = 9.2 * sH;
        float dRing = evalGlassGroupSDF(pt - float2(0.0, ringOff));
        float ringBand = exp(-pow((dRing + 1.8 * sH) / (3.6 * sH), 2.0));
        float innerLipMask = smoothstep(4.2 * sH, 7.6 * sH, distIn);
        float sideWall = pow(max(0.0, abs(n.x)), 2.2) * smoothstep(0.5 * sH, 2.0 * sH, distIn)
                       * (1.0 - smoothstep(4.8 * sH, 10.8 * sH, distIn));

        if (!dark) {
            float shade = (ringBand * innerLipMask * 0.048 + sideWall * 0.036) * lensFade;
            glassCol *= (1.0 - shade);
            float innerDarkWall = exp(-distIn / (0.38 * sH)) * (0.04 + 0.24 * pow(max(0.0, abs(n.x)), 1.9)) * lensFade;
            glassCol *= (1.0 - innerDarkWall);
            if (shapeCount == 1u) {
                float yNorm = clamp((pt.y - (shapes[0].cy - shapes[0].hy)) / max(1.0, hPt), 0.0, 1.0);
                float botLift = smoothstep(0.54, 0.88, yNorm) * innerLipMask * lensFade;
                glassCol += float3(0.010, 0.010, 0.010) * botLift;
            }
        } else {
            glassCol *= (1.0 - ringBand * innerLipMask * 0.16 * lensFade);
            glassCol += float3(0.025, 0.025, 0.025) * sideWall * lensFade;
            if (shapeCount == 1u) {
                float yNorm = clamp((pt.y - (shapes[0].cy - shapes[0].hy)) / max(1.0, hPt), 0.0, 1.0);
                float lowerBounce = smoothstep(0.58, 0.96, yNorm) * exp(-max(0.0, distIn - 1.2) / (5.2 * sH)) * lensFade;
                glassCol += float3(0.055, 0.055, 0.055) * lowerBounce;
            }
        }

        float crispEdge = exp(-pow((distIn - 0.95 * sH) / (0.48 * sH), 2.0)) * lensFade;
        if (!dark) {
            float tbSpec = pow(max(0.0, abs(n.y)), 1.95);
            float crispRim = exp(-pow((distIn - 0.55) / 0.55, 2.0)) * lensFade;
            float lTL = max(0.0, dot(n, normalize(float2(-0.68, -0.73))));
            float lBR = max(0.0, dot(n, normalize(float2( 0.68,  0.73))));
            float lRimMod = 0.42 + 0.34 * abs(n.y) + 0.28 * pow(lTL, 2.2) + 0.22 * pow(lBR, 2.4);
            float lRimGain = clamp(rimHighlightAmount, 0.0, 2.0) * 0.88;
            glassCol = clamp(glassCol + float3(0.11, 0.11, 0.11) * (crispEdge * tbSpec) + float3(0.97, 0.99, 1.0) * (crispRim * lRimGain * lRimMod), 0.0, 1.0);
            float tbTail = exp(-pow((distIn - 1.55 * sH) / (0.48 * sH), 2.0)) * pow(max(0.0, abs(n.y)), 3.2) * lensFade;
            glassCol *= (1.0 - tbTail * float3(0.010, 0.004, -0.012));
        }

        float ca = 0.9659258;
        float sa = -0.2588190;
        float2 nr = float2(n.x * ca - n.y * sa, n.x * sa + n.y * ca);
        float quad = 2.0 * nr.x * nr.y;

        float ax = abs(n.x);
        float capMask = smoothstep(0.16, 0.56, ax);
        float warmCenter = lerp(2.05, 1.40, smoothstep(0.55, 0.92, ax)) * sH;
        float warmWidth  = lerp(0.88, 0.68, smoothstep(0.55, 0.92, ax)) * sH;
        float coolCenter = lerp(2.10, 2.25, smoothstep(0.50, 0.85, ax)) * sH;
        float coolWidth  = lerp(0.92, 1.05, smoothstep(0.50, 0.85, ax)) * sH;

        float warmBand = exp(-pow((distIn - warmCenter) / warmWidth, 2.0)) * capMask;
        float coolBand = exp(-pow((distIn - coolCenter) / coolWidth, 2.0)) * capMask;
        float apexBand = exp(-pow((distIn - 1.12 * sH) / (0.58 * sH), 2.0));
        float apexMask = pow(max(0.0, ax), 5.0) * exp(-pow((n.y - (-0.06 * sign(n.x))) / 0.24, 2.0));
        float coatPinch = exp(-pow((distIn - 0.58 * sH) / (0.36 * sH), 2.0)) * smoothstep(0.35, 0.85, ax) * lensFade;
        float upperSub = smoothstep(0.10, -0.45, n.y);
        float subBand  = exp(-pow((distIn - 4.75 * sH) / (1.15 * sH), 2.0)) * capMask * 0.14 * upperSub;

        float dispVis = clamp(dispersion / 2.4, 0.0, 1.6) * lensFade;
        if (lensContentScale > 0.0) dispVis *= 0.65;
        float warmW = (max(0.0,  quad) * warmBand + max(0.0, -quad) * subBand) * dispVis;
        float coolW = (max(0.0, -quad) * coolBand + max(0.0,  quad) * subBand) * dispVis;
        float apexW = apexMask * apexBand * dispVis;

        if (!dark) {
            float lowerGain = 0.86 + 0.24 * smoothstep(-0.55, 0.55, n.y);
            float3 absWarm = warmW * lowerGain * float3(0.010, 0.028, 0.148);
            float3 absCool = coolW * lowerGain * float3(0.125, 0.032, 0.012);
            float3 absApex = apexW * float3(0.225, 0.062, 0.018);
            glassCol *= (1.0 - clamp(absWarm + absCool + absApex, 0.0, 0.42));
            glassCol.g *= (1.0 - coatPinch * 0.026 * clamp(dispersion / 2.4, 0.0, 1.6));
        } else {
            glassCol += float3(0.135, 0.090, 0.018) * warmW;
            glassCol += float3(0.018, 0.110, 0.160) * (coolW + apexW * 0.75);
            float crispDark = exp(-pow((distIn - 0.50) / 0.52, 2.0)) * lensFade;
            float dTL = max(0.0, dot(n, normalize(float2(-0.68, -0.73))));
            float dBR = max(0.0, dot(n, normalize(float2( 0.68,  0.73))));
            float rimMod = 0.44 + 0.32 * abs(n.y) + 0.24 * pow(dTL, 2.4) + 0.18 * pow(dBR, 2.6);
            glassCol += float3(0.96, 0.98, 1.0) * (crispDark * clamp(rimHighlightAmount, 0.0, 2.0) * rimMod);
        }

        glassCol = clamp(glassCol, 0.0, 1.0) + highlight;
        float4 outCol;
        float effInside = insideMask * smoothstep(0.0, 0.22, lensFade);
        outCol.a = effInside + outsideCol.a * (1.0 - effInside);
        if (outCol.a > 1e-4) {
            outCol.rgb = (glassCol * effInside + outsideCol.rgb * outsideCol.a * (1.0 - effInside)) / outCol.a;
        } else {
            outCol = float4(0.0, 0.0, 0.0, 0.0);
        }
        outCol.a *= 1.0 - transparency; return outCol;
    }

    float bevelSlope = (blurMix < 0.05) ? pow(max(0.0, 1.0 - u), 2.35) : pow(max(0.0, 1.0 - u), 1.80);
    float pressGate = (hdrPressShine > 0.0005) ? 1.0 : 0.0;
    float interactBoost = 1.0 + pressAmount * pressGate * 0.22 + hoverAmount * 0.04;
    float2 refractPt = -n * bevelSlope * refractionAmount * interactBoost;
    float2 refractUV = refractPt / viewport;

    float dispScale = dispersion * bevelSlope * (1.0 + pressAmount * pressGate * 0.35);
    float2 dispUV = (-n * dispScale) / viewport;

    float rimBlurFloor = (blurMix > 0.99) ? 1.0 : ((menu || popover || blurMix > 0.75) ? 0.84 : 0.32);
    float localBlur = blurMix * lerp(rimBlurFloor, 1.0, smoothstep(0.0, 0.75, u));

    // Compact controls gather color locally. Keep the wider scatter on
    // sheets, menus and popovers so text underneath cannot show through.
    float span = min(shapes[0].hx, shapes[0].hy);
    float locality = (menu || popover) ? 0.0 : 1.0 - smoothstep(26.0, 94.0, span);

    // With zero dispersion the three color channels have identical UVs.
    float3 refracted = sampleDualBlur(inp.uv + refractUV, localBlur, locality);
    if (dispersion != 0.0) {
        float3 colR = sampleDualBlur(inp.uv + refractUV + dispUV, localBlur, locality);
        float3 colB = sampleDualBlur(inp.uv + refractUV - dispUV, localBlur, locality);
        refracted.r = colR.r;
        refracted.b = colB.b;
    }

    // Gather a short outward reflection only in the bevel. Let the material
    // apply saturation once, and keep the negative outline sentinel out of it.
    float bleed = clamp(bleedAmount, 0.0, 1.0);
    float3 outwardCol = refracted;
    if (bleed > 0.001) {
        float reach = clamp(H * 0.60, 3.0, 9.0);
        float bleedBand = exp(-distIn / (0.5 * reach));
        outwardCol = sampleDualBlur(inp.uv + n * (reach / viewport), 0.5);
        refracted = lerp(refracted, outwardCol, bleedBand * bleed * 0.36);
    }

    float3 glassCol = adjustSaturation(refracted, saturation);
    float effFaceBlack = faceBlack;
    if (!dark && !menu && !popover && effFaceBlack > 0.001) {
        float bgLuma = dot(sampleDualBlur(inp.uv, 1.0, locality), float3(0.2126, 0.7152, 0.0722));
        effFaceBlack *= lerp(0.14, 1.0, smoothstep(0.06, 0.46, bgLuma));
    }
    glassCol = glassCol * (faceWhite - effFaceBlack) + effFaceBlack;

    float luma = dot(glassCol, float3(0.2126, 0.7152, 0.0722));
    // Fade out the artificial inner shade on untinted diffuse white.
    // Use the weakest channel so bright colors keep their original contrast.
    float faceShade = 1.0;
    if (!dark && !menu && !popover && tintColor.a <= 0.001 && maxLuma >= 0.99 && faceWhite >= 1.0 &&
        (fillColor.a <= 0.001 || min(fillColor.r, min(fillColor.g, fillColor.b)) >= 0.999)) {
        faceShade -= smoothstep(0.96, 0.998, min(refracted.r, min(refracted.g, refracted.b)));
    }
    if (luma > maxLuma) {
        glassCol *= lerp(1.0, maxLuma / max(1e-4, luma), 0.75 * faceShade);
    }

    glassCol = lerp(glassCol, fillColor.rgb, fillColor.a);
    if (tintColor.a > 0.001) {
        glassCol = lerp(glassCol, tintColor.rgb, tintColor.a * 0.88);
    }

    float2 diagKey = normalize(float2(-0.707, -0.707));
    float2 ptrVec = float2(pointerX, pointerY) - pt;
    float ptrDist = length(ptrVec);
    float2 ptrDir = ptrVec / max(1.0, ptrDist);
    float hGate = (hdrHoverShine > 0.0005) ? 1.0 : 0.0;
    float pGate = (hdrPressShine > 0.0005) ? 1.0 : 0.0;
    float2 effLightDir = normalize(lerp(diagKey, ptrDir, hoverAmount * 0.14 * hGate + pressAmount * 0.30 * pGate));

    float ndlTL = max(0.0, dot(n,  effLightDir));
    float ndlBR = max(0.0, dot(n, -diagKey));
    float topBotBias = 0.34 + 0.28 * abs(n.y) + 0.08 * max(0.0, -n.y);
    float cornerGlint = pow(ndlTL, 2.8) * 0.36 + pow(ndlBR, 3.0) * 0.26;

    float lipDistance = floatingPanel ? (distIn - 0.36) / 0.62 : (distIn - 0.22) / 0.50;
    float crispRim = exp(-lipDistance * lipDistance);
    float bevelGlow = dark
        ? (exp(-distIn / 4.2) * (0.16 + 0.14 * abs(n.y)))
        : (exp(-distIn / 1.5) * (0.05 + 0.08 * max(0.0, -n.y)));

    float spec = rimHighlightAmount * (
        crispRim * (topBotBias + cornerGlint * 0.75) +
        bevelGlow
    );

    if (controlPill) spec *= 1.0 - n.x * n.x;
    if ((popover || menu) && !dark) spec *= (0.48 + 0.52 * abs(n.y));
    float pressShineGain = clamp(hdrPressShine / 0.25, 0.0, 1.35);
    float hoverShineGain = clamp(hdrHoverShine / 0.20, 0.0, 1.35);
    float pressMask = (shapeCount > 1u)
        ? (smoothstep(76.0, 28.0, ptrDist) * pressAmount)
        : (exp(-(ptrDist * ptrDist) / (120.0 * 120.0)) * pressAmount);
    float pressRimBoost = 1.0 + pressMask * 0.55 * pressShineGain;

    // Reflections modulate a white glint. Neutrals stay neutral and the
    // brightest channel of each reflected hue keeps the original glint.
    float rimPeak = max(outwardCol.r, max(outwardCol.g, outwardCol.b));
    float3 rimTint = 1.0 + (outwardCol - rimPeak) * (0.46 * bleed / max(1.0, rimPeak));
    float envWeight = clamp(ambientRimTint.a, 0.0, 1.0);
    float3 envRim = float3(1.0, 1.0, 1.0);
    if (envWeight > 0.001) {
        float3 envCol = clamp(ambientRimTint.rgb, 0.0, 1.0);
        envRim = 1.0 + envCol - max(envCol.r, max(envCol.g, envCol.b));
        rimTint = lerp(rimTint, envRim, envWeight * (dark ? 0.64 : 0.40));
    }
    if (dark && (selectedTab || (toolbarSurface != 0u && !cancelSurface))) {
        // Horizontal highlights taper off before the vertical cap.
        float lip = distIn / 0.85;
        spec = rimHighlightAmount * (exp(-lip * lip) + 0.30 * exp(-distIn / 2.7))
             * (selectedTab ? n.y * n.y : 0.16 + 0.84 * n.y * n.y);
    }
    glassCol += rimTint * spec * pressRimBoost * (dark ? 0.72 : 0.86);
    if (envWeight > 0.001) {
        float envRimFloor = envWeight * (dark ? 0.14 : 0.06)
                          * (crispRim * (0.45 + 0.55 * abs(n.y)) + bevelGlow * 0.45);
        glassCol += envRim * envRimFloor * rimHighlightAmount;
    }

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
        glassCol -= float3(shade, shade, shade);
    } else if (shapeCount == 1u && !dark) {
        float h = max(1.0, shapes[0].hy * 2.0);
        float yNorm = clamp((pt.y - (shapes[0].cy - shapes[0].hy)) / h, 0.0, 1.0);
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
        glassCol -= float3(trough * lipMask, trough * lipMask, trough * lipMask) * faceShade;
    } else {
        float botShade = smoothstep(2.4, 0.0, distIn) * max(0.0, n.y) * (dark ? 0.025 : 0.015);
        glassCol -= float3(botShade, botShade, botShade);
    }

    glassCol = clamp(glassCol, 0.0, 1.0);
    // Attenuate the HDR edge independently of the face and pointer halo.
    const float hdrRimScale = 0.75;
    float effHoverAmt = hoverAmount * hGate;
    float effPressAmt = pressAmount * pGate;
    if (effHoverAmt > 0.005 || effPressAmt > 0.005) {
        float hoverMask = exp(-(ptrDist * ptrDist) / (68.0 * 68.0)) * effHoverAmt;
        float touchCore = exp(-(ptrDist * ptrDist) / (36.0 * 36.0)) * effPressAmt;
        float touchHalo = exp(-(ptrDist * ptrDist) / (96.0 * 96.0)) * effPressAmt;

        float3 hueDir = normalize(glassCol + float3(0.08, 0.08, 0.08));
        float3 litCol = clamp(glassCol * (dark ? 1.18 : 1.22) + hueDir * (dark ? 0.07 : 0.09) + float3(0.02, 0.02, 0.02), 0.0, 1.0);
        float sdrMix = clamp(pressMask * (dark ? 0.28 : 0.38) * min(1.0, pressShineGain)
                           + hoverMask * 0.09 * min(1.0, hoverShineGain), 0.0, 0.55);
        glassCol = lerp(glassCol, litCol, sdrMix);

        float rimEdge   = hdrRimScale * (crispRim * 1.15 + exp(-distIn / 3.0) * 0.24);
        float hoverRim  = rimEdge * exp(-(ptrDist * ptrDist) / (80.0 * 80.0)) * effHoverAmt;
        float touchRim  = rimEdge * exp(-(ptrDist * ptrDist) / (98.0 * 98.0)) * effPressAmt;

        float darkBody = dark ? 0.30 : 1.00;
        float3 hdrHover = (float3(0.16, 0.17, 0.19) * (hoverMask * (dark ? 0.36 : 1.0) * (1.0 - hoverRimBias))
                         + float3(0.28, 0.30, 0.34) * hoverRim) * hdrHoverShine;
        float3 hdrTouch = (float3(0.46, 0.49, 0.54) * (touchCore * darkBody)
                         + float3(0.18, 0.20, 0.23) * (touchHalo * darkBody)
                         + float3(0.68, 0.72, 0.78) * touchRim) * hdrPressShine;
        float maxHR = max(1.0, hdrMaxHeadroom);
        glassCol = clamp(glassCol + hdrHover + hdrTouch, 0.0, maxHR);
    }

    // A resting sheen adds extended-range light to the glass specular rim and lower caustic bevel.
    // The exposure is linear, while the material buffer uses extended sRGB.
    float restingLinear = min(hdrRestingExposure, hdrDisplayHeadroom);
    if (restingLinear > 1.02 && hdrMaxHeadroom > 1.0 && focusAmount < 0.005) {
        float encodedExposure = 1.055 * pow(restingLinear, 1.0 / 2.4) - 0.055;
        float ceiling = min(encodedExposure, hdrMaxHeadroom);
        float bodyOpacity = clamp(hdrRestingSheenOpacity, 0.0, 1.0);
        glassCol = lerp(glassCol, max(glassCol, ceiling.xxx), bodyOpacity);
        float strength = clamp(hdrRestingRimStrength, 0.0, 1.0);
        float botDir = max(0.0, n.y);
        float topDir = max(0.0, -n.y);
        float rimMask = selectedTab
            ? crispRim * (0.62 * topDir + 0.85 * botDir)
            : crispRim * (0.14 * topDir + 0.85 * botDir);
        float botBevel = selectedTab
            ? exp(-distIn / 2.4) * (0.16 * topDir * topDir + 0.24 * botDir * botDir)
            : exp(-distIn / 2.2) * (botDir * botDir) * 0.22;
        float lowerBody = 0.0;
        if (controlPill && !dark && shapeCount == 1u) {
            float h = max(1.0, shapes[0].hy * 2.0);
            float yNorm = clamp((pt.y - (shapes[0].cy - shapes[0].hy)) / h, 0.0, 1.0);
            lowerBody = selectedTab
                ? smoothstep(0.24, 0.46, abs(yNorm - 0.5)) * (1.0 - n.x * n.x * 0.75) * 0.10
                : smoothstep(0.72, 0.96, yNorm) * (1.0 - n.x * n.x * 0.80) * 0.08;
        }
        float emission = max(0.0, ceiling - 1.0) * (hdrRimScale * (rimMask + botBevel) + lowerBody) * strength;
        glassCol += min(emission.xxx, max(float3(0.0,0.0,0.0), ceiling.xxx - glassCol));
    }

    // Keep the touch highlight inside the moving button even when its
    // distance field is united with a longer, unlit search field or tab bar.
    if (contactExposure > 0.0 && shapeCount > 0u) {
        uint k = min(shapeCount,8u)-1u;
        float2 centre = float2(shapes[k].cx,shapes[k].cy);
        float2 radii = float2(shapes[k].hx*shapes[k].stretchX,shapes[k].hy*shapes[k].stretchY)*shapes[k].scale;
        float inset = (1.0-length((pt-centre)/max(radii,float2(0.5,0.5)))) * min(radii.x,radii.y);
        float weight = cancelSurface ? smoothstep(-aa,aa,inset) : smoothstep(-1.0,2.1,inset);
        float2 anchor = float2(pointerX,pointerY);
        float2 bounds = max(radii,float2(0.5,0.5));
        float2 delta = (pt-anchor)/bounds;
        float travel = min(1.0,length((anchor-centre)/bounds));
        weight *= 1.0 - 0.42*travel*(1.0-exp(-1.6*dot(delta,delta)));
        glassCol += (float3(1.0,1.0,1.0)-glassCol) * (0.25*weight*min(1.0,contactExposure*4.0));
        glassCol += float3(1.0,1.0,1.0) * (weight*contactExposure);
    } else if (contactExposure < 0.0 && shapeCount > 0u) {
        float2 delta = (pt - float2(pointerX,pointerY)) / float2(63.0,32.0);
        float inside = shapes[0].hx*shapes[0].scale - abs(pt.x - shapes[0].cx);
        float mask = smoothstep(0.0,5.0,inside);
        float light = (0.50 + 0.50*exp(-dot(delta,delta))) * (-contactExposure);
        glassCol += float3(1.0,1.0,1.0) * (mask*light);
    }
    float4 insideCol = float4(glassCol, 1.0);
    float4 outCol;
    outCol.a = insideMask + outsideCol.a * (1.0 - insideMask);
    if (outCol.a > 1e-4) {
        outCol.rgb = (insideCol.rgb * insideMask + outsideCol.rgb * outsideCol.a * (1.0 - insideMask)) / outCol.a;
    } else {
        outCol = float4(0.0, 0.0, 0.0, 0.0);
    }
    outCol.a *= 1.0 - transparency; return outCol;
}

// ============================================================================
// Pass 4: Crisp SDF UI Primitives
// ============================================================================
cbuffer UIRectCmdGPU : register(b0) {
    float  ur_x, ur_y, ur_w, ur_h;
    float  ur_radius;
    float  ur_borderWidth;
    float  ur_shadowBlur;
    float  ur_shadowOffsetY;
    float4 ur_fillColor;
    float4 ur_borderColor;
    float4 ur_shadowColor;
    float4 ur_clipRect;
    float  ur_viewportW;
    float  ur_viewportH;
    float  ur_mode;
    float  ur_pad0;
};

float4 ui_rect_frag(FullscreenOut inp) : SV_Target {
    float2 pt = inp.uv * float2(ur_viewportW, ur_viewportH);

    if (ur_clipRect.z > 0.0 && ur_clipRect.w > 0.0) {
        if (pt.x < ur_clipRect.x || pt.x > ur_clipRect.x + ur_clipRect.z ||
            pt.y < ur_clipRect.y || pt.y > ur_clipRect.y + ur_clipRect.w) {
            discard;
        }
    }

    if (ur_mode > 1.5 && ur_mode < 2.5) {
        if (pt.x < ur_x || pt.x > ur_x + ur_w || pt.y < ur_y || pt.y > ur_y + ur_h) discard;
        float t = clamp((pt.y - ur_y) / max(1.0, ur_h), 0.0, 1.0);
        return float4(ur_fillColor.rgb, pow(max(0.0, 1.0 - t), 1.8) * ur_fillColor.a);
    }

    // Address focus expands from the outside of the capsule.
    if (ur_mode > 10.5) {
        float2 q = abs(pt - float2(ur_x + ur_w * 0.5, ur_y + ur_h * 0.5));
        float radius = ur_h * 0.5;
        float edge = length(float2(max(0.0, q.x - ur_w * 0.5 + radius), q.y)) - radius;
        float aa = clamp(0.65 * fwidth(pt.x), 0.22, 0.65);
        float band = smoothstep(-0.45 - aa, -0.45 + aa, edge) * (1.0 - smoothstep(3.0 - aa, 3.0 + aa, edge));
        return float4(ur_fillColor.rgb, ur_fillColor.a * band);
    }

    // Modes 8 and 9 draw active and inactive capsules with an outer contact line.
    if (ur_mode > 7.5 && ur_mode < 9.5) {
        float2 q = abs(pt - float2(ur_x + ur_w * 0.5, ur_y + ur_h * 0.5));
        float radius = ur_h * 0.5;
        float dx = max(0.0, q.x - ur_w * 0.5 + radius);
        float edge = length(float2(dx, q.y)) - radius;
        float aa = clamp(0.5 * fwidth(pt.x), 0.18, 0.5);
        float face = 1.0 - smoothstep(-aa, aa, edge);
        float shell = 1.0 - smoothstep(0.5 - aa, 0.5 + aa, edge);
        float side = clamp(dx / max(1.0, radius), 0.0, 1.0);
        float stroke = (shell - face) * ur_borderColor.a * (ur_mode > 8.5 ? 0.67 + 0.33 * side * side : 0.33 + 0.67 * side * side);
        float alpha = face * ur_fillColor.a + stroke;
        float3 color = (ur_fillColor.rgb * face * ur_fillColor.a + ur_borderColor.rgb * stroke) / max(alpha, 0.0001);
        return float4(color, alpha);
    }

    // Circular window controls. Normalize to a 14 pt disc for custom diameters.
    if (ur_mode > 3.5) {
        float2 q = (pt - float2(ur_x, ur_y)) * (14.0 / ur_w) - float2(7.0, 7.0);
        float edge = length(q) - 7.0;
        if (edge > 0.55) discard;
        float3 rgb = ur_fillColor.rgb;
        rgb = lerp(rgb, ur_borderColor.rgb, smoothstep(-4.75, 4.5, q.y));
        float rim = smoothstep(-1.1, -0.10, edge);
        // Inactive discs catch light above and below, with stronger side edges.
        bool inactiveDisc = ur_mode > 9.5;
        float side = abs(q.x) / 7.0;
        float shade = inactiveDisc ? 0.06 + 0.35 * side * side : 0.20 + 0.075 * side;
        rgb *= 1.0 - rim * shade;
        if (ur_borderWidth > 0.0) {
            float lip = smoothstep(-1.6 * ur_borderWidth, -0.25 * ur_borderWidth, edge);
            float top = max(0.0, -q.y / 7.0);
            rgb += lip * (0.03 + 0.44 * top * top + 0.26 * max(0.0, q.y / 7.0));
        }
        float ink = 10.0;
        if (inactiveDisc) {
            rgb *= 1.0 + 0.018 * smoothstep(4.5, 6.5, abs(q.y));
        } else if (ur_mode > 6.5) {
            ink = max(max(abs(q.x), abs(q.y)) - 3.1, (1.7 - abs(q.x + q.y)) * 0.707);
        } else if (ur_mode > 5.5) {
            ink = max(abs(q.x) - 3.7, abs(q.y) - 0.72);
        } else if (ur_mode > 4.5) {
            float2 v = abs(float2(q.x + q.y, q.x - q.y)) * 0.707;
            ink = max(max(v.x, v.y) - 3.85, min(v.x, v.y) - 0.7);
        }
        rgb *= 0.32 + 0.68 * smoothstep(-0.36, 0.36, ink);
        return float4(rgb, ur_fillColor.a * (1.0 - smoothstep(-0.57, 0.57, edge)));
    }

    if (ur_mode > 2.5) {
        float2 center = float2(ur_x + ur_w * 0.5, ur_y + ur_h * 0.5);
        float2 halfExt = float2(ur_w * 0.5, ur_h * 0.5);
        float d = sdSquircleBox(pt - center, halfExt, ur_radius);
        if (d > 1.0) discard;
        float mask = smoothstep(0.6, -0.6, d);
        float2 luv = (pt - float2(ur_x, ur_y)) / max(float2(1.0, 1.0), float2(ur_w, ur_h));
        float3 col = lerp(float3(0.08, 0.38, 0.92), float3(0.86, 0.24, 0.52), luv.x);
        col = lerp(col, float3(0.14, 0.80, 0.58), smoothstep(0.85, 0.10, length(luv - float2(0.18, 0.82))) * 0.78);
        col = lerp(col, float3(1.00, 0.64, 0.16), smoothstep(0.70, 0.08, length(luv - float2(0.84, 0.22))) * 0.72);
        col = lerp(col, float3(0.42, 0.18, 0.88), smoothstep(0.65, 0.10, length(luv - float2(0.54, 0.50))) * 0.55);
        float stripe = sin((luv.x * 18.0 + luv.y * 6.0) * 3.14159) * 0.5 + 0.5;
        col = lerp(col, float3(1.0, 1.0, 1.0), smoothstep(0.86, 0.96, stripe) * 0.22);
        return float4(col, mask);
    }

    float2 center = float2(ur_x + ur_w * 0.5, ur_y + ur_h * 0.5);
    float2 halfExt = float2(ur_w * 0.5, ur_h * 0.5);
    float d = sdSquircleBox(pt - center, halfExt, ur_radius);

    float maxOut = max(ur_shadowBlur * 2.0 + abs(ur_shadowOffsetY) + 4.5, ur_borderWidth + 2.0);
    if (d > maxOut) discard;

    if (ur_mode > 0.5 && ur_mode < 1.5) {
        float outerR = smoothstep(3.9, 3.2, d) * smoothstep(-0.2, 0.3, d);
        float innerR = smoothstep(0.2, -0.2, d) * smoothstep(-1.3, -0.8, d);
        float a = max(outerR, innerR) * ur_fillColor.a;
        if (a < 0.002) discard;
        return float4(ur_fillColor.rgb, a);
    }

    float aa = ur_mode < -0.5 ? clamp(0.55 * fwidth(pt.x), 0.18, 0.55) : 0.55;
    float4 col = float4(0.0, 0.0, 0.0, 0.0);

    if (ur_shadowColor.a > 0.001 && ur_shadowBlur > 0.0) {
        float ds = sdSquircleBox(pt - center - float2(0.0, ur_shadowOffsetY), halfExt, ur_radius);
        float sf = exp(-max(0.0, ds) / max(1.0, ur_shadowBlur * 0.55)) * smoothstep(ur_shadowBlur * 2.0, 0.0, max(0.0, ds));
        col = float4(ur_shadowColor.rgb, ur_shadowColor.a * sf);
    }

    float fillMask = smoothstep(aa, -aa, d);
    if (ur_fillColor.a > 0.001) {
        float fa = ur_fillColor.a * fillMask;
        float outA = fa + col.a * (1.0 - fa);
        if (outA > 1e-4) {
            col.rgb = (ur_fillColor.rgb * fa + col.rgb * col.a * (1.0 - fa)) / outA;
            col.a = outA;
        }
    }

    if (ur_borderWidth > 0.0 && ur_borderColor.a > 0.001) {
        float bMask = smoothstep(aa, -aa, d) * smoothstep(-ur_borderWidth - aa, -ur_borderWidth + aa, d);
        float ba = ur_borderColor.a * bMask;
        float outA = ba + col.a * (1.0 - ba);
        if (outA > 1e-4) {
            col.rgb = (ur_borderColor.rgb * ba + col.rgb * col.a * (1.0 - ba)) / outA;
            col.a = outA;
        }
    }

    if (col.a < 0.002) discard;
    return col;
}

// ============================================================================
// Pass 5: Crisp Atlas Text Quad Shader + Blit / Present Shader (SDR & scRGB HDR)
// ============================================================================
cbuffer TextUniforms : register(b0) {
    float tu_viewportW;
    float tu_viewportH;
    float tu_pad0;
    float tu_pad1;
};

struct TextVertIn {
    float2 pos   : POSITION;
    float2 uv    : TEXCOORD0;
    float4 color : COLOR0;
};

struct TextVertOut {
    float4 pos   : SV_Position;
    float2 uv    : TEXCOORD0;
    float4 color : COLOR0;
    float2 pt    : TEXCOORD1;
};

TextVertOut text_vert(TextVertIn inp) {
    TextVertOut o;
    float nx = (inp.pos.x / tu_viewportW) * 2.0 - 1.0;
    float ny = 1.0 - (inp.pos.y / tu_viewportH) * 2.0;
    o.pos = float4(nx, ny, 0.0, 1.0);
    o.uv  = inp.uv;
    o.color = inp.color;
    o.pt = inp.pos;
    return o;
}

cbuffer TextTint : register(b0) {
    float4 tt_frame;
    float4 tt_color;
    float4 tt_parameters;
};

Texture2D<float> atlasTex : register(t0);

float4 text_frag(TextVertOut inp) : SV_Target {
    float a = atlasTex.Sample(linearClamp, inp.uv).r;
    if (a < 0.005) discard;
    float4 ink = inp.color;
    if (tt_frame.z > 0.0) {
        float2 halfSize = tt_frame.zw * 0.5;
        float2 local = inp.pt - tt_frame.xy - halfSize;
        float d = sdSquircleBox(local, halfSize, tt_parameters.x);
        ink = lerp(inp.color, tt_color, 1.0 - smoothstep(-1.0, 1.0, d));
    }
    return float4(ink.rgb, ink.a * a);
}

float4 blit_frag(FullscreenOut inp) : SV_Target {
    return srcTex.Sample(linearClamp, inp.uv);
}

cbuffer PresentParams : register(b0) {
    float pr_hdrEnabled;
    float pr_sdrWhiteScale;
    float pr_pad0;
    float pr_pad1;
};

float3 extSrgbToLinear(float3 c) {
    float3 a = abs(c);
    float3 lin = (a <= 0.04045) ? (a / 12.92) : pow((a + 0.055) / 1.055, 2.4);
    return sign(c) * lin;
}

float4 present_frag(FullscreenOut inp) : SV_Target {
    float4 c = srcTex.Sample(linearClamp, inp.uv);
    if (pr_hdrEnabled > 0.5) {
        return float4(extSrgbToLinear(c.rgb) * pr_sdrWhiteScale, 1.0);
    }
    return float4(clamp(c.rgb, 0.0, 1.0), 1.0);
}

cbuffer ImageUniforms : register(b0) {
    float4 imageFrame, imageUV, imageTint, imageViewport, imageLimits, imageClip;
};

float4 image_frag(FullscreenOut inp) : SV_Target {
    float2 pt = inp.uv * imageViewport.xy;
    float2 pos = pt - imageFrame.xy;
    float2 sizePt = imageFrame.zw;
    float coverage = 1.0;
    if (imageViewport.z > 0.0) {
        float radius = imageViewport.z;
        float2 q = abs(pos - sizePt*0.5) - sizePt*0.5 + radius;
        float dist = length(max(q, float2(0.0,0.0))) + min(max(q.x,q.y),0.0) - radius;
        coverage = clamp(0.5 - dist / max(fwidth(dist),0.0001),0.0,1.0);
    }
    if (pos.x < 0.0 || pos.y < 0.0 || pos.x >= sizePt.x || pos.y >= sizePt.y) discard;
    if (imageClip.z > 0.0 && imageClip.w > 0.0 &&
        (pt.x < imageClip.x || pt.y < imageClip.y ||
         pt.x >= imageClip.x + imageClip.z || pt.y >= imageClip.y + imageClip.w)) discard;
    float2 coord = clamp(imageUV.xy + pos / sizePt * imageUV.zw, imageLimits.xy, imageLimits.zw);
    float4 color = srcTex.Sample(linearClamp,coord);
    // Filter premultiplied texels, then supply straight alpha to the UI blend state.
    float3 rgb = color.rgb / max(color.a,0.00001) * imageTint.rgb;
    if (imageViewport.w != 0.0) {
        float luma = dot(rgb,float3(0.213,0.715,0.072));
        float tone = imageViewport.w < 0.0 ? 0.59 - 0.42*luma
                   : 0.645 + 0.285*clamp((luma-0.56)/0.44,0.0,1.0);
        rgb = lerp(rgb,float3(tone,tone,tone),abs(imageViewport.w));
    }
    return float4(rgb,color.a * imageTint.a * coverage);
}
