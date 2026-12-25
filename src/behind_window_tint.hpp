#pragma once
#include "renderer.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace lg::detail {

struct BehindWindowRegion {
    float u0 = 0.0f;
    float v0 = 0.0f;
    float u1 = 1.0f;
    float v1 = 1.0f;
};

// Map a window's screen-space bounds into normalized [0..1] top-down image UVs
// for the display wallpaper covering `screenBounds`.
// Set `screenOriginTopLeft = false` on Cocoa/AppKit (bottom-left screen Y)
// and `true` on Win32 / X11 (top-left screen Y).
inline BehindWindowRegion behindWindowRegionOnScreen(Rect windowBounds, Rect screenBounds,
                                                     bool screenOriginTopLeft) {
    BehindWindowRegion r{};
    if (screenBounds.w <= 1.0f || screenBounds.h <= 1.0f) return r;
    const float x0 = (windowBounds.x - screenBounds.x) / screenBounds.w;
    const float x1 = (windowBounds.right() - screenBounds.x) / screenBounds.w;
    float y0 = 0.0f;
    float y1 = 1.0f;
    if (screenOriginTopLeft) {
        y0 = (windowBounds.y - screenBounds.y) / screenBounds.h;
        y1 = (windowBounds.bottom() - screenBounds.y) / screenBounds.h;
    } else {
        // Cocoa screen coordinates increase upward; image V increases downward.
        const float topFromBottom = windowBounds.y + windowBounds.h - screenBounds.y;
        const float bottomFromBottom = windowBounds.y - screenBounds.y;
        y0 = 1.0f - topFromBottom / screenBounds.h;
        y1 = 1.0f - bottomFromBottom / screenBounds.h;
    }
    r.u0 = clampf(std::min(x0, x1), 0.0f, 1.0f);
    r.u1 = clampf(std::max(x0, x1), 0.0f, 1.0f);
    r.v0 = clampf(std::min(y0, y1), 0.0f, 1.0f);
    r.v1 = clampf(std::max(y0, y1), 0.0f, 1.0f);
    if (r.u1 - r.u0 < 0.02f) {
        const float mid = clampf((r.u0 + r.u1) * 0.5f, 0.01f, 0.99f);
        r.u0 = clampf(mid - 0.01f, 0.0f, 1.0f);
        r.u1 = clampf(mid + 0.01f, 0.0f, 1.0f);
    }
    if (r.v1 - r.v0 < 0.02f) {
        const float mid = clampf((r.v0 + r.v1) * 0.5f, 0.01f, 0.99f);
        r.v0 = clampf(mid - 0.01f, 0.0f, 1.0f);
        r.v1 = clampf(mid + 0.01f, 0.0f, 1.0f);
    }
    return r;
}

// Compute a natural automatic reflection strength for an ambient desktop color:
// vivid/chromatic wallpapers gleam clearly along glass rims, while dark or
// achromatic wallpapers contribute only a subtle neutral sheen.
inline float computeAmbientRimStrength(float rIn, float gIn, float bIn) {
    const float r = clampf(rIn, 0.0f, 1.0f);
    const float g = clampf(gIn, 0.0f, 1.0f);
    const float b = clampf(bIn, 0.0f, 1.0f);
    const float hi = std::max({r, g, b});
    const float lo = std::min({r, g, b});
    const float chroma = hi - lo;
    const float luma = 0.2126f * r + 0.7152f * g + 0.0722f * b;
    const float chromatic = clampf(chroma / 0.35f, 0.0f, 1.0f);
    const float visibility = clampf((luma - 0.04f) / 0.28f, 0.0f, 1.0f);
    return clampf(0.16f + 0.64f * chromatic * (0.45f + 0.55f * visibility) + 0.10f * visibility,
                  0.16f, 0.86f);
}

