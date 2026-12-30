#include "demo_app.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace lgdemo {

namespace {

constexpr float kTitlebarH = 56.0f;
constexpr float kToolbarY  = 10.0f;
constexpr float kSidebarW  = 212.0f;

const lg::Vec4 kJewelTintsLight[4] = {
    lg::Vec4::hex(0x007AFF, 0.44f), // Sapphire
    lg::Vec4::hex(0xFF3B6B, 0.42f), // Coral
    lg::Vec4::hex(0x00B87C, 0.40f), // Emerald
    lg::Vec4::hex(0x7A4DFF, 0.44f), // Iris
};

const lg::Vec4 kJewelTintsDark[4] = {
    lg::Vec4::hex(0x0A8FFF, 0.50f), // Sapphire
    lg::Vec4::hex(0xFF4F7D, 0.46f), // Coral
    lg::Vec4::hex(0x18D695, 0.44f), // Emerald
    lg::Vec4::hex(0x9870FF, 0.48f), // Iris
};

} // namespace

lg::Vec4 jewelTintColor(int idx, bool darkMode) {
    int i = std::clamp(idx, 0, 3);
    return darkMode ? kJewelTintsDark[i] : kJewelTintsLight[i];
}

LiquidGlassDemoApp::LiquidGlassDemoApp() {
    sidebarDrag_.onCommit = [this](int row) { sidebarSelected_ = row; };
    windowCfg_.title = "Liquid Glass";
    windowCfg_.defaultWidth = 1280.0f;
    windowCfg_.defaultHeight = 840.0f;
    windowCfg_.minWidth = 960.0f;
    windowCfg_.minHeight = 640.0f;
    windowCfg_.titlebarHeight = kTitlebarH;
    windowCfg_.cornerRadius = 26.0f;
    windowCfg_.trafficLights.spacing = 23.0f;
    for (auto& n : morphNodes_) n = lg::Spring2D{{640.0f, 420.0f}, 0.28f, 0.70f};
    for (auto& p : optSpecPos_) p = lg::Spring2D{{640.0f, 420.0f}, 0.24f, 0.72f};
    applyOpticsPreset(0);
}

void LiquidGlassDemoApp::setViewport(float widthPt, float heightPt) {
    vpW_ = std::max(640.0f, widthPt);
    vpH_ = std::max(480.0f, heightPt);
    optSpecInit_ = false;
}

lg::Rect LiquidGlassDemoApp::trafficLightHitRect() const {
    float f = (activeTab_ == DemoTab::Controls) ? (sidebarAnim_.value * sidebarStylePos_.value) : 0.0f;
    float tlX = lg::lerpf(20.0f, 24.0f, f);
    float tlY = lg::lerpf(21.0f, 27.0f, f);
    return {tlX - 6.0f, tlY - 6.0f, 74.0f, 26.0f};
}

lg::Rect LiquidGlassDemoApp::toolbarThemeBtnRect() const {
    return {vpW_ - 94.0f, kToolbarY, 82.0f, 36.0f};
}

lg::Rect LiquidGlassDemoApp::toolbarSearchRect() const {
    lg::Rect th = toolbarThemeBtnRect();
    float maxW = (vpW_ < 1040.0f) ? 156.0f : searchWidth_.value;
    return {th.x - 8.0f - maxW, kToolbarY, maxW, 36.0f};
}

lg::Rect LiquidGlassDemoApp::controlsSidebarToggleRect() const {
    return lg::computeSidebarToggleRect(vpW_, kSidebarW, sidebarAnim_.value, sidebarStylePos_.value,
                                        kToolbarY, &sidebarCfg_);
}

lg::Rect LiquidGlassDemoApp::topSegmentedRect() const {
    float w = 320.0f;
    lg::Rect sr = toolbarSearchRect();
    float leftEdge = 224.0f;
    if (activeTab_ == DemoTab::Controls) {
        float sbVis = lg::clampf(sidebarAnim_.value, 0.0f, 1.0f);
        float floatT = lg::clampf(sidebarStylePos_.value, 0.0f, 1.0f);
        float shownLeft = lg::lerpf(kSidebarW + 96.0f, 10.0f + kSidebarW + 96.0f, floatT);
        leftEdge = lg::lerpf(224.0f, shownLeft, sbVis);
    }
    float rightEdge = sr.x - 16.0f;
    float cx = (vpW_ - w) * 0.5f;
    float x = lg::clampf(cx, leftEdge, std::max(leftEdge, rightEdge - w));
    return {x, kToolbarY, w, 36.0f};
}

float LiquidGlassDemoApp::galleryContentWidth() const {
    return std::min(vpW_ - 72.0f, 1140.0f);
}

float LiquidGlassDemoApp::galleryContentLeft() const {
    return (vpW_ - galleryContentWidth()) * 0.5f;
}

float LiquidGlassDemoApp::maxScrollForActiveTab() const {
    if (activeTab_ == DemoTab::Gallery) {
        return std::max(0.0f, 1110.0f - vpH_);
    }
    if (activeTab_ == DemoTab::Controls) {
        return std::max(0.0f, 900.0f - vpH_);
    }
    return 0.0f;
}

bool LiquidGlassDemoApp::isEmptyTitlebar(float x, float y) const {
    if (y > kTitlebarH) return false;
    lg::Vec2 p{x, y};
    if (trafficLightHitRect().contains(p)) return false;
    if (topSegmentedRect().inset(-4.0f).contains(p)) return false;
    if (toolbarSearchRect().inset(-3.0f).contains(p)) return false;
    if (toolbarThemeBtnRect().inset(-3.0f).contains(p)) return false;
    if (activeTab_ == DemoTab::Controls && controlsSidebarToggleRect().inset(-3.0f).contains(p)) return false;
    return true;
}

void LiquidGlassDemoApp::selectTab(DemoTab tab, bool snap) {
    int idx = std::clamp((int)tab, 0, 3);
    if ((int)activeTab_ != idx) {
        activeTab_ = static_cast<DemoTab>(idx);
        ctrlMenuOpen_ = false;
        ctrlPopoverOpen_ = false;
        ctrlTextFocused_ = false;
    }
    segPos_.target = (float)idx;
    if (snap) {
        segPos_.snap((float)idx);
        segLens_.snap(0.0f);
    }
}

void LiquidGlassDemoApp::setDarkMode(bool dark) { darkMode_ = dark; }

void LiquidGlassDemoApp::setScrollY(float y, bool snap) {
    int ti = (int)activeTab_;
    float clamped = lg::clampf(y, 0.0f, maxScrollForActiveTab());
    scrollTarget_[ti] = clamped;
    scrollAnim_[ti].target = clamped;
    if (snap) scrollAnim_[ti].snap(clamped);
}

