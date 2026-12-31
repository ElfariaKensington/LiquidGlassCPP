#include "behind_window_tint.hpp"
#include "elements.hpp"
#include "frame_history.hpp"
#include "platform.hpp"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <vector>

namespace {
using namespace lg;

void check(bool ok, const char* msg) {
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", msg);
        std::abort();
    }
}

void testRegionAndSampling() {
    // 1) Top-left origin (Windows / X11): top-left quadrant of 2000x1000 screen.
    auto tl = detail::behindWindowRegionOnScreen({0.f, 0.f, 1000.f, 500.f}, {0.f, 0.f, 2000.f, 1000.f}, true);
    check(std::fabs(tl.u0 - 0.0f) < 0.001f && std::fabs(tl.u1 - 0.5f) < 0.001f &&
          std::fabs(tl.v0 - 0.0f) < 0.001f && std::fabs(tl.v1 - 0.5f) < 0.001f,
          "Top-left origin region mapping");

    // 2) Bottom-left origin (macOS Cocoa): window at top-right of 2000x1000 screen (y=500..1000 in Cocoa).
    auto tr = detail::behindWindowRegionOnScreen({1000.f, 500.f, 1000.f, 500.f}, {0.f, 0.f, 2000.f, 1000.f}, false);
    check(std::fabs(tr.u0 - 0.5f) < 0.001f && std::fabs(tr.u1 - 1.0f) < 0.001f &&
          std::fabs(tr.v0 - 0.0f) < 0.001f && std::fabs(tr.v1 - 0.5f) < 0.001f,
          "Bottom-left Cocoa origin maps upper screen to top image V");

    // 3) Split wallpaper: vivid crimson on left half, vivid cobalt blue on right half.
    constexpr int W = 64, H = 36;
    std::vector<uint8_t> rgba(size_t(W * H * 4), 255);
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            size_t i = size_t(y * W + x) * 4u;
            if (x < W / 2) {
                rgba[i + 0] = 230; rgba[i + 1] = 45; rgba[i + 2] = 90; rgba[i + 3] = 255;
            } else {
                rgba[i + 0] = 35; rgba[i + 1] = 115; rgba[i + 2] = 245; rgba[i + 3] = 255;
            }
        }
    }
    Vec4 leftTint = detail::sampleBehindWindowRGBA(rgba.data(), W, H, {0.0f, 0.0f, 0.45f, 1.0f}, true);
    Vec4 rightTint = detail::sampleBehindWindowRGBA(rgba.data(), W, H, {0.55f, 0.0f, 1.0f, 1.0f}, true);
    check(leftTint.x > 0.80f && leftTint.z < 0.45f && leftTint.w >= 0.60f,
          "Left wallpaper half yields vivid warm crimson tint");
    check(rightTint.z > 0.85f && rightTint.x < 0.25f && rightTint.w >= 0.60f,
          "Right wallpaper half yields vivid cobalt blue tint");

    // 4) Chromatic wallpapers get stronger automatic rim strength than neutral dark gray.
    float vivid = detail::computeAmbientRimStrength(0.20f, 0.50f, 0.96f);
    float neutralDark = detail::computeAmbientRimStrength(0.12f, 0.12f, 0.12f);
    check(vivid > neutralDark + 0.35f && neutralDark <= 0.30f,
          "Chromatic desktop yields higher rim strength than dark neutral desktop");
}

