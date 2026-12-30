#include "demo_app.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace lgdemo {

lg::Vec4 jewelTintColor(int idx, bool darkMode);

void LiquidGlassDemoApp::handleGalleryMouseDown(lg::Vec2 p) {
    // 1. Tinted card native segmented tint picker
    if (cachedGalleryTintSeg_.contains(p)) {
        float sw = cachedGalleryTintSeg_.w / 4.0f;
        galleryTintIdx_ = std::clamp((int)std::floor((p.x - cachedGalleryTintSeg_.x) / sw), 0, 3);
        return;
    }

    // 2. Hero trio press feedback
    for (int i = 0; i < 3; ++i) {
        if (cachedGalleryHeroCards_[i].contains(p)) {
            pressedHeroCard_ = i;
            return;
        }
    }

    // 3. Morph strip native segmented toggles (Merge/Split, Clear/Frost)
    if (cachedGalleryMorphModeSeg_.contains(p)) {
        galleryMorphSplit_ = (p.x >= cachedGalleryMorphModeSeg_.center().x);
        return;
    }
    if (cachedGalleryMorphMatSeg_.contains(p)) {
        galleryMorphFrosted_ = (p.x >= cachedGalleryMorphMatSeg_.center().x);
        return;
    }

    // 5. Tactile quick controls switches & dispersion slider
    for (int i = 0; i < 2; ++i) {
        if (cachedGallerySwitches_[i].inset(-6.0f).contains(p)) {
            auto& sw = (i == 0) ? gallerySpecSwitch_ : galleryMotionSwitch_;
            sw.begin(p.x);
            return;
        }
    }
    if (cachedGalleryDispSlider_.inset(-8.0f, -14.0f).contains(p)) {
        galleryDispSlider_.dragging = true;
        galleryDispSlider_.value = lg::sliderValueFromX(cachedGalleryDispSlider_, p.x);
        return;
    }
    if (cachedGalleryMorphLink_.contains(p)) {
        galleryMorphLinkPressed_ = true;
        selectTab(DemoTab::Morph);
        return;
    }

    // 6. Scrolled Now Playing audio controls
    if (cachedAudioPlayBtn_.contains(p)) {
        audioPlayPressed_ = true;
        audioPlaying_ = !audioPlaying_;
        return;
    }
    if (cachedAudioScrub_.inset(-8.0f, -14.0f).contains(p)) {
        audioScrub_.dragging = true;
        audioScrub_.value = lg::sliderValueFromX(cachedAudioScrub_, p.x);
        return;
    }
}

