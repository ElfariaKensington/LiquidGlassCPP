#pragma once
#include "math_types.hpp"
#include "image.hpp"
#include "glass_params.hpp"
#include <vector>
#include <string>
#include <cstdint>
#include <functional>
#include <utility>

namespace lg {

enum class BackdropStyle : uint32_t {
    PureSurface = 0,      // Clean macOS 27 window canvas
    OpticalGrid = 1,      // High-contrast calibration stripes & grid to inspect refraction
    TahoeMesh = 2,        // Rich vibrant macOS-style flowing mesh + colorful cards
    SunsetPhoto = 3,      // Warm editorial gradient + crisp botanical/geometric forms
    BehindWindowBlur = 4, // Transparent canvas revealing native behind-window Gaussian blur
};

struct alignas(16) BackdropUniforms {
    float viewportW;
    float viewportH;
    float time;
    float scrollY;
    uint32_t darkMode;
    uint32_t style;
    float sidebarWidth;
    float pad0;
};

// Up to 8 SDF shapes can merge inside a single GlassDrawCmd (NSGlassEffectContainerView)
static constexpr int kMaxShapesPerGroup = 8;

struct alignas(16) GlassShapeGPU {
    float cx, cy;       // center in logical pt
    float hx, hy;       // half-extents in logical pt
    float radius;       // corner radius in pt
    float scale;        // interactive spring scale
    float stretchX;     // horizontal velocity/press stretch
    float stretchY;     // vertical velocity/press stretch
};

struct alignas(16) GlassCmdGPU {
    GlassShapeGPU shapes[kMaxShapesPerGroup];
    uint32_t shapeCount;
    float mergeSmoothness;    // smin k in pt (0 = no merge, ~28-40 = liquid bridge)
    float refractionAmount;
    float refractionHeight; // Negative: flat fill. Zero: soft scroll-edge blur.

    float blurMix;
    float saturation;
    float faceWhite;
    float faceBlack;

    float maxLuma;
    float rimHighlightAmount;
    float rimSpreadRad;
    float bleedAmount;

    float dispersion;
    float shadowOffsetY;
    float shadowBlur;
    float shadowAlpha;

    Vec4 fillColor;
    Vec4 tintColor;

    // Interactive state (macOS 27 effectIsInteractive)
    float pointerX;
    float pointerY;
    float hoverAmount;        // 0..1 spring
    float pressAmount;        // 0..1 spring

    float focusAmount;        // 0..1 focus ring
    uint32_t darkMode;
    float viewportW;
    float viewportH;

    // Clip rect in logical pt (0,0,0,0 = unclipped)
    Vec4 clipRect;

    // Interactive pointer-following HDR/EDR shine controls (0 = off, subtle default ~0.16/0.24)
    float hdrHoverShine;      // Hover shine intensity (0 disables hover shine)
    float hdrPressShine;      // Touch / mouse-down shine intensity (0 disables press shine)
    float hdrMaxHeadroom;     // Max extended-sRGB headroom (1.0 = pure SDR, default ~1.26)
    float hoverRimBias; // 0..1, suppress broad hover lighting while preserving the rim
    uint32_t menuSurface = 0; // Context menu material has a narrow contact line and broad shadow.
    float tabContact = 0; // Nonzero for the selected tab. Controls the narrow outer contour.
    static constexpr uint32_t searchCancel = 7; // Field followed by a round cancel button.
    uint32_t toolbarSurface = 0; // 1–2 toolbar, 3–5 bottom/left/right fade, 6 mirrored extension, 7 search cancel
    float transparency = 0; // Final coverage reduction, including material, lens and shadow.
    // Linear SDR-relative exposure and the display's actual linear headroom.
    // Resting sheen is opt-in via exposure > 1.0; strength scales the fine rim.
    float hdrRestingExposure = 1.0f;
    float hdrRestingRimStrength = .14f;
    float hdrDisplayHeadroom = 1.0f;
    float hdrRestingSheenOpacity = 0.0f; // Optional low-opacity panel-wide exposure lift
    // Behind-window ambient environment reflection tint for glass rims:
    // rgb = ambient desktop color (0..1), a > 0 enables rim blend, a < 0 explicitly opts out.
    Vec4 ambientRimTint{0.0f, 0.0f, 0.0f, 0.0f};
    // Apparent size through a single crystal lens. Zero keeps desktop optics.
    float lensContentScale = 0;
    float lensAxisScale = 0; // Optional long-axis scale for labels anchored to a bar.
    float lensSoftness = 0;  // Blur radius in points as a solid thumb turns clear.
    float contactExposure = 0; // Positive for a round button, negative for a tracking field.
#if defined(__EMSCRIPTEN__)
    // Proximity lights the rim independently of the control's motion springs.
    float lightHover = 0, lightPress = 0;
    float lightPadding[2]{}; // Keep the std140 tail deterministic for frame comparisons.
#endif
};

struct alignas(16) ToolbarReflectionCmdGPU {
    float x, y, w, h;           // Toolbar glass region in logical pt
    float fadeBottom;           // Scroll-edge progressive blur tail below y + h
    float lipHeight;            // Curved top refractive reflection lip height in pt
    float frost;                // User frost amount in pt (0..24)
    float opacity;              // Master fade (0..1)