void testPrecedenceAndState() {
    static_assert(sizeof(GlassCmdGPU) % 16 == 0, "GlassCmdGPU must remain 16-byte aligned");

    ElementContext ctx{};
    ctx.darkMode = true;
    ctx.windowActive = true;
    GlassCmdGPU glass = makeGlassCmd(ctx, {40, 40, 220, 44}, 22, GlassVariant::Regular);
    const Vec4 winTint{0.15f, 0.45f, 0.98f, 0.80f};
    const Vec4 listTint{0.95f, 0.25f, 0.55f, 0.70f};
    const Vec4 cmdTint{0.20f, 0.88f, 0.40f, 0.65f};

    // Automatic window tint applies when no list or command override is set.
    Vec4 r0 = detail::resolveGlassAmbientRimTint(glass, {}, winTint);
    check(std::fabs(r0.z - winTint.z) < 0.001f && std::fabs(r0.w - winTint.w) < 0.001f,
          "Default resolves to platform window tint");

    // Per-DrawList override takes precedence over window tint.
    Vec4 r1 = detail::resolveGlassAmbientRimTint(glass, listTint, winTint);
    check(std::fabs(r1.x - listTint.x) < 0.001f && std::fabs(r1.w - listTint.w) < 0.001f,
          "DrawList ambientRimTint overrides window tint");

    // Per-DrawList negative alpha explicitly disables reflection.
    Vec4 r2 = detail::resolveGlassAmbientRimTint(glass, {0, 0, 0, -1.f}, winTint);
    check(r2.w == 0.0f, "DrawList negative alpha opts out");

    // Per-command GlassStyleOverride takes highest precedence (including opt-out over DrawList).
    GlassStyleOverride ov;
    ov.ambientRimTint = cmdTint;
    applyGlassOverride(glass, ov);
    Vec4 r3 = detail::resolveGlassAmbientRimTint(glass, listTint, winTint);
    check(std::fabs(r3.y - cmdTint.y) < 0.001f && std::fabs(r3.w - cmdTint.w) < 0.001f,
          "Per-command ambientRimTint overrides DrawList and window tint");

    ov.ambientRimTint = Vec4{0, 0, 0, -1.f};
    applyGlassOverride(glass, ov);
    Vec4 r4 = detail::resolveGlassAmbientRimTint(glass, listTint, winTint);
    check(r4.w == 0.0f, "Per-command negative alpha opts out");

    // Non-glass flat fills (refractionHeight < 0) never receive ambient rim tint.
    GlassCmdGPU flat = makeGlassCmd(ctx, {40, 40, 220, 44}, 22, GlassVariant::Regular);
    flat.refractionHeight = -1.f;
    Vec4 r5 = detail::resolveGlassAmbientRimTint(flat, listTint, winTint);
    check(r5.w == 0.0f, "Flat non-glass fill skips ambient rim tint");

    // FrameHistory invalidates when DrawList::ambientRimTint changes.
    detail::FrameHistory history;
    DrawList dl;
    dl.backdrop.viewportW = 400; dl.backdrop.viewportH = 200;
    dl.ambientRimTint = {0.1f, 0.3f, 0.9f, 0.8f};
    history.remember(dl);
    check(history.matchesBase(dl), "FrameHistory matches unchanged ambientRimTint");
    dl.ambientRimTint = {0.9f, 0.2f, 0.4f, 0.8f};
    check(!history.matchesBase(dl), "FrameHistory detects changed ambientRimTint");
}

struct RimTestApp final : PlatformApp {
    WindowConfig cfg = [] {
        WindowConfig c{};
        c.title = "Behind-Window Rim Test";
        c.defaultWidth = 320;
        c.defaultHeight = 140;
        c.minWidth = 320;
        c.minHeight = 140;
        c.resizable = false;
        return c;
    }();
    int tintCallbacks = 0;
    Vec4 lastCallbackTint{};
    Vec4 listOverride{};
    GlassStyleOverride pillOverride{};

    const WindowConfig& windowConfig() const override { return cfg; }
    void setViewport(float, float) override {}
    void setWindowActionCallback(std::function<void(int)>) override {}
    bool isEmptyTitlebar(float, float) const override { return false; }
    void onInput(const InputEvent&) override {}
    void tick(float) override {}
    void onBehindWindowTintChanged(Vec4 t) override {
        ++tintCallbacks;
        lastCallbackTint = t;
    }
    void buildDrawList(DrawList& out, MetalRenderer&) override {
        out.clear();
        out.backdrop.style = uint32_t(BackdropStyle::PureSurface);
        out.backdrop.darkMode = 1u;
        out.backdrop.viewportW = 320;
        out.backdrop.viewportH = 140;
        out.ambientRimTint = listOverride;

        ElementContext c{};
        c.vpW = 320; c.vpH = 140;
        c.darkMode = true;
        c.windowActive = true;
        // Dark neutral interior backdrop (#101010) so in-window refraction is purely achromatic.
        out.backdropRects.push_back(makeRectCmd(c, {0, 0, 320, 140}, 0, Vec4::hex(0x101010)));

        GlassCmdGPU pill = makeGlassCmd(c, {40, 44, 240, 52}, 26, GlassVariant::ControlPill);
        pill.toolbarSurface = 1u;
        pill.fillColor = Vec4::hex(0x28282a, 0.65f);
        pill.rimHighlightAmount = 0.42f;
        pill.bleedAmount = 0.25f;
        applyGlassOverride(pill, pillOverride);
        out.glassMain.push_back(pill);
    }
};