void LiquidGlassDemoApp::setSearchState(const std::string& text, bool focused, bool snap) {
    searchEdit_.setText(text);
    searchFocused_ = focused;
    searchFocus_.target = focused ? 1.0f : 0.0f;
    searchWidth_.target = focused ? 228.0f : 188.0f;
    if (snap) {
        searchFocus_.snap(searchFocus_.target);
        searchWidth_.snap(searchWidth_.target);
    }
}

void LiquidGlassDemoApp::setPopoverOpen(bool open, bool snap) {
    ctrlPopoverOpen_ = open;
    ctrlPopoverAnim_.target = open ? 1.0f : 0.0f;
    if (snap) ctrlPopoverAnim_.snap(open ? 1.0f : 0.0f);
}

void LiquidGlassDemoApp::setControlsMenuOpen(bool open) { ctrlMenuOpen_ = open; }
void LiquidGlassDemoApp::setControlsSidebarFloating(bool floating, bool snap) {
    sidebarFloating_ = floating;
    sidebarStylePos_.target = floating ? 1.0f : 0.0f;
    if (snap) sidebarStylePos_.snap(sidebarStylePos_.target);
}
void LiquidGlassDemoApp::setControlsSidebarOpen(bool open, bool snap) {
    sidebarOpen_ = open;
    sidebarAnim_.target = open ? 1.0f : 0.0f;
    if (snap) sidebarAnim_.snap(sidebarAnim_.target);
}
void LiquidGlassDemoApp::setMorphPreset(MorphPreset preset, bool snap) {
    morphPreset_ = preset;
    morphPresetPos_.target = (float)(int)preset;
    if (snap) morphPresetPos_.snap(morphPresetPos_.target);
}
void LiquidGlassDemoApp::setMorphMaterial(int mat, bool snap) {
    morphMaterial_ = std::clamp(mat, 0, 3);
    morphMatPos_.target = (float)morphMaterial_;
    if (snap) morphMatPos_.snap(morphMatPos_.target);
}
void LiquidGlassDemoApp::setOpticsStage(OpticsStage stage, bool snap) {
    opticsStage_ = stage;
    opticsStagePos_.target = (float)(int)stage;
    if (snap) opticsStagePos_.snap(opticsStagePos_.target);
}

void LiquidGlassDemoApp::holdToolbarLens(bool hold, float dragNormPos) {
    segDragging_ = hold;
    if (hold && dragNormPos >= 0.0f) {
        segPos_.snap(lg::clampf(dragNormPos, 0.0f, 1.0f) * 3.0f);
    } else if (!hold) {
        segPos_.target = (float)(int)activeTab_;
    }
}

void LiquidGlassDemoApp::holdControlsSwitch(int idx, bool hold) {
    if (idx >= 0 && idx < 3) ctrlSwitches_[idx].holding = hold;
}

void LiquidGlassDemoApp::holdControlsSlider(int idx, bool hold) {
    if (idx >= 0 && idx < 3) ctrlSliders_[idx].dragging = hold;
}

void LiquidGlassDemoApp::holdSearchBar(bool hold, float normX) {
    lg::Rect sr = toolbarSearchRect();
    searchPressed_ = hold;
    mouseDown_ = hold;
    if (hold) {
        mouse_ = {sr.x + sr.w * lg::clampf(normX, 0.05f, 0.95f), sr.center().y};
        prevMouse_ = mouse_;
        searchBtnSpring_.hover.snap(1.0f);
        searchBtnSpring_.press.snap(1.0f);
        searchBtnSpring_.scale.snap(1.032f);
    } else {
        searchBtnSpring_.hover.snap(0.0f);
        searchBtnSpring_.press.snap(0.0f);
        searchBtnSpring_.scale.snap(1.0f);
    }
}

void LiquidGlassDemoApp::setControlsTextFocused(bool focused, bool snap) {
    ctrlTextFocused_ = focused;
    ctrlTextFocusAnim_.target = focused ? 1.0f : 0.0f;
    if (snap) ctrlTextFocusAnim_.snap(ctrlTextFocusAnim_.target);
}

void LiquidGlassDemoApp::selectControlsTextWord(size_t pos) {
    ctrlTextEdit_.selectWordAt(pos);
}

void LiquidGlassDemoApp::setHdrShineMode(bool hoverOn, bool pressOn, float intensity) {
    ctrlSwitches_[0].on = hoverOn;
    ctrlSwitches_[0].anim.snap(hoverOn ? 1.0f : 0.0f);
    ctrlSwitches_[1].on = pressOn;
    ctrlSwitches_[1].anim.snap(pressOn ? 1.0f : 0.0f);
    optHdrShine_.snap(lg::clampf(intensity, 0.0f, 1.0f));
}

void LiquidGlassDemoApp::settleSprings(int steps, float dt) {
    bool prevPaused = paused_;
    paused_ = true;
    for (int i = 0; i < steps; ++i) tick(dt);
    paused_ = prevPaused;
}

void LiquidGlassDemoApp::resetCurrentScene() {
    if (activeTab_ == DemoTab::Gallery) {
        galleryMorphSplit_ = false;
        galleryMorphFrosted_ = false;
        galleryDispSlider_.value = 0.22f;
        galleryTintIdx_ = 0;
        setScrollY(0.0f, false);
    } else if (activeTab_ == DemoTab::Morph) {
        morphPreset_ = MorphPreset::Orbit;
        morphMaterial_ = 0;
        morphSmoothSlider_.value = 0.56f;
        morphSizeSlider_.value = 0.52f;
        morphShowGrid_ = true;
    } else if (activeTab_ == DemoTab::Controls) {
        sidebarOpen_ = true;
        sidebarFloating_ = false;
        ctrlMenuOpen_ = false;
        ctrlPopoverOpen_ = false;
        ctrlTextEdit_.setText("Liquid Glass 27");
        searchEdit_.setText("");
        setScrollY(0.0f, false);
    } else if (activeTab_ == DemoTab::Optics) {
        applyOpticsPreset(0);
        optHdrShine_.value = 0.24f;
        optSpecRel_[0] = {0.34f, 0.38f};
        optSpecRel_[1] = {0.69f, 0.36f};
        optSpecRel_[2] = {0.50f, 0.73f};
        optSpecInit_ = false;
    }
}

lg::ElementContext LiquidGlassDemoApp::makeContext() const {
    lg::ElementContext ctx{};
    ctx.vpW = vpW_;
    ctx.vpH = vpH_;
    ctx.time = time_;
    ctx.mouse = gallerySpecSwitch_.on ? mouse_ : lg::Vec2{vpW_ * 0.22f, vpH_ * 0.16f};
    ctx.darkMode = darkMode_;
    ctx.windowActive = windowActive_;
    ctx.pointerDown = mouseDown_;
    float hdrAmt = lg::clampf(optHdrShine_.value, 0.0f, 1.0f);
    ctx.enableHoverHdrShine = ctrlSwitches_[0].on && (hdrAmt > 0.005f);
    ctx.enablePressHdrShine = ctrlSwitches_[1].on && (hdrAmt > 0.005f);
    ctx.hdrHoverShine       = hdrAmt * 0.65f;
    ctx.hdrPressShine       = hdrAmt;
    ctx.hdrMaxHeadroom      = 1.0f + hdrAmt * 1.10f;
    if (activeTab_ == DemoTab::Gallery) {
        ctx.optDispersion = galleryDispSlider_.value * 1.85f;
    } else if (activeTab_ == DemoTab::Controls && !ctrlSwitches_[2].on) {
        ctx.optDispersion = -2.5f;
    }
    return ctx;
}

