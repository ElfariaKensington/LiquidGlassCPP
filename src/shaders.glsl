// ============================================================================
// LiquidGlassCPP — Exact 1:1 OpenGL 3.30 Core GLSL Shader Port
// Matches src/shaders.metal optics, Dual-Kawase blur, LensKnob dispersion,
// HDR/EDR pointer-following shine, and SDF UI primitives bit-for-bit.
// ============================================================================

// === SHADER: fullscreen_vert ===
#version 330 core
out vec2 vTexUV;
out vec2 vPtUV;
void main() {
    vec2 p[3] = vec2[3](vec2(-1.0, -1.0), vec2(3.0, -1.0), vec2(-1.0, 3.0));
    vec2 pos = p[gl_VertexID];
    gl_Position = vec4(pos, 0.0, 1.0);
    vTexUV = pos * 0.5 + 0.5;
    vPtUV  = vec2(vTexUV.x, 1.0 - vTexUV.y);
}

// === SHADER: backdrop_frag ===
#version 330 core
in vec2 vTexUV;
in vec2 vPtUV;
out vec4 fragColor;

layout(std140) uniform BackdropUniforms {
    float viewportW;
    float viewportH;
    float time;
    float scrollY;
    uint  darkMode;
    uint  style;
    float sidebarWidth;
    float pad0;
} u;

void main() {
    vec2 pt = vPtUV * vec2(u.viewportW, u.viewportH);
    bool dark = (u.darkMode != 0u);

    if (u.style == 4u) {
        vec3 blurFallback = dark ? vec3(0.110, 0.110, 0.118) : vec3(0.875, 0.875, 0.882);
        fragColor = vec4(blurFallback, 1.0);
        return;
    }

    if (u.style == 0u) {
        vec3 winBg = dark ? vec3(0.118, 0.118, 0.118) : vec3(1.000, 1.000, 1.000);
        if (u.sidebarWidth > 1.0 && pt.x < u.sidebarWidth) {
            winBg = dark ? vec3(0.155, 0.155, 0.165) : vec3(0.955, 0.957, 0.965);
        }
        fragColor = vec4(winBg, 1.0);
        return;
    }

    if (u.style == 1u) {
        vec2 sp = vec2(pt.x, pt.y + u.scrollY);
        int idx = int(floor(sp.x / 22.0)) % 7;
        if (idx < 0) idx += 7;
        vec3 pal[7] = vec3[7](
            vec3(0.96, 0.24, 0.28),
            vec3(1.00, 0.60, 0.12),
            vec3(0.18, 0.78, 0.42),
            vec3(0.04, 0.53, 1.00),
            vec3(0.62, 0.28, 0.96),
            dark ? vec3(0.16, 0.17, 0.20) : vec3(0.96, 0.97, 0.99),
            dark ? vec3(0.07, 0.08, 0.10) : vec3(0.12, 0.13, 0.16)
        );
        vec3 col = pal[idx];
        float gy = abs(fract(sp.y / 22.0) - 0.5);
        float ln = smoothstep(0.06, 0.025, gy);
        col = mix(col, vec3(1.0), ln * 0.50);
        fragColor = vec4(col, 1.0);
        return;
    }

    float t = u.time * 0.20;
    vec2 uv = vPtUV;
    vec3 cBase, c1, c2, c3;
    if (u.style == 3u) {
        cBase = dark ? vec3(0.10, 0.06, 0.12) : vec3(0.98, 0.91, 0.86);
        c1    = dark ? vec3(0.76, 0.22, 0.34) : vec3(0.98, 0.46, 0.38);
        c2    = dark ? vec3(0.84, 0.48, 0.16) : vec3(1.00, 0.74, 0.30);
        c3    = dark ? vec3(0.32, 0.22, 0.68) : vec3(0.68, 0.48, 0.95);
    } else {
        cBase = dark ? vec3(0.06, 0.09, 0.15) : vec3(0.87, 0.93, 0.99);
        c1    = dark ? vec3(0.06, 0.40, 0.86) : vec3(0.24, 0.62, 0.98);
        c2    = dark ? vec3(0.46, 0.20, 0.72) : vec3(0.76, 0.56, 0.96);
        c3    = dark ? vec3(0.06, 0.54, 0.48) : vec3(0.32, 0.84, 0.70);
    }
    vec3 col = cBase;
    col = mix(col, c1, smoothstep(0.75, 0.05, length(uv - vec2(0.26 + 0.04 * sin(t), 0.25))) * 0.65);
    col = mix(col, c2, smoothstep(0.70, 0.05, length(uv - vec2(0.78, 0.30 + 0.04 * cos(t)))) * 0.58);
    col = mix(col, c3, smoothstep(0.72, 0.05, length(uv - vec2(0.45, 0.82))) * 0.55);
    fragColor = vec4(col, 1.0);
}

// === SHADER: kawase_down_frag ===
#version 330 core
in vec2 vTexUV;
out vec4 fragColor;
uniform sampler2D srcTex;

layout(std140) uniform BlurParams {
    vec2  texelSize;
    float offset;
    float pad0;
} bp;

void main() {
    vec2 hp = bp.texelSize * bp.offset;
    vec4 sum = texture(srcTex, vTexUV) * 4.0;
    sum += texture(srcTex, vTexUV - hp);
    sum += texture(srcTex, vTexUV + hp);
    sum += texture(srcTex, vTexUV + vec2(hp.x, -hp.y));
    sum += texture(srcTex, vTexUV - vec2(hp.x, -hp.y));
    fragColor = sum * 0.125;
}

// === SHADER: kawase_up_frag ===
#version 330 core
in vec2 vTexUV;
out vec4 fragColor;
uniform sampler2D srcTex;

layout(std140) uniform BlurParams {
    vec2  texelSize;
    float offset;
    float pad0;
} bp;

void main() {
    vec2 hp = bp.texelSize * bp.offset;
    vec4 sum = vec4(0.0);
    sum += texture(srcTex, vTexUV + vec2(-hp.x * 2.0, 0.0));
    sum += texture(srcTex, vTexUV + vec2(-hp.x,  hp.y)) * 2.0;
    sum += texture(srcTex, vTexUV + vec2(0.0,  hp.y * 2.0));
    sum += texture(srcTex, vTexUV + vec2( hp.x,  hp.y)) * 2.0;
    sum += texture(srcTex, vTexUV + vec2( hp.x * 2.0, 0.0));
    sum += texture(srcTex, vTexUV + vec2( hp.x, -hp.y)) * 2.0;
    sum += texture(srcTex, vTexUV + vec2(0.0, -hp.y * 2.0));
    sum += texture(srcTex, vTexUV + vec2(-hp.x, -hp.y)) * 2.0;
    fragColor = sum / 12.0;
}

// === SHADER: glass_frag ===
#version 330 core
in vec2 vTexUV;
in vec2 vPtUV;
out vec4 fragColor;

uniform sampler2D sharpTex;
uniform sampler2D blurMedTex;
uniform sampler2D blurHeavyTex;

struct GlassShapeGPU {
    vec4 posHalf;         // cx, cy, hx, hy
    vec4 radScaleStretch; // radius, scale, stretchX, stretchY
};

layout(std140) uniform GlassCmdGPU {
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

    vec4 fillColor;
    vec4 tintColor;

    float pointerX;
    float pointerY;
    float hoverAmount;
    float pressAmount;

    float focusAmount;
    uint  darkMode;
    float viewportW;
    float viewportH;

    vec4 clipRect;

    float hdrHoverShine;
    float hdrPressShine;
    float hdrMaxHeadroom;
    float hoverRimBias;
    uint menuSurface; float tabContact; uint toolbarSurface; float transparency;
    float hdrRestingExposure; float hdrRestingRimStrength; float hdrDisplayHeadroom; float hdrRestingSheenOpacity;
    vec4 ambientRimTint;
    float lensContentScale;
    float lensAxisScale;
    float lensSoftness;
    float contactExposure;
#ifdef GL_ES
    float lightHover;
    float lightPress;
#endif
} cmd;

float sdSquircleBox(vec2 p, vec2 b, float r) {
    float minB = min(b.x, b.y);
    float rc = clamp(r, 0.0, minB);
    vec2 q = abs(p) - (b - vec2(rc));
    vec2 o = max(q, 0.0);
    float outside = (rc > 0.001 && rc < minB - 0.5 && o.x > 0.0 && o.y > 0.0)
        ? pow(pow(o.x, 2.45) + pow(o.y, 2.45), 1.0 / 2.45)
        : length(o);
    return outside + min(max(q.x, q.y), 0.0) - rc;
}

