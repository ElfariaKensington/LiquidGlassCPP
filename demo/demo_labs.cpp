#include "demo_app.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace lgdemo {

lg::Vec4 jewelTintColor(int idx, bool darkMode);

namespace {

// Draws a rounded stage backdrop without leaking internal shapes outside the squircle corners.
void drawCleanClippedBars(const lg::ElementContext& ctx, lg::DrawList& out,
                          const lg::Rect& r, float cornerInset,
                          const uint32_t* pal, int palCount, float barW, float gap,
                          float alphaEven, float alphaOdd, float topPad = 0.0f, float botPad = 0.0f) {
    float x0 = r.x + cornerInset;
    float x1 = r.right() - cornerInset;
    float y0 = r.y + topPad;
    float h = std::max(8.0f, r.h - topPad - botPad);
    int n = (int)std::floor((x1 - x0 + gap) / (barW + gap));
    float totalW = n * barW + std::max(0, n - 1) * gap;
    float startX = r.center().x - totalW * 0.5f;
    for (int i = 0; i < n; ++i) {
        float bx = startX + i * (barW + gap);
        float a = (i % 2 == 0) ? alphaEven : alphaOdd;
        out.backdropRects.push_back(lg::makeRectCmd(ctx, {bx, y0, barW, h}, std::min(5.0f, barW * 0.35f),
                                                    lg::Vec4::hex(pal[i % palCount], a)));
    }
}

bool containsCaseInsensitive(const std::string& hay, const std::string& needle) {
    if (needle.empty()) return true;
    auto lo = [](char c) -> char { return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c; };
    if (needle.size() > hay.size()) return false;
    for (size_t i = 0; i + needle.size() <= hay.size(); ++i) {
        bool ok = true;
        for (size_t j = 0; j < needle.size(); ++j) {
            if (lo(hay[i + j]) != lo(needle[j])) { ok = false; break; }
        }
        if (ok) return true;
    }
    return false;
}

} // namespace

// ============================================================================
// SCENE 1: MORPH LAB (8-Shape Single-Pass SDF Liquid Physics Playground)
// ============================================================================

void LiquidGlassDemoApp::handleMorphMouseDown(lg::Vec2 p) {
    if (cachedMorphPresetSeg_.contains(p)) {
        float sw = cachedMorphPresetSeg_.w / 5.0f;
        int idx = std::clamp((int)std::floor((p.x - cachedMorphPresetSeg_.x) / sw), 0, 4);
        morphPreset_ = static_cast<MorphPreset>(idx);
        morphImpulse_ = 0.0f;
        return;
    }
    if (cachedMorphMatSeg_.contains(p)) {
        float sw = cachedMorphMatSeg_.w / 4.0f;
        int idx = std::clamp((int)std::floor((p.x - cachedMorphMatSeg_.x) / sw), 0, 3);
        if (idx == 2 && morphMaterial_ == 2) morphTintIdx_ = (morphTintIdx_ + 1) % 4;
        morphMaterial_ = idx;
        return;
    }
    if (cachedMorphGridBtn_.contains(p)) {
        morphShowGrid_ = !morphShowGrid_;
        return;
    }
    if (cachedMorphSmoothSlider_.inset(-8.0f, -14.0f).contains(p)) {
        morphSmoothSlider_.dragging = true;
        morphSmoothSlider_.value = lg::sliderValueFromX(cachedMorphSmoothSlider_, p.x);
        return;
    }
    if (cachedMorphSizeSlider_.inset(-8.0f, -14.0f).contains(p)) {
        morphSizeSlider_.dragging = true;
        morphSizeSlider_.value = lg::sliderValueFromX(cachedMorphSizeSlider_, p.x);
        return;
    }
    if (cachedMorphStage_.contains(p)) {
        morphCursorDragging_ = true;
        morphDragTarget_ = p;
        morphImpulse_ = 1.0f;
    }
}