void LiquidGlassDemoApp::onInput(const lg::InputEvent& ev) {
    switch (ev.type) {
        case lg::InputEvent::FocusGained:
            windowActive_ = true;
            break;
        case lg::InputEvent::FocusLost:
            windowActive_ = false;
            [[fallthrough]];
        case lg::InputEvent::Cancel:
            pressedLight_ = -1;
            if (mouseDown_) {
                mouseDown_ = false;
                handleMouseUp({-100, -100}, true);
            }
            [[fallthrough]];
        case lg::InputEvent::PointerLeave:
            mouse_ = {-100, -100};
            break;
        case lg::InputEvent::Swipe:
        case lg::InputEvent::SmartMagnify:
        case lg::InputEvent::GestureContacts:
        case lg::InputEvent::Magnify:
        case lg::InputEvent::MiddleMouseDown:
        case lg::InputEvent::MiddleMouseUp:
        case lg::InputEvent::ContextMenu:
            break;
        case lg::InputEvent::MouseMove:
            handleMouseMove({ev.x, ev.y});
            break;
        case lg::InputEvent::MouseDown: {
            lg::Vec2 p{ev.x, ev.y};
            mouse_ = p;
            prevMouse_ = p;
            mouseDown_ = true;
            lastClickCount_ = std::max(1, ev.clickCount);
            lastShiftHeld_ = ev.shift;

            // Traffic lights (smoothly animated position matching floating/docked sidebar transition)
            float tlF = (activeTab_ == DemoTab::Controls) ? (sidebarAnim_.value * sidebarStylePos_.value) : 0.0f;
            float tlX = lg::lerpf(20.0f, 24.0f, tlF);
            float tlY = lg::lerpf(21.0f, 27.0f, tlF);
            int tlAction = lg::hitTestTrafficLights(p, tlX, tlY, &windowCfg_.trafficLights);
            if (tlAction >= 0) {
                pressedLight_ = tlAction;
                return;
            }

            // Toolbar Liquid Glass Search Bar (focus, HDR touch shine, clear button, full TextEditState)
            if (!searchEdit_.empty() && cachedSearchClear_.w > 0.0f && cachedSearchClear_.inset(-4.0f).contains(p)) {
                searchEdit_.clear(time_);
                searchFocused_ = true;
                searchPressed_ = true;
                searchTouchPulse_ = 0.20f;
                ctrlTextFocused_ = false;
                return;
            }
            if (toolbarSearchRect().contains(p)) {
                searchFocused_ = true;
                searchPressed_ = true;
                searchTouchPulse_ = 0.22f;
                ctrlTextFocused_ = false;
                searchEdit_.handleMouseDown(p.x, lastClickCount_, lastShiftHeld_, time_);
                return;
            }
            searchFocused_ = false;

            // Top toolbar view segmented pill (hold & glide Tier-6 crystal lens; switch tab ONLY on MouseUp!)
            lg::Rect segR = topSegmentedRect();
            if (segR.contains(p)) {
                segDragging_ = true;
                updateValueDrags(p);
                return;
            }

            // Light/Dark Glass Pill (toggle on MouseUp so holding displays HDR touch shine)
            if (toolbarThemeBtnRect().contains(p)) {
                themeBtnPressed_ = true;
                return;
            }
            if (activeTab_ == DemoTab::Controls && controlsSidebarToggleRect().contains(p)) {
                sbTogglePressed_ = true;
                return;
            }

            // Per-scene mouse down
            if (activeTab_ == DemoTab::Gallery) handleGalleryMouseDown(p);
            else if (activeTab_ == DemoTab::Morph) handleMorphMouseDown(p);
            else if (activeTab_ == DemoTab::Controls) handleControlsMouseDown(p);
            else if (activeTab_ == DemoTab::Optics) handleOpticsMouseDown(p);
            break;
        }
        case lg::InputEvent::MouseUp:
            mouseDown_ = false;
            if (pressedLight_ >= 0) {
                int action = std::exchange(pressedLight_, -1);
                float t = activeTab_ == DemoTab::Controls ? sidebarAnim_.value * sidebarStylePos_.value : 0;
                if (windowAction_ && action == lg::hitTestTrafficLights({ev.x, ev.y},
                    20 + 4*t, 21 + 6*t, &windowCfg_.trafficLights)) windowAction_(action);
                break;
            }
            handleMouseUp({ev.x, ev.y});
            break;
        case lg::InputEvent::Scroll: {
            int ti = (int)activeTab_;
            float maxS = maxScrollForActiveTab();
            if (maxS > 0.5f) {
                scrollTarget_[ti] = lg::clampf(scrollTarget_[ti] - ev.dy * 1.15f, 0.0f, maxS);
                scrollAnim_[ti].target = scrollTarget_[ti];
            }
            break;
        }
        case lg::InputEvent::KeyDown:
            if (mouseDown_ && ev.keyCode == lg::KeyCode::Escape) {
                onInput(lg::InputEvent::signal(lg::InputEvent::Cancel));
                return;
            }
            handleKeyDown(ev);
            break;
    }
}

