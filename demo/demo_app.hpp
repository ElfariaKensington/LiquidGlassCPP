#pragma once
#include "../src/platform.hpp"
#include "../src/elements.hpp"
#include <array>
#include <functional>
#include <string>
#include <vector>

namespace lgdemo {

enum class DemoTab : int {
    Gallery = 0,
    Morph = 1,
    Controls = 2,
    Optics = 3,
};

enum class MorphPreset : int {
    Orbit = 0,
    Split = 1,
    Cluster = 2,
    Bridge = 3,
    Wave = 4,
};

enum class OpticsStage : int {
    Stripes = 0,
    Editorial = 1,
    Mesh = 2,
    Checker = 3,
};

struct InteractiveSpring {
    lg::Spring1D hover{0.0f, 0.22f, 0.85f};
    lg::Spring1D press{0.0f, 0.16f, 0.68f};
    lg::Spring1D scale{1.0f, 0.24f, 0.65f};

    void step(float dt, bool isHovered, bool isPressed, float pressScale = 0.965f, float hoverScale = 1.015f) {
        hover.target = isHovered ? 1.0f : 0.0f;
        press.target = isPressed ? 1.0f : 0.0f;
        scale.target = isPressed ? pressScale : (isHovered ? hoverScale : 1.0f);
        hover.step(dt);
        press.step(dt);
        scale.step(dt);
    }
};

struct SwitchState {
    bool on = false;
    bool holding = false;
    bool dragged = false;
    bool original = false;
    float downX = 0.0f;
    lg::Spring1D anim{0.0f, 0.24f, 0.72f};
    lg::Spring1D lens{0.0f, 0.26f, 0.74f};

    SwitchState() = default;
    explicit SwitchState(bool initial) : on(initial), anim(initial ? 1.0f : 0.0f, 0.24f, 0.72f) {}

    void begin(float x) {
        original = on;
        downX = x;
        holding = true;
        dragged = false;
    }

    void step(float dt) {
        anim.target = on ? 1.0f : 0.0f;
        anim.step(dt);
        lg::stepLensBubbleSpring(lens, holding, dt);
    }
};

struct SliderState {
    float value = 0.5f; // target normalized 0..1
    lg::Spring1D pos{0.5f, 0.095f, 0.64f}; // elastic thumb tracking matching original library
    bool dragging = false;
    int lastTick = -1;
    lg::Spring1D lens{0.0f, 0.42f, 0.82f};

    SliderState() = default;
    explicit SliderState(float initial, float resp = 0.095f, float damp = 0.64f)
        : value(initial), pos(initial, resp, damp) {}

    void snap(float v) { value = v; pos.snap(v); }

    void step(float dt) {
        pos.target = value;
        pos.step(dt);
        lg::stepLensBubbleSpring(lens, dragging, dt);
    }
};

class LiquidGlassDemoApp final : public lg::PlatformApp {
public:
    LiquidGlassDemoApp();

    const lg::WindowConfig& windowConfig() const override { return windowCfg_; }
    void setViewport(float widthPt, float heightPt) override;
#if defined(__EMSCRIPTEN__)
    bool wantsTextInput() const override { return searchFocused_ || ctrlTextFocused_; }
#endif
    void setWindowActionCallback(std::function<void(int)> cb) override { windowAction_ = std::move(cb); }
    bool isEmptyTitlebar(float x, float y) const override;
    void onInput(const lg::InputEvent& ev) override;
    void tick(float dt) override;
    void buildDrawList(lg::DrawList& out, lg::MetalRenderer& renderer) override;

    // Programmatic helpers for automated verification captures
    void selectTab(DemoTab tab, bool snap = false);
    DemoTab activeTab() const { return activeTab_; }
    void setDarkMode(bool dark);
    void setScrollY(float y, bool snap = false);
    void setSearchState(const std::string& text, bool focused, bool snap = false);
    void setPopoverOpen(bool open, bool snap = false);
    void setControlsMenuOpen(bool open);
    void setControlsSidebarFloating(bool floating, bool snap = false);
    void setControlsSidebarOpen(bool open, bool snap = false);
    lg::Rect sidebarToggleRectForTest() const { return controlsSidebarToggleRect(); }
    void setMorphPreset(MorphPreset preset, bool snap = false);
    void setMorphMaterial(int mat, bool snap = false);
    void setOpticsStage(OpticsStage stage, bool snap = false);
    void applyOpticsPreset(int presetIdx);
    void setTime(float t) { time_ = t; }
    void settleSprings(int steps = 120, float dt = 1.0f / 60.0f);
    void holdToolbarLens(bool hold, float dragNormPos = -1.0f);
    void holdControlsSwitch(int idx, bool hold);
    void holdControlsSlider(int idx, bool hold);
    void holdSearchBar(bool hold, float normX = 0.5f);
    void setControlsTextFocused(bool focused, bool snap = false);
    void selectControlsTextWord(size_t pos);
    void setHdrShineMode(bool hoverOn, bool pressOn, float intensity = 0.24f);
    void setMouseForCapture(float x, float y) { mouse_ = {x, y}; prevMouse_ = {x, y}; }

private:
    // Layout helpers (pure Window canvas: Segmented nav, Search Bar, Light/Dark pill)
    lg::Rect topSegmentedRect() const;
    lg::Rect toolbarSearchRect() const;
    lg::Rect toolbarThemeBtnRect() const;
    lg::Rect controlsSidebarToggleRect() const;
    lg::Rect trafficLightHitRect() const;
    float galleryContentWidth() const;
    float galleryContentLeft() const;
    float maxScrollForActiveTab() const;