void testGPURimReflection() {
    RimTestApp app;
    // Verify PlatformApp notification plumbing.
    detail::WindowAccess::updateBehindWindowTint(app, {0.2f, 0.5f, 0.95f, 0.8f});
    check(app.tintCallbacks == 1 && std::fabs(app.behindWindowTint().z - 0.95f) < 0.001f,
          "WindowAccess::updateBehindWindowTint delivers callback");
    detail::WindowAccess::updateBehindWindowTint(app, {0.2f, 0.5f, 0.95f, 0.8f});
    check(app.tintCallbacks == 1, "Identical behindWindowTint does not spuriously re-notify");

    const auto stamp = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    const auto tmpPath = std::filesystem::temp_directory_path() / ("lg_behind_rim_" + stamp + ".png");

    int rc = runHeadlessSession(app, 2.0f, [&](Renderer& renderer) -> int {
        auto capture = [&](const DrawList& dl, const char* label) -> Image {
            check(renderer.captureNextFrameToPNG(tmpPath.string()), label);
            check(renderer.renderImmediate(dl, true), label);
            Image img = loadImageFile(tmpPath.string());
            std::filesystem::remove(tmpPath);
            check(img && img.width() == 640 && img.height() == 280, label);
            return img;
        };
        auto renderAndRead = [&](const char* label) {
            DrawList dl;
            app.buildDrawList(dl, renderer);
            return capture(dl, label);
        };

        auto sampleRowRange = [](const Image& img, int x0, int x1, int y0, int y1) {
            double r = 0, g = 0, b = 0;
            int n = 0;
            const auto px = img.pixels();
            for (int y = y0; y <= y1; ++y) {
                for (int x = x0; x <= x1; ++x) {
                    size_t idx = (size_t(y) * size_t(img.width()) + size_t(x)) * 4u;
                    r += px[idx + 0];
                    g += px[idx + 1];
                    b += px[idx + 2];
                    ++n;
                }
            }
            return Vec4{float(r / n), float(g / n), float(b / n), 255.f};
        };

        // At 2x Retina: pill is x=[80..560], y=[88..192].
        // Top rim sits at y=88..91; flat center interior sits at y=134..146.
        renderer.setBehindWindowTint({0, 0, 0, 0});
        app.listOverride = {};
        app.pillOverride = {};
        Image base = renderAndRead("baseline render");
        Vec4 baseRim = sampleRowRange(base, 260, 380, 88, 91);
        Vec4 baseCenter = sampleRowRange(base, 260, 380, 134, 146);
        check(std::fabs(baseRim.z - baseRim.x) <= 4.0f, "Baseline rim over dark scene is achromatic");

        // 1) Vivid cobalt behind-window tint via Renderer::setBehindWindowTint
        renderer.setBehindWindowTint({0.12f, 0.44f, 1.0f, 0.88f});
        Image blue = renderAndRead("cobalt behind-window render");
        Vec4 blueRim = sampleRowRange(blue, 260, 380, 88, 91);
        Vec4 blueCenter = sampleRowRange(blue, 260, 380, 134, 146);
        check(blueRim.z - blueRim.x >= 12.0f, "Cobalt behind-window tint reflects blue on glass rim");
        check(std::fabs(blueCenter.z - blueCenter.x) <= 5.0f &&
              std::fabs(blueCenter.y - baseCenter.y) <= 5.0f,
              "Behind-window rim reflection preserves dark unwashed glass interior");

        // 2) Per-DrawList warm magenta-pink override supersedes Renderer::setBehindWindowTint
        app.listOverride = {1.0f, 0.20f, 0.58f, 0.88f};
        Image pink = renderAndRead("pink DrawList override render");
        Vec4 pinkRim = sampleRowRange(pink, 260, 380, 88, 91);
        check(pinkRim.x - pinkRim.y >= 12.0f, "DrawList ambientRimTint shifts rim to warm magenta");

        // 3) Per-command negative alpha opt-out restores neutral rim
        app.pillOverride.ambientRimTint = Vec4{0.f, 0.f, 0.f, -1.f};
        Image optOut = renderAndRead("per-command opt-out render");
        Vec4 optRim = sampleRowRange(optOut, 260, 380, 88, 91);
        check(std::fabs(optRim.x - optRim.y) <= 4.0f && std::fabs(optRim.z - optRim.x) <= 4.0f,
              "Per-command opt-out restores neutral rim");

        // Compare a blue accent 14pt above the control with the same hue
        // directly under it. Desaturating all glass would fail the second check.
        renderer.setBehindWindowTint({});
        auto glassCenter = [&](bool dark, bool under) {
            ElementContext c{};
            c.vpW = 320; c.vpH = 140;
            c.darkMode = dark;
            c.windowActive = true;
            DrawList dl;
            dl.backdrop.viewportW = c.vpW;
            dl.backdrop.viewportH = c.vpH;
            dl.backdrop.style = uint32_t(BackdropStyle::PureSurface);
            dl.backdrop.darkMode = dark;
            const auto neutral = Vec4::hex(dark ? 0x292929 : 0xffffff);
            const auto accent = Vec4::hex(dark ? 0xff3848 : 0x0088ff);
            dl.backdropRects.push_back(makeRectCmd(c, {0, 0, 320, 140}, 0, under ? accent : neutral));
            dl.backdropRects.push_back(makeRectCmd(c, {40, 4, 240, 34}, 17, accent));
            dl.glassMain.push_back(makeGlassCmd(c, {40, 52, 240, 52}, 26, GlassVariant::Regular));
            return sampleRowRange(capture(dl, "local color render"), 260, 380, 152, 160);
        };
        for (bool dark : {false, true}) {
            Vec4 nearby = glassCenter(dark, false);
            Vec4 under = glassCenter(dark, true);
            check(std::fabs(nearby.z - nearby.x) < 6.f,
                  "A separate accent must not tint the center of neutral glass");
            check((dark ? under.x - under.y : under.z - under.x) > 60.f,
                  "Glass retains the hue of the backdrop directly beneath it");
        }

        // Two glass siblings, as in a tinted action beside a round button.
        // Cross the old 2pt layer boundary in both directions and measure the
        // inside of the stationary button, clear of the moving silhouette.
        auto reflectedBlue = [&](float gap) {
            ElementContext c{};
            c.vpW = 320; c.vpH = 140;
            c.windowActive = true;
            DrawList dl;
            dl.backdrop.viewportW = c.vpW;
            dl.backdrop.viewportH = c.vpH;
            dl.backdrop.style = uint32_t(BackdropStyle::PureSurface);
            dl.backdropRects.push_back(makeRectCmd(c, {0, 0, 320, 140}, 0, Vec4::hex(0xbebebe)));
            auto action = makeGlassCmd(c, {60 - gap, 48, 160, 44}, 22, GlassVariant::Tinted);
            dl.glassMain.push_back(action);
            dl.glassMain.push_back(makeGlassCmd(c, {220, 48, 44, 44}, 22, GlassVariant::Regular));
            Vec4 patch = sampleRowRange(capture(dl, "moving glass"), 454, 462, 136, 144);
            return patch.z - patch.x;
        };
        const float far = reflectedBlue(14.f);
        float previous = reflectedBlue(2.5f);
        for (float gap : {2.25f, 2.f, 1.75f, 1.5f, 1.75f, 2.f, 2.25f, 2.5f}) {
            const float current = reflectedBlue(gap);
            check(std::fabs(current - previous) < 3.f, "Neighbor color must change continuously");
            previous = current;
        }
        check(reflectedBlue(-2.f) > far + 4.f, "Color increases smoothly as the buttons approach");
        return 0;
    });
    check(rc == 0, "Headless GPU rim reflection test completed");
}

} // namespace

int main() {
    testRegionAndSampling();
    testPrecedenceAndState();
    testGPURimReflection();
    std::printf("behind_window_rim passed\n");
    return 0;
}