void LiquidGlassDemoApp::handleMouseMove(lg::Vec2 p) {
    prevMouse_ = mouse_;
    mouse_ = p;

    if (searchEdit_.mouseSelecting) {
        searchEdit_.handleMouseDrag(p.x, time_);
        return;
    }
    if (ctrlTextEdit_.mouseSelecting) {
        ctrlTextEdit_.handleMouseDrag(p.x, time_);
        return;
    }

    if (sidebarDrag_.held() >= 0) {
        sidebarDrag_.input({.type=lg::InputEvent::MouseMove, .x=p.x, .y=p.y}, cachedCtrlSidebar_,
                           sidebarItems_, sidebarCfg_.selection);
        if (sidebarDrag_.dragging()) {
            // Interpolate across the extra section gap in the floating sidebar.
            const auto& rows = cachedCtrlSidebar_.rows;
            float y = sidebarDrag_.centerY();
            for (size_t i = 1; i < rows.size(); ++i) {
                float lo = rows[i-1].center().y, hi = rows[i].center().y;
                if (y > hi && i + 1 < rows.size()) continue;
                sidebarSelPos_.target = float(i-1) + lg::clampf((y-lo) / (hi-lo), 0, 1);
                break;
            }
        }
        return;
    }

    updateValueDrags(p);
    if (segDragging_) return;

    if (morphCursorDragging_) {
        morphDragTarget_ = p;
    }

    if (ctrlMenuOpen_) {
        ctrlMenuHovered_ = -1;
        if (cachedCtrlMenuRect_.contains(p)) {
            float padM = 5.0f;
            float rowH = (cachedCtrlMenuRect_.h - padM * 2.0f) / 5.0f;
            int idx = (int)std::floor((p.y - cachedCtrlMenuRect_.y - padM) / std::max(1.0f, rowH));
            if (idx >= 0 && idx < 5) ctrlMenuHovered_ = idx;
        }
    }

    if (optDragSpec_ >= 0 && optDragSpec_ < 3 && cachedOptStage_.w > 1.0f) {
        lg::Vec2 np = p - optGrabOff_;
        float padX = 56.0f, padY = 46.0f;
        np.x = lg::clampf(np.x, cachedOptStage_.x + padX, cachedOptStage_.right() - padX);
        np.y = lg::clampf(np.y, cachedOptStage_.y + padY, cachedOptStage_.bottom() - padY);
        optSpecPos_[optDragSpec_].setTarget(np);
        optSpecRel_[optDragSpec_].x = (np.x - cachedOptStage_.x) / cachedOptStage_.w;
        optSpecRel_[optDragSpec_].y = (np.y - cachedOptStage_.y) / cachedOptStage_.h;
    }
}

void LiquidGlassDemoApp::updateValueDrags(lg::Vec2 p) {
    if (segDragging_) {
        lg::Rect segR = topSegmentedRect();
        float sw = (segR.w - 8.0f) / 4.0f;
        float pos = lg::clampf((p.x - (segR.x + 4.0f) - sw * 0.5f) / std::max(1.0f, sw), 0.0f, 3.0f);
        segPos_.target = pos;
        return;
    }

    auto dragSlider = [&](SliderState& s, const lg::Rect& r, int ticks = 0) {
        if (!s.dragging || r.w <= 1.0f) return;
        float nv = lg::sliderValueFromX(r, p.x);
        if (ticks > 1) {
            int ti = std::clamp((int)std::round(nv * (ticks - 1)), 0, ticks - 1);
            if (ti != s.lastTick) {
                s.lastTick = ti;
                lg::defaultLiquidGel().tickPop(); // crisp jelly pop on tick jump
            }
            nv = (float)ti / (float)(ticks - 1);
        }
        s.value = nv;
    };
    dragSlider(galleryDispSlider_, cachedGalleryDispSlider_);
    dragSlider(audioScrub_, cachedAudioScrub_);
    dragSlider(morphSmoothSlider_, cachedMorphSmoothSlider_);
    dragSlider(morphSizeSlider_, cachedMorphSizeSlider_);
    dragSlider(ctrlSliders_[0], cachedCtrlSliders_[0]);
    dragSlider(ctrlSliders_[1], cachedCtrlSliders_[1]);
    dragSlider(ctrlSliders_[2], cachedCtrlSliders_[2], 5);
    SliderState* optList[10] = {
        &optRefract_, &optBevel_, &optBlur_, &optDispersion_, &optSaturation_,
        &optRim_, &optFill_, &optRadius_, &optShadow_, &optHdrShine_
    };
    for (int i = 0; i < 10; ++i) dragSlider(*optList[i], cachedOptSliders_[i]);

    auto dragSwitch = [&](SwitchState& sw, const lg::Rect& r) {
        if (!sw.holding) return;
        if (std::fabs(p.x - sw.downX) > 3.0f) sw.dragged = true;
        if (sw.dragged) {
            sw.on = (p.x >= r.center().x);
        }
    };
    dragSwitch(gallerySpecSwitch_, cachedGallerySwitches_[0]);
    dragSwitch(galleryMotionSwitch_, cachedGallerySwitches_[1]);
    for (int i = 0; i < 3; ++i) dragSwitch(ctrlSwitches_[i], cachedCtrlSwitches_[i]);
}

void LiquidGlassDemoApp::handleMouseUp(lg::Vec2 p, bool cancelled) {
    if (sidebarDrag_.held() >= 0) {
        if (cancelled) sidebarDrag_.cancel();
        else sidebarDrag_.input({.type=lg::InputEvent::MouseUp, .x=p.x, .y=p.y}, cachedCtrlSidebar_,
                                sidebarItems_, sidebarCfg_.selection);
        sidebarSelPos_.target = float(sidebarSelected_);
        return;
    }
    // The release can contain a final movement that never arrived as a move event.
    if (!cancelled) updateValueDrags(p);
    searchEdit_.handleMouseUp();
    ctrlTextEdit_.handleMouseUp();
    if (searchPressed_) {
        searchPressed_ = false;
        searchBtnSpring_.scale.velocity += 2.2f;
    }
    if (themeBtnPressed_) {
        themeBtnPressed_ = false;
        themeBtnSpring_.scale.velocity += 2.2f;
        if (toolbarThemeBtnRect().contains(p)) darkMode_ = !darkMode_;
    }
    if (sbTogglePressed_) {
        sbTogglePressed_ = false;
        sbToggleSpring_.scale.velocity += 2.2f;
        if (activeTab_ == DemoTab::Controls && controlsSidebarToggleRect().contains(p)) sidebarOpen_ = !sidebarOpen_;
    }
    if (segDragging_) {
        segDragging_ = false;
        if (cancelled) segPos_.target = float(activeTab_);
        else selectTab(static_cast<DemoTab>(std::round(segPos_.target)));
    }
    if (pressedHeroCard_ >= 0) pressedHeroCard_ = -1;
    galleryMorphLinkPressed_ = false;
    audioPlayPressed_ = false;

    auto releaseSwitch = [&](SwitchState& sw, const lg::Rect& r) {
        if (sw.holding) {
            if (cancelled) sw.on = sw.original;
            else if (!sw.dragged && r.inset(-8.0f).contains(p)) sw.on = !sw.on;
            sw.holding = false;
            sw.dragged = false;
        }
    };
    releaseSwitch(gallerySpecSwitch_, cachedGallerySwitches_[0]);
    releaseSwitch(galleryMotionSwitch_, cachedGallerySwitches_[1]);
    for (int i = 0; i < 3; ++i) releaseSwitch(ctrlSwitches_[i], cachedCtrlSwitches_[i]);

    galleryDispSlider_.dragging = false;
    audioScrub_.dragging = false;
    morphSmoothSlider_.dragging = false;
    morphSizeSlider_.dragging = false;
    for (auto& sl : ctrlSliders_) sl.dragging = false;
    optRefract_.dragging = optBevel_.dragging = optBlur_.dragging = false;
    optDispersion_.dragging = optSaturation_.dragging = optRim_.dragging = false;
    optFill_.dragging = optRadius_.dragging = optShadow_.dragging = optHdrShine_.dragging = false;

    morphCursorDragging_ = false;
    if (ctrlMenuBtnPressed_) {
        ctrlMenuBtnPressed_ = false;
        if (cachedCtrlMenuBtn_.contains(p)) {
            ctrlMenuOpen_ = !ctrlMenuOpen_;
            ctrlPopoverOpen_ = false;
        }
    }
    if (ctrlPopoverBtnPressed_) {
        ctrlPopoverBtnPressed_ = false;
        if (cachedCtrlPopoverBtn_.contains(p)) {
            ctrlPopoverOpen_ = !ctrlPopoverOpen_;
            ctrlMenuOpen_ = false;
        }
    }
    if (ctrlTextPressed_) {
        ctrlTextPressed_ = false;
        ctrlTextSpring_.scale.velocity += 1.6f;
    }
    ctrlPressedBtn_ = -1;
    optDragSpec_ = -1;
    (void)p;
}