float smin(float a, float b, float k) {
    if (k <= 0.001) return min(a, b);
    float h = max(k - abs(a - b), 0.0) / k;
    return min(a, b) - h * h * h * k * (1.0 / 6.0);
}

float evalGlassGroupSDF(vec2 pt) {
    float d = 1e6;
    uint cnt = min(cmd.shapeCount, 8u);
    for (uint i = 0u; i < cnt; ++i) {
        vec4 ph = cmd.shapes[i].posHalf;
        vec4 rs = cmd.shapes[i].radScaleStretch;
        float sx = max(0.2, rs.y * rs.z);
        float sy = max(0.2, rs.y * rs.w);
        vec2 p = pt - ph.xy;
        float di;
        if (rs.x < -0.5) {
            bool sideways = rs.x < -2.5;
            float hw = sideways ? ph.w * sy : ph.z * sx;
            float hh = sideways ? ph.z * sx : ph.w * sy;
            vec2 q = sideways ? vec2(abs(p.y), rs.x < -3.5 ? -p.x : p.x)
                               : vec2(abs(p.x), rs.x < -1.5 ? -p.y : p.y);
            vec2 a = vec2(0.0, -hh * 0.5);
            vec2 b = vec2(hw, hh * 0.5);
            vec2 e = b - a;
            vec2 pa = q - a;
            float t = clamp(dot(pa, e) / max(1e-4, dot(e, e)), 0.0, 1.0);
            float dEdge = length(pa - e * t);
            float side = pa.x * e.y - pa.y * e.x;
            float dBase = q.y - hh * 0.5;
            float raw = (side < 0.0 && dBase < 0.0) ? -min(dEdge, -dBase) : (dBase > 0.0 && q.x < hw ? dBase : dEdge);
            di = raw - min(4.0, hh * 0.42);
        } else if (rs.x >= ph.z-0.5 && abs(ph.z-ph.w)<0.001 && abs(sx-sy)>0.0001) {
            di = (length(p / vec2(sx,sy)) - ph.z) * min(sx,sy);
        } else {
            vec2 b = vec2(ph.z * sx, ph.w * sy);
            float r = min(rs.x * min(sx, sy), min(b.x, b.y));
#ifdef GL_ES
            // Match the native capsule and the pointer projection. When a
            // spring compresses the long axis, the caps still span the short
            // axis. Otherwise the SDF switches to a squircle mid-rebound.
            if (rs.x >= min(ph.z, ph.w) - 0.5) r = min(b.x, b.y);
#endif
            di = sdSquircleBox(p, b, r);
        }
        if (i == 0u) d = di;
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

vec2 evalGlassNormal(vec2 pt) {
    const float eps = 0.75;
    float dx = evalGlassGroupSDF(pt + vec2(eps, 0.0)) - evalGlassGroupSDF(pt - vec2(eps, 0.0));
    float dy = evalGlassGroupSDF(pt + vec2(0.0, eps)) - evalGlassGroupSDF(pt - vec2(0.0, eps));
    vec2 g = vec2(dx, dy);
    float len = length(g);
    return (len > 1e-5) ? (g / len) : vec2(0.0, -1.0);
}

vec3 adjustSaturation(vec3 c, float sat) {
    float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
    return mix(vec3(l), c, sat);
}

vec2 lightAmounts() {
    vec2 amounts = vec2(cmd.hoverAmount,cmd.pressAmount);
#ifdef GL_ES
    amounts = max(amounts,vec2(cmd.lightHover,cmd.lightPress));
#endif
    return amounts;
}

#ifdef GL_ES
// A compact specular reflection under the pointer. A soft highlight inside
// the bevel survives SDR presentation without brightening the entire face.
vec3 pointerGlint(vec3 color, vec2 pt, float depth) {
    vec2 amounts = lightAmounts();
    float hover = amounts.x * clamp(cmd.hdrHoverShine / (cmd.darkMode != 0u ? 0.0448 : 0.008064),0.0,1.4);
    float press = amounts.y * clamp(cmd.hdrPressShine / (cmd.darkMode != 0u ? 0.0672 : 0.051744),0.0,1.4);
    if (max(hover,press) <= 0.001) return color;
    vec2 delta = pt - vec2(cmd.pointerX,cmd.pointerY);
    float d2 = dot(delta,delta);
    float spot = exp(-d2 / 1010.0);
    float edge = exp(-abs(depth - 0.72) / 1.05);
    float intensity = min(1.0, hover * 0.63 + press * 0.63);
    float reflection = intensity * spot * edge;
    float soft = (hover * 0.095 + press * 0.13) * exp(-d2 / 1420.0) * exp(-depth / 19.0);
    // Keep pale rails visible through a clear thumb. Only the diffuse wash
    // uses the remaining SDR range. The specular rim still reaches HDR.
    if (cmd.lensContentScale > 0.0)
        soft *= max(0.0, 1.0 - max(color.r,max(color.g,color.b)));
    float ceiling = min(cmd.hdrMaxHeadroom, 1.055 * pow(max(cmd.hdrDisplayHeadroom,1.0),1.0/2.4) - 0.055);
    vec3 lit = color + vec3(0.92,0.96,1.0) * (reflection * 0.61 + soft);
    return max(color,min(lit,vec3(ceiling)));
}
#endif

vec3 sampleDualBlur(vec2 uv, float bMix) {
    vec2 cuv = clamp(uv, vec2(0.001), vec2(0.999));
    if (bMix <= 0.001) return texture(sharpTex, cuv).rgb;
    if (bMix >= 0.999) return texture(blurHeavyTex, cuv).rgb;
    vec3 c1 = texture(blurMedTex, cuv).rgb;
    if (bMix < 0.5) {
        vec3 c0 = texture(sharpTex, cuv).rgb;
        return mix(c0, c1, bMix * 2.0);
    }
    if (bMix <= 0.501) return c1;
    vec3 c2 = texture(blurHeavyTex, cuv).rgb;
    return mix(c1, c2, (bMix - 0.5) * 2.0);
}

// Separable Gaussian, truncated at three sigma. Pair adjacent taps using
// bilinear filtering. The Default toolbar radius is in points.
vec3 gaussianFrost(sampler2D tex, vec2 uv, vec2 axis, vec2 viewport, float radiusPt) {
    vec2 sizePx = vec2(textureSize(tex, 0));
    float radius = 3.0 * radiusPt * dot(axis, sizePx / viewport);
    vec3 sum = clamp(textureLod(tex, uv, 0.0).rgb, 0.0, 1.0);
    if (radius < 0.5) return sum;
    float exponent = -4.5 / (radius * radius);
    float total = 1.0;
    vec2 strideUV = axis / sizePx;
    int last = int(ceil(radius));
    for (int i = 1; i <= last; i += 2) {
        float a = float(i);
        float b = a + 1.0;
        float wa = exp(exponent * a * a);
        float wb = i < last ? exp(exponent * b * b) : 0.0;
        float weight = wa + wb;
        vec2 delta = strideUV * (a + wb / weight);
        vec3 lo = clamp(textureLod(tex, uv - delta, 0.0).rgb, 0.0, 1.0);
        vec3 hi = clamp(textureLod(tex, uv + delta, 0.0).rgb, 0.0, 1.0);
        sum += (lo + hi) * weight;
        total += 2.0 * weight;
    }
    return sum / total;
}

void main() {
    vec2 viewport = vec2(cmd.viewportW, cmd.viewportH);
    vec2 pt = vPtUV * viewport;

    if (cmd.clipRect.z > 0.0 && cmd.clipRect.w > 0.0) {
        if (pt.x < cmd.clipRect.x || pt.x > cmd.clipRect.x + cmd.clipRect.z ||
            pt.y < cmd.clipRect.y || pt.y > cmd.clipRect.y + cmd.clipRect.w) {
            discard;
        }
    }

    // Default toolbar only. Apply its tint once, after both SDR passes.
    if (cmd.refractionHeight < -2.5) {
        vec3 frost = gaussianFrost(blurMedTex, vTexUV, vec2(0.0, 1.0), viewport, 18.0 * cmd.blurMix);
        frost = mix(frost, cmd.fillColor.rgb, cmd.fillColor.a);
        fragColor = vec4(clamp(frost, 0.0, 1.0), 1.0 - cmd.transparency);
        return;
    }
    if (cmd.refractionHeight < -1.5) {
        vec3 horizontal = gaussianFrost(sharpTex, vTexUV, vec2(1.0, 0.0), viewport, 18.0 * cmd.blurMix);
        fragColor = vec4(horizontal, 1.0);
        return;
    }

    // The recessed track samples the composed toolbar underneath it.
    if (cmd.refractionHeight < -0.5) {
        float d = evalGlassGroupSDF(pt);
        float coverage = 1.0 - smoothstep(-0.5, 0.5, d);
        vec4 track = cmd.fillColor;
        if (cmd.refractionAmount > 0.0 && coverage > 0.0) {
            vec2 normal = evalGlassNormal(pt);
            float rim = 1.0 - smoothstep(0.0, 12.0, -d);
            vec2 offset = normal * vec2(1.0, -1.0) * (rim * cmd.refractionAmount) / viewport;
            vec3 through = sampleDualBlur(vTexUV - offset, cmd.blurMix);
            track.rgb = mix(through, track.rgb, track.a);
            track.rgb += normal.y * rim * 0.012;
            // Keep the brighter specular line on the lip, away from the labels.
            float lip = 1.0 - smoothstep(0.0, 1.25, -d);
            track.rgb += (cmd.hdrMaxHeadroom - 1.0) * lip * 0.67 * (1.0 - normal.y);
            track.rgb = clamp(track.rgb, 0.0, cmd.hdrMaxHeadroom);
            track.a = 1.0;
        }
        fragColor = vec4(track.rgb, track.a * coverage * (1.0 - cmd.transparency));
        return;
    }

    // Reflect each axis independently, including corners wider than the source.
    if (cmd.toolbarSurface == 6u && cmd.shapeCount == 2u) {
        vec2 outer = abs(pt - cmd.shapes[0].posHalf.xy) - cmd.shapes[0].posHalf.zw;
        vec2 center = cmd.shapes[1].posHalf.xy;
        vec2 extent = max(cmd.shapes[1].posHalf.zw, vec2(0.001, 0.001));
        vec2 inner = abs(pt - center) - extent;
        if (max(outer.x, outer.y) > 0.0 || max(inner.x, inner.y) <= 0.0) discard;
        vec2 tile = (pt - center + extent) / (4.0 * extent);
        vec2 folded = center + extent * (1.0 - 4.0 * abs(fract(tile) - 0.5));
        vec2 uv = folded / viewport;
        fragColor = vec4(sampleDualBlur(vec2(uv.x, 1.0 - uv.y), cmd.blurMix), 1.0 - cmd.transparency);
        return;
    }

    if (cmd.refractionHeight < 0.5 && cmd.shapeCount == 1u) {
        float xMin = cmd.shapes[0].posHalf.x - cmd.shapes[0].posHalf.z;
        float xMax = cmd.shapes[0].posHalf.x + cmd.shapes[0].posHalf.z;
        float yTop = cmd.shapes[0].posHalf.y - cmd.shapes[0].posHalf.w;
        float yBot = cmd.shapes[0].posHalf.y + cmd.shapes[0].posHalf.w;
        if (pt.x < xMin || pt.x > xMax || pt.y < yTop || pt.y > yBot) discard;
        float edgeH = cmd.shapes[0].radScaleStretch.x;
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
        if (topFade < 0.002) discard;
        float effBlur = cmd.blurMix * topFade;
        vec2 uv = vTexUV;
        vec3 bCol;
        bool lens = edgeH > 0.5 && cmd.refractionAmount > 0.0;
        float seam = yBot - edgeH;
        float frostFade = 1.0 - smoothstep(seam - 2.0, yBot, pt.y);
        if (lens) {
            effBlur = cmd.blurMix * frostFade;
            float lower = 1.0 - smoothstep(0.0, 13.0, abs(pt.y - seam));
            uv.y -= 0.65 * lower * cmd.refractionAmount / viewport.y;
        }
        bCol = sampleDualBlur(uv, effBlur);
        // The curved upper lip reflects the page behind the tab track.
        // Its source runs from 41pt back to 18pt over the first 8pt.
        float lipY = pt.y - yTop;
        if (lens && lipY < 9.0) {
            float t = clamp(1.0 - lipY / 8.0, 0.0, 1.0);
            float reflectedY = 18.0 + t * (6.0 + 17.0 * t);
            vec2 reflectionUV = vTexUV;
            reflectionUV.y -= (reflectedY - lipY) / viewport.y;
            float reflection = 1.0 - smoothstep(7.5, 9.0, lipY);
            // Preserve the narrow reflection at low frost and diffuse it fully at maximum.
            float lipBlur = effBlur * mix(0.65, 1.0, smoothstep(0.5, 1.0, effBlur));
            bCol = mix(bCol, sampleDualBlur(reflectionUV, lipBlur), reflection);
        }
        bCol = adjustSaturation(bCol, mix(1.0, cmd.saturation, topFade));
        if (lens) bCol = max(bCol, 0.0);
        bCol = mix(bCol, bCol * (cmd.faceWhite - cmd.faceBlack) + cmd.faceBlack, topFade);
        float veil = lens ? 0.12 * frostFade * smoothstep(0.0, 0.06, cmd.fillColor.a) : 0.0;
        bCol = mix(bCol, cmd.fillColor.rgb, cmd.fillColor.a * topFade);
        bCol = mix(bCol, cmd.darkMode != 0u ? vec3(0.10) : vec3(1.0), veil);
        float white = lens ? mix(1.0, cmd.hdrMaxHeadroom, topFade) : 1.0;
        fragColor = vec4(clamp(bCol * white, 0.0, white), (lens ? 1.0 : topFade) * (1.0 - cmd.transparency));
        return;
    }

    float d = evalGlassGroupSDF(pt);
    float maxOutside = max(cmd.shadowBlur * 2.2 + abs(cmd.shadowOffsetY) + 8.0, 10.0);
    if (d > maxOutside) discard;

    bool dark = (cmd.darkMode != 0u);
    // At 2x, resolve the silhouette and its adjoining half-point stroke
    // separately. A fixed one-point fade blends away the contact line.
    bool controlPill = !dark && cmd.shapeCount == 1u && cmd.blurMix >= 0.25 && cmd.blurMix <= 0.45;
    bool popover = cmd.shapeCount == 2u && cmd.shapes[1].radScaleStretch.x < -0.5;
    bool menu = cmd.menuSurface != 0u;
    bool floatingPanel = cmd.menuSurface == 2u;
    bool selectedTab = cmd.tabContact > 0.0;
    bool cancelSurface = cmd.toolbarSurface == 7u;
    float aa = (controlPill || popover || menu || selectedTab || cancelSurface) ? clamp(0.50 * fwidth(pt.x), 0.18, 0.50) : 0.50;

    bool haveN = false;
    vec2 n = vec2(0.0, -1.0);
    vec4 outsideCol = vec4(0.0);
    if (d > -aa) {
        if (cmd.shadowAlpha > 0.001 && cmd.shadowBlur > 0.1) {
            float shadowFactor;
            if (floatingPanel) {
                // Integrate both edges at corners. A tighter contact shadow follows
                // the original curved silhouette without the elevation offset.
                GlassShapeGPU panel = cmd.shapes[0];
                vec2 extent = panel.posHalf.zw * panel.radScaleStretch.y * panel.radScaleStretch.zw;
                vec2 q = abs(pt - panel.posHalf.xy - vec2(0.0, cmd.shadowOffsetY)) - extent;
                vec2 z = clamp(2.0 * q / cmd.shadowBlur, -6.0, 6.0);
                vec2 coverage = 0.5 - 0.5 * tanh(0.797885 * z * (1.0 + 0.044715 * z * z));
                shadowFactor = coverage.x * coverage.y + 0.22 * exp(-max(0.0, d) / 2.5);
            } else {
                float dShadow = (abs(cmd.shadowOffsetY) > 0.001)
                    ? evalGlassGroupSDF(pt - vec2(0.0, cmd.shadowOffsetY))
                    : d;
                // Integrated Gaussian across the offset silhouette, with a continuous
                // falloff around the entire shape.
                float z = clamp(2.0 * dShadow / cmd.shadowBlur, -6.0, 6.0);
                shadowFactor = 0.5 - 0.5 * tanh(0.797885 * z * (1.0 + 0.044715 * z * z));
            }
            float shA = cmd.shadowAlpha * shadowFactor * smoothstep(-aa, aa, d);
            outsideCol = vec4(0.0, 0.0, 0.0, shA);
        }

        if (d < 0.85 && (cmd.blurMix < 0.01 || selectedTab || (!dark && cmd.bleedAmount >= -0.5))) {
            vec2 nOut = evalGlassNormal(pt);
            n = nOut;
            haveN = true;
            // On light material the side wall is denser than the horizontal lip.
            float capWeight = pow(abs(nOut.x), 2.4);
            
            float contactAlpha = (dark || cmd.bleedAmount < -0.5) ? 0.0 :
                (controlPill ? 0.045 + 0.085 * capWeight : 0.135);
            float contactWidth = 0.55;
            float contactCenter = 0.25;
            if (cmd.blurMix < 0.01) {
                float lensFade = clamp(cmd.rimHighlightAmount / (dark ? 0.34 : 0.48), 0.0, 1.0);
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
                contactAlpha = (dark ? 0.94 * capWeight : (0.014 * max(0.0, nOut.y) + 0.045 * capWeight)) * cmd.tabContact;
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
        }

        if (cmd.focusAmount > 0.01 && d > 0.0 && d < 4.5) {
            vec3 blue = dark ? vec3(0.0, 0.57, 1.0) : vec3(0.0, 0.53, 1.0);
            float ring = smoothstep(4.0, 3.3, d) * smoothstep(0.0, 0.4, d) * 0.42 * cmd.focusAmount;
            outsideCol.rgb = mix(outsideCol.rgb, blue, ring / max(1e-4, outsideCol.a + ring));
            outsideCol.a = clamp(outsideCol.a + ring, 0.0, 1.0);
        }
    }

    if (d > aa) {
        if (outsideCol.a < 0.002) discard;
        outsideCol.a *= 1.0 - cmd.transparency; fragColor = outsideCol;
        return;
    }

    float insideMask = smoothstep(aa, -aa, d);
    if (!haveN) n = evalGlassNormal(pt);
    float distIn = max(0.0, -d);
    float H = max(2.0, cmd.refractionHeight);
    float u = clamp(distIn / H, 0.0, 1.0);

    bool isLens = (cmd.blurMix < 0.01);
    if (isLens) {
        float lensFade = clamp(cmd.rimHighlightAmount / (dark ? 0.34 : 0.48), 0.0, 1.0);
        float hPt = (cmd.shapeCount >= 1u) ? (cmd.shapes[0].posHalf.w * 2.0) : 45.5;
        float sH = clamp(hPt / 45.5, 0.42, 1.25);

        float s = 1.0 - u;
        float edgeSlope = s * s * sqrt(max(0.0, s));
        float bevelSlope = edgeSlope;
        vec2 refractPt = -n * bevelSlope * cmd.refractionAmount;
        vec2 fromCenter = vec2(0.0);

        if (cmd.shapeCount == 1u) {
            fromCenter = pt - cmd.shapes[0].posHalf.xy;
            if (cmd.lensContentScale > 0.0) {
                // Inverse mapping along the rail must stay monotone. Ease
                // compression out towards the tips without sampling past
                // the lens and folding a second copy of the rail into view.
                vec2 extent = cmd.shapes[0].posHalf.zw * cmd.shapes[0].radScaleStretch.zw;
                extent *= cmd.shapes[0].radScaleStretch.y;
                bool alongX = extent.x >= extent.y;
                float axial = alongX ? fromCenter.x : fromCenter.y;
                float z = clamp(axial / max(1.0, max(extent.x, extent.y)), -1.0, 1.0);
                float longitudinal = cmd.lensAxisScale > 0.0 ? cmd.lensAxisScale : cmd.lensContentScale;
                float k = min(0.48, 1.0 / longitudinal - 1.0);
                float along = k * (1.0 - z*z);
                float across = (1.0 / cmd.lensContentScale - 1.0) * smoothstep(0.0, H, distIn);
                vec2 warp = alongX ? vec2(along, across) : vec2(across, along);
                // Spread refraction over the curved end, with no secondary
                // reflection of the text in the last few pixels.
                float cap = alongX ? abs(n.x) : abs(n.y);
                // Round buttons bend around their entire perimeter. Blend
                // continuously into the long-bar profile during a squash.
                float roundness = smoothstep(0.58, 0.94, min(extent.x,extent.y) / max(1.0,max(extent.x,extent.y)));
                cap += (1.0-cap)*roundness;
                warp += (vec2(across,across)-warp)*roundness;
                float shoulder = max(0.0, 1.0 - distIn / (2.65*H));
                float bend = shoulder * sqrt(shoulder) * cap * 0.79;
                refractPt = fromCenter * warp * lensFade - n * bend * cmd.refractionAmount;
                bevelSlope = bend;
            } else {
                float magMask = smoothstep(5.2 * sH, 10.5 * sH, distIn);
                refractPt -= fromCenter * 0.042 * lensFade * magMask;
            }
        }
        // Logical +Y is DOWN, OpenGL texture +V is UP -> negate Y when converting pt offset to UV offset
        vec2 baseUV = vTexUV + vec2(refractPt.x, -refractPt.y) / viewport;

        // Physical Cauchy chromatic dispersion across the curved bevel (radial + normal split
        // so both horizontal and vertical high-contrast strokes separate into crisp RGB fringes
        // while uniform white stays energy-conserving white).
        float dispBandU = clamp(distIn / max(1.0, H * 1.45), 0.0, 1.0);
        float ds = 1.0 - dispBandU;
        float dispScale = cmd.dispersion * (max(bevelSlope, edgeSlope) * 1.25 + ds * ds * 0.45) * lensFade;
        vec3 glassCol;
        if (dispScale > 0.02) {
            vec2 radDir = (length(fromCenter) > 1.0) ? normalize(fromCenter) : vec2(0.0);
            vec2 dispDir = normalize(-n * 0.82 - radDir * 0.36);
            vec2 dUV = vec2(dispDir.x, -dispDir.y) * dispScale / viewport;
            vec3 s0 = texture(sharpTex, clamp(baseUV + dUV * 1.05, vec2(0.0005), vec2(0.9995))).rgb;
            vec3 s1 = texture(sharpTex, clamp(baseUV + dUV * 0.50, vec2(0.0005), vec2(0.9995))).rgb;
            vec3 s2 = texture(sharpTex, clamp(baseUV,              vec2(0.0005), vec2(0.9995))).rgb;
            vec3 s3 = texture(sharpTex, clamp(baseUV - dUV * 0.50, vec2(0.0005), vec2(0.9995))).rgb;
            vec3 s4 = texture(sharpTex, clamp(baseUV - dUV * 1.05, vec2(0.0005), vec2(0.9995))).rgb;
            glassCol = vec3(
                s0.r * 0.62 + s1.r * 0.34 + s2.r * 0.04,
                s1.g * 0.14 + s2.g * 0.72 + s3.g * 0.14,
                s2.b * 0.04 + s3.b * 0.34 + s4.b * 0.62
            );
        } else {
            glassCol = texture(sharpTex, clamp(baseUV, vec2(0.0005), vec2(0.9995))).rgb;
        }

        float echoBand = pow(max(0.0, abs(n.x)), 1.4) * exp(-pow((distIn - 5.1 * sH) / (1.8 * sH), 2.0)) * lensFade;
        if (cmd.lensContentScale <= 0.0 && echoBand > 0.01) {
            vec2 echoUV = clamp(vTexUV + vec2(-n.x, n.y) * (2.5 * sH) / viewport, vec2(0.0005), vec2(0.9995));
            vec2 eDisp = vec2(-n.x, n.y) * (0.42 * cmd.dispersion) / viewport;
            vec3 echoCol = vec3(
                texture(sharpTex, clamp(echoUV + eDisp, vec2(0.0005), vec2(0.9995))).r,
                texture(sharpTex, echoUV).g,
                texture(sharpTex, clamp(echoUV - eDisp, vec2(0.0005), vec2(0.9995))).b
            );
            float baseL = dot(glassCol, vec3(0.2126, 0.7152, 0.0722));
            float echoL = dot(echoCol,  vec3(0.2126, 0.7152, 0.0722));
            float contrastGate = smoothstep(0.36, 0.16, abs(echoL - baseL));
            glassCol = mix(glassCol, echoCol, echoBand * contrastGate * 0.55);
        }

        // A brief soft transition between the opaque thumb and the
        // clear lens. Use the same refracted coordinates on both sides.
        if (cmd.lensSoftness > 0.05) {
            vec2 stepUV = cmd.lensSoftness / viewport;
            vec3 soft = glassCol * 4.0;
            for (int j = -1; j <= 1; ++j) {
                for (int i = -1; i <= 1; ++i) {
                    if (i == 0 && j == 0) continue;
                    vec2 uv = clamp(baseUV + vec2(float(i),float(j))*stepUV, vec2(0.0,0.0), vec2(1.0,1.0));
                    soft += texture(sharpTex, uv).rgb * ((i == 0 || j == 0) ? 2.0 : 1.0);
                }
            }
            // At zero blur the extra taps are all unshifted. Blend them out
            // continuously so the spectral edges do not pop into view.
            glassCol = mix(glassCol,soft / 16.0,smoothstep(0.05,1.0,cmd.lensSoftness));
        }
        // Refract the underlying HDR highlight without clipping it during SDR rim shading.
        vec3 highlight = max(glassCol - 1.0, vec3(0.0,0.0,0.0));
        glassCol -= highlight;
        float dispChroma = ds * ds * clamp(cmd.dispersion / 2.4, 0.0, 1.5) * lensFade;
        glassCol = adjustSaturation(glassCol, mix(1.0, cmd.saturation + dispChroma * 0.45, lensFade));
        glassCol = mix(glassCol, cmd.fillColor.rgb, cmd.fillColor.a * lensFade);

        float ringOff = 9.2 * sH;
        float dRing = evalGlassGroupSDF(pt - vec2(0.0, ringOff));
        float ringBand = exp(-pow((dRing + 1.8 * sH) / (3.6 * sH), 2.0));
        float innerLipMask = smoothstep(4.2 * sH, 7.6 * sH, distIn);
        float sideWall = pow(max(0.0, abs(n.x)), 2.2) * smoothstep(0.5 * sH, 2.0 * sH, distIn)
                       * (1.0 - smoothstep(4.8 * sH, 10.8 * sH, distIn));

        if (!dark) {
            float shade = (ringBand * innerLipMask * 0.048 + sideWall * 0.036) * lensFade;
            glassCol *= (1.0 - shade);
            float innerDarkWall = exp(-distIn / (0.38 * sH)) * (0.04 + 0.24 * pow(max(0.0, abs(n.x)), 1.9)) * lensFade;
            glassCol *= (1.0 - innerDarkWall);
            if (cmd.shapeCount == 1u) {
                float yNorm = clamp((pt.y - (cmd.shapes[0].posHalf.y - cmd.shapes[0].posHalf.w)) / max(1.0, hPt), 0.0, 1.0);
                float botLift = smoothstep(0.54, 0.88, yNorm) * innerLipMask * lensFade;
                glassCol += vec3(0.010 * botLift);
            }
        } else {
            glassCol *= (1.0 - ringBand * innerLipMask * 0.16 * lensFade);
            glassCol += vec3(0.025) * sideWall * lensFade;
            if (cmd.shapeCount == 1u) {
                float yNorm = clamp((pt.y - (cmd.shapes[0].posHalf.y - cmd.shapes[0].posHalf.w)) / max(1.0, hPt), 0.0, 1.0);
                float lowerBounce = smoothstep(0.58, 0.96, yNorm) * exp(-max(0.0, distIn - 1.2) / (5.2 * sH)) * lensFade;
                glassCol += vec3(0.055 * lowerBounce);
            }
        }

        float crispEdge = exp(-pow((distIn - 0.95 * sH) / (0.48 * sH), 2.0)) * lensFade;
        if (!dark) {
            float tbSpec = pow(max(0.0, abs(n.y)), 1.95);
            float crispRim = exp(-pow((distIn - 0.55) / 0.55, 2.0)) * lensFade;
            float lTL = max(0.0, dot(n, normalize(vec2(-0.68, -0.73))));
            float lBR = max(0.0, dot(n, normalize(vec2( 0.68,  0.73))));
            float lRimMod = 0.42 + 0.34 * abs(n.y) + 0.28 * pow(lTL, 2.2) + 0.22 * pow(lBR, 2.4);
            float lRimGain = clamp(cmd.rimHighlightAmount, 0.0, 2.0) * 0.88;
            glassCol = clamp(glassCol + vec3(0.11 * crispEdge * tbSpec) + vec3(0.97, 0.99, 1.0) * (crispRim * lRimGain * lRimMod), 0.0, 1.0);
            float tbTail = exp(-pow((distIn - 1.55 * sH) / (0.48 * sH), 2.0)) * pow(max(0.0, abs(n.y)), 3.2) * lensFade;
            glassCol *= (1.0 - tbTail * vec3(0.010, 0.004, -0.012));
        }

        float ca = 0.9659258;
        float sa = -0.2588190;
        vec2 nr = vec2(n.x * ca - n.y * sa, n.x * sa + n.y * ca);
        float quad = 2.0 * nr.x * nr.y;

        float ax = abs(n.x);
        float capMask = smoothstep(0.16, 0.56, ax);
        float warmCenter = mix(2.05, 1.40, smoothstep(0.55, 0.92, ax)) * sH;
        float warmWidth  = mix(0.88, 0.68, smoothstep(0.55, 0.92, ax)) * sH;
        float coolCenter = mix(2.10, 2.25, smoothstep(0.50, 0.85, ax)) * sH;
        float coolWidth  = mix(0.92, 1.05, smoothstep(0.50, 0.85, ax)) * sH;

        float warmBand = exp(-pow((distIn - warmCenter) / warmWidth, 2.0)) * capMask;
        float coolBand = exp(-pow((distIn - coolCenter) / coolWidth, 2.0)) * capMask;
        float apexBand = exp(-pow((distIn - 1.12 * sH) / (0.58 * sH), 2.0));
        float apexMask = pow(max(0.0, ax), 5.0) * exp(-pow((n.y - (-0.06 * sign(n.x))) / 0.24, 2.0));
        float coatPinch = exp(-pow((distIn - 0.58 * sH) / (0.36 * sH), 2.0)) * smoothstep(0.35, 0.85, ax) * lensFade;
        float upperSub = smoothstep(0.10, -0.45, n.y);
        float subBand  = exp(-pow((distIn - 4.75 * sH) / (1.15 * sH), 2.0)) * capMask * 0.14 * upperSub;

        float dispVis = clamp(cmd.dispersion / 2.4, 0.0, 1.6) * lensFade;
        if (cmd.lensContentScale > 0.0) dispVis *= 0.65;
        float warmW = (max(0.0,  quad) * warmBand + max(0.0, -quad) * subBand) * dispVis;
        float coolW = (max(0.0, -quad) * coolBand + max(0.0,  quad) * subBand) * dispVis;
        float apexW = apexMask * apexBand * dispVis;

        if (!dark) {
            float lowerGain = 0.86 + 0.24 * smoothstep(-0.55, 0.55, n.y);
            vec3 absWarm = warmW * lowerGain * vec3(0.010, 0.028, 0.148);
            vec3 absCool = coolW * lowerGain * vec3(0.125, 0.032, 0.012);
            vec3 absApex = apexW * vec3(0.225, 0.062, 0.018);
            glassCol *= (1.0 - clamp(absWarm + absCool + absApex, 0.0, 0.42));
            glassCol.g *= (1.0 - coatPinch * 0.026 * clamp(cmd.dispersion / 2.4, 0.0, 1.6));
        } else {
            glassCol += vec3(0.135, 0.090, 0.018) * warmW;
            glassCol += vec3(0.018, 0.110, 0.160) * (coolW + apexW * 0.75);
            float crispDark = exp(-pow((distIn - 0.50) / 0.52, 2.0)) * lensFade;
            float dTL = max(0.0, dot(n, normalize(vec2(-0.68, -0.73))));
            float dBR = max(0.0, dot(n, normalize(vec2( 0.68,  0.73))));
            float rimMod = 0.44 + 0.32 * abs(n.y) + 0.24 * pow(dTL, 2.4) + 0.18 * pow(dBR, 2.6);
            glassCol += vec3(0.96, 0.98, 1.0) * (crispDark * clamp(cmd.rimHighlightAmount, 0.0, 2.0) * rimMod);
        }

        glassCol = clamp(glassCol, 0.0, 1.0) + highlight;
#ifdef GL_ES
        glassCol = mix(glassCol,pointerGlint(glassCol,pt,distIn),lensFade);
#endif
        vec4 outCol;
        float effInside = insideMask * smoothstep(0.0, 0.22, lensFade);
        outCol.a = effInside + outsideCol.a * (1.0 - effInside);
        if (outCol.a > 1e-4) {
            outCol.rgb = (glassCol * effInside + outsideCol.rgb * outsideCol.a * (1.0 - effInside)) / outCol.a;
        } else {
            outCol = vec4(0.0);
        }
        outCol.a *= 1.0 - cmd.transparency; fragColor = outCol;
        return;
    }

    float bevelSlope = (cmd.blurMix < 0.05) ? pow(max(0.0, 1.0 - u), 2.35) : pow(max(0.0, 1.0 - u), 1.80);
    // Only the control's springs can bend the whole image. A nearby light
    // changes the local highlight without moving the opposite edge.
    float pressGate = (cmd.hdrPressShine > 0.0005) ? 1.0 : 0.0;
    float interactBoost = 1.0 + cmd.pressAmount * pressGate * 0.22 + cmd.hoverAmount * 0.04;
    vec2 refractPt = -n * bevelSlope * cmd.refractionAmount * interactBoost;
    vec2 refractUV = vec2(refractPt.x, -refractPt.y) / viewport;

    float dispScale = cmd.dispersion * bevelSlope * (1.0 + cmd.pressAmount * pressGate * 0.35);
    vec2 dispUV = vec2(-n.x * dispScale, n.y * dispScale) / viewport;

    float rimBlurFloor = (menu || popover || cmd.blurMix > 0.95) ? 1.0 : ((cmd.blurMix > 0.75) ? 0.88 : 0.32);
    float localBlur = cmd.blurMix * mix(rimBlurFloor, 1.0, smoothstep(0.0, 0.75, u));

    // With zero dispersion or flat interiors the three channels share identical UVs.
    vec3 refracted = sampleDualBlur(vTexUV + refractUV, localBlur);
    if (abs(dispScale) > 0.001) {
        vec3 colR = sampleDualBlur(vTexUV + refractUV + dispUV, localBlur);
        vec3 colB = sampleDualBlur(vTexUV + refractUV - dispUV, localBlur);
        refracted.r = colR.r;
        refracted.b = colB.b;
    }

    vec3 outwardCol = refracted;
    if (cmd.bleedAmount > 0.001) {
        float bleedBand = exp(-max(0.0, -d) / max(2.6, H * 0.58));
        float bleedBlur = (menu || popover) ? 0.96 : 0.42;
        outwardCol = sampleDualBlur(vTexUV + vec2(n.x, -n.y) * (14.0 / viewport), bleedBlur);
        outwardCol = adjustSaturation(outwardCol, 1.50);
        refracted = mix(refracted, outwardCol, bleedBand * cmd.bleedAmount * 0.68);
    }

    vec3 glassCol = adjustSaturation(refracted, cmd.saturation);
    float effFaceBlack = cmd.faceBlack;
    if (!dark && !menu && !popover && effFaceBlack > 0.001) {
        float bgLuma = dot(sampleDualBlur(vTexUV, 1.0), vec3(0.2126, 0.7152, 0.0722));
        effFaceBlack *= mix(0.14, 1.0, smoothstep(0.06, 0.46, bgLuma));
    }
    glassCol = glassCol * (cmd.faceWhite - effFaceBlack) + effFaceBlack;

    float luma = dot(glassCol, vec3(0.2126, 0.7152, 0.0722));
    if (luma > cmd.maxLuma) {
        glassCol *= mix(1.0, cmd.maxLuma / max(1e-4, luma), 0.75);
    }

    glassCol = mix(glassCol, cmd.fillColor.rgb, cmd.fillColor.a);
    if (cmd.tintColor.a > 0.001) {
        glassCol = mix(glassCol, cmd.tintColor.rgb, cmd.tintColor.a * 0.88);
    }

    vec2 diagKey = normalize(vec2(-0.707, -0.707));
    vec2 ptrVec = vec2(cmd.pointerX, cmd.pointerY) - pt;
    float ptrDist = length(ptrVec);
    vec2 ptrDir = ptrVec / max(1.0, ptrDist);
    float hGate = (cmd.hdrHoverShine > 0.0005) ? 1.0 : 0.0;
    float pGate = (cmd.hdrPressShine > 0.0005) ? 1.0 : 0.0;
    vec2 effLightDir = normalize(mix(diagKey, ptrDir, cmd.hoverAmount * 0.14 * hGate + cmd.pressAmount * 0.30 * pGate));

    float ndlTL = max(0.0, dot(n,  effLightDir));
    float ndlBR = max(0.0, dot(n, -diagKey));
    float topBotBias = 0.34 + 0.28 * abs(n.y) + 0.08 * max(0.0, -n.y);
    float cornerGlint = pow(ndlTL, 2.8) * 0.36 + pow(ndlBR, 3.0) * 0.26;

    float lipDistance = floatingPanel ? (distIn - 0.36) / 0.62 : (distIn - 0.22) / 0.50;
    float crispRim = exp(-lipDistance * lipDistance);
    float bevelGlow = dark
        ? (exp(-distIn / 4.2) * (0.16 + 0.14 * abs(n.y)))
        : (exp(-distIn / 1.5) * (0.05 + 0.08 * max(0.0, -n.y)));

    float spec = cmd.rimHighlightAmount * (
        crispRim * (topBotBias + cornerGlint * 0.75) +
        bevelGlow
    );

    if (controlPill) spec *= 1.0 - n.x * n.x;
    if ((popover || menu) && !dark) spec *= (0.48 + 0.52 * abs(n.y));
    float pressShineGain = clamp(cmd.hdrPressShine / 0.25, 0.0, 1.35);
    float hoverShineGain = clamp(cmd.hdrHoverShine / 0.20, 0.0, 1.35);
    float pressMask = (cmd.shapeCount > 1u)
        ? (smoothstep(76.0, 28.0, ptrDist) * cmd.pressAmount)
        : (exp(-(ptrDist * ptrDist) / (120.0 * 120.0)) * cmd.pressAmount);
    float pressRimBoost = 1.0 + pressMask * 0.55 * pressShineGain;

    vec3 rimTint = mix(vec3(1.0), clamp(outwardCol * 1.45 + 0.22, 0.0, 1.0), max(0.0, cmd.bleedAmount) * 0.75);
    float envWeight = clamp(cmd.ambientRimTint.a, 0.0, 1.0);
    vec3 envRim = vec3(1.0);
    if (envWeight > 0.001) {
        vec3 envCol = adjustSaturation(clamp(cmd.ambientRimTint.rgb, 0.0, 1.0), 1.45);
        envRim = clamp(envCol * 1.35 + (dark ? 0.14 : 0.22), 0.0, 1.0);
        rimTint = mix(rimTint, envRim, envWeight * (dark ? 0.78 : 0.48));
    }
    if (dark && (selectedTab || (cmd.toolbarSurface != 0u && !cancelSurface))) {
        // Horizontal highlights taper off before the vertical cap.
        float lip = distIn / 0.85;
        spec = cmd.rimHighlightAmount * (exp(-lip * lip) + 0.30 * exp(-distIn / 2.7))
             * (selectedTab ? n.y * n.y : 0.16 + 0.84 * n.y * n.y);
    }
    glassCol += rimTint * spec * pressRimBoost * (dark ? 0.72 : 0.86);
    if (envWeight > 0.001) {
        float envRimFloor = envWeight * (dark ? 0.14 : 0.06)
                          * (crispRim * (0.45 + 0.55 * abs(n.y)) + bevelGlow * 0.45);
        glassCol += envRim * envRimFloor * cmd.rimHighlightAmount;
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
        glassCol -= vec3(shade);
    } else if (cmd.shapeCount == 1u && !dark) {
        float h = max(1.0, cmd.shapes[0].posHalf.w * 2.0);
        float yNorm = clamp((pt.y - (cmd.shapes[0].posHalf.y - cmd.shapes[0].posHalf.w)) / h, 0.0, 1.0);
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
        glassCol -= vec3(trough * lipMask);
    } else {
        float botShade = smoothstep(2.4, 0.0, distIn) * max(0.0, n.y) * (dark ? 0.025 : 0.015);
        glassCol -= vec3(botShade);
    }

    glassCol = clamp(glassCol, 0.0, 1.0);
    vec2 light = lightAmounts();
    float effHoverAmt = light.x * hGate;
    float effPressAmt = light.y * pGate;
    if (effHoverAmt > 0.005 || effPressAmt > 0.005) {
        float hoverMask = exp(-(ptrDist * ptrDist) / (68.0 * 68.0)) * effHoverAmt;
        float touchCore = exp(-(ptrDist * ptrDist) / (36.0 * 36.0)) * effPressAmt;
        float touchHalo = exp(-(ptrDist * ptrDist) / (96.0 * 96.0)) * effPressAmt;

        vec3 hueDir = normalize(glassCol + vec3(0.08));
        vec3 litCol = clamp(glassCol * (dark ? 1.18 : 1.22) + hueDir * (dark ? 0.07 : 0.09) + vec3(0.02), 0.0, 1.0);
        float sdrMix = clamp(pressMask * (dark ? 0.28 : 0.38) * min(1.0, pressShineGain)
                           + hoverMask * 0.09 * min(1.0, hoverShineGain), 0.0, 0.55);
        glassCol = mix(glassCol, litCol, sdrMix);

        float rimEdge   = crispRim * 1.15 + exp(-distIn / 3.0) * 0.24;
        float hoverRim  = rimEdge * exp(-(ptrDist * ptrDist) / (80.0 * 80.0)) * effHoverAmt;
        float touchRim  = rimEdge * exp(-(ptrDist * ptrDist) / (98.0 * 98.0)) * effPressAmt;

        float darkBody = dark ? 0.30 : 1.00;
        vec3 hdrHover = (vec3(0.16, 0.17, 0.19) * (hoverMask * (dark ? 0.36 : 1.0) * (1.0 - cmd.hoverRimBias))
                       + vec3(0.28, 0.30, 0.34) * hoverRim) * cmd.hdrHoverShine;
        vec3 hdrTouch = (vec3(0.46, 0.49, 0.54) * (touchCore * darkBody)
                       + vec3(0.18, 0.20, 0.23) * (touchHalo * darkBody)
                       + vec3(0.68, 0.72, 0.78) * touchRim) * cmd.hdrPressShine;
        float maxHR = max(1.0, cmd.hdrMaxHeadroom);
        glassCol = clamp(glassCol + hdrHover + hdrTouch, 0.0, maxHR);
#ifdef GL_ES
        glassCol = pointerGlint(glassCol,pt,distIn);
#endif
    }

    // A resting sheen adds extended-range light to the glass specular rim and lower caustic bevel.
    // The exposure is linear, while the material buffer uses extended sRGB.
    float restingLinear = min(cmd.hdrRestingExposure, cmd.hdrDisplayHeadroom);
    if (restingLinear > 1.02 && cmd.hdrMaxHeadroom > 1.0 && cmd.focusAmount < 0.005) {
        float encodedExposure = 1.055 * pow(restingLinear, 1.0 / 2.4) - 0.055;
        float ceiling = min(encodedExposure, cmd.hdrMaxHeadroom);
        float bodyOpacity = clamp(cmd.hdrRestingSheenOpacity, 0.0, 1.0);
        glassCol = mix(glassCol, max(glassCol, vec3(ceiling)), bodyOpacity);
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
            float h = max(1.0, cmd.shapes[0].posHalf.w * 2.0);
            float yNorm = clamp((pt.y - (cmd.shapes[0].posHalf.y - cmd.shapes[0].posHalf.w)) / h, 0.0, 1.0);
            lowerBody = selectedTab
                ? smoothstep(0.24, 0.46, abs(yNorm - 0.5)) * (1.0 - n.x * n.x * 0.75) * 0.10
                : smoothstep(0.72, 0.96, yNorm) * (1.0 - n.x * n.x * 0.80) * 0.08;
        }
        float emission = max(0.0, ceiling - 1.0) * (rimMask + botBevel + lowerBody) * strength;
        glassCol += min(vec3(emission), max(vec3(0.0), vec3(ceiling) - glassCol));
    }

    // Keep the touch highlight inside the moving button even when its
    // distance field is united with a longer, unlit search field or tab bar.
    if (cmd.contactExposure > 0.0 && cmd.shapeCount > 0u) {
        uint k = min(cmd.shapeCount,8u)-1u;
        vec2 centre = cmd.shapes[k].posHalf.xy;
        vec2 radii = cmd.shapes[k].posHalf.zw * cmd.shapes[k].radScaleStretch.y * cmd.shapes[k].radScaleStretch.zw;
        float inset = (1.0-length((pt-centre)/max(radii,vec2(0.5,0.5)))) * min(radii.x,radii.y);
        float weight = cancelSurface ? smoothstep(-aa,aa,inset) : smoothstep(-1.0,2.1,inset);
        vec2 anchor = vec2(cmd.pointerX,cmd.pointerY);
        vec2 bounds = max(radii,vec2(0.5,0.5));
        vec2 delta = (pt-anchor)/bounds;
        float travel = min(1.0,length((anchor-centre)/bounds));
        weight *= 1.0 - 0.42*travel*(1.0-exp(-1.6*dot(delta,delta)));
        glassCol += (vec3(1.0,1.0,1.0)-glassCol) * (0.25*weight*min(1.0,cmd.contactExposure*4.0));
        glassCol += vec3(1.0,1.0,1.0) * (weight*cmd.contactExposure);
    } else if (cmd.contactExposure < 0.0 && cmd.shapeCount > 0u) {
        vec2 delta = (pt - vec2(cmd.pointerX,cmd.pointerY)) / vec2(63.0,32.0);
        float inside = cmd.shapes[0].posHalf.z*cmd.shapes[0].radScaleStretch.y - abs(pt.x - cmd.shapes[0].posHalf.x);
        float mask = smoothstep(0.0,5.0,inside);
        float light = (0.50 + 0.50*exp(-dot(delta,delta))) * (-cmd.contactExposure);
        glassCol += vec3(1.0,1.0,1.0) * (mask*light);
    }
    vec4 insideCol = vec4(glassCol, 1.0);
    vec4 outCol;
    outCol.a = insideMask + outsideCol.a * (1.0 - insideMask);
    if (outCol.a > 1e-4) {
        outCol.rgb = (insideCol.rgb * insideMask + outsideCol.rgb * outsideCol.a * (1.0 - insideMask)) / outCol.a;
    } else {
        outCol = vec4(0.0);
    }
    outCol.a *= 1.0 - cmd.transparency; fragColor = outCol;
}

// === SHADER: ui_rect_frag ===
#version 330 core
in vec2 vPtUV;
out vec4 fragColor;

layout(std140) uniform UIRectCmdGPU {
    float x, y, w, h;
    float radius;
    float borderWidth;
    float shadowBlur;
    float shadowOffsetY;
    vec4  fillColor;
    vec4  borderColor;
    vec4  shadowColor;
    vec4  clipRect;
    float viewportW;
    float viewportH;
    float mode;
    float pad0;
} u;

float sdSquircleBox(vec2 p, vec2 b, float r) {
    float minB = min(b.x, b.y);
    float rc = clamp(r, 0.0, minB);
    vec2 q = abs(p) - (b - vec2(rc));
    vec2 o = max(q, 0.0);
    float outside = (rc > 0.001 && rc < minB - 0.5 && o.x > 0.0 && o.y > 0.0)
        ? pow(pow(o.x, 2.45) + pow(o.y, 2.45), 1.0 / 2.45)
        : length(o);
    return outside + min(max(q.x, q.y), 0.0) - rc;
}

void main() {
    vec2 pt = vPtUV * vec2(u.viewportW, u.viewportH);

    if (u.clipRect.z > 0.0 && u.clipRect.w > 0.0) {
        if (pt.x < u.clipRect.x || pt.x > u.clipRect.x + u.clipRect.z ||
            pt.y < u.clipRect.y || pt.y > u.clipRect.y + u.clipRect.w) {
            discard;
        }
    }

    if (u.mode > 1.5 && u.mode < 2.5) {
        if (pt.x < u.x || pt.x > u.x + u.w || pt.y < u.y || pt.y > u.y + u.h) discard;
        float t = clamp((pt.y - u.y) / max(1.0, u.h), 0.0, 1.0);
        fragColor = vec4(u.fillColor.rgb, pow(max(0.0, 1.0 - t), 1.8) * u.fillColor.a);
        return;
    }

    // Address focus expands from the outside of the capsule.
    if (u.mode > 10.5) {
        vec2 q = abs(pt - vec2(u.x + u.w * 0.5, u.y + u.h * 0.5));
        float radius = u.h * 0.5;
        float edge = length(vec2(max(0.0, q.x - u.w * 0.5 + radius), q.y)) - radius;
        float aa = clamp(0.65 * fwidth(pt.x), 0.22, 0.65);
        float band = smoothstep(-0.45 - aa, -0.45 + aa, edge) * (1.0 - smoothstep(3.0 - aa, 3.0 + aa, edge));
        fragColor = vec4(u.fillColor.rgb, u.fillColor.a * band); return;
    }

    // Modes 8 and 9 draw active and inactive capsules with an outer contact line.
    if (u.mode > 7.5 && u.mode < 9.5) {
        vec2 q = abs(pt - vec2(u.x + u.w * 0.5, u.y + u.h * 0.5));
        float radius = u.h * 0.5;
        float dx = max(0.0, q.x - u.w * 0.5 + radius);
        float edge = length(vec2(dx, q.y)) - radius;
        float aa = clamp(0.5 * fwidth(pt.x), 0.18, 0.5);
        float face = 1.0 - smoothstep(-aa, aa, edge);
        float shell = 1.0 - smoothstep(0.5 - aa, 0.5 + aa, edge);
        float side = clamp(dx / max(1.0, radius), 0.0, 1.0);
        float stroke = (shell - face) * u.borderColor.a * (u.mode > 8.5 ? 0.67 + 0.33 * side * side : 0.33 + 0.67 * side * side);
        float alpha = face * u.fillColor.a + stroke;
        vec3 color = (u.fillColor.rgb * face * u.fillColor.a + u.borderColor.rgb * stroke) / max(alpha, 0.0001);
        fragColor = vec4(color, alpha); return;
    }

    // Circular window controls. Normalize to a 14 pt disc for custom diameters.
    if (u.mode > 3.5) {
        vec2 q = (pt - vec2(u.x, u.y)) * (14.0 / u.w) - vec2(7.0, 7.0);
        float edge = length(q) - 7.0;
        if (edge > 0.55) discard;
        vec3 rgb = u.fillColor.rgb;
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
            vec2 v = abs(vec2(q.x + q.y, q.x - q.y)) * 0.707;
            ink = max(max(v.x, v.y) - 3.85, min(v.x, v.y) - 0.7);
        }
        rgb *= 0.32 + 0.68 * smoothstep(-0.36, 0.36, ink);
        fragColor = vec4(rgb, u.fillColor.a * (1.0 - smoothstep(-0.57, 0.57, edge)));
        return;
    }

    if (u.mode > 2.5) {
        vec2 center = vec2(u.x + u.w * 0.5, u.y + u.h * 0.5);
        vec2 halfExt = vec2(u.w * 0.5, u.h * 0.5);
        float d = sdSquircleBox(pt - center, halfExt, u.radius);
        if (d > 1.0) discard;
        float mask = smoothstep(0.6, -0.6, d);
        vec2 luv = (pt - vec2(u.x, u.y)) / max(vec2(1.0), vec2(u.w, u.h));
        vec3 col = mix(vec3(0.08, 0.38, 0.92), vec3(0.86, 0.24, 0.52), luv.x);
        col = mix(col, vec3(0.14, 0.80, 0.58), smoothstep(0.85, 0.10, length(luv - vec2(0.18, 0.82))) * 0.78);
        col = mix(col, vec3(1.00, 0.64, 0.16), smoothstep(0.70, 0.08, length(luv - vec2(0.84, 0.22))) * 0.72);
        col = mix(col, vec3(0.42, 0.18, 0.88), smoothstep(0.65, 0.10, length(luv - vec2(0.54, 0.50))) * 0.55);
        float stripe = sin((luv.x * 18.0 + luv.y * 6.0) * 3.14159) * 0.5 + 0.5;
        col = mix(col, vec3(1.0), smoothstep(0.86, 0.96, stripe) * 0.22);
        fragColor = vec4(col, mask);
        return;
    }

    vec2 center = vec2(u.x + u.w * 0.5, u.y + u.h * 0.5);
    vec2 halfExt = vec2(u.w * 0.5, u.h * 0.5);
    float d = sdSquircleBox(pt - center, halfExt, u.radius);

    float maxOut = max(u.shadowBlur * 2.0 + abs(u.shadowOffsetY) + 4.5, u.borderWidth + 2.0);
    if (d > maxOut) discard;

    if (u.mode > 0.5 && u.mode < 1.5) {
        float outerR = smoothstep(3.9, 3.2, d) * smoothstep(-0.2, 0.3, d);
        float innerR = smoothstep(0.2, -0.2, d) * smoothstep(-1.3, -0.8, d);
        float a = max(outerR, innerR) * u.fillColor.a;
        if (a < 0.002) discard;
        fragColor = vec4(u.fillColor.rgb, a);
        return;
    }

    float aa = u.mode < -0.5 ? clamp(0.55 * fwidth(pt.x), 0.18, 0.55) : 0.55;
    vec4 col = vec4(0.0);

    if (u.shadowColor.a > 0.001 && u.shadowBlur > 0.0) {
        float ds = sdSquircleBox(pt - center - vec2(0.0, u.shadowOffsetY), halfExt, u.radius);
        float sf = exp(-max(0.0, ds) / max(1.0, u.shadowBlur * 0.55)) * smoothstep(u.shadowBlur * 2.0, 0.0, max(0.0, ds));
        col = vec4(u.shadowColor.rgb, u.shadowColor.a * sf);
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

    if (col.a < 0.002) discard;
    fragColor = col;
}

// === SHADER: text_vert ===
#version 330 core
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aUV;
layout(location = 2) in vec4 aColor;

out vec2 vUV;
out vec4 vColor;
out vec2 vPt;

layout(std140) uniform TextUniforms {
    float viewportW;
    float viewportH;
    float pad0;
    float pad1;
} u;

void main() {
    float nx = (aPos.x / u.viewportW) * 2.0 - 1.0;
    float ny = 1.0 - (aPos.y / u.viewportH) * 2.0;
    gl_Position = vec4(nx, ny, 0.0, 1.0);
    vUV = aUV;
    vColor = aColor;
    vPt = aPos;
}

// === SHADER: text_frag ===
#version 330 core
in vec2 vUV;
in vec4 vColor;
in vec2 vPt;
out vec4 fragColor;
uniform sampler2D atlasTex;

layout(std140) uniform TextTint {
    vec4 frame;
    vec4 color;
    vec4 parameters;
} tint;

float sdSquircleBox(vec2 p, vec2 b, float r) {
    float minB = min(b.x, b.y);
    float rc = clamp(r, 0.0, minB);
    vec2 q = abs(p) - (b - vec2(rc));
    vec2 o = max(q, 0.0);
    float outside = (rc > 0.001 && rc < minB - 0.5 && o.x > 0.0 && o.y > 0.0)
        ? pow(pow(o.x, 2.45) + pow(o.y, 2.45), 1.0 / 2.45)
        : length(o);
    return outside + min(max(q.x, q.y), 0.0) - rc;
}

void main() {
    float a = texture(atlasTex, vUV).r;
    if (a < 0.005) discard;
    vec4 ink = vColor;
    if (tint.frame.z > 0.0) {
        vec2 halfSize = tint.frame.zw * 0.5;
        vec2 local = vPt - tint.frame.xy - halfSize;
        float d = sdSquircleBox(local, halfSize, tint.parameters.x);
        ink = mix(vColor, tint.color, 1.0 - smoothstep(-1.0, 1.0, d));
    }
    fragColor = vec4(ink.rgb, ink.a * a);
}

// === SHADER: blit_frag ===
#version 330 core
in vec2 vTexUV;
out vec4 fragColor;
uniform sampler2D srcTex;

#ifdef GL_ES
uniform int encodeExtended;
#endif
void main() {
    fragColor = texture(srcTex, vTexUV);
#ifdef GL_ES
    // Reserve values 201..255 for super-white during the GPU canvas copy.
    if (encodeExtended != 0) fragColor.rgb *= 200.0/255.0;
#endif
}

// === SHADER: image_frag ===
#version 330 core
in vec2 vPtUV;
out vec4 fragColor;
uniform sampler2D pixels;
layout(std140) uniform ImageUniforms {
    vec4 imageFrame, imageUV, imageTint, imageViewport, imageLimits, imageClip;
};
void main() {
    vec2 pt = vPtUV * imageViewport.xy;
    vec2 pos = pt - imageFrame.xy;
    vec2 sizePt = imageFrame.zw;
    float coverage = 1.0;
    if (imageViewport.z > 0.0) {
        float radius = imageViewport.z;
        vec2 q = abs(pos - sizePt*0.5) - sizePt*0.5 + radius;
        float dist = length(max(q, vec2(0.0,0.0))) + min(max(q.x,q.y),0.0) - radius;
        coverage = clamp(0.5 - dist / max(fwidth(dist),0.0001),0.0,1.0);
    }
    if (pos.x < 0.0 || pos.y < 0.0 || pos.x >= sizePt.x || pos.y >= sizePt.y) discard;
    if (imageClip.z > 0.0 && imageClip.w > 0.0 &&
        (pt.x < imageClip.x || pt.y < imageClip.y ||
         pt.x >= imageClip.x + imageClip.z || pt.y >= imageClip.y + imageClip.w)) discard;
    vec2 coord = clamp(imageUV.xy + pos / sizePt * imageUV.zw, imageLimits.xy, imageLimits.zw);
    vec4 color = texture(pixels,coord);
    // Filter premultiplied texels, then supply straight alpha to the UI blend state.
    vec3 rgb = color.rgb / max(color.a,0.00001) * imageTint.rgb;
    if (imageViewport.w != 0.0) {
        float luma = dot(rgb,vec3(0.213,0.715,0.072));
        float tone = imageViewport.w < 0.0 ? 0.59 - 0.42*luma
                   : 0.645 + 0.285*clamp((luma-0.56)/0.44,0.0,1.0);
        rgb = mix(rgb,vec3(tone,tone,tone),abs(imageViewport.w));
    }
    fragColor = vec4(rgb,color.a * imageTint.a * coverage);
}