    // Hit-testing & input per scene
    void handleGalleryMouseDown(lg::Vec2 p);
    void handleMorphMouseDown(lg::Vec2 p);
    void handleControlsMouseDown(lg::Vec2 p);
    void handleOpticsMouseDown(lg::Vec2 p);
    void handleMouseMove(lg::Vec2 p);
    void updateValueDrags(lg::Vec2 p);
    void handleMouseUp(lg::Vec2 p, bool cancelled = false);
    void handleKeyDown(const lg::InputEvent& ev);

    // Drawing passes
    void drawTopChrome(const lg::ElementContext& ctx, lg::DrawList& out, lg::MetalRenderer& renderer, const lg::ThemeColors& tc);

    void drawGalleryScene(const lg::ElementContext& ctx, lg::DrawList& out, const lg::ThemeColors& tc);
    void drawMorphScene(const lg::ElementContext& ctx, lg::DrawList& out, const lg::ThemeColors& tc);
    void drawControlsScene(const lg::ElementContext& ctx, lg::DrawList& out, lg::MetalRenderer& renderer, const lg::ThemeColors& tc);
    void drawOpticsScene(const lg::ElementContext& ctx, lg::DrawList& out, const lg::ThemeColors& tc);

    // Editorial backdrop artwork helper (Tier 1)
    void drawEditorialArtCard(const lg::ElementContext& ctx, lg::DrawList& out, const lg::Rect& r, float radius, int variant, lg::Vec4 clip = {});

    void resetCurrentScene();
    lg::ElementContext makeContext() const;

    lg::WindowConfig windowCfg_{};
    std::function<void(int)> windowAction_;

    float vpW_ = 1280.0f;
    float vpH_ = 840.0f;
    float time_ = 0.0f;
    bool paused_ = false;
    bool darkMode_ = false;
    // Locked to pure macOS 27 Window background (#FFFFFF / #1E1E1E)
    uint32_t backdropStyle_ = 0u;

    DemoTab activeTab_ = DemoTab::Gallery;
    lg::Vec2 mouse_{640.0f, 420.0f};
    lg::Vec2 prevMouse_{640.0f, 420.0f};
    int pressedLight_ = -1;
    bool windowActive_ = true;
    bool mouseDown_ = false;
    int lastClickCount_ = 1;
    bool lastShiftHeld_ = false;

    // Scrolling (Gallery & Controls)
    std::array<float, 4> scrollTarget_{0.0f, 0.0f, 0.0f, 0.0f};
    std::array<lg::Spring1D, 4> scrollAnim_{
        lg::Spring1D{0.0f, 0.24f, 0.92f},
        lg::Spring1D{0.0f, 0.24f, 0.92f},
        lg::Spring1D{0.0f, 0.24f, 0.92f},
        lg::Spring1D{0.0f, 0.24f, 0.92f},
    };

    // Toolbar view segmented control (with Tier-6 Crystal Lens)
    lg::Spring1D segPos_{0.0f, 0.28f, 0.72f};
    lg::Spring1D segLens_{0.0f, 0.42f, 0.82f};
    bool segDragging_ = false;

    // Toolbar Liquid Glass Search Bar (XL 36pt capsule expanding on focus, HDR touch shine)
    lg::SearchBarConfig searchCfg_{};
    lg::TextEditState searchEdit_{};
    bool searchFocused_ = false;
    bool searchPressed_ = false;
    float searchTouchPulse_ = 0.0f;
    InteractiveSpring searchBtnSpring_;
    lg::Spring1D searchFocus_{0.0f, 0.22f, 0.85f};
    lg::Spring1D searchWidth_{188.0f, 0.26f, 0.80f};
    lg::Rect cachedSearchClear_{};