void LiquidGlassDemoApp::handleKeyDown(const lg::InputEvent& ev) {
    // Global Cmd+F (macOS) / Ctrl+F (Windows & Linux) jumps into Search Bar and selects existing query
#if defined(__APPLE__)
    const bool findShortcut = ev.cmd && !ev.alt && !ev.ctrl;
#else
    const bool findShortcut = (ev.ctrl || ev.cmd) && !ev.alt;
#endif
    if (findShortcut && (ev.ch == 'f' || ev.ch == 'F')) {
        searchFocused_ = true;
        ctrlTextFocused_ = false;
        searchEdit_.selectAll(time_);
        return;
    }

    if (searchFocused_) {
        lg::TextEditAction act = searchEdit_.handleKey(ev, time_);
        if (act == lg::TextEditAction::Cancelled) {
            searchFocused_ = false;
        } else if (act == lg::TextEditAction::Submitted) {
            std::string q = searchEdit_.text;
            for (char& ch : q) if (ch >= 'A' && ch <= 'Z') ch = (char)(ch - 'A' + 'a');
            if (q.find("gal") != std::string::npos) selectTab(DemoTab::Gallery);
            else if (q.find("mor") != std::string::npos) selectTab(DemoTab::Morph);
            else if (q.find("con") != std::string::npos || q.find("side") != std::string::npos || q.find("pop") != std::string::npos) selectTab(DemoTab::Controls);
            else if (q.find("opt") != std::string::npos || q.find("lab") != std::string::npos) selectTab(DemoTab::Optics);
            else if (q.find("dark") != std::string::npos) darkMode_ = true;
            else if (q.find("light") != std::string::npos) darkMode_ = false;
            searchFocused_ = false;
        }
        return;
    }

    if (activeTab_ == DemoTab::Controls && ctrlTextFocused_) {
        lg::TextEditAction act = ctrlTextEdit_.handleKey(ev, time_);
        if (act == lg::TextEditAction::Cancelled || act == lg::TextEditAction::Submitted) {
            ctrlTextFocused_ = false;
        }
        return;
    }
    if (ev.keyCode == 53) { // Escape closes overlays
        ctrlMenuOpen_ = false;
        ctrlPopoverOpen_ = false;
        return;
    }
    if (ev.ch == '1') selectTab(DemoTab::Gallery);
    else if (ev.ch == '2') selectTab(DemoTab::Morph);
    else if (ev.ch == '3') selectTab(DemoTab::Controls);
    else if (ev.ch == '4') selectTab(DemoTab::Optics);
    else if (ev.ch == 'd' || ev.ch == 'D') darkMode_ = !darkMode_;
    else if (ev.ch == ' ') {
        paused_ = !paused_;
    } else if (ev.ch == 'r' || ev.ch == 'R') {
        resetCurrentScene();
    }
}