void LiquidGlassDemoApp::drawMorphScene(const lg::ElementContext& ctx, lg::DrawList& out, const lg::ThemeColors& tc) {
    float pad = 32.0f;
    float barH = 92.0f;
    lg::Rect stage = {pad, 74.0f, vpW_ - pad * 2.0f, vpH_ - 74.0f - barH - 34.0f};
    cachedMorphStage_ = stage;

    // Rich dark studio optical stage (no corner bleed: all internal discs & bars respect radius 30)
    lg::Vec4 base = darkMode_ ? lg::Vec4::hex(0x0B0F1E, 1.0f) : lg::Vec4::hex(0x101C36, 1.0f);
    out.backdropRects.push_back(lg::makeRectCmd(ctx, stage, 30.0f, base,
                                                lg::Vec4::rgba(1, 1, 1, 0.22f), 1.0f,
                                                lg::Vec4::rgba(0, 0, 0, darkMode_ ? 0.42f : 0.16f), 26.0f, 12.0f));

    // Ambient floating color pools strictly inside stage bounds
    float sw = std::min(stage.w * 0.34f, stage.h * 0.66f);
    float d1 = std::sin(time_ * 0.42f) * 20.0f;
    float d2 = std::cos(time_ * 0.37f) * 18.0f;
    out.backdropRects.push_back(lg::makeRectCmd(ctx, {stage.x + 48.0f + d1, stage.center().y - sw * 0.52f, sw, sw}, sw * 0.5f,
                                                lg::Vec4::hex(0x00C2FF, 0.54f)));
    out.backdropRects.push_back(lg::makeRectCmd(ctx, {stage.center().x - sw * 0.5f, stage.center().y - sw * 0.48f + d2, sw, sw}, sw * 0.5f,
                                                lg::Vec4::hex(0x8E54E9, 0.58f)));
    out.backdropRects.push_back(lg::makeRectCmd(ctx, {stage.right() - sw - 48.0f - d1, stage.center().y - sw * 0.50f, sw, sw}, sw * 0.5f,
                                                lg::Vec4::hex(0xFF3E6C, 0.54f)));

    if (morphShowGrid_) {
        static constexpr uint32_t kPal[8] = {
            0x2EE8C6, 0x0A99FF, 0xF5F7FF, 0xFF4F7D,
            0xFFB830, 0x8F6BFF, 0x16B8F3, 0xFFFFFF
        };
        drawCleanClippedBars(ctx, out, stage, 28.0f, kPal, 8, 22.0f, 5.0f, 0.46f, 0.22f, 86.0f, 34.0f);

        // Crisp horizontal precision lines
        int rows = 7;
        for (int r = 0; r < rows; ++r) {
            float hy = stage.y + 116.0f + r * ((stage.h - 178.0f) / (rows - 1));
            out.backdropRects.push_back(lg::makeRectCmd(ctx, {stage.x + 28.0f, hy, stage.w - 56.0f, 1.5f}, 0.75f,
                                                        lg::Vec4::rgba(1, 1, 1, 0.40f)));
        }
        // Concentric target rings in stage center
        float rOuter = std::min(stage.w, stage.h) * 0.62f;
        out.backdropRects.push_back(lg::makeRectCmd(ctx, {stage.center().x - rOuter * 0.5f, stage.center().y - rOuter * 0.5f + 18.0f, rOuter, rOuter},
                                                    rOuter * 0.5f, {}, lg::Vec4::rgba(1, 1, 1, 0.45f), 2.0f));
        float rInner = rOuter * 0.60f;
        out.backdropRects.push_back(lg::makeRectCmd(ctx, {stage.center().x - rInner * 0.5f, stage.center().y - rInner * 0.5f + 18.0f, rInner, rInner},
                                                    rInner * 0.5f, {}, lg::Vec4::rgba(1, 1, 1, 0.28f), 1.5f));
    }

    // Monumental typography directly behind morphing meniscus necks
    lg::putTextCmd(ctx, out, "MENISCUS", stage.center().x, stage.center().y + 18.0f, 128.0f,
                   lg::FontWeight::Bold, lg::Vec4::rgba(1, 1, 1, 0.86f), 1, 0,
                   {stage.x + 20.0f, stage.y + 60.0f, stage.w - 40.0f, stage.h - 80.0f});

    // Stage Header
    lg::putTextCmd(ctx, out, "NSGLASSEFFECTCONTAINERVIEW · 8-SHAPE SDF", stage.x + 28.0f, stage.y + 28.0f, 10.0f,
                   lg::FontWeight::Semibold, lg::Vec4::rgba(1, 1, 1, 0.68f), 0, 1);
    lg::putTextCmd(ctx, out, "Liquid Morphing Playground", stage.x + 28.0f, stage.y + 52.0f, 22.0f,
                   lg::FontWeight::Bold, lg::Vec4::rgba(1, 1, 1, 0.98f), 0, 1);

    // Canonical 3 Rg push button top-right inside stage
    cachedMorphGridBtn_ = {stage.right() - 124.0f, stage.y + 26.0f, 98.0f, 24.0f};
    lg::ThemeColors stageDarkTc = lg::makeThemeColors(true);
    lg::drawPushButton(ctx, out, cachedMorphGridBtn_, morphShowGrid_ ? "Hide Grid" : "Show Grid",
                       stageDarkTc.borderedIdle, stageDarkTc.textPrimary, {}, false, 6.0f);

    // Compute 8 target positions & half-extents for active preset
    float cx = stage.center().x;
    float cy = stage.center().y + 22.0f;
    float sc = lg::lerpf(0.68f, 1.32f, morphSizeSlider_.value);
    float imp = morphImpulse_ * 42.0f;
    std::array<lg::Vec2, 8> targets{};
    std::array<lg::Vec2, 8> halfs{};
    std::array<float, 8> radii{};

    for (int i = 0; i < 8; ++i) {
        float fi = (float)i;
        if (morphPreset_ == MorphPreset::Orbit) {
            if (i == 0) {
                targets[i] = {cx, cy};
                halfs[i] = {74.0f * sc, 74.0f * sc};
                radii[i] = 74.0f * sc;
            } else if (i < 7) {
                float ang = time_ * 0.58f + (fi - 1.0f) * (6.283185f / 6.0f);
                float rad = (118.0f + std::sin(time_ * 1.3f + fi * 1.4f) * 32.0f + imp) * std::min(1.15f, sc + 0.1f);
                targets[i] = {cx + std::cos(ang) * rad * 1.45f, cy + std::sin(ang) * rad * 0.78f};
                float r = ((i % 2 == 0) ? 46.0f : 38.0f) * sc;
                halfs[i] = {r, r};
                radii[i] = r;
            }
        } else if (morphPreset_ == MorphPreset::Split) {
            // Toolbar pill splitting & coalescing horizontally
            float pulse = 0.5f + 0.5f * std::sin(time_ * 1.25f);
            float spread = lg::lerpf(62.0f, 128.0f, pulse) + imp * 0.6f;
            float idxOff = (fi - 3.0f);
            targets[i] = {cx + idxOff * spread * 0.92f, cy + std::sin(time_ * 1.8f + fi * 0.8f) * 14.0f};
            halfs[i] = {(i == 3 ? 66.0f : 42.0f) * sc, 40.0f * sc};
            radii[i] = 40.0f * sc;
        } else if (morphPreset_ == MorphPreset::Cluster) {
            static constexpr float kOx[7] = {0, -108, 108, -56, 58, -196, 198};
            static constexpr float kOy[7] = {-4, -52, 46, 78, -82, 24, -26};
            static constexpr float kRr[7] = {66, 52, 54, 42, 44, 38, 36};
            if (i < 7) {
                float b = 1.0f + 0.12f * std::sin(time_ * 1.3f + fi) + imp * 0.008f;
                targets[i] = {cx + kOx[i] * b, cy + kOy[i] * b};
                float r = kRr[i] * sc;
                halfs[i] = {r * (i == 0 ? 1.18f : 1.0f), r};
                radii[i] = r;
            }
        } else if (morphPreset_ == MorphPreset::Bridge) {
            // Two bold anchor squircles with droplets stretching between them
            if (i == 0) { targets[i] = {cx - 210.0f, cy}; halfs[i] = {88.0f * sc, 68.0f * sc}; radii[i] = 32.0f * sc; }
            else if (i == 1) { targets[i] = {cx + 210.0f, cy}; halfs[i] = {88.0f * sc, 68.0f * sc}; radii[i] = 32.0f * sc; }
            else if (i < 7) {
                float u = (fi - 1.5f) / 5.0f;
                float bx = lg::lerpf(cx - 160.0f, cx + 160.0f, u) + std::sin(time_ * 1.6f + fi) * 26.0f;
                float by = cy + std::sin(time_ * 2.1f + fi * 1.3f) * (24.0f + imp * 0.4f);
                targets[i] = {bx, by};
                float r = (34.0f + (i % 2) * 10.0f) * sc;
                halfs[i] = {r, r};
                radii[i] = r;
            }
        } else { // Wave
            float u = (fi / 6.0f) - 0.5f;
            targets[i] = {cx + u * 580.0f, cy + std::sin(time_ * 2.0f + fi * 0.95f) * (76.0f + imp * 0.4f)};
            float r = (46.0f - std::fabs(u) * 14.0f) * sc;
            halfs[i] = {r * 1.1f, r};
            radii[i] = r;
        }
    }

    // Node 7 is the interactive pointer-attracted liquid droplet!
    lg::Rect dragBounds = stage.inset(44.0f, 88.0f);
    if (morphCursorDragging_ || dragBounds.contains(mouse_)) {
        lg::Vec2 g = morphCursorDragging_ ? morphDragTarget_ : mouse_;
        targets[7] = {lg::clampf(g.x, stage.x + 56.0f, stage.right() - 56.0f),
                      lg::clampf(g.y, stage.y + 104.0f, stage.bottom() - 52.0f)};
    } else {
        targets[7] = {cx + std::cos(time_ * 0.9f) * 156.0f, cy + std::sin(time_ * 1.35f) * 62.0f};
    }
    halfs[7] = {46.0f * sc, 46.0f * sc};
    radii[7] = 46.0f * sc;

    if (!morphNodesInit_) {
        for (int i = 0; i < 8; ++i) morphNodes_[i].snap(targets[i]);
        morphNodesInit_ = true;
    } else {
        for (int i = 0; i < 8; ++i) morphNodes_[i].setTarget(targets[i]);
    }

    lg::GlassVariant var = lg::GlassVariant::Clear;
    lg::Vec4 tint{};
    if (morphMaterial_ == 1) var = lg::GlassVariant::Regular;
    else if (morphMaterial_ == 2) { var = lg::GlassVariant::Tinted; tint = jewelTintColor(morphTintIdx_, true); }

    lg::GlassCmdGPU cmd = lg::makeGlassCmd(ctx, {cx - 60, cy - 60, 120, 120}, 44.0f, var, tint,
                                           {stage.x + 4.0f, stage.y + 4.0f, stage.w - 8.0f, stage.h - 8.0f},
                                           dragBounds.contains(mouse_) ? 0.9f : 0.2f,
                                           morphCursorDragging_ ? 0.85f : 0.0f);
    cmd.shapeCount = 8;
    cmd.mergeSmoothness = morphSmoothSlider_.value * 66.0f;
    for (int i = 0; i < 8; ++i) {
        lg::Vec2 p = morphNodes_[i].value();
        float bvx = lg::clampf(morphNodes_[i].x.velocity * 0.00018f, -0.10f, 0.10f);
        float sx = 1.0f + std::fabs(bvx);
        float sy = 1.0f / std::sqrt(sx);
        cmd.shapes[i] = {p.x, p.y, halfs[i].x, halfs[i].y, radii[i], 1.0f, sx, sy};
    }
    if (morphMaterial_ == 0) {
        cmd.refractionAmount = 44.0f;
        cmd.refractionHeight = 22.0f;
        cmd.rimHighlightAmount = 0.72f;
        cmd.dispersion = 0.85f;
        cmd.shadowAlpha = 0.36f;
    } else if (morphMaterial_ == 3) { // Chromatic Prism
        cmd.refractionAmount = 54.0f;
        cmd.refractionHeight = 26.0f;
        cmd.blurMix = 0.03f;
        cmd.saturation = 1.38f;
        cmd.rimHighlightAmount = 0.88f;
        cmd.dispersion = 4.2f;
        cmd.bleedAmount = 0.55f;
        cmd.shadowAlpha = 0.40f;
    } else if (morphMaterial_ == 2) {
        cmd.blurMix = 0.38f;
        cmd.refractionAmount = 34.0f;
        cmd.refractionHeight = 18.0f;
        cmd.rimHighlightAmount = 0.84f;
    } else {
        cmd.rimHighlightAmount = 0.84f;
        cmd.fillColor = darkMode_ ? lg::Vec4::rgba(0.16f, 0.18f, 0.26f, 0.18f)
                                  : lg::Vec4::rgba(1, 1, 1, 0.20f);
    }
    out.glassMain.push_back(cmd);

    lg::putTextCmd(ctx, out, "Move pointer to pull liquid bridges  ·  Click to send spring ripple",
                   stage.center().x, stage.bottom() - 18.0f, 11.2f, lg::FontWeight::Medium,
                   lg::Vec4::rgba(1, 1, 1, 0.64f), 1, 1);

    // Floating Bottom Liquid Glass Control Bar
    lg::Rect bar = {pad, stage.bottom() + 14.0f, vpW_ - pad * 2.0f, barH};
    lg::GlassCmdGPU bg = lg::makeGlassCmd(ctx, bar, 24.0f, lg::GlassVariant::Regular);
    bg.fillColor = darkMode_ ? lg::Vec4::rgba(0.13f, 0.14f, 0.19f, 0.58f)
                             : lg::Vec4::rgba(1, 1, 1, 0.62f);
    out.glassMain.push_back(bg);

    // Left: Canonical Native Segmented for Formation
    lg::putTextCmd(ctx, out, "FORMATION", bar.x + 22.0f, bar.y + 24.0f, 9.5f, lg::FontWeight::Semibold, tc.textSecondary, 0, 1);
    cachedMorphPresetSeg_ = {bar.x + 22.0f, bar.y + 41.0f, 336.0f, 26.0f};
    lg::drawNativeSegmented(ctx, out, tc, cachedMorphPresetSeg_, {"Orbit", "Split", "Cluster", "Bridge", "Wave"},
                            (int)morphPreset_, morphPresetPos_.value);

    // Center: Canonical Native Segmented for Material
    float matX = cachedMorphPresetSeg_.right() + 24.0f;
    lg::putTextCmd(ctx, out, "MATERIAL", matX, bar.y + 24.0f, 9.5f, lg::FontWeight::Semibold, tc.textSecondary, 0, 1);
    cachedMorphMatSeg_ = {matX, bar.y + 41.0f, 256.0f, 26.0f};
    lg::drawNativeSegmented(ctx, out, tc, cachedMorphMatSeg_, {"Clear", "Frost", "Tinted", "Prism"},
                            morphMaterial_, morphMatPos_.value);

    // Right: Merge smoothness + Orb scale lens sliders
    float slAreaX = matX + 286.0f;
    float slAreaW = std::max(220.0f, bar.right() - slAreaX - 24.0f);
    float halfSl = (slAreaW - 22.0f) * 0.5f;

    char smBuf[16];
    std::snprintf(smBuf, sizeof(smBuf), "%.0f pt", morphSmoothSlider_.value * 66.0f);
    lg::putTextCmd(ctx, out, "BRIDGE SMOOTH", slAreaX, bar.y + 24.0f, 9.5f, lg::FontWeight::Semibold, tc.textSecondary, 0, 1);
    lg::putTextCmd(ctx, out, smBuf, slAreaX + halfSl, bar.y + 24.0f, 10.5f, lg::FontWeight::Semibold, tc.accentBlue, 2, 1);
    cachedMorphSmoothSlider_ = {slAreaX, bar.y + 52.0f, halfSl, 5.0f};
    lg::drawLensSlider(ctx, out, tc, cachedMorphSmoothSlider_,
                       morphSmoothSlider_.pos.value, morphSmoothSlider_.lens.value);

    float s2X = slAreaX + halfSl + 22.0f;
    char szBuf[16];
    std::snprintf(szBuf, sizeof(szBuf), "%.2f×", sc);
    lg::putTextCmd(ctx, out, "DROPLET SCALE", s2X, bar.y + 24.0f, 9.5f, lg::FontWeight::Semibold, tc.textSecondary, 0, 1);
    lg::putTextCmd(ctx, out, szBuf, s2X + halfSl, bar.y + 24.0f, 10.5f, lg::FontWeight::Semibold, tc.accentBlue, 2, 1);
    cachedMorphSizeSlider_ = {s2X, bar.y + 52.0f, halfSl, 5.0f};
    lg::drawLensSlider(ctx, out, tc, cachedMorphSizeSlider_,
                       morphSizeSlider_.pos.value, morphSizeSlider_.lens.value);
}