    float refractionDepth;      // Max downward meniscus reflection reach at top edge in pt
    float dispersion;           // 5-band spectral chromatic aberration strength
    float cornerRadius;         // Window top-corner horizontal bevel radius in pt
    float saturation;           // Vibrancy multiplier inside glass

    Vec4 tintColor;             // Adaptive glass tint (light/dark)
    Vec4 clipRect;              // Optional clip rect in logical pt (z <= 0 = unclipped)

    float viewportW;
    float viewportH;
    uint32_t darkMode;
    uint32_t mode;              // 0 = horizontal top toolbar glass, 1 = vertical rail glass

    float hdrHeadroom;          // Extended-sRGB ceiling (1.0 = pure SDR, ~1.083 on XDR)
    float pad0, pad1, pad2;
};

static_assert(sizeof(ToolbarReflectionCmdGPU) == 112, "Keep the Metal reflection uniforms in sync");

struct alignas(16) UIRectCmdGPU {
    float x, y, w, h;
    float radius;
    float borderWidth;
    float shadowBlur;
    float shadowOffsetY;
    Vec4 fillColor;
    Vec4 borderColor;
    Vec4 shadowColor;
    Vec4 clipRect;            // x, y, w, h (w <= 0 means unclipped)
    float viewportW;
    float viewportH;
    float isCircleOrSoft;     // -1 = pixel-aligned selection, 0 = standard squircle, 1 = focus ring, 2 = scroll fade, 3 = wallpaper, 4..7 = traffic lights, 8/9 = active/inactive capsule, 10 = inactive light, 11 = address ring
    float pad0;
};

struct TextVertexGPU {
    float x, y;
    float u, v;
    float r, g, b, a;
};

enum class FontWeight : uint8_t {
    Regular = 0,
    Medium = 1,
    Semibold = 2,
    Bold = 3,
};

enum class CursorShape : uint8_t {
    Arrow = 0,
    IBeam,
    PointingHand,
    Crosshair,
    OpenHand,
    ClosedHand,
    ResizeLeftRight,
    ResizeUpDown,
    NotAllowed,
};

struct DrawList {
    BackdropUniforms backdrop{};
    // Tier 1: Base content & scrolled cards drawn onto the backdrop BEFORE glass
    std::vector<UIRectCmdGPU> backdropRects;
    // Tier 1.5: Dedicated Liquid Glass toolbar reflection pass (samples Tier 1 before Tier 2 glass pills)
    std::vector<ToolbarReflectionCmdGPU> toolbarReflections;
    // Tier 2: Main Liquid Glass surfaces (Sidebar, Cards, Toolbar, Buttons, Morphing Container, Dock)
    std::vector<GlassCmdGPU> glassMain;
    // Tier 3: Crisp UI elements & labels on top of main glass (also captured for chrome/overlay refraction!)
    std::vector<UIRectCmdGPU> uiMainRects;
    // Tier 3.5: Window Chrome Blur layer (e.g. Frosted Top Bar) composited BEFORE floating toolbar pills
    std::vector<GlassCmdGPU> glassChrome;
    // Tier 4: Floating Toolbar Pills, Dock, Switch/Slider LensKnob, Popover, Menu (samples chrome layer!)
    std::vector<GlassCmdGPU> glassOverlay;
    // Tier 5: Foreground overlay UI (Toolbar labels, Dock icons, Popover/Menu items)
    std::vector<UIRectCmdGPU> uiOverlayRects;
    // Tier 6: Top-most crystal Lens (e.g. held Toolbar Segmented Lens sampling composited Tier 4+5!)
    std::vector<GlassCmdGPU> glassTopLens;