void LiquidGlassDemoApp::tick(float dt) {
    dt = lg::clampf(dt, 0.0f, 1.0f / 24.0f);
    if (!paused_ && galleryMotionSwitch_.on) {
        time_ += dt;
        if (audioPlaying_) {
            audioScrub_.value += dt * 0.012f;
            if (audioScrub_.value > 1.0f) audioScrub_.value = 0.0f;
        }
    }

    // Single canonical drag liquid-gel wobble (0.72s / 0.38 damping) driven strictly by drag speed.
    bool anyLensDrag = segDragging_ || sidebarDrag_.held() >= 0 || (optDragSpec_ == 2) ||
                       gallerySpecSwitch_.holding || galleryMotionSwitch_.holding ||
                       galleryDispSlider_.dragging || audioScrub_.dragging ||
                       morphSmoothSlider_.dragging || morphSizeSlider_.dragging ||
                       optRefract_.dragging || optBevel_.dragging || optBlur_.dragging ||
                       optDispersion_.dragging || optSaturation_.dragging || optRim_.dragging ||
                       optFill_.dragging || optRadius_.dragging || optShadow_.dragging || optHdrShine_.dragging;
    for (const auto& sw : ctrlSwitches_) if (sw.holding) anyLensDrag = true;
    for (const auto& sl : ctrlSliders_) if (sl.dragging) anyLensDrag = true;
    lg::stepDefaultLiquidGel(dt, mouse_.x, mouseDown_, anyLensDrag);

    for (int i = 0; i < 4; ++i) scrollAnim_[i].step(dt);

    segPos_.step(dt);
    lg::stepLensBubbleSpring(segLens_, segDragging_, dt);

    searchFocus_.target = searchFocused_ ? 1.0f : 0.0f;
    searchFocus_.step(dt);
    searchWidth_.target = searchFocused_ ? 228.0f : 188.0f;
    searchWidth_.step(dt);
    if (searchTouchPulse_ > 0.0f) searchTouchPulse_ = std::max(0.0f, searchTouchPulse_ - dt);
    bool searchHov = toolbarSearchRect().contains(mouse_);
    bool searchPrs = searchPressed_ || (searchTouchPulse_ > 0.0f);
    searchBtnSpring_.step(dt, searchHov, searchPrs, 1.032f, 1.012f);

    themeBtnSpring_.step(dt, toolbarThemeBtnRect().contains(mouse_), themeBtnPressed_, 1.032f, 1.012f);
    sbToggleSpring_.step(dt, controlsSidebarToggleRect().contains(mouse_), sbTogglePressed_, 1.042f, 1.016f);

    // Gallery springs
    for (int i = 0; i < 3; ++i) {
        bool hov = (activeTab_ == DemoTab::Gallery) && cachedGalleryHeroCards_[i].contains(mouse_);
        heroCardSprings_[i].step(dt, hov, pressedHeroCard_ == i, 0.975f, 1.014f);
    }
    galleryTintSegPos_.target = (float)galleryTintIdx_;
    galleryTintSegPos_.step(dt);
    galleryMorphSpread_.target = galleryMorphSplit_ ? 1.0f : 0.0f;
    galleryMorphSpread_.step(dt);
    galleryMorphModePos_.target = galleryMorphSplit_ ? 1.0f : 0.0f;
    galleryMorphModePos_.step(dt);
    galleryMorphMatPos_.target = galleryMorphFrosted_ ? 1.0f : 0.0f;
    galleryMorphMatPos_.step(dt);
    galleryMorphOrb_.step(dt);
    gallerySpecSwitch_.step(dt);
    galleryMotionSwitch_.step(dt);
    galleryDispSlider_.step(dt);
    galleryMorphLinkSpring_.step(dt, cachedGalleryMorphLink_.contains(mouse_), galleryMorphLinkPressed_, 0.95f, 1.03f);
    audioScrub_.step(dt);
    audioPlaySpring_.step(dt, cachedAudioPlayBtn_.contains(mouse_), audioPlayPressed_, 0.92f, 1.05f);

    // Morph Lab springs
    morphPresetPos_.target = (float)(int)morphPreset_;
    morphPresetPos_.step(dt);
    morphMatPos_.target = (float)morphMaterial_;
    morphMatPos_.step(dt);
    morphSmoothSlider_.step(dt);
    morphSizeSlider_.step(dt);
    if (morphImpulse_ > 0.001f) morphImpulse_ *= std::pow(0.08f, dt);
    for (int i = 0; i < 8; ++i) morphNodes_[i].step(dt);

    // Controls springs
    sidebarAnim_.target = sidebarOpen_ ? 1.0f : 0.0f;
    sidebarAnim_.step(dt);
    sidebarStylePos_.target = sidebarFloating_ ? 1.0f : 0.0f;
    sidebarStylePos_.step(dt);
    sidebarSelPos_.step(dt);
    lg::stepLensBubbleSpring(sidebarSelLens_, mouseDown_ && sidebarDrag_.held() >= 0, dt);
    for (auto& sw : ctrlSwitches_) sw.step(dt);
    for (auto& sl : ctrlSliders_) sl.step(dt);
    ctrlSegGlassPos_.target = (float)ctrlSegGlass_;
    ctrlSegGlassPos_.step(dt);
    ctrlSegNativePos_.target = (float)ctrlSegNative_;
    ctrlSegNativePos_.step(dt);
    ctrlTextFocusAnim_.target = ctrlTextFocused_ ? 1.0f : 0.0f;
    ctrlTextFocusAnim_.step(dt);
    if (ctrlTextTouchPulse_ > 0.0f) ctrlTextTouchPulse_ = std::max(0.0f, ctrlTextTouchPulse_ - dt);
    ctrlTextSpring_.step(dt, (activeTab_ == DemoTab::Controls) && cachedCtrlTextField_.contains(mouse_),
                         ctrlTextPressed_ || (ctrlTextTouchPulse_ > 0.0f), 1.022f, 1.008f);
    lg::stepPopoverSpring(ctrlPopoverAnim_, ctrlPopoverOpen_, dt);
    for (int i = 0; i < 4; ++i) {
        ctrlBtnSprings_[i].step(dt, cachedCtrlBtns_[i].contains(mouse_), ctrlPressedBtn_ == i, 0.94f, 1.03f);
    }

    // Optics springs
    opticsStagePos_.target = (float)(int)opticsStage_;
    opticsStagePos_.step(dt);
    optRefract_.step(dt);
    optBevel_.step(dt);
    optBlur_.step(dt);
    optDispersion_.step(dt);
    optSaturation_.step(dt);
    optRim_.step(dt);
    optFill_.step(dt);
    optRadius_.step(dt);
    optShadow_.step(dt);
    optHdrShine_.step(dt);
    for (int i = 0; i < 3; ++i) optSpecPos_[i].step(dt);
}

void LiquidGlassDemoApp::buildDrawList(lg::DrawList& out, lg::MetalRenderer& renderer) {
    out.clear();
    lg::ElementContext ctx = makeContext();
    lg::ThemeColors tc = lg::makeThemeColors(darkMode_);

    int ti = (int)activeTab_;
    out.backdrop.viewportW = vpW_;
    out.backdrop.viewportH = vpH_;
    out.backdrop.time = time_;
    out.backdrop.scrollY = scrollAnim_[ti].value;
    out.backdrop.darkMode = darkMode_ ? 1u : 0u;
    out.backdrop.style = 0u; // Pure macOS 27 Window canvas (#FFFFFF / #1E1E1E)
    out.backdrop.sidebarWidth = (activeTab_ == DemoTab::Controls && !sidebarFloating_)
        ? (kSidebarW * sidebarAnim_.value) : 0.0f;

    if (activeTab_ == DemoTab::Gallery) drawGalleryScene(ctx, out, tc);
    else if (activeTab_ == DemoTab::Morph) drawMorphScene(ctx, out, tc);
    else if (activeTab_ == DemoTab::Controls) drawControlsScene(ctx, out, renderer, tc);
    else if (activeTab_ == DemoTab::Optics) drawOpticsScene(ctx, out, tc);

    drawTopChrome(ctx, out, renderer, tc);
}

