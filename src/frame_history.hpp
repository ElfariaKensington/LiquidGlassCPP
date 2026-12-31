#pragma once
#include "blur_plan.hpp"
#include <cstddef>
#include <optional>
#include <type_traits>

namespace lg::detail {

// Compare submitted commands, never texture contents. Retain only the image
// revisions, since images are mutable and an old surface may still be in use by the host.
class FrameHistory {
    DrawList previous_;
    std::vector<uint64_t> revisions_;
    bool valid_ = false;

    template<class T>
    static bool sameCommands(const std::vector<T>& a, const std::vector<T>& b) {
        static_assert(std::is_trivially_copyable_v<T>);
        return a.size() == b.size() &&
               (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(T)) == 0);
    }

    // The pointer only contributes to the shaders' hover and press terms.
    // A shared pointer position otherwise makes every resting control dirty.
    static bool sameGlass(std::span<const GlassCmdGPU> a, std::span<const GlassCmdGPU> b) {
        if (a.size() != b.size()) return false;
        if (a.empty() || std::memcmp(a.data(), b.data(), a.size_bytes()) == 0) return true;
        constexpr size_t before = offsetof(GlassCmdGPU, pointerX);
        constexpr size_t after = offsetof(GlassCmdGPU, hoverAmount);
        for (size_t i = 0; i < a.size(); ++i) {
            const auto& x = a[i];
            const auto& y = b[i];
            const auto* xb = reinterpret_cast<const unsigned char*>(&x);
            const auto* yb = reinterpret_cast<const unsigned char*>(&y);
            if (std::memcmp(xb, yb, before) || std::memcmp(xb + after, yb + after, sizeof(x) - after))
                return false;
            if (x.pointerX == y.pointerX && x.pointerY == y.pointerY) continue;
#if defined(__EMSCRIPTEN__)
            if (x.lightHover != 0 || x.lightPress != 0) return false;
#endif
            if (x.hoverAmount != 0 || x.pressAmount != 0 || x.contactExposure != 0 ||
                !std::isfinite(x.pointerX) || !std::isfinite(x.pointerY) ||
                !std::isfinite(y.pointerX) || !std::isfinite(y.pointerY)) return false;
        }
        return true;
    }

    static BackdropUniforms uniforms(const DrawList& list) {
        auto u = list.backdrop;
        // Both shader backends return before reading time for static backdrops.
        // The two animated wallpapers must keep receiving every tick.
        if (u.style <= 1 || u.style == uint32_t(BackdropStyle::BehindWindowBlur)) u.time = 0;
        return u;
    }

public:
    void invalidate() { valid_ = false; }
    bool valid() const { return valid_; }

    // Filter both lists in submission order. An overlay upload or a new
    // foreground image cannot change the texture below main glass.
    bool matchesBase(const DrawList& list, ImageLayer through = ImageLayer::Overlay) const {
        if (!valid_) return false;
        // A moving tab's ink mask belongs to the overlay. It cannot affect
        // an untinted photograph or labels on lower layers.
        if (previous_.textTints != list.textTints &&
            (through == ImageLayer::Overlay || std::any_of(list.texts.begin(), list.texts.end(),
                [through](const auto& text) { return text.tint && text.tier <= int(through); }))) return false;
        const auto u = uniforms(list);
        if (std::memcmp(&previous_.backdrop, &u, sizeof(u)) ||
            std::memcmp(&previous_.ambientRimTint, &list.ambientRimTint, sizeof(Vec4)) ||
            !sameCommands(previous_.toolbarReflections, list.toolbarReflections) ||
            !sameCommands(previous_.backdropRects, list.backdropRects)) return false;
        size_t i = 0;
        auto skip = [&] {
            while (i < revisions_.size() && previous_.images[i].style.layer > through) ++i;
        };
        for (const auto& a : list.images) {
            if (a.style.layer > through) continue;
            skip();
            if (i == revisions_.size()) return false;
            const auto& b = previous_.images[i];
            if (a.image.revision() != revisions_[i] || a.frame != b.frame || a.style != b.style ||
                a.afterRects != b.afterRects || a.inactive != b.inactive || a.dark != b.dark) return false;
            ++i;
        }
        skip();
        return i == revisions_.size();
    }