// ============================================================================
// SCENE 2: CONTROLS (Authentic macOS 27 Liquid Glass UI & Overlays)
// ============================================================================

void LiquidGlassDemoApp::handleControlsMouseDown(lg::Vec2 p) {
    // Open pop-up menu intercepts first
    if (ctrlMenuOpen_) {
        if (cachedCtrlMenuRect_.contains(p)) {
            float padM = 5.0f;
            float rowH = (cachedCtrlMenuRect_.h - padM * 2.0f) / 5.0f;
            int idx = std::clamp((int)std::floor((p.y - cachedCtrlMenuRect_.y - padM) / std::max(1.0f, rowH)), 0, 4);
            ctrlMenuSelected_ = idx;
            ctrlMenuOpen_ = false;
            return;
        }
        ctrlMenuOpen_ = false;
        if (cachedCtrlMenuBtn_.contains(p)) return;
    }

    // Open popover intercepts before closing on outside click
    if (ctrlPopoverOpen_) {
        if (cachedCtrlPopoverDarkBtn_.contains(p)) {
            darkMode_ = !darkMode_;
            return;
        }
        if (cachedCtrlPopoverMotionBtn_.contains(p)) {
            paused_ = !paused_;
            return;
        }
        if (cachedCtrlPopoverPanel_.contains(p)) return;
        if (!cachedCtrlPopoverBtn_.contains(p)) ctrlPopoverOpen_ = false;
    }

    // Sidebar interactions
    if (sidebarAnim_.value > 0.4f && cachedCtrlSidebar_.contains(p)) {
        if (cachedCtrlSidebarStyleSeg_.contains(p)) {
            sidebarFloating_ = (p.x >= cachedCtrlSidebarStyleSeg_.center().x);
            return;
        }
        for (int i = 0; i < 5; ++i) {
            if (cachedCtrlSidebarRows_[i].contains(p)) {
                sidebarSelected_ = i;
                sidebarSelPos_.target = (float)i;
                sidebarDragging_ = true;
                return;
            }
        }
    }

    if (!ctrlTextEdit_.empty() && cachedCtrlTextClear_.w > 0.0f && cachedCtrlTextClear_.inset(-4.0f).contains(p)) {
        ctrlTextEdit_.clear(time_);
        ctrlTextFocused_ = true;
        ctrlTextPressed_ = true;
        ctrlTextTouchPulse_ = 0.20f;
        return;
    }
    ctrlTextFocused_ = cachedCtrlTextField_.contains(p);
    if (ctrlTextFocused_) {
        ctrlTextPressed_ = true;
        ctrlTextTouchPulse_ = 0.22f;
        ctrlTextEdit_.handleMouseDown(p.x, lastClickCount_, lastShiftHeld_, time_);
        return;
    }

    for (int i = 0; i < 3; ++i) {
        if (cachedCtrlSwitches_[i].inset(-6.0f).contains(p)) {
            ctrlSwitches_[i].holding = true;
            ctrlSwitches_[i].dragged = false;
            ctrlSwitches_[i].downX = p.x;
            return;
        }
        if (cachedCtrlSliders_[i].inset(-8.0f, -14.0f).contains(p)) {
            ctrlSliders_[i].dragging = true;
            float nv = lg::sliderValueFromX(cachedCtrlSliders_[i], p.x);
            if (i == 2) {
                int ti = std::clamp((int)std::round(nv * 4.0f), 0, 4);
                if (ti != ctrlSliders_[i].lastTick) {
                    ctrlSliders_[i].lastTick = ti;
                    lg::defaultLiquidGel().tickPop();
                }
                nv = ti * 0.25f;
            }
            ctrlSliders_[i].value = nv;
            return;
        }
        if (cachedCtrlChecks_[i].contains(p)) {
            ctrlChecks_[i] = !ctrlChecks_[i];
            return;
        }
        if (cachedCtrlRadios_[i].contains(p)) {
            ctrlRadio_ = i;
            return;
        }
    }

    if (cachedCtrlSegGlass_.contains(p)) {
        float sw = (cachedCtrlSegGlass_.w - 8.0f) / 3.0f;
        ctrlSegGlass_ = std::clamp((int)std::floor((p.x - cachedCtrlSegGlass_.x - 4.0f) / sw), 0, 2);
        return;
    }
    if (cachedCtrlSegNative_.contains(p)) {
        float sw = cachedCtrlSegNative_.w / 3.0f;
        ctrlSegNative_ = std::clamp((int)std::floor((p.x - cachedCtrlSegNative_.x) / sw), 0, 2);
        return;
    }

    if (cachedCtrlMenuBtn_.contains(p)) {
        ctrlMenuBtnPressed_ = true;
        return;
    }
    if (cachedCtrlPopoverBtn_.contains(p)) {
        ctrlPopoverBtnPressed_ = true;
        return;
    }
    for (int i = 0; i < 4; ++i) {
        if (cachedCtrlBtns_[i].contains(p)) {
            ctrlPressedBtn_ = i;
            return;
        }
    }
}