void LiquidGlassDemoApp::drawEditorialArtCard(const lg::ElementContext& ctx, lg::DrawList& out,
                                              const lg::Rect& r, float radius, int variant, lg::Vec4 clip) {
    // Rich backdrop card rendered in Tier 1 (backdropRects) with every internal shape kept inside
    // the squircle corner arc so rounded corners stay crisp without rectangular clip bleed.
    lg::Vec4 c = (clip.z > 0.0f) ? clip : lg::Vec4{r.x, r.y, r.w, r.h};
    if (variant == 0) {
        out.backdropRects.push_back(lg::makeRectCmd(ctx, r, radius, lg::Vec4::rgba(1, 1, 1, 1),
                                                    {}, 0.0f, lg::Vec4::rgba(0, 0, 0, darkMode_ ? 0.38f : 0.14f),
                                                    26.0f, 12.0f, clip, 3.0f));
        // Full-rounded studio veil (preserves crisp squircle top corners with zero corner bleed)
        out.backdropRects.push_back(lg::makeRectCmd(ctx, r, radius,
                                                    lg::Vec4::rgba(0.05f, 0.06f, 0.13f, darkMode_ ? 0.32f : 0.12f),
                                                    {}, 0.0f, {}, 0.0f, 0.0f, clip));

        // Crisp luminous Bauhaus spheres drifting strictly inside the rounded frame
        float drift = std::sin(time_ * 0.45f) * 10.0f;
        float drift2 = std::cos(time_ * 0.38f) * 9.0f;
        out.backdropRects.push_back(lg::makeRectCmd(ctx, {r.x + 28.0f + drift, r.y + r.h - 228.0f, 200.0f, 200.0f}, 100.0f,
                                                    lg::Vec4::hex(0x00D4A8, 0.72f), {}, 0.0f, {}, 0.0f, 0.0f, c));
        out.backdropRects.push_back(lg::makeRectCmd(ctx, {r.x + r.w * 0.31f - drift2, r.y + 46.0f, 206.0f, 206.0f}, 103.0f,
                                                    lg::Vec4::hex(0xFF9F1C, 0.68f), {}, 0.0f, {}, 0.0f, 0.0f, c));
        out.backdropRects.push_back(lg::makeRectCmd(ctx, {r.right() - 256.0f + drift2, r.y + r.h - 238.0f, 212.0f, 212.0f}, 106.0f,
                                                    lg::Vec4::hex(0xFF2E7E, 0.66f), {}, 0.0f, {}, 0.0f, 0.0f, c));

        // Curated high-contrast optical refraction bars inset cleanly inside the corner arcs
        const uint32_t pal[8] = {
            0x0B1530, 0xF7F9FF, 0x0A84FF, 0xFF3B6B,
            0xFFB82E, 0x15D1A0, 0x6F42FF, 0xFFFFFF
        };
        float bandY = r.y + 122.0f;
        float bandH = r.h - 150.0f;
        float barW = 21.0f;
        float gap = 3.0f;
        float innerW = r.w - 44.0f;
        int count = std::max(1, (int)std::floor((innerW + gap) / (barW + gap)));
        float totalW = count * barW + (count - 1) * gap;
        float startX = r.center().x - totalW * 0.5f;
        for (int i = 0; i < count; ++i) {
            float sx = startX + i * (barW + gap);
            float u = (float)i / std::max(1.0f, (float)count);
            float alpha = (i % 2 == 0) ? 0.56f : 0.42f;
            if (u > 0.34f && u < 0.66f) alpha *= 0.92f;
            out.backdropRects.push_back(lg::makeRectCmd(ctx, {sx, bandY, barW, bandH}, 4.5f,
                                                        lg::Vec4::hex(pal[i % 8], alpha), {}, 0.0f, {}, 0.0f, 0.0f, c));
        }

        // Crisp concentric orbital rings intersecting glass bevels cleanly
        out.backdropRects.push_back(lg::makeRectCmd(ctx, {r.x + 82.0f, r.y + 108.0f, 228.0f, 228.0f}, 114.0f,
                                                    {}, lg::Vec4::rgba(1, 1, 1, 0.62f), 2.0f, {}, 0.0f, 0.0f, c));
        out.backdropRects.push_back(lg::makeRectCmd(ctx, {r.x + 110.0f, r.y + 136.0f, 172.0f, 172.0f}, 86.0f,
                                                    {}, lg::Vec4::rgba(1, 1, 1, 0.38f), 1.5f, {}, 0.0f, 0.0f, c));

        // Precision horizontal hairlines so vertical bevel edges show sharp curvature too
        for (int row = 0; row < 5; ++row) {
            float hy = bandY + 24.0f + row * 46.0f;
            out.backdropRects.push_back(lg::makeRectCmd(ctx, {startX, hy, totalW, 1.5f}, 0.75f,
                                                        lg::Vec4::rgba(1, 1, 1, 0.42f), {}, 0.0f, {}, 0.0f, 0.0f, c));
        }

        // Monumental display poster typography right behind the floating glass edges
        lg::putTextCmd(ctx, out, "OPTICS", r.x + r.w * 0.215f, r.y + 216.0f, 82.0f,
                       lg::FontWeight::Bold, lg::Vec4::rgba(1, 1, 1, 0.92f), 1, 0, c);
        lg::putTextCmd(ctx, out, "27", r.x + r.w * 0.80f, r.y + 218.0f, 112.0f,
                       lg::FontWeight::Bold, lg::Vec4::rgba(1, 1, 1, 0.88f), 1, 0, c);
        lg::putTextCmd(ctx, out, "REFRACT", r.x + r.w * 0.51f, r.y + 290.0f, 50.0f,
                       lg::FontWeight::Bold, lg::Vec4::rgba(0.05f, 0.08f, 0.16f, 0.44f), 1, 0, c);

        // Thin inner glass-edge frame on the poster
        out.backdropRects.push_back(lg::makeRectCmd(ctx, r, radius, {},
                                                    lg::Vec4::rgba(1, 1, 1, darkMode_ ? 0.16f : 0.36f),
                                                    1.0f, {}, 0.0f, 0.0f, clip));
    } else if (variant == 1) {
        // Liquid Morph Ribbon backdrop: deep marine/indigo editorial plate with vivid neon-prism bars
        lg::Vec4 base = darkMode_ ? lg::Vec4::hex(0x0D1324, 1.0f) : lg::Vec4::hex(0x13203B, 1.0f);
        out.backdropRects.push_back(lg::makeRectCmd(ctx, r, radius, base,
                                                    lg::Vec4::rgba(1, 1, 1, 0.18f), 1.0f,
                                                    lg::Vec4::rgba(0, 0, 0, darkMode_ ? 0.34f : 0.14f),
                                                    20.0f, 8.0f, clip));
        // Soft jewel color glows strictly inside rounded frame
        float gd = 166.0f;
        float gy = r.y + 62.0f;
        out.backdropRects.push_back(lg::makeRectCmd(ctx, {r.x + 38.0f, gy, gd, gd}, gd * 0.5f,
                                                    lg::Vec4::hex(0x00C2FF, 0.50f), {}, 0.0f, {}, 0.0f, 0.0f, c));
        out.backdropRects.push_back(lg::makeRectCmd(ctx, {r.center().x - gd * 0.5f, gy - 6.0f, gd, gd}, gd * 0.5f,
                                                    lg::Vec4::hex(0x9B51E0, 0.56f), {}, 0.0f, {}, 0.0f, 0.0f, c));
        out.backdropRects.push_back(lg::makeRectCmd(ctx, {r.right() - gd - 38.0f, gy, gd, gd}, gd * 0.5f,
                                                    lg::Vec4::hex(0xFF4D6D, 0.54f), {}, 0.0f, {}, 0.0f, 0.0f, c));
        // Crisp optical ribs inset cleanly inside corner arcs
        const uint32_t pal[6] = {0x38E8C6, 0x0A99FF, 0xF8FAFF, 0xFF5E7E, 0xFFB830, 0x8F6BFF};
        float bw = 15.0f, bg = 4.0f;
        int n = std::max(1, (int)std::floor((r.w - 40.0f + bg) / (bw + bg)));
        float tw = n * bw + (n - 1) * bg;
        float sx0 = r.center().x - tw * 0.5f;
        for (int i = 0; i < n; ++i) {
            float a = (i % 3 == 0) ? 0.52f : 0.24f;
            out.backdropRects.push_back(lg::makeRectCmd(ctx, {sx0 + i * (bw + bg), r.y + 62.0f, bw, r.h - 82.0f}, 4.0f,
                                                        lg::Vec4::hex(pal[i % 6], a), {}, 0.0f, {}, 0.0f, 0.0f, c));
        }
        for (int k = 0; k < 3; ++k) {
            float hy = r.y + 94.0f + k * 42.0f;
            out.backdropRects.push_back(lg::makeRectCmd(ctx, {sx0, hy, tw, 1.5f}, 0.75f,
                                                        lg::Vec4::rgba(1, 1, 1, 0.44f), {}, 0.0f, {}, 0.0f, 0.0f, c));
        }
        lg::putTextCmd(ctx, out, "LIQUID", r.center().x, r.y + r.h * 0.59f, 76.0f,
                       lg::FontWeight::Bold, lg::Vec4::rgba(1, 1, 1, 0.86f), 1, 0, c);
    } else {
        // Warm sunset editorial swatch strictly contained inside rounded corners
        out.backdropRects.push_back(lg::makeRectCmd(ctx, r, radius, lg::Vec4::hex(darkMode_ ? 0x1E1633 : 0xFFE8DA, 1.0f),
                                                    {}, 0.0f, {}, 0.0f, 0.0f, clip));
        float d1 = std::min(r.w, r.h) * 0.62f;
        out.backdropRects.push_back(lg::makeRectCmd(ctx, {r.x + 18.0f, r.y + 18.0f, d1, d1}, d1 * 0.5f,
                                                    lg::Vec4::hex(0xFF6B4A, darkMode_ ? 0.62f : 0.68f), {}, 0.0f, {}, 0.0f, 0.0f, c));
        out.backdropRects.push_back(lg::makeRectCmd(ctx, {r.right() - d1 - 18.0f, r.bottom() - d1 - 18.0f, d1, d1}, d1 * 0.5f,
                                                    lg::Vec4::hex(0x5E5CE6, darkMode_ ? 0.65f : 0.60f), {}, 0.0f, {}, 0.0f, 0.0f, c));
        float d2 = d1 * 0.78f;
        out.backdropRects.push_back(lg::makeRectCmd(ctx, {r.center().x - d2 * 0.5f, r.center().y - d2 * 0.5f, d2, d2}, d2 * 0.5f,
                                                    lg::Vec4::hex(0xFFBD2E, 0.58f), {}, 0.0f, {}, 0.0f, 0.0f, c));
    }
}