    bool matchesInput(const DrawList& list, GlassInput input, GlassSlice last = {}) const {
        if (input == GlassInput::None) return false;
        if (previous_.underlayPunchoutRect != list.underlayPunchoutRect) return false;
        if (input == GlassInput::Composite) {
            if (list.underlayPunchoutRect.w > 0.f && list.underlayPunchoutRect.h > 0.f) return false;
            if (last.tier == GlassSlice::None) return false;
            // All glass outside the final slice must match, even when groups resort.
            auto sameOutside = [&](GlassSlice::Tier tier, std::span<const GlassCmdGPU> a,
                                   std::span<const GlassCmdGPU> b) {
                if (last.tier != tier) return sameGlass(a, b);
                if (a.size() != b.size() || last.first > a.size() || last.count > a.size() - last.first)
                    return false;
                const auto end = last.first + last.count;
                return sameGlass(a.first(last.first), b.first(last.first)) &&
                       sameGlass(a.subspan(end), b.subspan(end));
            };
            if (!sameOutside(GlassSlice::Main, previous_.glassMain, list.glassMain) ||
                !sameOutside(GlassSlice::Chrome, previous_.glassChrome, list.glassChrome) ||
                !sameOutside(GlassSlice::Overlay, previous_.glassOverlay, list.glassOverlay) ||
                !sameOutside(GlassSlice::Lens, previous_.glassTopLens, list.glassTopLens)) return false;
            // A final main or chrome slice still has all of its foreground
            // ahead of it. Overlay and lens passes can have sorted UI below.
            if (last.tier == GlassSlice::Main) input = GlassInput::Backdrop;
            else if (last.tier == GlassSlice::Chrome) input = GlassInput::Main;
            else return matchesBase(list) && previous_.overlayStarts == list.overlayStarts &&
                        sameCommands(previous_.uiMainRects, list.uiMainRects) &&
                        sameCommands(previous_.uiOverlayRects, list.uiOverlayRects) &&
                        previous_.texts == list.texts;
        }
        if (!matchesBase(list, input == GlassInput::Main ? ImageLayer::Main : ImageLayer::Backdrop))
            return false;
        if (input == GlassInput::Main && !sameCommands(previous_.uiMainRects, list.uiMainRects)) return false;
        // A changing foreground caption must not invalidate the backdrop.
        const int lastTier = input == GlassInput::Main ? 1 : 0;
        auto below = [lastTier](const auto& t) { return t.tier <= lastTier; };
        auto old = previous_.texts.begin();
        for (const auto& text : list.texts) {
            if (!below(text)) continue;
            old = std::find_if(old, previous_.texts.end(), below);
            if (old == previous_.texts.end() || *old++ != text) return false;
        }
        return std::none_of(old, previous_.texts.end(), below);
    }

    bool matchesMainLayer(const DrawList& list) const {
        return sameGlass(previous_.glassMain, list.glassMain) && matchesInput(list, GlassInput::Main);
    }

    bool matches(const DrawList& list) const {
        return previous_.underlayPunchoutRect == list.underlayPunchoutRect &&
               matchesBase(list) &&
               sameGlass(previous_.glassMain, list.glassMain) &&
               sameCommands(previous_.uiMainRects, list.uiMainRects) &&
               sameGlass(previous_.glassChrome, list.glassChrome) &&
               sameGlass(previous_.glassOverlay, list.glassOverlay) &&
               sameCommands(previous_.uiOverlayRects, list.uiOverlayRects) &&
               sameGlass(previous_.glassTopLens, list.glassTopLens) &&
               previous_.overlayStarts == list.overlayStarts && previous_.texts == list.texts;
    }

    void remember(const DrawList& list) {
        previous_ = list;
        previous_.backdrop = uniforms(list);
        previous_.popupTarget = nullptr;
        revisions_.resize(list.images.size());
        for (size_t i = 0; i < list.images.size(); ++i) {
            revisions_[i] = list.images[i].image.revision();
            previous_.images[i].image = {};
        }
        valid_ = true;
    }
};

// The renderer already owns the input and blur textures. Only remember what
// they contain. Explicit submissions, invalidations and failed frames cannot
// authorize reuse. A moving lens can reuse a larger region from an earlier tick.
struct GlassInputCache {
    GlassInput source = GlassInput::None;
    BlurRegion coverage{1, 1, 0, 0, false};
    bool popover = false;
    bool ready = false;
    struct FrostKey {
        Vec4 clip, bounds;
        float width, height, mix;
        bool operator==(const FrostKey&) const = default;
    };
    std::optional<FrostKey> horizontal;

    bool begin(GlassInput input, bool allowReuse) {
        const bool reuse = allowReuse && source == input && input != GlassInput::None;
        source = input;
        if (!reuse) {
            coverage = {1, 1, 0, 0, false};
            horizontal.reset();
        }
        return reuse;
    }

    // Only the single-toolbar case has a dedicated, unchanged scratch
    // texture. Tint, transparency and pointer state do not enter this pass.
    bool needsHorizontal(std::span<const GlassCmdGPU> commands) {
        if (source != GlassInput::Backdrop || commands.size() != 1) {
            horizontal.reset();
            return true;
        }
        const auto& g = commands.front();
        const auto b = rasterBounds(g);
        const FrostKey key{g.clipRect, {b.x0, b.y0, b.x1, b.y1}, g.viewportW, g.viewportH, g.blurMix};
        if (horizontal && *horizontal == key) return false;
        horizontal = key;
        return true;
    }

    bool needsBlur(BlurRegion requested, bool panel) {
        if (requested.empty()) return false;
        if (source == GlassInput::None) return true;
        if (coverage.covers(requested) &&
            (!requested.deep || (coverage.deep && panel == popover))) return false;
        coverage = requested;
        popover = panel;
        return true;
    }
};

} // namespace lg::detail