void LiquidGlassDemoApp::drawControlsScene(const lg::ElementContext& ctx, lg::DrawList& out,
                                           lg::MetalRenderer& renderer, const lg::ThemeColors& tc) {
    float scrollY = scrollAnim_[(int)DemoTab::Controls].value;
    float sbW = 212.0f;
    float sbVis = sidebarAnim_.value;
    float leftOffset = sbW * sbVis + (sidebarFloating_ ? 10.0f * sbVis : 0.0f);

    // Content area grid cleanly over pure #FFFFFF / #1E1E1E window canvas (zero stray backdrop strips)
    float padX = 28.0f;
    float areaX = leftOffset + padX;
    float areaW = std::max(540.0f, vpW_ - areaX - padX);
    float colGap = 20.0f;
    float colW = (areaW - colGap) * 0.5f;
    float y0 = 72.0f - scrollY;

    auto drawGlassCard = [&](const lg::Rect& r, const char* kicker, const char* title) {
        out.backdropRects.push_back(lg::makeRectCmd(ctx, r, 16.0f, tc.groupBoxBg, tc.groupBoxBorder, 1.0f));
        lg::putTextCmd(ctx, out, kicker, r.x + 22.0f, r.y + 24.0f, 9.5f, lg::FontWeight::Semibold, tc.textSecondary, 0, 1);
        lg::putTextCmd(ctx, out, title, r.x + 22.0f, r.y + 44.0f, 16.5f, lg::FontWeight::Bold, tc.textPrimary, 0, 1);
    };

    // Card 1: Crystal Lens Switches
    lg::Rect c1 = {areaX, y0, colW, 212.0f};
    drawGlassCard(c1, "INTERACTIVE LIFTLAYER", "Crystal Lens Switches");
    static const char* kSwLabels[3] = {"Hover HDR Shine", "Touch HDR Shine", "Chromatic Dispersion"};
    static const char* kSwSubs[3] = {"Subtle pointer sheen on hover", "Luminous glass shine on mouse down", "Warm/cool cap spectral fringes"};
    for (int i = 0; i < 3; ++i) {
        float ry = c1.y + 72.0f + i * 44.0f;
        lg::putTextCmd(ctx, out, kSwLabels[i], c1.x + 22.0f, ry + 5.0f, 13.0f, lg::FontWeight::Medium, tc.textPrimary, 0, 1);
        lg::putTextCmd(ctx, out, kSwSubs[i],   c1.x + 22.0f, ry + 20.0f, 10.5f, lg::FontWeight::Regular, tc.textSecondary, 0, 1);
        cachedCtrlSwitches_[i] = {c1.right() - 76.0f, ry + 1.0f, 54.0f, 24.0f};
        lg::drawLensSwitch(ctx, out, tc, cachedCtrlSwitches_[i],
                           ctrlSwitches_[i].anim.value, ctrlSwitches_[i].lens.value);
    }

    // Card 2: Crystal Lens Sliders
    lg::Rect c2 = {areaX + colW + colGap, y0, colW, 212.0f};
    drawGlassCard(c2, "GEL WOBBLE OPTICS", "Crystal Lens Sliders");
    struct SlInfo { const char* name; int ticks; bool centered; };
    static constexpr SlInfo kSl[3] = {
        {"Continuous Exposure", 0, false},
        {"Bipolar Balance",     0, true},
        {"Ticked Slider (5 Steps)", 5, false},
    };
    for (int i = 0; i < 3; ++i) {
        float ry = c2.y + 72.0f + i * 44.0f;
        char vbuf[16];
        if (kSl[i].centered) std::snprintf(vbuf, sizeof(vbuf), "%+.0f%%", (ctrlSliders_[i].value - 0.5f) * 200.0f);
        else std::snprintf(vbuf, sizeof(vbuf), "%.0f%%", ctrlSliders_[i].value * 100.0f);
        lg::putTextCmd(ctx, out, kSl[i].name, c2.x + 22.0f, ry, 12.2f, lg::FontWeight::Medium, tc.textPrimary, 0, 1);
        lg::putTextCmd(ctx, out, vbuf, c2.right() - 22.0f, ry, 11.2f, lg::FontWeight::Semibold, tc.accentBlue, 2, 1);
        cachedCtrlSliders_[i] = {c2.x + 22.0f, ry + 18.0f, c2.w - 44.0f, 6.0f};
        lg::drawLensSlider(ctx, out, tc, cachedCtrlSliders_[i],
                           ctrlSliders_[i].pos.value, ctrlSliders_[i].lens.value,
                           kSl[i].ticks, kSl[i].centered);
    }

    // Card 3: Capsule Liquid Glass Buttons (sitting over a mini colorful strip so glass buttons refract!)
    float row2Y = c1.bottom() + 20.0f;
    lg::Rect c3 = {areaX, row2Y, colW, 218.0f};
    drawGlassCard(c3, "MACOS 27 CAPSULES", "Glass & Tinted Buttons");
    // Embedded vibrant crisp color ribbon on uiMainRects so Tier-4 overlay glass buttons refract real stripes!
    lg::Rect btnStage = {c3.x + 18.0f, c3.y + 66.0f, c3.w - 36.0f, 132.0f};
    out.uiMainRects.push_back(lg::makeRectCmd(ctx, btnStage, 18.0f, lg::Vec4::rgba(1, 1, 1, 1), {}, 0.0f, {}, 0.0f, 0.0f, {}, 3.0f));
    out.uiMainRects.push_back(lg::makeRectCmd(ctx, btnStage, 18.0f, lg::Vec4::rgba(0.05f, 0.07f, 0.15f, darkMode_ ? 0.36f : 0.24f)));
    static constexpr uint32_t kBtnPal[4] = {0x0B1530, 0xFFFFFF, 0x0A84FF, 0xFF3B6B};
    {
        float barW = 16.0f, bg = 6.0f;
        int n = std::max(1, (int)std::floor((btnStage.w - 32.0f + bg) / (barW + bg)));
        float tw = n * barW + (n - 1) * bg;
        float sx0 = btnStage.center().x - tw * 0.5f;
        for (int i = 0; i < n; ++i) {
            out.uiMainRects.push_back(lg::makeRectCmd(ctx, {sx0 + i * (barW + bg), btnStage.y + 12.0f, barW, btnStage.h - 24.0f},
                                                      4.0f, lg::Vec4::hex(kBtnPal[i % 4], (i % 2 == 0) ? 0.42f : 0.26f)));
        }
    }
    out.uiMainRects.push_back(lg::makeRectCmd(ctx, btnStage, 18.0f, {}, lg::Vec4::rgba(1, 1, 1, 0.28f), 0.75f));

    float bw = (btnStage.w - 38.0f) * 0.5f;
    struct BSpec { const char* lbl; const char* ic; lg::GlassVariant v; lg::Vec4 tint; bool whiteText; };
    BSpec bspecs[4] = {
        {"Clear Glass",  "sf:sparkles",       lg::GlassVariant::Clear,       {}, true},
        {"Control Pill", "sf:wand.and.stars", lg::GlassVariant::ControlPill, {}, darkMode_},
        {"Sapphire",     "sf:bolt.fill",      lg::GlassVariant::Tinted,      lg::Vec4::hex(0x0080FF, 0.72f), true},
        {"Coral Action", "sf:heart.fill",     lg::GlassVariant::Tinted,      lg::Vec4::hex(0xFF3666, 0.72f), true},
    };
    for (int i = 0; i < 4; ++i) {
        int col = i % 2, row = i / 2;
        lg::Rect br = {btnStage.x + 14.0f + col * (bw + 10.0f), btnStage.y + 20.0f + row * 50.0f, bw, 38.0f};
        cachedCtrlBtns_[i] = br;
        lg::GlassCmdGPU bgCmd = lg::makeGlassCmd(ctx, br, 19.0f, bspecs[i].v, bspecs[i].tint, {},
                                                 ctrlBtnSprings_[i].hover.value, ctrlBtnSprings_[i].press.value,
                                                 0.0f, ctrlBtnSprings_[i].scale.value);
        if (i == 0) { bgCmd.rimHighlightAmount = 0.76f; bgCmd.dispersion = 0.85f; bgCmd.fillColor = lg::Vec4::rgba(0.04f, 0.06f, 0.14f, 0.22f); }
        if (i == 1 && !darkMode_) { bgCmd.fillColor = lg::Vec4::rgba(1, 1, 1, 0.46f); }
        out.glassOverlay.push_back(bgCmd);
        lg::Vec4 tCol = bspecs[i].whiteText ? lg::Vec4::rgba(1, 1, 1, 0.99f) : tc.textPrimary;
        float tw = renderer.measureTextWidth(bspecs[i].lbl, 12.5f, lg::FontWeight::Semibold);
        float gapIc = 6.0f, icW = 14.0f;
        float startX = br.center().x - (icW + gapIc + tw) * 0.5f;
        lg::putTextCmd(ctx, out, bspecs[i].ic, startX + icW * 0.5f, br.center().y, 12.5f, lg::FontWeight::Semibold, tCol, 1, 2);
        lg::putTextCmd(ctx, out, bspecs[i].lbl, startX + icW + gapIc, br.center().y, 12.5f, lg::FontWeight::Semibold, tCol, 0, 2);
    }

    // Card 4: Segmented Controls & Text Field
    lg::Rect c4 = {areaX + colW + colGap, row2Y, colW, 218.0f};
    drawGlassCard(c4, "SELECTION & INPUT", "Segments & Focus Ring");
    lg::putTextCmd(ctx, out, "Liquid Glass Segmented", c4.x + 22.0f, c4.y + 72.0f, 11.2f, lg::FontWeight::Medium, tc.textSecondary, 0, 1);
    cachedCtrlSegGlass_ = {c4.x + 22.0f, c4.y + 84.0f, c4.w - 44.0f, 34.0f};
    lg::drawGlassSegmented(ctx, out, tc, cachedCtrlSegGlass_, {"Icons", "Columns", "Gallery"}, ctrlSegGlass_, ctrlSegGlassPos_.value);

    lg::putTextCmd(ctx, out, "Compact Segmented", c4.x + 22.0f, c4.y + 132.0f, 11.2f, lg::FontWeight::Medium, tc.textSecondary, 0, 1);
    cachedCtrlSegNative_ = {c4.x + 22.0f, c4.y + 144.0f, (c4.w - 58.0f) * 0.44f, 30.0f};
    lg::drawNativeSegmented(ctx, out, tc, cachedCtrlSegNative_, {"Day", "Week", "Year"}, ctrlSegNative_, ctrlSegNativePos_.value);

    lg::putTextCmd(ctx, out, "Glass Text Field", cachedCtrlSegNative_.right() + 14.0f, c4.y + 132.0f, 11.2f, lg::FontWeight::Medium, tc.textSecondary, 0, 1);
    cachedCtrlTextField_ = {cachedCtrlSegNative_.right() + 14.0f, c4.y + 144.0f,
                            c4.right() - 22.0f - (cachedCtrlSegNative_.right() + 14.0f), 30.0f};
    cachedCtrlTextClear_ = lg::drawTextField(ctx, out, renderer, tc, cachedCtrlTextField_, ctrlTextEdit_, "Type here...",
                                             ctrlTextFocused_, {}, ctrlTextFocusAnim_.value, -1.0f,
                                             ctrlTextSpring_.hover.value, ctrlTextSpring_.press.value,
                                             ctrlTextSpring_.scale.value);

    // Footer tip inside c4
    lg::putTextCmd(ctx, out, "Frosted glass input · HDR touch sheen · dual-layer focus ring", c4.x + 22.0f, c4.bottom() - 20.0f, 10.5f, lg::FontWeight::Regular, tc.textTertiary, 0, 1);

    // Card 5: Checkboxes & Radios
    float row3Y = c3.bottom() + 20.0f;
    lg::Rect c5 = {areaX, row3Y, colW, 184.0f};
    drawGlassCard(c5, "DISCRETE CHOICES", "Checkboxes & Radio Group");
    static const char* kChk[3] = {"Fresnel Rim Glow", "Concentric Radii", "120 Hz ProMotion"};
    static const char* kRad[3] = {"Regular Frost", "Clear Crystal", "Vibrant Tinted"};
    for (int i = 0; i < 3; ++i) {
        float ry = c5.y + 74.0f + i * 32.0f;
        lg::drawCheckbox(ctx, out, tc, c5.x + 22.0f, ry, ctrlChecks_[i], kChk[i]);
        cachedCtrlChecks_[i] = {c5.x + 18.0f, ry - 4.0f, colW * 0.48f, 24.0f};
        float rx = c5.x + colW * 0.52f;
        lg::drawRadioButton(ctx, out, tc, rx, ry, ctrlRadio_ == i, kRad[i]);
        cachedCtrlRadios_[i] = {rx - 4.0f, ry - 4.0f, colW * 0.44f, 24.0f};
    }

    // Card 6: Canonical macOS 27 Pop-up Button (over-button 14pt Menu) & Popover (bouncy 20pt SDF beak)
    lg::Rect c6 = {areaX + colW + colGap, row3Y, colW, 184.0f};
    drawGlassCard(c6, "TIER 4 OVERLAYS", "Pop-up Menu & Popover");
    lg::putTextCmd(ctx, out, "Exact 3 Rg (24 pt, cr 6) triggers · over-button menu & bouncy 20 pt popover.",
                   c6.x + 22.0f, c6.y + 72.0f, 11.5f, lg::FontWeight::Regular, tc.textSecondary, 0, 1);

    static const std::vector<std::string> kMenuLabels = {
        "Regular Liquid Glass", "Clear Optical Glass", "Tinted Accent Glass", "Menu Surface (12pt)", "Dock Capsule"
    };
    static const std::vector<std::string> kMenuKeys = {"⌘1", "⌘2", "⌘3", "⌘4", "⌘5"};
    float popTrigW = 138.0f;
    float popBtnW = std::max(176.0f, c6.w - 44.0f - popTrigW - 14.0f);
    cachedCtrlMenuBtn_ = {c6.x + 22.0f, c6.y + 106.0f, popBtnW, 24.0f};
    lg::drawPopUpButton(ctx, out, tc, cachedCtrlMenuBtn_, kMenuLabels[ctrlMenuSelected_],
                        ctrlMenuBtnPressed_ && cachedCtrlMenuBtn_.contains(mouse_));

    cachedCtrlPopoverBtn_ = {cachedCtrlMenuBtn_.right() + 14.0f, c6.y + 106.0f, popTrigW, 24.0f};
    lg::drawPopoverButton(ctx, out, tc, cachedCtrlPopoverBtn_, ctrlPopoverOpen_,
                          ctrlPopoverBtnPressed_ && cachedCtrlPopoverBtn_.contains(mouse_));

    // Canonical Sidebar: macOS 27 Edge-to-Edge Docked by default, or macOS 26 Floating Liquid Glass Sidebar
    if (sbVis > 0.02f) {
        lg::Rect sbR = lg::drawSidebarSurface(ctx, out, tc, sbW, sbVis, sidebarFloating_,
                                              windowCfg_.cornerRadius, &sidebarCfg_);
        cachedCtrlSidebar_ = sbR;
        lg::Vec4 sbClip = sidebarFloating_ ? lg::Vec4{sbR.x, sbR.y, sbR.w, sbR.h}
                                           : lg::Vec4{0.0f, 0.0f, sbW * sbVis, vpH_};

        struct Row { const char* ic; const char* name; };
        static constexpr Row kRows[5] = {
            {"sf:clock",                   "Overview"},
            {"sf:slider.horizontal.3",     "Controls"},
            {"sf:square.stack.3d.up",      "Materials"},
            {"sf:bolt",                    "Animations"},
            {"sf:rectangle.on.rectangle",  "Overlays"},
        };

        float rowH    = sidebarFloating_ ? 30.0f : 28.0f;
        float rowStep = sidebarFloating_ ? 32.0f : 30.0f;
        float rowPadX = 10.0f;
        float rowRad  = sidebarFloating_ ? 9.0f : 7.0f;
        float topY0   = sidebarFloating_ ? (sbR.y + 54.0f) : 78.0f;
        float secGap  = sidebarFloating_ ? 28.0f : 0.0f;

        if (!sidebarFloating_) {
            lg::putTextCmd(ctx, out, "Components", sbR.x + 16.0f, 62.0f, 11.5f,
                           lg::FontWeight::Semibold, tc.textSecondary, 0, 2, sbClip);
        } else {
            // Finder-style Title Case section header between top items and grouped components
            float hdrY = topY0 + 2.0f * rowStep + 14.0f;
            lg::putTextCmd(ctx, out, "Components", sbR.x + 16.0f, hdrY, 11.5f,
                           lg::FontWeight::Semibold, tc.textSecondary, 0, 2, sbClip);
        }

        auto rowTopFor = [&](float fIdx) -> float {
            if (!sidebarFloating_) return topY0 + fIdx * rowStep;
            float extra = (fIdx <= 1.0f) ? 0.0f : ((fIdx >= 2.0f) ? secGap : lg::lerpf(0.0f, secGap, fIdx - 1.0f));
            return topY0 + fIdx * rowStep + extra;
        };

        float selY = rowTopFor(sidebarSelPos_.value);
        lg::Rect selR = {sbR.x + rowPadX, selY, sbR.w - rowPadX * 2.0f, rowH};
        float sbl = lg::clampf(sidebarSelLens_.value, 0.0f, 1.0f);
        if (sbl < 0.92f) {
            float op = 1.0f - sbl;
            lg::Vec4 selFill = darkMode_ ? lg::Vec4::rgba(1, 1, 1, 0.11f * op)
                                         : lg::Vec4::rgba(0, 0, 0, 0.065f * op);
            out.uiOverlayRects.push_back(lg::makeRectCmd(ctx, selR, rowRad, selFill, {}, 0.0f, {}, 0.0f, 0.0f, sbClip));
        }

        for (int i = 0; i < 5; ++i) {
            lg::Rect rr = {sbR.x + rowPadX, rowTopFor((float)i), sbR.w - rowPadX * 2.0f, rowH};
            cachedCtrlSidebarRows_[i] = rr;
            bool sel = (sidebarSelected_ == i);
            bool hov = rr.contains(mouse_) && !sel;
            bool match = containsCaseInsensitive(kRows[i].name, searchEdit_.text);
            float dim = match ? 1.0f : 0.28f;
            if (hov) {
                out.uiOverlayRects.push_back(lg::makeRectCmd(ctx, rr, rowRad,
                                                             darkMode_ ? lg::Vec4::rgba(1, 1, 1, 0.055f) : lg::Vec4::rgba(0, 0, 0, 0.035f),
                                                             {}, 0.0f, {}, 0.0f, 0.0f, sbClip));
            }
            // Monochrome Finder-style icons & clean primary text (zero noisy pills or neon clutter)
            lg::Vec4 icCol = sidebarFloating_ ? tc.textPrimary : (sel ? tc.accentBlue : tc.textSecondary);
            lg::Vec4 txCol = tc.textPrimary;
            if (sidebarFloating_) icCol.w *= 0.80f;
            if (!sel && !sidebarFloating_) txCol = tc.textSecondary;
            icCol.w *= dim;
            txCol.w *= dim;
            lg::putTextCmd(ctx, out, kRows[i].ic, rr.x + 17.0f, rr.center().y, 13.5f, lg::FontWeight::Regular, icCol, 1, 2, sbClip);
            lg::putTextCmd(ctx, out, kRows[i].name, rr.x + 34.0f, rr.center().y, 13.0f,
                           sel ? lg::FontWeight::Medium : lg::FontWeight::Regular, txCol, 0, 2, sbClip);
        }

        // Gliding Tier-6 crystal lens bubble while dragging rows
        if (sbl > 0.02f) {
            lg::Rect lr = {selR.x - 5.0f * sbl, selR.y - 4.0f * sbl, selR.w + 10.0f * sbl, selR.h + 8.0f * sbl};
            float wob = lg::clampf(lg::defaultLiquidGel().wobble.value, -0.14f, 0.20f);
            float sx = 1.0f + wob * sbl;
            float sy = 1.0f / std::sqrt(std::max(0.75f, sx));
            lg::GlassCmdGPU lc = lg::makeGlassCmd(ctx, lr, lr.h * 0.5f, lg::GlassVariant::LensKnob,
                                                  {}, sbClip, 0.0f, 0.0f, 0.0f, 1.0f, sx, sy);
            lc.refractionAmount *= sbl;
            lc.dispersion *= sbl;
            lc.rimHighlightAmount *= sbl;
            lc.shadowAlpha *= sbl;
            out.glassTopLens.push_back(lc);
        }

        // Minimal canonical Docked | Floating switcher cleanly inset at bottom
        cachedCtrlSidebarStyleSeg_ = {sbR.x + 10.0f, sbR.bottom() - 34.0f, sbR.w - 20.0f, 24.0f};
        lg::drawNativeSegmented(ctx, out, tc, cachedCtrlSidebarStyleSeg_, {"Docked", "Floating"},
                                sidebarFloating_ ? 1 : 0, sidebarStylePos_.value, sbClip, true);
    }

    // Sidebar-owned Hide/Show Toggle Button: lives inside sidebar top-right when shown,
    // smoothly glides beside traffic lights as sidebar hides/shows (honors SidebarToggleButtonConfig).
    lg::drawSidebarToggleButton(ctx, out, tc, sbW, sbVis, sidebarStylePos_.value, 10.0f, &sidebarCfg_,
                                sbToggleSpring_.hover.value, sbToggleSpring_.press.value,
                                sbToggleSpring_.scale.value);

    // Open Pop-up Glass Menu: aligned directly OVER Pop-up button (selected item matches button text!)
    if (ctrlMenuOpen_) {
        cachedCtrlMenuRect_ = lg::computePopUpMenuRect(cachedCtrlMenuBtn_, (int)kMenuLabels.size(), ctrlMenuSelected_, vpH_, 214.0f);
        lg::drawGlassMenu(ctx, out, tc, cachedCtrlMenuRect_, kMenuLabels, kMenuKeys, ctrlMenuSelected_, ctrlMenuHovered_);
    }

    // Open SDF-Beak Popover: exact anchor-scaled bouncy NSPopover bloom (0.27s / 0.56 damping)
    if (ctrlPopoverAnim_.value > 0.02f) {
        float pt = ctrlPopoverAnim_.value;
        float baseW = 248.0f, baseH = 142.0f;
        lg::Vec2 anchor = {cachedCtrlPopoverBtn_.center().x, cachedCtrlPopoverBtn_.bottom() + 2.0f};
        float baseX = lg::clampf(anchor.x - baseW * 0.5f, leftOffset + 16.0f, vpW_ - baseW - 16.0f);
        float baseY = cachedCtrlPopoverBtn_.bottom() + 10.0f;
        lg::Rect baseBox = {baseX, baseY, baseW, baseH};
        lg::PopoverTransform xf = lg::drawGlassPopoverFrame(ctx, out, baseBox, anchor, pt);
        cachedCtrlPopoverPanel_ = xf.rect(baseBox);

        lg::Vec2 t1p = xf.pt(baseX + 16.0f, baseY + 24.0f);
        lg::Vec2 t2p = xf.pt(baseX + 16.0f, baseY + 42.0f);
        lg::putTextCmd(ctx, out, "Liquid Glass Popover", t1p.x, t1p.y, 14.0f, lg::FontWeight::Semibold,
                       xf.fade(tc.textPrimary), 0, 2, {}, xf.scale);
        lg::putTextCmd(ctx, out, "Real SDF Beak · 20pt corners", t2p.x, t2p.y, 11.5f, lg::FontWeight::Regular,
                       xf.fade(tc.textSecondary), 0, 2, {}, xf.scale);

        lg::Rect pBtn1 = xf.rect({baseX + 16.0f, baseY + 64.0f, baseW - 32.0f, 28.0f});
        cachedCtrlPopoverDarkBtn_ = pBtn1;
        out.uiOverlayRects.push_back(lg::makeRectCmd(ctx, pBtn1, 14.0f * xf.scale, xf.fade(tc.accentBlue)));
        lg::putTextCmd(ctx, out, darkMode_ ? "Switch to Light Mode" : "Switch to Dark Mode",
                       pBtn1.center().x, pBtn1.center().y, 12.5f, lg::FontWeight::Medium,
                       xf.fade(lg::Vec4::rgba(1, 1, 1, 1)), 1, 2, {}, xf.scale);

        lg::Rect pBtn2 = xf.rect({baseX + 16.0f, baseY + 100.0f, baseW - 32.0f, 28.0f});
        cachedCtrlPopoverMotionBtn_ = pBtn2;
        out.uiOverlayRects.push_back(lg::makeRectCmd(ctx, pBtn2, 14.0f * xf.scale, xf.fade(tc.borderedIdle)));
        lg::putTextCmd(ctx, out, paused_ ? "Resume Motion" : "Pause Motion",
                       pBtn2.center().x, pBtn2.center().y, 12.5f, lg::FontWeight::Medium,
                       xf.fade(tc.textPrimary), 1, 2, {}, xf.scale);
    }
}