    // Toolbar Light/Dark pill & Sidebar toggle button
    InteractiveSpring themeBtnSpring_;
    bool themeBtnPressed_ = false;
    InteractiveSpring sbToggleSpring_;
    bool sbTogglePressed_ = false;

    // --- Gallery Scene State ---
    int galleryTintIdx_ = 0; // 0=Blue, 1=Pink, 2=Green, 3=Purple
    lg::Spring1D galleryTintSegPos_{0.0f, 0.25f, 0.76f};
    std::array<InteractiveSpring, 3> heroCardSprings_;
    int pressedHeroCard_ = -1;
    // Gallery morph strip
    bool galleryMorphSplit_ = false;
    bool galleryMorphFrosted_ = false;
    lg::Spring1D galleryMorphSpread_{0.0f, 0.34f, 0.70f};
    lg::Spring1D galleryMorphModePos_{0.0f, 0.25f, 0.76f};
    lg::Spring1D galleryMorphMatPos_{0.0f, 0.25f, 0.76f};
    lg::Spring2D galleryMorphOrb_{{0.0f, 0.0f}, 0.28f, 0.70f};
    bool galleryMorphOrbInit_ = false;
    // Gallery tactile quick card
    SwitchState gallerySpecSwitch_{true};
    SwitchState galleryMotionSwitch_{true};
    SliderState galleryDispSlider_{0.22f};
    InteractiveSpring galleryMorphLinkSpring_;
    bool galleryMorphLinkPressed_ = false;
    // Gallery scrolled Now Playing widget
    bool audioPlaying_ = true;
    SliderState audioScrub_{0.38f};
    InteractiveSpring audioPlaySpring_;
    bool audioPlayPressed_ = false;

    // --- Morph Lab Scene State ---
    MorphPreset morphPreset_ = MorphPreset::Orbit;
    lg::Spring1D morphPresetPos_{0.0f, 0.25f, 0.76f};
    int morphMaterial_ = 0; // 0=Clear, 1=Regular, 2=Tinted, 3=Prism
    lg::Spring1D morphMatPos_{0.0f, 0.25f, 0.76f};
    int morphTintIdx_ = 0;
    bool morphShowGrid_ = true;
    SliderState morphSmoothSlider_{0.56f}; // 0..64 pt
    SliderState morphSizeSlider_{0.52f};   // scale 0.65..1.35
    std::array<lg::Spring2D, 8> morphNodes_;
    bool morphNodesInit_ = false;
    bool morphCursorDragging_ = false;
    lg::Vec2 morphDragTarget_{0.0f, 0.0f};
    float morphImpulse_ = 0.0f;

    // --- Controls Scene State ---
    lg::SidebarConfig sidebarCfg_{};
    bool sidebarOpen_ = true;
    bool sidebarFloating_ = false; // Default: canonical macOS 27 edge-to-edge docked sidebar
    lg::Spring1D sidebarStylePos_{0.0f, 0.30f, 0.82f};
    lg::Spring1D sidebarAnim_{1.0f, 0.38f, 0.86f};
    int sidebarSelected_ = 0;
    lg::Spring1D sidebarSelPos_{0.0f, 0.26f, 0.72f};
    lg::Spring1D sidebarSelLens_{0.0f, 0.42f, 0.82f};
    lg::SidebarSelectionDrag sidebarDrag_;
    std::vector<lg::SidebarItem> sidebarItems_{
        {.label="Overview",   .sfIcon="sf:clock"},
        {.label="Controls",   .sfIcon="sf:slider.horizontal.3"},
        {.label="Materials",  .sfIcon="sf:square.stack.3d.up"},
        {.label="Animations", .sfIcon="sf:bolt"},
        {.label="Overlays",   .sfIcon="sf:rectangle.on.rectangle"},
    };
    std::array<SwitchState, 3> ctrlSwitches_{SwitchState{true}, SwitchState{true}, SwitchState{true}};
    std::array<SliderState, 3> ctrlSliders_{
        SliderState{0.62f, 0.095f, 0.64f},
        SliderState{0.50f, 0.095f, 0.64f},
        SliderState{0.50f, 0.115f, 0.56f}, // stepped tick spring
    };
    int ctrlSegGlass_ = 1;
    lg::Spring1D ctrlSegGlassPos_{1.0f, 0.25f, 0.72f};
    int ctrlSegNative_ = 0;
    lg::Spring1D ctrlSegNativePos_{0.0f, 0.25f, 0.76f};
    std::array<bool, 3> ctrlChecks_{true, true, false};
    int ctrlRadio_ = 0;
    lg::TextEditState ctrlTextEdit_{"Liquid Glass 27"};
    bool ctrlTextFocused_ = false;
    bool ctrlTextPressed_ = false;
    float ctrlTextTouchPulse_ = 0.0f;
    InteractiveSpring ctrlTextSpring_;
    lg::Spring1D ctrlTextFocusAnim_{0.0f, 0.20f, 0.85f};
    lg::Rect cachedCtrlTextClear_{};
    bool ctrlMenuOpen_ = false;
    bool ctrlMenuBtnPressed_ = false;
    int ctrlMenuSelected_ = 0;
    int ctrlMenuHovered_ = -1;
    bool ctrlPopoverOpen_ = false;
    bool ctrlPopoverBtnPressed_ = false;
    lg::Spring1D ctrlPopoverAnim_{0.0f, 0.27f, 0.56f};
    std::array<InteractiveSpring, 4> ctrlBtnSprings_;
    int ctrlPressedBtn_ = -1;