    struct TextCall {
        bool operator==(const TextCall&) const = default;
        std::string text;
        float x, y;
        float sizePt;
        FontWeight weight;
        Vec4 color;
        int align; // 0 = left, 1 = center, 2 = right
        int tier;  // 0 = backdrop, 1 = main UI, 2 = overlay UI
        Vec4 clipRect;
        float drawScale = 1.0f; // GPU quad scale during animations
        bool toolbarCoverage = false; // Grayscale coverage for small Retina toolbar labels
        bool snapToPixels = true; // Disable for continuously translated scroll content.
        float drawScaleY = 0.0f; // Optional vertical GPU quad scale (<= 0 inherits drawScale)
        uint16_t tint = 0; // One-based index into the owning draw list.
    };
    struct TextTint {
        Rect frame;
        Vec4 color;
        float radius;
        bool operator==(const TextTint&) const = default;
    };
    std::vector<TextTint> textTints;
    void tintLastText(TextTint tint) {
        if (texts.empty()) return;
        if (textTints.empty() || textTints.back() != tint) {
            if (textTints.size() == UINT16_MAX) return;
            textTints.push_back(tint);
        }
        texts.back().tint = uint16_t(textTints.size());
    }
    std::vector<TextCall> texts;
    std::vector<ImageCall> images;

    // Overlay z-priority layers. Floating surfaces (panels, popovers, menus, alerts,
    // tooltips) sort cleanly above lower-priority overlay controls regardless of draw order.
    enum class OverlayLayer : uint8_t {
        Content = 0,  // Default overlay controls (toolbar, form controls, scrollbars)
        Panel   = 10, // Floating panels, sheets, revealed menu bar strip
        Popover = 20, // Anchored popovers
        Menu    = 30, // Context menus, PopUpButton dropdowns, menu bar dropdowns
        Alert   = 40, // Modal alerts (dimmer + alert panel)
        Tooltip = 60, // Tooltips (always topmost)
    };

    // A floating surface and its subsequent overlay content form a compositing
    // group. A later group samples the completed earlier groups, including UI.
    struct OverlayStart {
        size_t glass = 0, rects = 0, texts = 0, images = 0;
        uint8_t priority = static_cast<uint8_t>(OverlayLayer::Content);
        bool sameOffsets(const OverlayStart& o) const {
            return glass == o.glass && rects == o.rects && texts == o.texts && images == o.images;
        }
        bool operator==(const OverlayStart&) const = default;
    };
    std::vector<OverlayStart> overlayStarts;
    uint8_t currentOverlayPriority_ = static_cast<uint8_t>(OverlayLayer::Content);

    uint8_t currentOverlayPriority() const { return currentOverlayPriority_; }

    void recordOverlayBoundary(uint8_t priority) {
        OverlayStart start{glassOverlay.size(), uiOverlayRects.size(), texts.size(), images.size(), priority};
        if (overlayStarts.empty() && start.sameOffsets({})) {
            if (priority != static_cast<uint8_t>(OverlayLayer::Content)) overlayStarts.push_back(start);
        } else if (!overlayStarts.empty() && overlayStarts.back().sameOffsets(start)) {
            overlayStarts.back().priority = priority;
        } else {
            overlayStarts.push_back(start);
        }
        currentOverlayPriority_ = priority;
    }

