#pragma once
#include "math_types.hpp"
#include "image.hpp"
#include "glass_params.hpp"
#include <vector>
#include <string>
#include <cstdint>

namespace lg {

enum class BackdropStyle : uint32_t {
    TahoeMesh = 0,     // Rich vibrant macOS-style flowing mesh + colorful cards
    OpticalGrid = 1,   // High-contrast calibration stripes & grid to inspect refraction
    SunsetPhoto = 2,   // Warm editorial gradient + crisp botanical/geometric forms
    PureSurface = 3,   // Clean macOS 27 window canvas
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
    float refractionHeight;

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
    uint32_t toolbarSurface = 0;
    float transparency = 0; // Final coverage reduction, including material, lens and shadow.
};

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

struct DrawList {
    BackdropUniforms backdrop{};
    // Tier 1: Base content & scrolled cards drawn onto the backdrop BEFORE glass
    std::vector<UIRectCmdGPU> backdropRects;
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
    };
    std::vector<TextCall> texts;
    std::vector<ImageCall> images;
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

    // Optional host-owned popup canvas. Set before building a frame, with
    // room beyond the right edge in points. Commands use parent coordinates.
    DrawList* popupTarget = nullptr;
    float popupRoom = 0;
    Rect popupFrame{};
    bool popupIgnoresMouse = false;

    void clear() {
        popupFrame = {};
        popupIgnoresMouse = false;
        backdropRects.clear();
        glassMain.clear();
        uiMainRects.clear();
        glassChrome.clear();
        glassOverlay.clear();
        uiOverlayRects.clear();
        glassTopLens.clear();
        texts.clear();
        images.clear();
        textCursor = false;
    }
};

class MetalRenderer {
public:
    MetalRenderer();
    ~MetalRenderer();

    bool init(void* caMetalLayer, float scaleFactor);
    void resize(int pixelW, int pixelH, float scaleFactor);
    void render(const DrawList& list);
#ifdef __APPLE__
    void renderPopup(void* layer, const DrawList& popup);
#endif
    bool captureNextFrameToPNG(const std::string& path);
    float measureTextWidth(const std::string& text, float sizePt, FontWeight weight);

private:
    struct Impl;
    Impl* impl_ = nullptr;
};

// Platform-neutral alias (Metal on macOS, Direct3D 11 on Windows, OpenGL 3.3 on Linux).
using Renderer = MetalRenderer;

} // namespace lg
