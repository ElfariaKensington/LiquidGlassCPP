#include "frame_history.hpp"
#include "image_renderer.inl"
#include <cassert>

using namespace lg;
using namespace lg::detail;

static GlassCmdGPU pill(float x, float y) {
    GlassCmdGPU g{};
    g.viewportW = 1280;
    g.viewportH = 800;
    g.shapes[0] = {x, y, 50, 18, 18, 1, 1, 1};
    g.shapeCount = 1;
    g.blurMix = .36f;
    g.refractionAmount = 18;
    g.refractionHeight = 9;
    return g;
}

static void composition() {
    DrawList list;
    auto trace = [&](GlassInput expected, bool reuse = false) {
        std::string order;
        compositeScene(list, [&](bool last, GlassInput input) {
            assert(input == expected);
            order += last ? 'B' : 'b';
            return reuse;
        }, [&](const auto& layer, const ToolbarFrost* frost, bool panel, bool last) {
            assert(!layer.empty() || (frost && !frost->horizontal.empty()));
            if (panel) order += 'p';
            order += last ? 'G' : 'g';
        }, [&](auto, auto, auto, ImageLayer level, int, size_t) {
            order += level == ImageLayer::Main ? 'm' : 'o';
        });
        return order;
    };

    list.uiOverlayRects.push_back({});
    assert(trace(GlassInput::None) == "Bmo");
    list.glassMain = {pill(100, 50), pill(202, 50)};
    assert(trace(GlassInput::Backdrop) == "bGmo");
    list.glassMain.back().shapes[0].cx -= .25f;
    list.glassMain.back().shapes[0].scale = .5f;
    assert(trace(GlassInput::None) == "bgGmo"); // Shrinking still reserves the resting extent.
    list.glassMain.clear();
    list.glassChrome.push_back(pill(100, 50));
    assert(trace(GlassInput::Main) == "bmGo");
    assert(trace(GlassInput::Main, true) == "bGo");
    list.glassChrome.clear();
    list.beginOverlayGroup(DrawList::OverlayLayer::Popover);
    list.glassOverlay.push_back(pill(220, 180));
    list.glassOverlay.back().menuSurface = 1;
    assert(trace(GlassInput::None) == "bmopG"); // Overlay UI is below the panel.
    assert(list.glassOverlay.back().menuSurface == 1);
    list.glassTopLens.push_back(pill(220, 180));
    assert(trace(GlassInput::None) == "bmogpG");

    list.clear();
    auto toolbar = pill(180, 60);
    toolbar.toolbarSurface = 1;
    toolbar.refractionAmount = toolbar.refractionHeight = toolbar.shapes[0].radius = 0;
    list.glassMain.push_back(toolbar);
    assert(trace(GlassInput::Backdrop) == "bGm");
}

static void checkKernel(int w, int h, float scale, bool panel, bool use32) {
    const BlurPlan plan(w, h, scale, {.22f, .03f, .41f, .23f, true}, panel, use32);
    const auto steps = plan.steps();
    assert(steps.size() == (panel ? (scale >= 1.5f ? 8 : 6) : (use32 ? 11 : 9)));
    assert(steps.front().src == BlurPlan::Source && steps.back().dst == BlurPlan::QuarterB);
    for (size_t i = 0; i < steps.size(); ++i) {
        const auto& p = steps[i];
        int width = std::max(1, w / BlurPlan::divisor(p.dst));
        int height = std::max(1, h / BlurPlan::divisor(p.dst));
        assert(0 <= p.x0 && p.x0 < p.x1 && p.x1 <= width);
        assert(0 <= p.y0 && p.y0 < p.y1 && p.y1 <= height);
        if (!i) continue;
        const auto& prev = steps[i-1];
        assert(prev.dst == p.src && p.src != p.dst);
        // Extremal Kawase taps on the first/last output pixel, including
        // both texels of the bilinear footprint, must be in the prior pass.
        auto checkAxis = [&](int lo, int hi, int size, int srcLo, int srcHi, int srcSize) {
            float reach = p.offset * (p.up ? 2.f : 1.f);
            float left = (lo + .5f) * srcSize / size - .5f - reach;
            float right = (hi - .5f) * srcSize / size - .5f + reach;
            assert(std::max(0, int(std::floor(left))) >= srcLo);
            assert(std::min(srcSize - 1, int(std::ceil(right))) < srcHi);
        };
        checkAxis(p.x0, p.x1, width, prev.x0, prev.x1, std::max(1, w / BlurPlan::divisor(p.src)));
        checkAxis(p.y0, p.y1, height, prev.y0, prev.y1, std::max(1, h / BlurPlan::divisor(p.src)));
    }
}

static void blur() {
    for (bool use32 : {false, true}) for (bool panel : {false, true}) {
        checkKernel(3, 2, 1, panel, use32);
        checkKernel(921, 665, 1.25f, panel, use32);
        checkKernel(2560, 1600, 2, panel, use32);
        checkKernel(4077, 2093, 2.25f, panel, use32);
    }
    auto g = pill(100, 52);
    auto region = [&] { return BlurRegion::forLayer({&g, 1}, 2560, 1600, 2); };
    const BlurPlan small(2560, 1600, 2, region(), false, true);
    assert(small.count == 2 && small.steps().front().y1 < 160);
    g.clipRect = {800, 200, 20, 20};
    assert(region().empty());
    g.clipRect = {};
    g.blurMix = 0;
    assert(region().empty());
    g.pressAmount = .6f;
    assert(!region().empty()); // The light press reads backdrop luminance.
    g.darkMode = 1;
    assert(region().empty());
    g.blurMix = .9f;
    assert(region().deep && !region().empty());
}