    void beginOverlayGroup(OverlayLayer layer) {
        uint8_t effective = std::max(currentOverlayPriority_, static_cast<uint8_t>(layer));
        recordOverlayBoundary(effective);
    }

    void beginOverlayGroup() {
        beginOverlayGroup(OverlayLayer::Panel);
    }

    void restoreOverlayPriority(uint8_t priority) {
        recordOverlayBoundary(priority);
    }

    struct ScopedOverlayGroup {
        DrawList* list = nullptr;
        uint8_t previousPriority = 0;
        ScopedOverlayGroup(DrawList& out, OverlayLayer layer)
            : list(&out), previousPriority(out.currentOverlayPriority()) {
            uint8_t req = static_cast<uint8_t>(layer);
            uint8_t effective = (req <= previousPriority && previousPriority > 0 && layer != OverlayLayer::Content)
                ? static_cast<uint8_t>(std::min<int>(250, int(previousPriority) + 5))
                : req;
            out.recordOverlayBoundary(effective);
        }
        ~ScopedOverlayGroup() {
            if (list) list->restoreOverlayPriority(previousPriority);
        }
        ScopedOverlayGroup(const ScopedOverlayGroup&) = delete;
        ScopedOverlayGroup& operator=(const ScopedOverlayGroup&) = delete;
    };

    template<class GetOffset>
    uint8_t overlayPriorityAt(size_t index, GetOffset getOffset) const {
        uint8_t prio = static_cast<uint8_t>(OverlayLayer::Content);
        for (const auto& s : overlayStarts) {
            if (getOffset(s) > index) break;
            prio = s.priority;
        }
        return prio;
    }
    uint8_t overlayPriorityAtGlass(size_t index) const {
        return overlayPriorityAt(index, [](const OverlayStart& s) { return s.glass; });
    }
    uint8_t overlayPriorityAtRect(size_t index) const {
        return overlayPriorityAt(index, [](const OverlayStart& s) { return s.rects; });
    }
    uint8_t overlayPriorityAtText(size_t index) const {
        return overlayPriorityAt(index, [](const OverlayStart& s) { return s.texts; });
    }
    uint8_t overlayPriorityAtImage(size_t index) const {
        return overlayPriorityAt(index, [](const OverlayStart& s) { return s.images; });
    }
    bool drawImage(const Image& image, Rect frame, ImageStyle style = {}) {
        if (!image || !(frame.w>0 && frame.h>0) || !std::isfinite(frame.right()) ||
            !std::isfinite(frame.bottom())) return false;
        const Rect& src = style.source;
        if ((src.w != 0 || src.h != 0) && !(src.w > 0 && src.h > 0 && src.x >= 0 && src.y >= 0 &&
            src.right() <= image.width() && src.bottom() <= image.height())) return false;
        size_t n = style.layer == ImageLayer::Backdrop ? backdropRects.size() :
                   style.layer == ImageLayer::Main ? uiMainRects.size() : uiOverlayRects.size();
        images.push_back({image,frame,style,n});
        return true;
    }

    bool textCursor = false; // Request an I-beam over editable text.
    CursorShape cursorShape = CursorShape::Arrow; // Host-requested cursor (e.g. web links).

    // Optional host-owned popup canvas. Set before building a frame, with
    // room beyond the right edge in points. Commands use parent coordinates.
    DrawList* popupTarget = nullptr;
    float popupRoom = 0;
    Rect popupFrame{};
    bool popupIgnoresMouse = false;
    Rect underlayPunchoutRect{};
    // Per-frame ambient behind-window rim reflection override (a > 0 overrides
    // platform-sampled desktop tint; a < 0 disables behind-window rim reflection).
    Vec4 ambientRimTint{0.0f, 0.0f, 0.0f, 0.0f};