void LiquidGlassDemoApp::drawGalleryScene(const lg::ElementContext& ctx, lg::DrawList& out, const lg::ThemeColors& tc) {
    float scrollY = scrollAnim_[(int)DemoTab::Gallery].value;
    float cw = galleryContentWidth();
    float cx = galleryContentLeft();
    float y = 74.0f - scrollY;

    // =========================================================================
    // SECTION 1: HERO EDITORIAL STAGE + CLEAR / REGULAR / TINTED TRIO
    // =========================================================================
    lg::Rect stage = {cx, y, cw, 382.0f};
    cachedGalleryStage_ = stage;
    drawEditorialArtCard(ctx, out, stage, 30.0f, 0);

    // Stage headline (drawn in Tier 1 overlay cleanly above the dark top scrim)
    lg::putTextCmd(ctx, out, "MACOS 27 OPTICAL ENGINE", stage.x + 30.0f, stage.y + 34.0f, 10.5f,
                   lg::FontWeight::Semibold, lg::Vec4::rgba(1, 1, 1, 0.72f), 0, 1);
    lg::putTextCmd(ctx, out, "Refraction, Frost & Liquid Morphing", stage.x + 30.0f, stage.y + 62.0f, 26.0f,
                   lg::FontWeight::Bold, lg::Vec4::rgba(1, 1, 1, 0.98f), 0, 1);
    lg::putTextCmd(ctx, out, "Dual-Kawase blur pyramid · continuous SDF bevels · real-time chromatic dispersion",
                   stage.x + 30.0f, stage.y + 89.0f, 12.5f, lg::FontWeight::Regular,
                   lg::Vec4::rgba(1, 1, 1, 0.76f), 0, 1);

    // Three floating hero glass cards hovering right over the high-contrast refraction ribs & poster text
    float padX = 28.0f;
    float gap = 22.0f;
    float cardW = (stage.w - padX * 2.0f - gap * 2.0f) / 3.0f;
    float cardH = 224.0f;
    float cardY = stage.y + 126.0f;
    float cardR = lg::concentricRadius(30.0f, 6.0f, 22.0f);

    struct HeroSpec {
        const char* badge;
        const char* title;
        const char* sub;
        const char* icon;
        lg::GlassVariant variant;
    };
    static constexpr HeroSpec kSpecs[3] = {
        {"01 · CRYSTAL", "Clear",   "Sharp interior · 38 pt S-curve bevel", "sf:diamond",              lg::GlassVariant::Clear},
        {"02 · FROSTED", "Regular", "Silky Kawase blur · 1.5× vibrancy",    "sf:circle.lefthalf.filled", lg::GlassVariant::Regular},
        {"03 · VIBRANT", "Tinted",  "Luminous jewel fill · specular rim",   "sf:drop.fill",            lg::GlassVariant::Tinted},
    };

    for (int i = 0; i < 3; ++i) {
        lg::Rect cr = {stage.x + padX + i * (cardW + gap), cardY, cardW, cardH};
        cachedGalleryHeroCards_[i] = cr;
        lg::Vec4 tint = (i == 2) ? jewelTintColor(galleryTintIdx_, darkMode_) : lg::Vec4{};
        lg::GlassCmdGPU g = lg::makeGlassCmd(ctx, cr, cardR, kSpecs[i].variant, tint, {},
                                             heroCardSprings_[i].hover.value,
                                             heroCardSprings_[i].press.value,
                                             0.0f, heroCardSprings_[i].scale.value);
        if (i == 0) {
            // Boost rim slightly on Clear so the sharp bevel glistens against the rich poster
            g.rimHighlightAmount = darkMode_ ? 0.42f : 0.64f;
            g.dispersion = 0.55f + galleryDispSlider_.value * 1.9f;
            g.shadowAlpha = darkMode_ ? 0.36f : 0.16f;
        } else if (i == 2) {
            g.blurMix = 0.86f;
            g.rimHighlightAmount = darkMode_ ? 0.58f : 0.78f;
        }
        out.glassMain.push_back(g);

        // Keep top & bottom clean so center 60% of each card showcases unobstructed pure optics!
        bool lightCard = (i == 1 && !darkMode_);
        lg::Vec4 primaryCol = lightCard ? lg::Vec4::rgba(0.05f, 0.07f, 0.12f, 0.90f)
                                        : lg::Vec4::rgba(1, 1, 1, 0.96f);
        lg::Vec4 secondaryCol = lightCard ? lg::Vec4::rgba(0.05f, 0.07f, 0.12f, 0.60f)
                                          : lg::Vec4::rgba(1, 1, 1, 0.78f);

        // Subtle corner icon top-left (no invented pill badges)
        lg::putTextCmd(ctx, out, kSpecs[i].icon, cr.x + 24.0f, cr.y + 26.0f, 14.0f,
                       lg::FontWeight::Semibold, primaryCol, 1, 1);

        // On Clear card, keep labels readable over crisp stripes
        if (i == 0) {
            lg::Rect cap = {cr.x + 12.0f, cr.bottom() - 62.0f, cr.w - 24.0f, 50.0f};
            out.uiMainRects.push_back(lg::makeRectCmd(ctx, cap, 16.0f, lg::Vec4::rgba(0.05f, 0.08f, 0.16f, 0.44f)));
        }

        // On Tinted card, canonical native segmented tint picker top-right
        if (i == 2) {
            cachedGalleryTintSeg_ = {cr.right() - 184.0f, cr.y + 15.0f, 168.0f, 22.0f};
            lg::ThemeColors darkTc = lg::makeThemeColors(true);
            lg::drawNativeSegmented(ctx, out, darkTc, cachedGalleryTintSeg_, {"Blue", "Pink", "Mint", "Iris"},
                                    galleryTintIdx_, galleryTintSegPos_.value);
        }

        float tx = cr.x + (i == 0 ? 24.0f : 20.0f);
        lg::putTextCmd(ctx, out, kSpecs[i].title, tx, cr.bottom() - 44.0f, 18.0f,
                       lg::FontWeight::Bold, primaryCol, 0, 1);
        lg::putTextCmd(ctx, out, kSpecs[i].sub, tx, cr.bottom() - 24.0f, 11.2f,
                       lg::FontWeight::Regular, secondaryCol, 0, 1);
    }

    // =========================================================================
    // SECTION 2: LIVE LIQUID MORPHING STRIP + TACTILE LENS CONTROLS CARD
    // =========================================================================
    float row2Y = stage.bottom() + 22.0f;
    float row2H = 248.0f;
    float leftW = std::floor(cw * 0.635f);
    float rightW = cw - leftW - 20.0f;

    // 2A. Left: Interactive SDF Liquid Morphing Ribbon
    lg::Rect morphR = {cx, row2Y, leftW, row2H};
    cachedGalleryMorph_ = morphR;
    drawEditorialArtCard(ctx, out, morphR, 28.0f, 1);

    lg::putTextCmd(ctx, out, "Liquid Morphing", morphR.x + 24.0f, morphR.y + 28.0f, 16.0f,
                   lg::FontWeight::Bold, lg::Vec4::rgba(1, 1, 1, 0.96f), 0, 1);
    lg::putTextCmd(ctx, out, "Move cursor across the ribbon to pull smooth SDF meniscus bridges",
                   morphR.x + 24.0f, morphR.y + 47.0f, 11.2f, lg::FontWeight::Regular,
                   lg::Vec4::rgba(1, 1, 1, 0.70f), 0, 1);

    // Canonical native segmented controls inside morph card (Merge/Split, Clear/Frost)
    lg::ThemeColors morphDarkTc = lg::makeThemeColors(true);
    cachedGalleryMorphModeSeg_ = {morphR.right() - 252.0f, morphR.y + 18.0f, 112.0f, 24.0f};
    cachedGalleryMorphMatSeg_  = {morphR.right() - 130.0f, morphR.y + 18.0f, 110.0f, 24.0f};
    lg::drawNativeSegmented(ctx, out, morphDarkTc, cachedGalleryMorphModeSeg_, {"Merge", "Split"},
                            galleryMorphSplit_ ? 1 : 0, galleryMorphModePos_.value);
    lg::drawNativeSegmented(ctx, out, morphDarkTc, cachedGalleryMorphMatSeg_, {"Clear", "Frost"},
                            galleryMorphFrosted_ ? 1 : 0, galleryMorphMatPos_.value);

    // 5-shape single-pass SDF liquid glass cluster with distinct sculpted droplets & concave bridges
    float mcy = morphR.y + 150.0f;
    float mcx = morphR.center().x;
    float sp = galleryMorphSpread_.value;
    float baseSep = lg::lerpf(86.0f, 138.0f, sp);
    float breath = std::sin(time_ * 1.35f) * 12.0f * (1.0f - sp * 0.45f);

    lg::Vec2 orbRest = {mcx + std::sin(time_ * 0.90f) * 112.0f, mcy + std::cos(time_ * 1.25f) * 30.0f};
    lg::Rect morphActiveZone = {morphR.x + 22.0f, morphR.y + 62.0f, morphR.w - 44.0f, morphR.h - 76.0f};
    lg::Vec2 orbGoal = morphActiveZone.contains(mouse_)
        ? lg::Vec2{lg::clampf(mouse_.x, morphR.x + 56.0f, morphR.right() - 56.0f),
                   lg::clampf(mouse_.y, morphR.y + 94.0f, morphR.bottom() - 48.0f)}
        : orbRest;
    if (!galleryMorphOrbInit_) { galleryMorphOrb_.snap(orbGoal); galleryMorphOrbInit_ = true; }
    else galleryMorphOrb_.setTarget(orbGoal);
    lg::Vec2 op = galleryMorphOrb_.value();
    float bvx = lg::clampf(galleryMorphOrb_.x.velocity * 0.00018f, -0.10f, 0.10f);
    float osx = 1.0f + std::fabs(bvx);
    float osy = 1.0f / std::sqrt(osx);

    std::vector<lg::GlassShapeGPU> shapes = {
        {mcx - baseSep * 1.62f - breath * 0.4f, mcy + 14.0f + std::sin(time_ * 1.1f) * 8.0f,  34.0f, 34.0f, 34.0f, 1.0f, 1.0f, 1.0f},
        {mcx - baseSep * 0.58f + breath * 0.3f, mcy - 12.0f - std::cos(time_ * 1.2f) * 9.0f,  42.0f, 40.0f, 40.0f, 1.0f, 1.0f, 1.0f},
        {mcx + baseSep * 0.56f - breath * 0.3f, mcy + 12.0f + std::cos(time_ * 0.9f) * 8.0f,  44.0f, 38.0f, 38.0f, 1.0f, 1.0f, 1.0f},
        {mcx + baseSep * 1.66f + breath * 0.4f, mcy - 14.0f - std::sin(time_ * 1.3f) * 7.0f,  32.0f, 32.0f, 32.0f, 1.0f, 1.0f, 1.0f},
        {op.x, op.y, 34.0f, 34.0f, 34.0f, 1.0f, osx, osy},
    };
    lg::GlassVariant mv = galleryMorphFrosted_ ? lg::GlassVariant::Regular : lg::GlassVariant::Clear;
    lg::GlassCmdGPU mCmd = lg::makeGlassCmd(ctx, {mcx - 60.0f, mcy - 40.0f, 120.0f, 80.0f}, 36.0f, mv, {},
                                            {morphR.x + 6.0f, morphR.y + 6.0f, morphR.w - 12.0f, morphR.h - 12.0f},
                                            morphActiveZone.contains(mouse_) ? 0.85f : 0.15f, 0.0f);
    mCmd.shapeCount = (uint32_t)shapes.size();
    for (size_t i = 0; i < shapes.size(); ++i) mCmd.shapes[i] = shapes[i];
    mCmd.mergeSmoothness = lg::lerpf(30.0f, 4.0f, sp);
    if (!galleryMorphFrosted_) {
        mCmd.refractionAmount = 42.0f;
        mCmd.refractionHeight = 19.0f;
        mCmd.rimHighlightAmount = 0.72f;
        mCmd.dispersion = 1.15f + galleryDispSlider_.value * 1.8f;
        mCmd.shadowAlpha = 0.34f;
    } else {
        mCmd.rimHighlightAmount = 0.82f;
        mCmd.fillColor = darkMode_ ? lg::Vec4::rgba(0.18f, 0.22f, 0.30f, 0.20f)
                                   : lg::Vec4::rgba(1.0f, 1.0f, 1.0f, 0.22f);
    }
    out.glassMain.push_back(mCmd);

    // 2B. Right: Tactile Lens Quick Controls Card
    lg::Rect rightR = {morphR.right() + 20.0f, row2Y, rightW, row2H};
    // Subtle decorative color blob behind right panel so Regular frost feels alive
    drawEditorialArtCard(ctx, out, rightR, 28.0f, 2);
    lg::GlassCmdGPU rGlass = lg::makeGlassCmd(ctx, rightR, 28.0f, lg::GlassVariant::Regular);
    rGlass.fillColor = darkMode_ ? lg::Vec4::rgba(0.12f, 0.13f, 0.18f, 0.50f)
                                 : lg::Vec4::rgba(1.0f, 1.0f, 1.0f, 0.56f);
    out.glassMain.push_back(rGlass);

    lg::putTextCmd(ctx, out, "Tactile Optics", rightR.x + 22.0f, rightR.y + 28.0f, 16.0f,
                   lg::FontWeight::Bold, tc.textPrimary, 0, 1);
    lg::putTextCmd(ctx, out, "Press & hold knobs to inflate crystal lens", rightR.x + 22.0f, rightR.y + 47.0f, 11.2f,
                   lg::FontWeight::Regular, tc.textSecondary, 0, 1);

    // Switch 1: Specular tracking
    float swY0 = rightR.y + 76.0f;
    lg::putTextCmd(ctx, out, "Specular Rim Tracking", rightR.x + 22.0f, swY0 + 12.0f, 12.8f,
                   lg::FontWeight::Medium, tc.textPrimary, 0, 1);
    cachedGallerySwitches_[0] = {rightR.right() - 76.0f, swY0, 54.0f, 24.0f};
    lg::drawLensSwitch(ctx, out, tc, cachedGallerySwitches_[0],
                       gallerySpecSwitch_.anim.value, gallerySpecSwitch_.lens.value);

    // Switch 2: Ambient motion
    float swY1 = swY0 + 38.0f;
    lg::putTextCmd(ctx, out, "Ambient Motion", rightR.x + 22.0f, swY1 + 12.0f, 12.8f,
                   lg::FontWeight::Medium, tc.textPrimary, 0, 1);
    cachedGallerySwitches_[1] = {rightR.right() - 76.0f, swY1, 54.0f, 24.0f};
    lg::drawLensSwitch(ctx, out, tc, cachedGallerySwitches_[1],
                       galleryMotionSwitch_.anim.value, galleryMotionSwitch_.lens.value);

    // Dispersion live crystal slider
    float slY = swY1 + 42.0f;
    char dispBuf[24];
    std::snprintf(dispBuf, sizeof(dispBuf), "%.1f pt", galleryDispSlider_.value * 1.85f);
    lg::putTextCmd(ctx, out, "Chromatic Dispersion", rightR.x + 22.0f, slY, 12.2f,
                   lg::FontWeight::Medium, tc.textPrimary, 0, 1);
    lg::putTextCmd(ctx, out, dispBuf, rightR.right() - 22.0f, slY, 11.5f,
                   lg::FontWeight::Semibold, tc.accentBlue, 2, 1);
    cachedGalleryDispSlider_ = {rightR.x + 22.0f, slY + 18.0f, rightR.w - 44.0f, 5.0f};
    lg::drawLensSlider(ctx, out, tc, cachedGalleryDispSlider_,
                       galleryDispSlider_.pos.value, galleryDispSlider_.lens.value);

    // Canonical library Glass Button launching Morph Lab
    cachedGalleryMorphLink_ = {rightR.x + 22.0f, rightR.bottom() - 48.0f, rightR.w - 44.0f, 34.0f};
    lg::drawGlassButton(ctx, out, cachedGalleryMorphLink_, "Open Morph Lab", "sf:sparkles",
                        lg::GlassVariant::ControlPill, {}, tc.textPrimary, {}, false,
                        galleryMorphLinkSpring_.hover.value, galleryMorphLinkSpring_.press.value,
                        galleryMorphLinkSpring_.scale.value);

    // =========================================================================
    // SECTION 3 (BELOW THE FOLD — PEEKS ABOVE DOCK): REAL-WORLD GLASS WIDGETS
    // =========================================================================
    float row3Y = row2Y + row2H + 26.0f;
    lg::putTextCmd(ctx, out, "LIVE INTERFACE COMPOSITIONS", cx + 4.0f, row3Y, 10.5f,
                   lg::FontWeight::Semibold, tc.textSecondary, 0, 1);

    float wY = row3Y + 18.0f;
    float wH = 264.0f;
    float wGap = 20.0f;
    float wW = (cw - wGap * 2.0f) / 3.0f;

    // 3A. Now Playing Audio Glass Widget
    {
        lg::Rect wr = {cx, wY, wW, wH};
        lg::Vec4 wClip = {wr.x, wr.y, wr.w, wr.h};
        // Deep violet/crimson album backdrop + animated live EQ bars rendered BEFORE glass!
        out.backdropRects.push_back(lg::makeRectCmd(ctx, wr, 28.0f, lg::Vec4::hex(0x19102E, 1.0f),
                                                    {}, 0.0f, lg::Vec4::rgba(0, 0, 0, darkMode_ ? 0.36f : 0.14f), 20.0f, 8.0f));
        out.backdropRects.push_back(lg::makeRectCmd(ctx, {wr.x + 18.0f, wr.y + 18.0f, 152.0f, 152.0f}, 76.0f,
                                                    lg::Vec4::hex(0xFF2E7E, 0.76f), {}, 0.0f, {}, 0.0f, 0.0f, wClip));
        out.backdropRects.push_back(lg::makeRectCmd(ctx, {wr.right() - 172.0f, wr.bottom() - 166.0f, 154.0f, 154.0f}, 77.0f,
                                                    lg::Vec4::hex(0x00A6FF, 0.76f), {}, 0.0f, {}, 0.0f, 0.0f, wClip));
        // Animated equalizer bars glowing & refracting through the frosted sheet!
        for (int b = 0; b < 14; ++b) {
            float phase = time_ * (audioPlaying_ ? 3.2f : 0.0f) + b * 0.65f;
            float amp = 0.28f + 0.62f * (0.5f + 0.5f * std::sin(phase)) * (0.55f + 0.45f * std::cos(phase * 0.7f + b));
            float bh = 36.0f + amp * 130.0f;
            float bx = wr.x + 18.0f + b * ((wr.w - 36.0f) / 14.0f);
            lg::Vec4 bCol = lg::lerp4(lg::Vec4::hex(0xFF5E9C, 0.85f), lg::Vec4::hex(0x38E8FF, 0.85f), (float)b / 13.0f);
            out.backdropRects.push_back(lg::makeRectCmd(ctx, {bx, wr.bottom() - bh - 16.0f, 12.0f, bh}, 6.0f,
                                                        bCol, {}, 0.0f, {}, 0.0f, 0.0f, wClip));
        }

        // Frosted inner glass player overlay
        lg::Rect sheet = wr.inset(12.0f);
        lg::GlassCmdGPU pg = lg::makeGlassCmd(ctx, sheet, lg::concentricRadius(28.0f, 12.0f), lg::GlassVariant::Regular);
        pg.fillColor = lg::Vec4::rgba(0.10f, 0.09f, 0.18f, 0.34f);
        pg.blurMix = 0.84f;
        pg.rimHighlightAmount = 0.68f;
        out.glassMain.push_back(pg);

        // Mini album art squircle
        lg::Rect art = {sheet.x + 18.0f, sheet.y + 18.0f, 62.0f, 62.0f};
        out.uiMainRects.push_back(lg::makeRectCmd(ctx, art, 14.0f, lg::Vec4::hex(0xFF3B7F, 0.96f),
                                                  lg::Vec4::rgba(1, 1, 1, 0.35f), 0.75f, lg::Vec4::rgba(0, 0, 0, 0.26f), 10.0f, 4.0f));
        out.uiMainRects.push_back(lg::makeRectCmd(ctx, {art.x + 14.0f, art.y + 14.0f, 34.0f, 34.0f}, 17.0f,
                                                  lg::Vec4::hex(0x1E1238, 0.88f), lg::Vec4::rgba(1, 1, 1, 0.35f), 1.0f));
        out.uiMainRects.push_back(lg::makeRectCmd(ctx, {art.center().x - 5.0f, art.center().y - 5.0f, 10.0f, 10.0f}, 5.0f,
                                                  lg::Vec4::hex(0x5AE6FF, 1.0f)));

        lg::putTextCmd(ctx, out, "NOW PLAYING", art.right() + 14.0f, art.y + 14.0f, 9.5f,
                       lg::FontWeight::Semibold, lg::Vec4::rgba(1, 1, 1, 0.66f), 0, 1);
        lg::putTextCmd(ctx, out, "Refraction Study", art.right() + 14.0f, art.y + 34.0f, 15.5f,
                       lg::FontWeight::Bold, lg::Vec4::rgba(1, 1, 1, 0.98f), 0, 1);
        lg::putTextCmd(ctx, out, "Glass Harmonics · 24-bit", art.right() + 14.0f, art.y + 52.0f, 11.5f,
                       lg::FontWeight::Regular, lg::Vec4::rgba(1, 1, 1, 0.72f), 0, 1);

        // Crystal lens scrubber
        cachedAudioScrub_ = {sheet.x + 18.0f, sheet.y + 124.0f, sheet.w - 36.0f, 5.0f};
        lg::ThemeColors darkTc = lg::makeThemeColors(true);
        lg::drawLensSlider(ctx, out, darkTc, cachedAudioScrub_, audioScrub_.pos.value, audioScrub_.lens.value);
        int curSec = (int)(audioScrub_.value * 246.0f);
        char tBuf[16];
        std::snprintf(tBuf, sizeof(tBuf), "%d:%02d", curSec / 60, curSec % 60);
        lg::putTextCmd(ctx, out, tBuf, sheet.x + 18.0f, sheet.y + 143.0f, 10.5f, lg::FontWeight::Medium, lg::Vec4::rgba(1, 1, 1, 0.65f), 0, 1);
        lg::putTextCmd(ctx, out, "4:06", sheet.right() - 18.0f, sheet.y + 143.0f, 10.5f, lg::FontWeight::Medium, lg::Vec4::rgba(1, 1, 1, 0.65f), 2, 1);

        // Transport controls (nested glass-on-glass pill!)
        float ty = sheet.bottom() - 40.0f;
        lg::putTextCmd(ctx, out, "sf:backward.fill", sheet.center().x - 66.0f, ty, 16.0f, lg::FontWeight::Semibold, lg::Vec4::rgba(1, 1, 1, 0.84f), 1, 1);
        lg::putTextCmd(ctx, out, "sf:forward.fill",  sheet.center().x + 66.0f, ty, 16.0f, lg::FontWeight::Semibold, lg::Vec4::rgba(1, 1, 1, 0.84f), 1, 1);
        cachedAudioPlayBtn_ = {sheet.center().x - 24.0f, ty - 24.0f, 48.0f, 48.0f};
        lg::GlassCmdGPU playG = lg::makeGlassCmd(ctx, cachedAudioPlayBtn_, 24.0f, lg::GlassVariant::ControlPill, {}, {},
                                                 audioPlaySpring_.hover.value, audioPlaySpring_.press.value, 0.0f, audioPlaySpring_.scale.value);
        playG.fillColor = lg::Vec4::rgba(1, 1, 1, 0.24f);
        out.glassMain.push_back(playG);
        lg::detail::paintContactLens(ctx, out, playG, playG.pressAmount);
        lg::putTextCmd(ctx, out, audioPlaying_ ? "sf:pause.fill" : "sf:play.fill",
                       cachedAudioPlayBtn_.center().x + (audioPlaying_ ? 0.0f : 1.5f),
                       cachedAudioPlayBtn_.center().y, 17.0f, lg::FontWeight::Bold, lg::Vec4::rgba(1, 1, 1, 0.98f), 1, 1);
    }

    // 3B. Atmosphere Weather Glass Widget
    {
        lg::Rect wr = {cx + wW + wGap, wY, wW, wH};
        lg::Vec4 wClip = {wr.x, wr.y, wr.w, wr.h};
        out.backdropRects.push_back(lg::makeRectCmd(ctx, wr, 28.0f, lg::Vec4::hex(darkMode_ ? 0x0F274D : 0x1D78E8, 1.0f),
                                                    {}, 0.0f, lg::Vec4::rgba(0, 0, 0, darkMode_ ? 0.36f : 0.14f), 20.0f, 8.0f));
        // Golden sun glow + soft drifting cloud discs kept inside rounded corners
        float cd = std::sin(time_ * 0.55f) * 10.0f;
        out.backdropRects.push_back(lg::makeRectCmd(ctx, {wr.right() - 150.0f, wr.y + 14.0f, 128.0f, 128.0f}, 64.0f,
                                                    lg::Vec4::hex(0xFFB830, 0.84f), {}, 0.0f, {}, 0.0f, 0.0f, wClip));
        out.backdropRects.push_back(lg::makeRectCmd(ctx, {wr.right() - 122.0f, wr.y + 42.0f, 72.0f, 72.0f}, 36.0f,
                                                    lg::Vec4::hex(0xFFF3B0, 0.92f), {}, 0.0f, {}, 0.0f, 0.0f, wClip));
        out.backdropRects.push_back(lg::makeRectCmd(ctx, {wr.x + 18.0f + cd, wr.y + 116.0f, 168.0f, 68.0f}, 34.0f,
                                                    lg::Vec4::rgba(1, 1, 1, 0.34f), {}, 0.0f, {}, 0.0f, 0.0f, wClip));
        out.backdropRects.push_back(lg::makeRectCmd(ctx, {wr.x + 118.0f - cd * 0.7f, wr.y + 146.0f, 196.0f, 78.0f}, 39.0f,
                                                    lg::Vec4::hex(0x52D1FF, 0.55f), {}, 0.0f, {}, 0.0f, 0.0f, wClip));

        lg::GlassCmdGPU wg = lg::makeGlassCmd(ctx, wr, 28.0f, lg::GlassVariant::Regular);
        wg.blurMix = 0.62f;
        wg.fillColor = lg::Vec4::rgba(0.10f, 0.30f, 0.58f, darkMode_ ? 0.32f : 0.14f);
        wg.rimHighlightAmount = 0.72f;
        out.glassMain.push_back(wg);

        lg::putTextCmd(ctx, out, "CUPERTINO", wr.x + 24.0f, wr.y + 30.0f, 11.0f,
                       lg::FontWeight::Semibold, lg::Vec4::rgba(1, 1, 1, 0.80f), 0, 1);
        lg::putTextCmd(ctx, out, "68°", wr.x + 22.0f, wr.y + 82.0f, 58.0f,
                       lg::FontWeight::Regular, lg::Vec4::rgba(1, 1, 1, 0.99f), 0, 1);
        lg::putTextCmd(ctx, out, "sf:sun.max.fill", wr.right() - 46.0f, wr.y + 46.0f, 28.0f,
                       lg::FontWeight::Semibold, lg::Vec4::rgba(1, 1, 1, 0.98f), 1, 1);
        lg::putTextCmd(ctx, out, "Mostly Clear · H:74° L:56°", wr.x + 24.0f, wr.y + 126.0f, 12.5f,
                       lg::FontWeight::Medium, lg::Vec4::rgba(1, 1, 1, 0.86f), 0, 1);

        // Nested Clear glass hourly capsule (glass-on-glass!)
        lg::Rect hr = {wr.x + 16.0f, wr.bottom() - 96.0f, wr.w - 32.0f, 80.0f};
        lg::GlassCmdGPU hg = lg::makeGlassCmd(ctx, hr, 18.0f, lg::GlassVariant::ControlPill);
        hg.fillColor = lg::Vec4::rgba(1, 1, 1, 0.14f);
        out.glassMain.push_back(hg);
        static const char* kHrs[4] = {"Now", "1PM", "4PM", "8PM"};
        static const char* kIcs[4] = {"sf:sun.max.fill", "sf:sun.max.fill", "sf:cloud.sun.fill", "sf:moon.stars.fill"};
        static const char* kTmp[4] = {"68°", "72°", "71°", "61°"};
        float colW = hr.w / 4.0f;
        for (int k = 0; k < 4; ++k) {
            float hx = hr.x + colW * (k + 0.5f);
            lg::putTextCmd(ctx, out, kHrs[k], hx, hr.y + 18.0f, 10.5f, lg::FontWeight::Semibold, lg::Vec4::rgba(1, 1, 1, 0.78f), 1, 1);
            lg::putTextCmd(ctx, out, kIcs[k], hx, hr.center().y + 1.0f, 15.5f, lg::FontWeight::Medium,
                           k < 2 ? lg::Vec4::hex(0xFFE066) : lg::Vec4::rgba(1, 1, 1, 0.94f), 1, 1);
            lg::putTextCmd(ctx, out, kTmp[k], hx, hr.bottom() - 16.0f, 12.5f, lg::FontWeight::Semibold, lg::Vec4::rgba(1, 1, 1, 0.96f), 1, 1);
        }
    }

    // 3C. Multi-Layer Glass-on-Glass Depth Stack (exploits splitIntoDepthLayers!)
    {
        lg::Rect wr = {cx + (wW + wGap) * 2.0f, wY, wW, wH};
        lg::Vec4 wClip = {wr.x, wr.y, wr.w, wr.h};
        out.backdropRects.push_back(lg::makeRectCmd(ctx, wr, 28.0f, lg::Vec4::hex(0x101420, 1.0f),
                                                    {}, 0.0f, lg::Vec4::rgba(0, 0, 0, darkMode_ ? 0.36f : 0.14f), 20.0f, 8.0f));
        // Bold emerald/amber/coral checker pattern inset cleanly inside rounded corners
        const uint32_t pal[4] = {0x00D4A8, 0xFF5E7E, 0xFFB830, 0x3D7BFF};
        float cell = 34.0f;
        int cols = (int)std::floor((wr.w - 36.0f) / cell);
        int rows = (int)std::floor((wr.h - 36.0f) / cell);
        float gx0 = wr.center().x - cols * cell * 0.5f;
        float gy0 = wr.center().y - rows * cell * 0.5f;
        for (int ry = 0; ry < rows; ++ry) {
            for (int rx = 0; rx < cols; ++rx) {
                if ((rx + ry) % 2 == 0) continue;
                lg::Vec4 cc = lg::Vec4::hex(pal[(rx + ry * 2) % 4], 0.80f);
                out.backdropRects.push_back(lg::makeRectCmd(ctx, {gx0 + rx * cell, gy0 + ry * cell, cell - 2.0f, cell - 2.0f},
                                                            6.0f, cc, {}, 0.0f, {}, 0.0f, 0.0f, wClip));
            }
        }
        float bob = std::sin(time_ * 1.1f) * 6.0f;
        // Layer 1: Wide Regular frosted pane
        lg::Rect l1 = {wr.x + 22.0f, wr.y + 68.0f, wr.w - 78.0f, 124.0f};
        out.glassMain.push_back(lg::makeGlassCmd(ctx, l1, 22.0f, lg::GlassVariant::Regular));
        // Layer 2: Overlapping Clear crystal pane (refracts Layer 1 edge!)
        lg::Rect l2 = {wr.x + 56.0f + bob, wr.y + 98.0f, wr.w - 86.0f, 118.0f};
        lg::GlassCmdGPU g2 = lg::makeGlassCmd(ctx, l2, 24.0f, lg::GlassVariant::Clear);
        g2.rimHighlightAmount = 0.76f;
        g2.dispersion = 1.1f;
        g2.shadowAlpha = 0.28f;
        out.glassMain.push_back(g2);
        // Layer 3: Overlapping Tinted jewel capsule (refracts Layer 2 + Layer 1!)
        lg::Rect l3 = {wr.right() - 134.0f - bob * 0.7f, wr.y + 138.0f, 112.0f, 52.0f};
        lg::GlassCmdGPU g3 = lg::makeGlassCmd(ctx, l3, 26.0f, lg::GlassVariant::Tinted, jewelTintColor(galleryTintIdx_, true));
        g3.blurMix = 0.42f;
        g3.rimHighlightAmount = 0.85f;
        out.glassMain.push_back(g3);

        // Header scrim & title
        out.uiMainRects.push_back(lg::makeRectCmd(ctx, {wr.x + 14.0f, wr.y + 14.0f, wr.w - 28.0f, 44.0f}, 14.0f,
                                                  lg::Vec4::rgba(0.05f, 0.07f, 0.14f, 0.62f), lg::Vec4::rgba(1, 1, 1, 0.18f), 0.6f));
        lg::putTextCmd(ctx, out, "Glass-on-Glass Depth", wr.x + 28.0f, wr.y + 29.0f, 13.5f,
                       lg::FontWeight::Bold, lg::Vec4::rgba(1, 1, 1, 0.98f), 0, 1);
        lg::putTextCmd(ctx, out, "3 recursive depth passes refracting each other", wr.x + 28.0f, wr.y + 46.0f, 10.5f,
                       lg::FontWeight::Regular, lg::Vec4::rgba(1, 1, 1, 0.72f), 0, 1);
        lg::putTextCmd(ctx, out, "Layer 3", l3.center().x, l3.center().y, 12.0f,
                       lg::FontWeight::Semibold, lg::Vec4::rgba(1, 1, 1, 0.98f), 1, 1);
    }

    // Subtle footer caption below widgets
    const char* footerText = "Shortcuts: 1–4 Views  ·  ⌘F Search  ·  D Dark Mode  ·  Space Pause  ·  R Reset";
    lg::putTextCmd(ctx, out, footerText, vpW_ * 0.5f, wY + wH + 28.0f, 11.2f, lg::FontWeight::Medium, tc.textSecondary, 1, 1);
}

} // namespace lgdemo