void LiquidGlassDemoApp::drawTopChrome(const lg::ElementContext& ctx, lg::DrawList& out,
                                       lg::MetalRenderer& renderer, const lg::ThemeColors& tc) {
    float curScroll = scrollAnim_[(int)activeTab_].value;
    lg::drawWindowTitlebar(ctx, out, vpW_, curScroll, darkMode_, windowCfg_);

    // macOS Traffic Lights (smoothly glide between window titlebar and floating sidebar top-left)
    float sbVis = (activeTab_ == DemoTab::Controls) ? lg::clampf(sidebarAnim_.value, 0.0f, 1.0f) : 0.0f;
    float floatT = (activeTab_ == DemoTab::Controls) ? lg::clampf(sidebarStylePos_.value, 0.0f, 1.0f) : 0.0f;
    float tlF = sbVis * floatT;
    float tlX = lg::lerpf(20.0f, 24.0f, tlF);
    float tlY = lg::lerpf(21.0f, 27.0f, tlF);
    bool tlHover = lg::Rect{tlX - 6.0f, tlY - 6.0f, 74.0f, 26.0f}.contains(mouse_);
    lg::drawTrafficLights(ctx, out, tlX, tlY, tlHover, &windowCfg_.trafficLights, windowActive_,
        lg::hitTestTrafficLights(mouse_, tlX, tlY, &windowCfg_.trafficLights) == pressedLight_ ? pressedLight_ : -1);

    if (activeTab_ == DemoTab::Controls) {
        // Sidebar toggle button belongs to the sidebar and is drawn by drawControlsScene;
        // smoothly glide the Controls title beside the sidebar (or beside the toggle pill when hidden).
        lg::Rect tbR = controlsSidebarToggleRect();
        float shownTitleX = lg::lerpf(kSidebarW + 18.0f, 10.0f + kSidebarW + 18.0f, floatT);
        float hiddenTitleX = tbR.right() + 14.0f;
        float titleX = lg::lerpf(hiddenTitleX, shownTitleX, sbVis);
        lg::putTextCmd(ctx, out, "Controls", titleX, kToolbarY + 18.0f, 14.5f,
                       lg::FontWeight::Bold, tc.textPrimary, 0, 2);
    } else {
        lg::putTextCmd(ctx, out, "Liquid Glass", 104.0f, kToolbarY + 18.0f, 14.0f,
                       lg::FontWeight::Semibold, tc.textPrimary, 0, 2);
    }

    // 1. Center View Segmented Glass Pill (Gallery | Morph | Controls | Optics) with exact LiftLayer LensKnob
    {
        static const std::vector<std::string> kTabLabels = {"Gallery", "Morph", "Controls", "Optics"};
        lg::drawToolbarSegmented(ctx, out, tc, topSegmentedRect(), kTabLabels,
                                 (int)activeTab_, segPos_.value, segLens_.value);
    }

    // 2. Canonical Toolbar Liquid Glass Search Bar (XL 36pt capsule, HDR touch shine, full macOS editing)
    cachedSearchClear_ = lg::drawGlassSearchBar(ctx, out, renderer, tc, toolbarSearchRect(),
                                                searchEdit_, searchFocused_, searchFocus_.value,
                                                "Search", true, &searchCfg_,
                                                searchBtnSpring_.hover.value,
                                                searchBtnSpring_.press.value,
                                                searchBtnSpring_.scale.value);

    // 3. Canonical Light/Dark Glass Pill (rightmost, 82x36pt)
    lg::Rect tr = toolbarThemeBtnRect();
    out.glassOverlay.push_back(lg::makeGlassCmd(ctx, tr, 18.0f, lg::GlassVariant::ControlPill,
                                                {}, {}, themeBtnSpring_.hover.value, themeBtnSpring_.press.value,
                                                0.0f, themeBtnSpring_.scale.value));
    lg::detail::paintContactLens(ctx, out, out.glassOverlay.back(), out.glassOverlay.back().pressAmount);
    lg::putTextCmd(ctx, out, darkMode_ ? "sf:moon.fill" : "sf:sun.max.fill",
                   tr.x + 21.0f, tr.center().y, 13.0f, lg::FontWeight::Medium, tc.textPrimary, 1, 2);
    lg::putTextCmd(ctx, out, darkMode_ ? "Dark" : "Light",
                   tr.x + 33.0f, tr.center().y, 13.0f, lg::FontWeight::Medium, tc.textPrimary, 0, 2);
}

} // namespace lgdemo