    // --- Optics Lab Scene State ---
    OpticsStage opticsStage_ = OpticsStage::Stripes;
    lg::Spring1D opticsStagePos_{0.0f, 0.25f, 0.76f};
    int opticsPreset_ = 0;
    int opticsTintIdx_ = 0;
    SliderState optRefract_{0.50f};    // 0..2.0x (0.5 -> 1.0x)
    SliderState optBevel_{0.50f};      // 0.2..2.2x
    SliderState optBlur_{0.02f};       // 0..1.0 absolute on hero specimen
    SliderState optDispersion_{0.35f}; // 0..3.5 pt
    SliderState optSaturation_{0.42f}; // 0.5..2.2
    SliderState optRim_{0.55f};        // 0..1.6
    SliderState optFill_{0.12f};       // 0..0.65
    SliderState optRadius_{0.48f};     // 8..72 pt
    SliderState optShadow_{0.45f};     // 0..1.8x
    SliderState optHdrShine_{0.24f};   // 0..1.0 HDR pointer/touch shine intensity (refined default 24%)
    // 3 draggable specimens in Optics stage (relative coords 0..1)
    std::array<lg::Vec2, 3> optSpecRel_{
        lg::Vec2{0.34f, 0.38f},
        lg::Vec2{0.69f, 0.36f},
        lg::Vec2{0.50f, 0.73f},
    };
    std::array<lg::Spring2D, 3> optSpecPos_;
    bool optSpecInit_ = false;
    int optDragSpec_ = -1;
    lg::Vec2 optGrabOff_{0.0f, 0.0f};
    // Dynamic rects computed during layout for accurate hit-testing
    lg::Rect cachedGalleryStage_{};
    lg::Rect cachedGalleryMorph_{};
    lg::Rect cachedGallerySwitches_[2]{};
    lg::Rect cachedGalleryDispSlider_{};
    lg::Rect cachedGalleryMorphLink_{};
    lg::Rect cachedGalleryHeroCards_[3]{};
    lg::Rect cachedGalleryTintSeg_{};
    lg::Rect cachedGalleryMorphModeSeg_{};
    lg::Rect cachedGalleryMorphMatSeg_{};
    lg::Rect cachedAudioScrub_{};
    lg::Rect cachedAudioPlayBtn_{};

    lg::Rect cachedMorphStage_{};
    lg::Rect cachedMorphSmoothSlider_{};
    lg::Rect cachedMorphSizeSlider_{};
    lg::Rect cachedMorphPresetSeg_{};
    lg::Rect cachedMorphMatSeg_{};
    lg::Rect cachedMorphGridBtn_{};

    lg::SidebarLayout cachedCtrlSidebar_;
    lg::Rect cachedCtrlSidebarStyleSeg_{};
    lg::Rect cachedCtrlSwitches_[3]{};
    lg::Rect cachedCtrlSliders_[3]{};
    lg::Rect cachedCtrlSegGlass_{};
    lg::Rect cachedCtrlSegNative_{};
    lg::Rect cachedCtrlChecks_[3]{};
    lg::Rect cachedCtrlRadios_[3]{};
    lg::Rect cachedCtrlTextField_{};
    lg::Rect cachedCtrlMenuBtn_{};
    lg::Rect cachedCtrlMenuRect_{};
    lg::Rect cachedCtrlPopoverBtn_{};
    lg::Rect cachedCtrlPopoverPanel_{};
    lg::Rect cachedCtrlPopoverDarkBtn_{};
    lg::Rect cachedCtrlPopoverMotionBtn_{};
    lg::Rect cachedCtrlBtns_[4]{};

    lg::Rect cachedOptStage_{};
    lg::Rect cachedOptStageSeg_{};
    lg::Rect cachedOptPresetBtns_[5]{};
    lg::Rect cachedOptSliders_[10]{};
    lg::Rect cachedOptResetBtn_{};
    lg::Rect cachedOptSpecRects_[3]{};
};

} // namespace lgdemo