// ============================================================================
// SCENE 3: OPTICS LAB (Real-Time Shader Parameter & Refraction Workbench)
// ============================================================================

void LiquidGlassDemoApp::applyOpticsPreset(int presetIdx) {
    opticsPreset_ = std::clamp(presetIdx, 0, 4);
    switch (opticsPreset_) {
        case 0: // macOS 27 Clear
            optRefract_.value = 0.64f; optBevel_.value = 0.56f; optBlur_.value = 0.02f;
            optDispersion_.value = 0.14f; optSaturation_.value = 0.36f; optRim_.value = 0.62f;
            optFill_.value = 0.06f; optRadius_.value = 0.44f; optShadow_.value = 0.45f;
            break;
        case 1: // macOS 27 Regular
            optRefract_.value = 0.34f; optBevel_.value = 0.44f; optBlur_.value = 0.96f;
            optDispersion_.value = 0.0f; optSaturation_.value = 0.64f; optRim_.value = 0.72f;
            optFill_.value = 0.28f; optRadius_.value = 0.44f; optShadow_.value = 0.40f;
            break;
        case 2: // Prismatic Crystal
            optRefract_.value = 0.86f; optBevel_.value = 0.78f; optBlur_.value = 0.03f;
            optDispersion_.value = 0.92f; optSaturation_.value = 0.56f; optRim_.value = 0.82f;
            optFill_.value = 0.05f; optRadius_.value = 0.62f; optShadow_.value = 0.56f;
            break;
        case 3: // Deep Frosted
            optRefract_.value = 0.42f; optBevel_.value = 0.52f; optBlur_.value = 1.0f;
            optDispersion_.value = 0.18f; optSaturation_.value = 0.80f; optRim_.value = 0.76f;
            optFill_.value = 0.48f; optRadius_.value = 0.36f; optShadow_.value = 0.52f;
            break;
        case 4: // Heavy Lens
            optRefract_.value = 1.0f; optBevel_.value = 0.92f; optBlur_.value = 0.18f;
            optDispersion_.value = 0.64f; optSaturation_.value = 0.70f; optRim_.value = 0.92f;
            optFill_.value = 0.12f; optRadius_.value = 0.88f; optShadow_.value = 0.66f;
            break;
    }
}