    void clear() {
        popupFrame = {};
        popupIgnoresMouse = false;
        underlayPunchoutRect = {};
        ambientRimTint = {0.0f, 0.0f, 0.0f, 0.0f};
        backdropRects.clear();
        toolbarReflections.clear();
        glassMain.clear();
        uiMainRects.clear();
        glassChrome.clear();
        glassOverlay.clear();
        overlayStarts.clear();
        currentOverlayPriority_ = static_cast<uint8_t>(OverlayLayer::Content);
        uiOverlayRects.clear();
        glassTopLens.clear();
        texts.clear();
        textTints.clear();
        images.clear();
        textCursor = false;
        cursorShape = CursorShape::Arrow;
    }
};

// Stats of the floating-point composited frame before SDR PNG conversion.
struct HDRFrameStats {
    int width = 0, height = 0;
    float maxRGB = 0;
    uint64_t pixelsAboveSDR = 0;
    bool valid = false;
};
using HDRFrameCompletion = std::function<void(HDRFrameStats)>;

// Hit and miss counts span the renderer's lifetime. Entry counts reflect
// the current scale and atlas only.
struct TextMetricsStats {
    uint64_t widthHits = 0, widthMisses = 0;
    uint64_t fitHits = 0, fitMisses = 0;
    size_t widthEntries = 0, fitEntries = 0;
};

class MetalRenderer {
public:
    MetalRenderer();
    ~MetalRenderer();

    bool init(void* caMetalLayer, float scaleFactor);
    void resize(int pixelW, int pixelH, float scaleFactor);
    void render(const DrawList& list);
#if defined(_WIN32) || defined(__APPLE__) || defined(__EMSCRIPTEN__)
    // Host display ticks can reuse the last presented frame. Explicit renders
    // and diagnostics always submit, including when the commands are identical.
    bool renderIfChanged(const DrawList& list);
    void invalidateFrame();
#endif
#if defined(__EMSCRIPTEN__)
    void setExtendedOutput(bool enabled);
    void setKeyboardFocus(bool enabled);
    void releaseTransientResources();
#endif
    // Ambient behind-window desktop tint sampled by the window host and applied to
    // glass rim highlights unless overridden or opted out per DrawList or GlassCmdGPU.
    void setBehindWindowTint(Vec4 tint);
    Vec4 behindWindowTint() const;
    bool hasPendingCapture() const;
#ifdef __APPLE__
    bool canPauseDisplayLink() const;
    void setDarkBevel(float radius, float strength, float verticalGain);
    // Supply the scene behind a transparent Metal overlay without presenting it.
    // Refresh after resize or a background change, then call renderPopup.
    bool setPopupBackdrop(Vec4 color, const Image& image = {}, Rect frame = {},
                          ImageScale scale = ImageScale::Stretch);
    // Release temporary Metal targets while keeping the presented frame.
    void releaseTransientResources();
#endif
    // Immediately encodes and submits a replacement frame on the UI thread.
    // Does not guarantee physical display scanout or OS capture timing.
    bool renderImmediate(const DrawList& list,
                         bool waitForCompletion = false,
                         std::function<void(bool completed)> onCompleted = {});
    void renderPopup(void* layer, const DrawList& popup);
    bool captureNextFrameToPNG(const std::string& path);
    // One pending diagnostic. Completion runs on the render caller's thread.
    bool measureNextFrameHDR(HDRFrameCompletion completion);
#ifdef _WIN32
    bool canReuseFrame() const;
    // The window host refreshes swapchain format and headroom when the monitor or HDR mode changes.
    float refreshDisplayHeadroom();
#endif
    float measureTextWidth(const std::string& text, float sizePt, FontWeight weight);
    // End-truncate a label on a UTF-8 boundary, probing up to 256 bytes.
    // Widths smaller than one em produce an empty label.
    std::string fitText(const std::string& text, float width, float sizePt, FontWeight weight);
    TextMetricsStats textMetricsStats() const;

private:
    struct Impl;
    Impl* impl_ = nullptr;
};

// Platform-neutral alias (Metal on macOS, Direct3D 11 on Windows, OpenGL 3.3 on Linux).
using Renderer = MetalRenderer;

#ifdef __APPLE__
// Shared Metal device & serial command queue so external IOSurface blits can
// serialize on the GPU without blocking the main CPU thread on waitUntilCompleted.
void* sharedMetalDeviceHandle();
void* sharedMetalCommandQueueHandle();
#endif

} // namespace lg
