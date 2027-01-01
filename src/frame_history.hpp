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
    static bool sameCommands(std::span<const T> a, std::span<const T> b) {
        static_assert(std::is_trivially_copyable_v<T>);
        return a.size() == b.size() &&
               (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(T)) == 0);
    }
    template<class T>
    static bool sameCommands(const std::vector<T>& a, const std::vector<T>& b) {
        return sameCommands(std::span<const T>(a), std::span<const T>(b));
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

    // Reuse the input of the final overlay or lens pass even when rectangles,
    // images, texts, or tint masks belonging to that pass (or later UI-only
    // passes) changed. Compare only passes strictly before the final glass pass.
    template<class OverlayPassT, class MakePasses>
    bool matchesCompositeInput(const DrawList& list, const std::vector<OverlayPassT>& currentPasses,
                               MakePasses makePasses, size_t& outLastIdx) const {
        if (!valid_ || previous_.underlayPunchoutRect != list.underlayPunchoutRect) return false;
        if (list.underlayPunchoutRect.w > 0.f && list.underlayPunchoutRect.h > 0.f) return false;
        if (!matchesInput(list, GlassInput::Main) ||
            !sameGlass(previous_.glassMain, list.glassMain) ||
            !sameGlass(previous_.glassChrome, list.glassChrome)) return false;
        const auto prevPasses = makePasses(previous_);
        auto findLastGlass = [](const auto& passes) -> size_t {
            for (size_t i = passes.size(); i > 0; --i)
                if (!passes[i - 1].glass.empty()) return i - 1;
            return passes.size();
        };
        const size_t prevLast = findLastGlass(prevPasses);
        const size_t currLast = findLastGlass(currentPasses);
        if (prevLast >= prevPasses.size() || currLast >= currentPasses.size() || prevLast != currLast)
            return false;
        auto sameOverlayTexts = [&](std::span<const DrawList::TextCall> a,
                                    std::span<const DrawList::TextCall> b) {
            auto isOverlay = [](const auto& t) { return t.tier == 2; };
            auto ia = a.begin();
            for (const auto& tb : b) {
                if (!isOverlay(tb)) continue;
                ia = std::find_if(ia, a.end(), isOverlay);
                if (ia == a.end() || *ia != tb) return false;
                if (tb.tint > 0) {
                    if (tb.tint > previous_.textTints.size() || tb.tint > list.textTints.size())
                        return false;
                    if (previous_.textTints[tb.tint - 1] != list.textTints[tb.tint - 1])
                        return false;
                }
                ++ia;
            }
            return std::none_of(ia, a.end(), isOverlay);
        };
        auto sameOverlayImages = [&](const OverlayPassT& a, const OverlayPassT& b) {
            auto isOverlay = [](const auto& im) { return im.style.layer == ImageLayer::Overlay; };
            auto ia = a.images.begin();
            for (const auto& imb : b.images) {
                if (!isOverlay(imb)) continue;
                ia = std::find_if(ia, a.images.end(), isOverlay);
                if (ia == a.images.end()) return false;
                const size_t idx = size_t(&(*ia) - previous_.images.data());
                const size_t relA = ia->afterRects > a.rectOffset ? ia->afterRects - a.rectOffset : 0;
                const size_t relB = imb.afterRects > b.rectOffset ? imb.afterRects - b.rectOffset : 0;
                if (idx >= revisions_.size() || imb.image.revision() != revisions_[idx] ||
                    ia->frame != imb.frame || ia->style != imb.style ||
                    relA != relB || ia->inactive != imb.inactive || ia->dark != imb.dark)
                    return false;
                ++ia;
            }
            return std::none_of(ia, a.images.end(), isOverlay);
        };
        for (size_t k = 0; k < currLast; ++k) {
            const auto& pa = prevPasses[k];
            const auto& pb = currentPasses[k];
            if (!sameGlass(pa.glass, pb.glass) ||
                !sameCommands(pa.rects, pb.rects) ||
                !sameOverlayImages(pa, pb) ||
                !sameOverlayTexts(pa.texts, pb.texts))
                return false;
        }
        outLastIdx = currLast;
        return true;
    }

    static Rect clippedRectBounds(const UIRectCmdGPU& u) {
        const float pad = std::max({u.shadowBlur * 2.1f + std::fabs(u.shadowOffsetY) + 6.f,
                                    u.borderWidth + 5.f, 6.f});
        float x0 = u.x - pad, y0 = u.y - pad, x1 = u.x + u.w + pad, y1 = u.y + u.h + pad;
        if (u.clipRect.z > 0.f && u.clipRect.w > 0.f) {
            x0 = std::max(x0, u.clipRect.x);
            y0 = std::max(y0, u.clipRect.y);
            x1 = std::min(x1, u.clipRect.x + u.clipRect.z);
            y1 = std::min(y1, u.clipRect.y + u.clipRect.w);
        }
        return x1 > x0 && y1 > y0 ? Rect{x0, y0, x1 - x0, y1 - y0} : Rect{};
    }

    static Rect clippedGlassBounds(const GlassCmdGPU& g) {
        auto b = rasterBounds(g);
        if (g.clipRect.z > 0.f && g.clipRect.w > 0.f) {
            b.x0 = std::max(b.x0, g.clipRect.x);
            b.y0 = std::max(b.y0, g.clipRect.y);
            b.x1 = std::min(b.x1, g.clipRect.x + g.clipRect.z);
            b.y1 = std::min(b.y1, g.clipRect.y + g.clipRect.w);
        }
        return b.x1 > b.x0 && b.y1 > b.y0 ? Rect{b.x0, b.y0, b.x1 - b.x0, b.y1 - b.y0} : Rect{};
    }

    static void includeRect(float& x0, float& y0, float& x1, float& y1, const Rect& r) {
        if (r.w <= 0.f || r.h <= 0.f) return;
        x0 = std::min(x0, r.x);
        y0 = std::min(y0, r.y);
        x1 = std::max(x1, r.x + r.w);
        y1 = std::max(y1, r.y + r.h);
    }

    // Compute a dirty rectangle covering changes in glassMain, uiMainRects,
    // and Main images when Backdrop and tier-1 texts are unchanged.
    bool mainDirtyBounds(const DrawList& list, Rect& outDirty) const {
        if (!valid_ || previous_.glassMain.size() != list.glassMain.size()) return false;
        // Fall back to full redraw if any tier-1 text or tint changed.
        if (previous_.textTints != list.textTints &&
            std::any_of(list.texts.begin(), list.texts.end(),
                        [](const auto& t) { return t.tier == 1 && t.tint; })) return false;
        {
            auto isMain = [](const auto& t) { return t.tier == 1; };
            auto old = previous_.texts.begin();
            for (const auto& t : list.texts) {
                if (!isMain(t)) continue;
                old = std::find_if(old, previous_.texts.end(), isMain);
                if (old == previous_.texts.end() || *old++ != t) return false;
            }
            if (std::any_of(old, previous_.texts.end(), isMain)) return false;
        }
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        for (size_t i = 0; i < list.glassMain.size(); ++i) {
            if (!sameGlass(std::span(&previous_.glassMain[i], 1), std::span(&list.glassMain[i], 1))) {
                includeRect(x0, y0, x1, y1, clippedGlassBounds(previous_.glassMain[i]));
                includeRect(x0, y0, x1, y1, clippedGlassBounds(list.glassMain[i]));
            }
        }
        const size_t minR = std::min(previous_.uiMainRects.size(), list.uiMainRects.size());
        for (size_t i = 0; i < minR; ++i) {
            if (std::memcmp(&previous_.uiMainRects[i], &list.uiMainRects[i], sizeof(UIRectCmdGPU)) != 0) {
                includeRect(x0, y0, x1, y1, clippedRectBounds(previous_.uiMainRects[i]));
                includeRect(x0, y0, x1, y1, clippedRectBounds(list.uiMainRects[i]));
            }
        }
        for (size_t i = minR; i < previous_.uiMainRects.size(); ++i)
            includeRect(x0, y0, x1, y1, clippedRectBounds(previous_.uiMainRects[i]));
        for (size_t i = minR; i < list.uiMainRects.size(); ++i)
            includeRect(x0, y0, x1, y1, clippedRectBounds(list.uiMainRects[i]));
        // Main images.
        auto isMainImg = [](const auto& im) { return im.style.layer == ImageLayer::Main; };
        auto oldIm = previous_.images.begin();
        for (const auto& im : list.images) {
            if (!isMainImg(im)) continue;
            oldIm = std::find_if(oldIm, previous_.images.end(), isMainImg);
            if (oldIm == previous_.images.end()) {
                includeRect(x0, y0, x1, y1, im.frame);
            } else {
                const size_t idx = size_t(&(*oldIm) - previous_.images.data());
                if (idx >= revisions_.size() || im.image.revision() != revisions_[idx] ||
                    im.frame != oldIm->frame || im.style != oldIm->style ||
                    im.afterRects != oldIm->afterRects || im.inactive != oldIm->inactive || im.dark != oldIm->dark) {
                    includeRect(x0, y0, x1, y1, oldIm->frame);
                    includeRect(x0, y0, x1, y1, im.frame);
                }
                ++oldIm;
            }
        }
        for (; oldIm != previous_.images.end(); ++oldIm)
            if (isMainImg(*oldIm)) includeRect(x0, y0, x1, y1, oldIm->frame);

        if (x1 <= x0 || y1 <= y0) return false;
        const float vpW = list.backdrop.viewportW, vpH = list.backdrop.viewportH;
        x0 = std::clamp(x0, 0.f, vpW);
        y0 = std::clamp(y0, 0.f, vpH);
        x1 = std::clamp(x1, 0.f, vpW);
        y1 = std::clamp(y1, 0.f, vpH);
        if (x1 <= x0 || y1 <= y0) return false;
        if ((x1 - x0) * (y1 - y0) >= 0.55f * vpW * vpH) return false;
        outDirty = {x0, y0, x1 - x0, y1 - y0};
        return true;
    }

    // Compute a dirty rectangle covering changes in currentPasses[lastIdx..end]
    // for HDR finalRT partial updates when resuming from a retained base.
    template<class OverlayPassT, class MakePasses>
    bool lastOverlayDirtyBounds(const DrawList& list, const std::vector<OverlayPassT>& currentPasses,
                                MakePasses makePasses, size_t lastIdx, Rect& outDirty) const {
        if (!valid_) return false;
        const auto prevPasses = makePasses(previous_);
        if (lastIdx >= prevPasses.size() || lastIdx >= currentPasses.size()) return false;
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        const size_t n = std::max(prevPasses.size(), currentPasses.size());
        for (size_t k = lastIdx; k < n; ++k) {
            const bool hasA = k < prevPasses.size();
            const bool hasB = k < currentPasses.size();
            if (!hasA || !hasB) return false;
            const auto& pa = prevPasses[k];
            const auto& pb = currentPasses[k];
            // Compare tier-2 texts; if any changed, fall back unless inside changed glass.
            auto isOv = [](const auto& t) { return t.tier == 2; };
            auto ia = pa.texts.begin();
            bool textChanged = false;
            for (const auto& tb : pb.texts) {
                if (!isOv(tb)) continue;
                ia = std::find_if(ia, pa.texts.end(), isOv);
                if (ia == pa.texts.end() || *ia != tb) { textChanged = true; break; }
                if (tb.tint > 0 && (tb.tint > previous_.textTints.size() || tb.tint > list.textTints.size() ||
                    previous_.textTints[tb.tint - 1] != list.textTints[tb.tint - 1])) {
                    textChanged = true; break;
                }
                ++ia;
            }
            if (!textChanged && std::any_of(ia, pa.texts.end(), isOv)) textChanged = true;
            if (textChanged) {
                if (pa.glass.empty() && pb.glass.empty()) return false;
                for (const auto& g : pa.glass) includeRect(x0, y0, x1, y1, clippedGlassBounds(g));
                for (const auto& g : pb.glass) includeRect(x0, y0, x1, y1, clippedGlassBounds(g));
            }
            // Glass
            if (pa.glass.size() != pb.glass.size()) {
                for (const auto& g : pa.glass) includeRect(x0, y0, x1, y1, clippedGlassBounds(g));
                for (const auto& g : pb.glass) includeRect(x0, y0, x1, y1, clippedGlassBounds(g));
            } else {
                for (size_t i = 0; i < pa.glass.size(); ++i) {
                    if (!sameGlass(std::span(&pa.glass[i], 1), std::span(&pb.glass[i], 1))) {
                        includeRect(x0, y0, x1, y1, clippedGlassBounds(pa.glass[i]));
                        includeRect(x0, y0, x1, y1, clippedGlassBounds(pb.glass[i]));
                    }
                }
            }
            // Rects
            const size_t minR = std::min(pa.rects.size(), pb.rects.size());
            for (size_t i = 0; i < minR; ++i) {
                if (std::memcmp(&pa.rects[i], &pb.rects[i], sizeof(UIRectCmdGPU)) != 0) {
                    includeRect(x0, y0, x1, y1, clippedRectBounds(pa.rects[i]));
                    includeRect(x0, y0, x1, y1, clippedRectBounds(pb.rects[i]));
                }
            }
            for (size_t i = minR; i < pa.rects.size(); ++i) includeRect(x0, y0, x1, y1, clippedRectBounds(pa.rects[i]));
            for (size_t i = minR; i < pb.rects.size(); ++i) includeRect(x0, y0, x1, y1, clippedRectBounds(pb.rects[i]));
            // Images
            auto isOvIm = [](const auto& im) { return im.style.layer == ImageLayer::Overlay; };
            auto ima = pa.images.begin();
            for (const auto& imb : pb.images) {
                if (!isOvIm(imb)) continue;
                ima = std::find_if(ima, pa.images.end(), isOvIm);
                if (ima == pa.images.end()) includeRect(x0, y0, x1, y1, imb.frame);
                else {
                    const size_t idx = size_t(&(*ima) - previous_.images.data());
                    const size_t relA = ima->afterRects > pa.rectOffset ? ima->afterRects - pa.rectOffset : 0;
                    const size_t relB = imb.afterRects > pb.rectOffset ? imb.afterRects - pb.rectOffset : 0;
                    if (idx >= revisions_.size() || imb.image.revision() != revisions_[idx] ||
                        ima->frame != imb.frame || ima->style != imb.style ||
                        relA != relB || ima->inactive != imb.inactive || ima->dark != imb.dark) {
                        includeRect(x0, y0, x1, y1, ima->frame);
                        includeRect(x0, y0, x1, y1, imb.frame);
                    }
                    ++ima;
                }
            }
            for (; ima != pa.images.end(); ++ima)
                if (isOvIm(*ima)) includeRect(x0, y0, x1, y1, ima->frame);
        }
        if (x1 <= x0 || y1 <= y0) return false;
        const float vpW = list.backdrop.viewportW, vpH = list.backdrop.viewportH;
        x0 = std::clamp(x0, 0.f, vpW);
        y0 = std::clamp(y0, 0.f, vpH);
        x1 = std::clamp(x1, 0.f, vpW);
        y1 = std::clamp(y1, 0.f, vpH);
        if (x1 <= x0 || y1 <= y0) return false;
        if ((x1 - x0) * (y1 - y0) >= 0.55f * vpW * vpH) return false;
        outDirty = {x0, y0, x1 - x0, y1 - y0};
        return true;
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