void LiquidGlassDemoApp::handleOpticsMouseDown(lg::Vec2 p) {
    if (cachedOptStageSeg_.contains(p)) {
        float sw = cachedOptStageSeg_.w / 4.0f;
        int idx = std::clamp((int)std::floor((p.x - cachedOptStageSeg_.x) / sw), 0, 3);
        opticsStage_ = static_cast<OpticsStage>(idx);
        return;
    }
    for (int i = 0; i < 5; ++i) {
        if (cachedOptPresetBtns_[i].contains(p)) {
            applyOpticsPreset(i);
            return;
        }
    }
    if (cachedOptResetBtn_.contains(p)) {
        resetCurrentScene();
        return;
    }
    SliderState* list[10] = {
        &optRefract_, &optBevel_, &optBlur_, &optDispersion_, &optSaturation_,
        &optRim_, &optFill_, &optRadius_, &optShadow_, &optHdrShine_
    };
    for (int i = 0; i < 10; ++i) {
        if (cachedOptSliders_[i].inset(-8.0f, -12.0f).contains(p)) {
            list[i]->dragging = true;
            list[i]->value = lg::sliderValueFromX(cachedOptSliders_[i], p.x);
            return;
        }
    }
    // Check draggable specimens in reverse (front-most first)
    for (int i = 2; i >= 0; --i) {
        if (cachedOptSpecRects_[i].contains(p)) {
            optDragSpec_ = i;
            optGrabOff_ = p - optSpecPos_[i].value();
            return;
        }
    }
}

