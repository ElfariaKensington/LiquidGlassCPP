#pragma once
#include "renderer.hpp"
#include <span>

namespace lg::detail {

struct GlassBounds {
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;

    void include(float x, float y, float hx, float hy) {
        x0 = std::min(x0, x - hx);
        y0 = std::min(y0, y - hy);
        x1 = std::max(x1, x + hx);
        y1 = std::max(y1, y + hy);
    }

    bool overlaps(const GlassBounds& b, float margin = 2.f) const {
        return x0 < b.x1 + margin && x1 + margin > b.x0 &&
               y0 < b.y1 + margin && y1 + margin > b.y0;
    }
};

// Depth ordering uses the resting extent even while a control shrinks.
// Rasterization uses the actual animated size plus shadow and merge support.
inline GlassBounds depthBounds(const GlassCmdGPU& g) {
    if (!g.shapeCount) return {0, 0, 0, 0};
    GlassBounds b;
    for (uint32_t i = 0; i < std::min<uint32_t>(g.shapeCount, kMaxShapesPerGroup); ++i) {
        const auto& s = g.shapes[i];
        const float scale = std::max(s.scale, 1.f);
        b.include(s.cx, s.cy, s.hx * scale * std::max(s.stretchX, 1.f),
                              s.hy * scale * std::max(s.stretchY, 1.f));
    }
    return b;
}

inline GlassBounds rasterBounds(const GlassCmdGPU& g) {
    GlassBounds b;
    for (uint32_t i = 0; i < std::min<uint32_t>(g.shapeCount, kMaxShapesPerGroup); ++i) {
        const auto& s = g.shapes[i];
        b.include(s.cx, s.cy, s.hx * std::max(.5f, s.scale * s.stretchX),
                              s.hy * std::max(.5f, s.scale * s.stretchY));
    }
    const float pad = std::max({g.shadowBlur * 2.3f + std::fabs(g.shadowOffsetY) + 10.f,
                                g.mergeSmoothness + 12.f, 12.f});
    return {b.x0 - pad, b.y0 - pad, b.x1 + pad, b.y1 + pad};
}

// In glass_frag the single rounded box has no coverage beyond the 4.5pt
// focus ring except its translated shadow. The shader discards alpha below
// .002. At z = 2.2, 2.8, 3.4 the shader's Gaussian tail times the respective
// maximum opacity is below .001. Leave two pixels for rounding and AA.
// Merged shapes, arrow tips, panel shadows and resize mismatches retain
// their original bounds. Blur sampling still uses the full kernel support.
inline GlassBounds metalRasterBounds(const GlassCmdGPU& g, int w, int h, float scale) {
    if (g.shapeCount != 1 || g.shapes[0].radius < 0 || g.refractionHeight < .5f ||
        g.menuSurface == 2 || g.shadowAlpha > 1.f ||
        std::fabs(g.viewportW * scale - w) > 1.f || std::fabs(g.viewportH * scale - h) > 1.f)
        return rasterBounds(g);
    const auto& s = g.shapes[0];
    const float hx = s.hx * std::max(.5f, s.scale * s.stretchX);
    const float hy = s.hy * std::max(.5f, s.scale * s.stretchY);
    const float z = g.shadowAlpha <= .07f ? 2.2f : g.shadowAlpha <= .25f ? 2.8f : 3.4f;
    const bool shadow = g.shadowAlpha > .001f && g.shadowBlur > .1f;
    const float radius = shadow ? .5f * z * g.shadowBlur : 0;
    const float offset = shadow ? g.shadowOffsetY : 0;
    const float guard = 2.f / scale;
    const float x = hx + std::max(4.5f, radius) + guard;
    return {s.cx - x, s.cy - hy - std::max(4.5f, radius - offset) - guard,
            s.cx + x, s.cy + hy + std::max(4.5f, radius + offset) + guard};
}

// A tinted sibling must already be in the backdrop when the first blur
// tap reaches it. Waiting for geometric overlap switches the whole reflection
// on at once. Keep the normal batching for neutral material and distant pairs.
inline bool castsGlassColor(const GlassCmdGPU& g) {
    const auto& c = g.fillColor;
    const float chroma = std::max({c.x, c.y, c.z}) - std::min({c.x, c.y, c.z});
    // Exclude the slight cool bias of the default dark neutral fills.
    return g.tintColor.w > 0.f || c.w * chroma > .02f;
}

inline float reflectionReach(const GlassCmdGPU& g) {
    // Conservative support in points for HalfB, EighthB and QuarterB,
    // including bilinear taps at 1x. Only the receiver's kernel matters.
    const bool compact = !g.menuSurface && g.shapeCount == 1 &&
                         std::min(g.shapes[0].hx, g.shapes[0].hy) <= 26.f;
    const float radius = g.blurMix <= .5f ? 16.f : (compact ? 80.f : 320.f);
    const float offset = 1.26f * std::fabs(g.refractionAmount) + 1.35f * std::fabs(g.dispersion);
    return radius + std::max(9.f, offset);
}

// A layer is always a contiguous run. Compare compact bounds, then copy the
// commands only once when the run closes (toolbar and popup passes edit them).
inline std::vector<std::vector<GlassCmdGPU>> splitIntoDepthLayers(std::span<const GlassCmdGPU> cmds) {
    std::vector<std::vector<GlassCmdGPU>> layers;
    if (cmds.empty()) return layers;
    struct Source { GlassBounds box; bool colored; };
    std::vector<Source> bounds;
    bounds.reserve(cmds.size());
    auto first = cmds.begin();
    for (auto it = first; it != cmds.end(); ++it) {
        const auto box = depthBounds(*it);
        const float reach = reflectionReach(*it);
        if (std::any_of(bounds.begin(), bounds.end(), [&](const Source& source) {
                return source.box.overlaps(box, source.colored ? reach : 2.f);
            })) {
            layers.emplace_back(first, it);
            first = it;
            bounds.clear();
        }
        bounds.push_back({box, castsGlassColor(*it)});
    }
    layers.emplace_back(first, cmds.end());
    return layers;
}

} // namespace lg::detail