static void separatedControls() {
    for (bool vertical : {false, true}) {
        std::array controls{pill(68, 30), vertical ? pill(68, 753) : pill(1212, 30)};
        auto region = BlurRegion::forLayer(controls, 2560, 1600, 2);
        assert(region.alongY == vertical && region.gap.start < region.gap.end);
        assert(region.covers(region));
        for (const auto& g : controls)
            assert(region.covers(BlurRegion::forLayer({&g, 1}, 2560, 1600, 2)));
        const auto center = vertical ? pill(68, 400) : pill(640, 30);
        auto middle = BlurRegion::forLayer({&center, 1}, 2560, 1600, 2);
        assert(!region.covers(middle));

        // A newly visible control in the untouched interval needs fresh pixels.
        GlassInputCache cache;
        assert(!cache.begin(GlassInput::Backdrop, false));
        assert(cache.needsBlur(region, false));
        assert(cache.begin(GlassInput::Backdrop, true));
        assert(cache.needsBlur(middle, false));

        const BlurPlan plan(2560, 1600, 2, region, false, true);
        const auto steps = plan.steps();
        assert(steps.size() == 2);
        for (const auto& p : steps) {
            int draws = 0;
            p.drawRegions([&](int x0, int y0, int x1, int y1) {
                assert(x1 > x0 && y1 > y0);
                assert(vertical ? (y1 <= p.gapStart || y0 >= p.gapEnd)
                                : (x1 <= p.gapStart || x0 >= p.gapEnd));
                ++draws;
            });
            assert(draws == 2);
        }
        assert(steps[0].gapStart >= steps[1].gapStart + 3);
        assert(steps[0].gapEnd <= steps[1].gapEnd - 3);
    }
}

static void reuse() {
    FrameHistory history;
    DrawList list;
    list.glassMain.push_back(pill(120, 48));
    list.texts.push_back({.text="Base", .tier=0});
    list.texts.push_back({.text="Caption", .tier=1});
    const uint8_t rgba[]{80, 140, 12, 255};
    auto image = Image::fromPixels(1, 1, rgba);
    list.drawImage(image, {20, 25, 50, 40}, {.layer=ImageLayer::Backdrop});
    history.remember(list);
    list.glassMain.front().pressAmount = 1;
    list.texts.back().text = "Press";
    assert(!history.matches(list));
    assert(history.matchesInput(list, GlassInput::Backdrop));
    assert(!history.matchesInput(list, GlassInput::Main));
    list.texts.front().text = "Changed";
    assert(!history.matchesInput(list, GlassInput::Backdrop));
    history.remember(list);
    assert(image.update(rgba) && !history.matchesInput(list, GlassInput::Backdrop));
    history.remember(list);
    list.backdrop.scrollY += .25f;
    assert(!history.matchesInput(list, GlassInput::Backdrop));
    history.remember(list);
    history.invalidate();
    assert(!history.matchesInput(list, GlassInput::Backdrop));

    GlassInputCache cache;
    BlurRegion full, small{.1f, .1f, .2f, .4f, false};
    assert(!cache.begin(GlassInput::Main, false));
    assert(cache.needsBlur(full, false));
    assert(cache.begin(GlassInput::Main, true));
    assert(!cache.needsBlur(small, false));
    assert(cache.needsBlur(full, true)); // Popover has a different deep kernel.
    assert(!cache.begin(GlassInput::Backdrop, true));
    assert(cache.needsBlur(small, false));
    assert(cache.needsBlur(full, false));
    assert(!cache.begin(GlassInput::Backdrop, false));
    assert(cache.needsBlur(full, false));

    auto horizontal = pill(90, 40);
    horizontal.refractionHeight = -2.f;
    assert(cache.needsHorizontal({&horizontal, 1}));
    assert(cache.begin(GlassInput::Backdrop, true));
    horizontal.pointerX += 20.f;
    horizontal.fillColor.w = .65f;
    assert(!cache.needsHorizontal({&horizontal, 1}));
    horizontal.blurMix += .01f;
    assert(cache.needsHorizontal({&horizontal, 1}));
    horizontal.clipRect = {20, 0, 100, 80};
    assert(cache.needsHorizontal({&horizontal, 1}));
    assert(!cache.begin(GlassInput::Backdrop, false));
    assert(cache.needsHorizontal({&horizontal, 1}));
}

static void overflow() {
    auto g = pill(40, 20);
    auto region = BlurRegion::forPopup({&g, 1}, {1300, 50, 250, 400}, 1280, 800);
    assert(!region.empty() && region.left < 1.f && region.right >= 1.f);
    assert(region.left > .9f && !region.deep);
    g.menuSurface = 1;
    region = BlurRegion::forPopup({&g, 1}, {-350, -340, 250, 230}, 1280, 800);
    assert(region.deep && !region.empty() && region.left <= 0 && region.top <= 0);
    assert(region.right > 0 && region.bottom > 0);
}

int main() {
    composition();
    blur();
    separatedControls();
    overflow();
    reuse();
}