void LiquidGlassDemoApp::drawOpticsScene(const lg::ElementContext& ctx, lg::DrawList& out, const lg::ThemeColors& tc) {
    float pad = 28.0f;
    float inspW = 316.0f;
    lg::Rect stage = {pad, 74.0f, vpW_ - pad * 2.0f - inspW - 18.0f, vpH_ - 98.0f};
    lg::Rect insp  = {stage.right() + 18.0f, 74.0f, inspW, stage.h};
    cachedOptStage_ = stage;

    // 1. High-contrast selectable optical stage (clean corner margins)
    lg::Vec4 stageBase = darkMode_ ? lg::Vec4::hex(0x0D111C, 1.0f) : lg::Vec4::hex(0x111828, 1.0f);
    if (opticsStage_ == OpticsStage::Editorial) {
        stageBase = darkMode_ ? lg::Vec4::hex(0x10131C, 1.0f) : lg::Vec4::hex(0xF6F4EE, 1.0f);
    }
    out.backdropRects.push_back(lg::makeRectCmd(ctx, stage, 30.0f, stageBase,
                                                lg::Vec4::rgba(1, 1, 1, darkMode_ ? 0.18f : 0.30f), 1.0f,
                                                lg::Vec4::rgba(0, 0, 0, darkMode_ ? 0.42f : 0.16f), 26.0f, 12.0f,
                                                {}, opticsStage_ == OpticsStage::Mesh ? 3.0f : 0.0f));

    if (opticsStage_ == OpticsStage::Stripes) {
        static constexpr uint32_t kPal[7] = {0xFF3B4E, 0xFF9F1C, 0x18D68C, 0x0A84FF, 0x9B5CFF, 0xF7F9FF, 0x161B26};
        drawCleanClippedBars(ctx, out, stage, 22.0f, kPal, 7, 22.0f, 2.0f, 0.96f, 0.92f, 74.0f, 24.0f);
        int rows = 14;
        for (int r = 0; r < rows; ++r) {
            float hy = stage.y + 92.0f + r * ((stage.h - 132.0f) / (rows - 1));
            out.backdropRects.push_back(lg::makeRectCmd(ctx, {stage.x + 22.0f, hy, stage.w - 44.0f, 1.5f}, 0.75f,
                                                        lg::Vec4::rgba(1, 1, 1, 0.56f)));
        }
    } else if (opticsStage_ == OpticsStage::Editorial) {
        lg::Vec4 ink = darkMode_ ? lg::Vec4::rgba(1, 1, 1, 0.92f) : lg::Vec4::hex(0x12151F, 0.92f);
        lg::Vec4 accent1 = lg::Vec4::hex(0xFF3B5C, 0.90f);
        lg::Vec4 accent2 = lg::Vec4::hex(0x0A84FF, 0.88f);
        lg::Vec4 accent3 = lg::Vec4::hex(0xFFB82E, 0.90f);
        out.backdropRects.push_back(lg::makeRectCmd(ctx, {stage.x + 68.0f, stage.y + 126.0f, 220.0f, 220.0f}, 110.0f, accent1));
        out.backdropRects.push_back(lg::makeRectCmd(ctx, {stage.right() - 290.0f, stage.y + 188.0f, 230.0f, 230.0f}, 115.0f, accent2));
        out.backdropRects.push_back(lg::makeRectCmd(ctx, {stage.center().x - 105.0f, stage.bottom() - 255.0f, 210.0f, 210.0f}, 105.0f, accent3));
        lg::putTextCmd(ctx, out, "Aa Bb", stage.center().x, stage.y + 218.0f, 118.0f, lg::FontWeight::Bold, ink, 1, 0);
        lg::putTextCmd(ctx, out, "REFRACTION", stage.center().x, stage.y + 346.0f, 74.0f, lg::FontWeight::Bold, ink, 1, 0);
        lg::putTextCmd(ctx, out, "1.52 IOR · CAUSTICS · FRESNEL · SNELL", stage.center().x, stage.y + 420.0f, 22.0f, lg::FontWeight::Semibold, ink, 1, 0);
        lg::putTextCmd(ctx, out, "0123456789", stage.center().x, stage.y + 506.0f, 82.0f, lg::FontWeight::Bold, ink, 1, 0);
        for (int r = 0; r < 6; ++r) {
            float hy = stage.y + 110.0f + r * 92.0f;
            out.backdropRects.push_back(lg::makeRectCmd(ctx, {stage.x + 32.0f, hy, stage.w - 64.0f, 1.5f}, 0.75f,
                                                        {ink.x, ink.y, ink.z, 0.22f}));
        }
    } else if (opticsStage_ == OpticsStage::Mesh) {
        float d = std::min(stage.w, stage.h) * 0.44f;
        out.backdropRects.push_back(lg::makeRectCmd(ctx, {stage.x + 56.0f, stage.y + 116.0f, d, d}, d * 0.5f, lg::Vec4::hex(0x00E0B8, 0.72f)));
        out.backdropRects.push_back(lg::makeRectCmd(ctx, {stage.right() - d - 56.0f, stage.bottom() - d - 56.0f, d, d}, d * 0.5f, lg::Vec4::hex(0xFF477E, 0.72f)));
        out.backdropRects.push_back(lg::makeRectCmd(ctx, {stage.center().x - d * 0.55f, stage.center().y - d * 0.45f, d * 1.1f, d * 1.1f},
                                                    d * 0.55f, {}, lg::Vec4::rgba(1, 1, 1, 0.72f), 3.0f));
        lg::putTextCmd(ctx, out, "GLASS", stage.center().x, stage.center().y + 16.0f, 140.0f,
                       lg::FontWeight::Bold, lg::Vec4::rgba(1, 1, 1, 0.88f), 1, 0);
    } else { // Checker
        float cell = 42.0f;
        float y0 = stage.y + 78.0f;
        int cols = (int)std::floor((stage.w - 48.0f) / cell);
        int rows = (int)std::floor((stage.h - 106.0f) / cell);
        float ox = stage.center().x - cols * cell * 0.5f;
        static constexpr uint32_t kCPal[4] = {0xF7F9FF, 0x0A84FF, 0xFF3B6B, 0x00D4A8};
        for (int r = 0; r < rows; ++r) {
            for (int c = 0; c < cols; ++c) {
                if ((r + c) % 2 == 0) continue;
                out.backdropRects.push_back(lg::makeRectCmd(ctx, {ox + c * cell, y0 + r * cell, cell - 2.0f, cell - 2.0f},
                                                            6.0f, lg::Vec4::hex(kCPal[(r + c / 2) % 4], 0.90f)));
            }
        }
    }

    // Stage header & background selector chips
    bool lightStageHeader = (opticsStage_ == OpticsStage::Editorial && !darkMode_);
    lg::Vec4 hdrCol = lightStageHeader ? lg::Vec4::hex(0x12151F, 0.92f) : lg::Vec4::rgba(1, 1, 1, 0.96f);
    lg::putTextCmd(ctx, out, "Optical Calibration Stage", stage.x + 26.0f, stage.y + 34.0f, 17.5f, lg::FontWeight::Bold, hdrCol, 0, 1);
    lg::putTextCmd(ctx, out, "Drag any specimen over edges to inspect live refraction & dispersion",
                   stage.x + 26.0f, stage.y + 53.0f, 11.0f, lg::FontWeight::Regular,
                   {hdrCol.x, hdrCol.y, hdrCol.z, 0.66f}, 0, 1);

    lg::ThemeColors segTc = lg::makeThemeColors(!lightStageHeader);
    cachedOptStageSeg_ = {stage.right() - 280.0f, stage.y + 24.0f, 254.0f, 24.0f};
    lg::drawNativeSegmented(ctx, out, segTc, cachedOptStageSeg_, {"Stripes", "Type", "Mesh", "Checker"},
                            (int)opticsStage_, opticsStagePos_.value);

    // Initialize 3 draggable optical specimens
    if (!optSpecInit_) {
        for (int i = 0; i < 3; ++i) {
            optSpecPos_[i].snap({stage.x + stage.w * optSpecRel_[i].x, stage.y + stage.h * optSpecRel_[i].y});
        }
        optSpecInit_ = true;
    }

    float pRefract = optRefract_.value * 64.0f;
    float pBevel   = 4.0f + optBevel_.value * 36.0f;
    float pBlur    = optBlur_.value;
    float pDisp    = optDispersion_.value * 4.5f;
    float pSat     = 0.5f + optSaturation_.value * 1.7f;
    float pRim     = optRim_.value * 1.25f;
    float pFill    = optFill_.value * 0.65f;
    float pRad     = 8.0f + optRadius_.value * 72.0f;
    float pShadow  = optShadow_.value * 0.55f;

    // Specimen 0: Primary Tunable Squircle Card (reflects all 9 sliders directly!)
    {
        lg::Vec2 c = optSpecPos_[0].value();
        lg::Rect r = {c.x - 132.0f, c.y - 102.0f, 264.0f, 204.0f};
        cachedOptSpecRects_[0] = r;
        lg::GlassCmdGPU g = lg::makeGlassCmd(ctx, r, std::min(pRad, 100.0f), lg::GlassVariant::Clear, {},
                                             {stage.x + 4, stage.y + 4, stage.w - 8, stage.h - 8},
                                             r.contains(mouse_) ? 0.8f : 0.0f, optDragSpec_ == 0 ? 0.9f : 0.0f);
        g.refractionAmount = pRefract;
        g.refractionHeight = pBevel;
        g.blurMix = std::max(0.015f, pBlur); // stay in main customizable shader path
        g.dispersion = pDisp;
        g.saturation = pSat;
        g.rimHighlightAmount = pRim;
        g.fillColor = darkMode_ ? lg::Vec4::rgba(0.14f, 0.16f, 0.22f, pFill)
                                : lg::Vec4::rgba(1.0f, 1.0f, 1.0f, pFill);
        g.faceBlack = darkMode_ ? 0.04f : (pBlur * 0.26f);
        g.shadowAlpha = pShadow;
        g.shadowBlur = 22.0f;
        out.glassMain.push_back(g);

        lg::putTextCmd(ctx, out, "Squircle", r.center().x, r.bottom() + 14.0f, 11.0f,
                       lg::FontWeight::Semibold, hdrCol, 1, 1);
    }

    // Specimen 1: Circular Convex Glass Disc (same live optics, true Euclidean circle!)
    {
        lg::Vec2 c = optSpecPos_[1].value();
        float d = 186.0f;
        lg::Rect r = {c.x - d * 0.5f, c.y - d * 0.5f, d, d};
        cachedOptSpecRects_[1] = r;
        lg::GlassCmdGPU g = lg::makeGlassCmd(ctx, r, d * 0.5f, lg::GlassVariant::Clear, {},
                                             {stage.x + 4, stage.y + 4, stage.w - 8, stage.h - 8},
                                             r.contains(mouse_) ? 0.8f : 0.0f, optDragSpec_ == 1 ? 0.9f : 0.0f);
        g.refractionAmount = pRefract * 1.15f;
        g.refractionHeight = std::min(pBevel * 1.25f, d * 0.42f);
        g.blurMix = std::max(0.015f, pBlur * 0.45f);
        g.dispersion = pDisp * 1.15f;
        g.saturation = pSat;
        g.rimHighlightAmount = pRim;
        g.fillColor = darkMode_ ? lg::Vec4::rgba(0.14f, 0.16f, 0.22f, pFill * 0.5f)
                                : lg::Vec4::rgba(1.0f, 1.0f, 1.0f, pFill * 0.5f);
        g.shadowAlpha = pShadow;
        g.shadowBlur = 24.0f;
        out.glassMain.push_back(g);

        lg::putTextCmd(ctx, out, "Convex Orb", r.center().x, r.bottom() + 14.0f, 11.0f,
                       lg::FontWeight::Semibold, hdrCol, 1, 1);
    }

    // Specimen 2: Reference Native LiftLayer Crystal Capsule (GlassVariant::LensKnob)
    {
        lg::Vec2 c = optSpecPos_[2].value();
        lg::Rect r = {c.x - 104.0f, c.y - 34.0f, 208.0f, 68.0f};
        cachedOptSpecRects_[2] = r;
        float wob = lg::clampf(lg::defaultLiquidGel().wobble.value, -0.14f, 0.20f);
        float sx = (optDragSpec_ == 2) ? (1.0f + wob) : 1.0f;
        float sy = 1.0f / std::sqrt(std::max(0.75f, sx));
        lg::GlassCmdGPU lc = lg::makeGlassCmd(ctx, r, 34.0f, lg::GlassVariant::LensKnob, {},
                                              {stage.x + 4, stage.y + 4, stage.w - 8, stage.h - 8},
                                              0.0f, 0.0f, 0.0f, 1.0f, sx, sy);
        lc.refractionAmount = 5.2f + optRefract_.value * 6.0f;
        lc.dispersion = 0.65f + optDispersion_.value * 1.4f;
        out.glassOverlay.push_back(lc);

        lg::putTextCmd(ctx, out, "LensKnob", r.center().x, r.bottom() + 14.0f, 11.0f,
                       lg::FontWeight::Semibold, hdrCol, 1, 2);
    }

    // 2. Right Floating Glass Optical Inspector Panel
    lg::GlassCmdGPU ig = lg::makeGlassCmd(ctx, insp, 26.0f, lg::GlassVariant::Regular);
    ig.fillColor = darkMode_ ? lg::Vec4::rgba(0.12f, 0.13f, 0.18f, 0.64f)
                             : lg::Vec4::rgba(1, 1, 1, 0.68f);
    out.glassMain.push_back(ig);

    lg::putTextCmd(ctx, out, "OPTICAL INSPECTOR", insp.x + 20.0f, insp.y + 24.0f, 9.5f, lg::FontWeight::Semibold, tc.textSecondary, 0, 1);
    lg::putTextCmd(ctx, out, "Shader Uniforms", insp.x + 20.0f, insp.y + 44.0f, 17.5f, lg::FontWeight::Bold, tc.textPrimary, 0, 1);

    // Canonical 3 Rg Push Buttons for presets (24pt height, 6pt corners)
    static const char* kOptPresets[5] = {"Clear", "Regular", "Prism", "Frosted", "Heavy Lens"};
    float pw3 = (insp.w - 40.0f - 12.0f) / 3.0f;
    float pw2 = (insp.w - 40.0f - 6.0f) / 2.0f;
    for (int i = 0; i < 5; ++i) {
        lg::Rect pr = (i < 3)
            ? lg::Rect{insp.x + 20.0f + i * (pw3 + 6.0f), insp.y + 66.0f, pw3, 24.0f}
            : lg::Rect{insp.x + 20.0f + (i - 3) * (pw2 + 6.0f), insp.y + 96.0f, pw2, 24.0f};
        cachedOptPresetBtns_[i] = pr;
        bool sel = (opticsPreset_ == i);
        lg::drawPushButton(ctx, out, pr, kOptPresets[i], sel ? tc.accentBlue : tc.borderedIdle,
                           sel ? lg::Vec4::rgba(1, 1, 1, 1) : tc.textPrimary, {}, false, 6.0f);
    }

    // Divider
    out.uiMainRects.push_back(lg::makeRectCmd(ctx, {insp.x + 20.0f, insp.y + 138.0f, insp.w - 40.0f, 0.75f}, 0.0f, tc.separator));

    // 10 Live Crystal Lens Sliders (including adjustable HDR Touch Shine)
    struct ParamRow { const char* label; SliderState* state; char val[20]; };
    ParamRow rows[10] = {
        {"Refraction",      &optRefract_,    ""},
        {"Bevel Width",     &optBevel_,      ""},
        {"Blur Mix",        &optBlur_,       ""},
        {"Dispersion",      &optDispersion_, ""},
        {"Saturation",      &optSaturation_, ""},
        {"Specular Rim",    &optRim_,        ""},
        {"Face Fill",       &optFill_,       ""},
        {"Corner Radius",   &optRadius_,     ""},
        {"Drop Shadow",     &optShadow_,     ""},
        {"HDR Touch Shine", &optHdrShine_,   ""},
    };
    std::snprintf(rows[0].val, 20, "%.0f pt", pRefract);
    std::snprintf(rows[1].val, 20, "%.0f pt", pBevel);
    std::snprintf(rows[2].val, 20, "%.0f%%",  pBlur * 100.0f);
    std::snprintf(rows[3].val, 20, "%.1f pt", pDisp);
    std::snprintf(rows[4].val, 20, "%.2f×",   pSat);
    std::snprintf(rows[5].val, 20, "%.0f%%",  pRim * 100.0f);
    std::snprintf(rows[6].val, 20, "%.0f%%",  pFill * 100.0f);
    std::snprintf(rows[7].val, 20, "%.0f pt", pRad);
    std::snprintf(rows[8].val, 20, "%.0f%%",  pShadow * 100.0f);
    if (optHdrShine_.value <= 0.005f) std::snprintf(rows[9].val, 20, "Off");
    else std::snprintf(rows[9].val, 20, "%.0f%%", optHdrShine_.value * 100.0f);

    float availH = insp.h - 208.0f;
    float stepY = std::min(53.0f, availH / 10.0f);
    for (int i = 0; i < 10; ++i) {
        float ry = insp.y + 150.0f + i * stepY;
        lg::putTextCmd(ctx, out, rows[i].label, insp.x + 20.0f, ry, 11.5f, lg::FontWeight::Medium, tc.textPrimary, 0, 1);
        lg::putTextCmd(ctx, out, rows[i].val, insp.right() - 20.0f, ry, 10.8f, lg::FontWeight::Semibold, tc.accentBlue, 2, 1);
        cachedOptSliders_[i] = {insp.x + 20.0f, ry + 19.0f, insp.w - 40.0f, 4.5f};
        lg::drawLensSlider(ctx, out, tc, cachedOptSliders_[i],
                           rows[i].state->pos.value, rows[i].state->lens.value);
    }

    // Canonical 3 Rg Reset Defaults push button (24pt, 6pt corners)
    cachedOptResetBtn_ = {insp.x + 20.0f, insp.bottom() - 40.0f, insp.w - 40.0f, 24.0f};
    lg::drawPushButton(ctx, out, cachedOptResetBtn_, "Reset Defaults", tc.borderedIdle, tc.textPrimary, {}, false, 6.0f);
}

} // namespace lgdemo