// Sample an RGBA8 (non-premultiplied or premultiplied opaque) wallpaper buffer
// over `region`, weighting the upper chrome band and perimeter where outward
// glass rims sit closest to the desktop behind the window.
inline Vec4 sampleBehindWindowRGBA(const uint8_t* rgba, int imgW, int imgH,
                                   BehindWindowRegion region, bool topBandWeighted = true) {
    if (!rgba || imgW <= 0 || imgH <= 0) return {0.0f, 0.0f, 0.0f, 0.0f};
    const int x0 = std::clamp(int(std::floor(region.u0 * float(imgW))), 0, imgW - 1);
    const int x1 = std::clamp(int(std::ceil(region.u1 * float(imgW))), x0 + 1, imgW);
    const int y0 = std::clamp(int(std::floor(region.v0 * float(imgH))), 0, imgH - 1);
    const int y1 = std::clamp(int(std::ceil(region.v1 * float(imgH))), y0 + 1, imgH);

    const float spanX = float(std::max(1, x1 - x0));
    const float spanY = float(std::max(1, y1 - y0));
    double sumR = 0.0, sumG = 0.0, sumB = 0.0, sumW = 0.0;
    for (int y = y0; y < y1; ++y) {
        const float relY = (float(y - y0) + 0.5f) / spanY;
        const float topW = topBandWeighted ? (relY < 0.26f ? 2.6f : (relY < 0.50f ? 1.15f : 0.65f)) : 1.0f;
        for (int x = x0; x < x1; ++x) {
            const size_t idx = (size_t(y) * size_t(imgW) + size_t(x)) * 4u;
            const float a = float(rgba[idx + 3]) / 255.0f;
            if (a < 0.05f) continue;
            const float r = float(rgba[idx + 0]) / 255.0f;
            const float g = float(rgba[idx + 1]) / 255.0f;
            const float b = float(rgba[idx + 2]) / 255.0f;
            const float relX = (float(x - x0) + 0.5f) / spanX;
            const float edgeW = (relX < 0.14f || relX > 0.86f || relY < 0.16f || relY > 0.86f) ? 1.35f : 1.0f;
            const float chroma = std::max({r, g, b}) - std::min({r, g, b});
            const float chromaW = 1.0f + chroma * 1.4f;
            const double w = double(a * topW * edgeW * chromaW);
            sumR += double(r) * w;
            sumG += double(g) * w;
            sumB += double(b) * w;
            sumW += w;
        }
    }
    if (sumW <= 1e-6) return {0.0f, 0.0f, 0.0f, 0.0f};
    const float r = clampf(float(sumR / sumW), 0.0f, 1.0f);
    const float g = clampf(float(sumG / sumW), 0.0f, 1.0f);
    const float b = clampf(float(sumB / sumW), 0.0f, 1.0f);
    return {r, g, b, computeAmbientRimStrength(r, g, b)};
}

// Resolve effective ambient rim tint for a submitted GlassCmdGPU.
// Precedence: per-command explicit override/opt-out > per-DrawList override/opt-out >
// platform-sampled behind-window tint. Negative alpha explicitly disables reflection.
inline Vec4 resolveGlassAmbientRimTint(const GlassCmdGPU& cmd, Vec4 listTint, Vec4 windowTint) {
    // Never tint flat non-glass fills or commands with no specular rim.
    if (cmd.refractionHeight < 0.0f || cmd.rimHighlightAmount <= 0.001f) {
        return {0.0f, 0.0f, 0.0f, 0.0f};
    }
    auto sanitize = [](Vec4 t) -> Vec4 {
        if (!std::isfinite(t.x) || !std::isfinite(t.y) || !std::isfinite(t.z) || !std::isfinite(t.w))
            return {0.0f, 0.0f, 0.0f, 0.0f};
        return {clampf(t.x, 0.0f, 1.0f), clampf(t.y, 0.0f, 1.0f),
                clampf(t.z, 0.0f, 1.0f), clampf(t.w, 0.0f, 1.0f)};
    };
    if (cmd.ambientRimTint.w < 0.0f) return {0.0f, 0.0f, 0.0f, 0.0f};
    if (cmd.ambientRimTint.w > 0.001f) return sanitize(cmd.ambientRimTint);
    if (listTint.w < 0.0f) return {0.0f, 0.0f, 0.0f, 0.0f};
    if (listTint.w > 0.001f) return sanitize(listTint);
    if (windowTint.w > 0.001f) return sanitize(windowTint);
    return {0.0f, 0.0f, 0.0f, 0.0f};
}

} // namespace lg::detail
