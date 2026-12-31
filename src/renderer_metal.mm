#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#import <TargetConditionals.h>
#if TARGET_OS_IOS
#import <UIKit/UIKit.h>
#else
#import <Cocoa/Cocoa.h>
#endif
#import <CoreText/CoreText.h>
#import <ImageIO/ImageIO.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include "renderer.hpp"
#include "behind_window_tint.hpp"
#include "text_metrics.hpp"
#include "image_renderer.inl"
#include "frame_history.hpp"
#include "sf_icons.hpp"
#include <unordered_map>
#include <string_view>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace lg {

#if TARGET_OS_IOS
using PlatformFont = UIFont;
using PlatformColor = UIColor;
using PlatformWeight = UIFontWeight;
static const auto PlatformWeightRegular = UIFontWeightRegular;
static const auto PlatformWeightMedium = UIFontWeightMedium;
static const auto PlatformWeightSemibold = UIFontWeightSemibold;
static const auto PlatformWeightBold = UIFontWeightBold;
#else
using PlatformFont = NSFont;
using PlatformColor = NSColor;
using PlatformWeight = NSFontWeight;
static const auto PlatformWeightRegular = NSFontWeightRegular;
static const auto PlatformWeightMedium = NSFontWeightMedium;
static const auto PlatformWeightSemibold = NSFontWeightSemibold;
static const auto PlatformWeightBold = NSFontWeightBold;
#endif

Image loadImage(std::span<const uint8_t> encoded) {
    if (encoded.empty() || encoded.size() > 128u*1024*1024) return {};
    @autoreleasepool {
        NSData* data = [NSData dataWithBytesNoCopy:const_cast<uint8_t*>(encoded.data())
                                            length:encoded.size() freeWhenDone:NO];
        CGImageSourceRef src = CGImageSourceCreateWithData((__bridge CFDataRef)data,nullptr);
        if (!src) return {};
        NSDictionary* props = CFBridgingRelease(CGImageSourceCopyPropertiesAtIndex(src,0,nullptr));
        size_t w = [props[(__bridge NSString*)kCGImagePropertyPixelWidth] unsignedIntegerValue];
        size_t h = [props[(__bridge NSString*)kCGImagePropertyPixelHeight] unsignedIntegerValue];
        CGImageRef bitmap = detail::validImageSize(w,h) ? CGImageSourceCreateImageAtIndex(src,0,nullptr) : nullptr;
        CFRelease(src);
        if (!bitmap) return {};
        Image image;
        image.data_ = std::make_shared<detail::ImageData>();
        auto& dst = *image.data_;
        dst.width = int(w);
        dst.height = int(h);
        dst.pixels.resize(w*h*4);
        auto cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        auto context = CGBitmapContextCreate(dst.pixels.data(),w,h,8,w*4,cs,
                    CGBitmapInfo(kCGImageAlphaPremultipliedLast) | kCGBitmapByteOrder32Big);
        CGColorSpaceRelease(cs);
        if (!context) { CGImageRelease(bitmap); return {}; }
        CGContextDrawImage(context,CGRectMake(0,0,w,h),bitmap);
        CGContextRelease(context);
        CGImageRelease(bitmap);
        dst.revision = detail::nextImageRevision();
        return image;
    }
}

enum class TextCoverage : uint8_t { Standard, Toolbar, OverlayToolbar, MobileLabel };
constexpr float textPaddingPt = 2.f;

template<class String>
struct TextKey {
    String text;
    int size10; // sizePt * 10
    uint8_t weight;
    TextCoverage coverage;
    template<class T> bool operator==(const TextKey<T>& o) const {
        return size10 == o.size10 && weight == o.weight && coverage == o.coverage && text == o.text;
    }
};

using TextRunKey = TextKey<std::string>;
using TextLookup = TextKey<std::string_view>;

struct TextRunKeyHash {
    using is_transparent = void;
    template<class T> size_t operator()(const TextKey<T>& k) const {
        size_t h = std::hash<std::string_view>{}(k.text);
        h ^= (size_t)k.size10 * 2654435761u + 0x9e3779b9 + (h << 6) + (h >> 2);
        h ^= (size_t)k.coverage << 16;
        h ^= (size_t)k.weight * 1315423911u;
        return h;
    }
};

struct CachedTextRun {
    int x, y, w, h;
    float wPt, hPt;
    float rasterScale, sizePt;
    bool ready = false;
    // Only mixed-color lines need an additional texture. Monochrome
    // labels and symbols continue to share the single-channel atlas.
    id<MTLTexture> colorLine = nil;
};

struct BlurParamsGPU {
    float texelW, texelH;
    float offset;
    float pad0;
};

struct TextUniformsGPU {
    float viewportW;
    float viewportH;
};

struct SharedTextAtlas {
    static constexpr int kAtlasSize = 4096;
    uint64_t generation = 0;
    id<MTLTexture> texture = nil;
    int penX = 2;
    int penY = 2;
    int rowH = 0;
    int height = 0;
    std::unordered_map<TextRunKey, CachedTextRun, TextRunKeyHash, std::equal_to<>> cache;

    // Returning to a display scale must restore identical texel coordinates,
    // even if the first frame after the switch draws labels in another order.
    void releasePixels() {
        texture = nil;
        height = 0;
        for (auto& [key, run] : cache) {
            run.colorLine = nil;
            run.ready = false;
        }
    }

    CachedTextRun& place(TextRunKey key, int w, int h, float scale, float sizePt) {
        if (penX + w + 2 >= kAtlasSize) {
            penX = 2;
            penY += rowH + 2;
            rowH = 0;
        }
        if (penY + h + 2 >= kAtlasSize) {
            // Encoded draws retain the previous texture, including on rollover.
            texture = nil;
            height = 0;
            penX = penY = 2;
            rowH = 0;
            cache.clear();
            ++generation;
        }
        CachedTextRun run{penX, penY, w, h, w / scale, h / scale, scale, sizePt};
        penX += w + 2;
        rowH = std::max(rowH, h);
        return cache.emplace(std::move(key), run).first->second;
    }

    void upload(id<MTLDevice> device, CachedTextRun& run, const uint8_t* pixels) {
        const int needed = run.y + run.h + 2;
        if (height < needed) grow(device, needed);
        [texture replaceRegion:MTLRegionMake2D(run.x, run.y, run.w, run.h) mipmapLevel:0
                     withBytes:pixels bytesPerRow:run.w];
        run.ready = true;
    }

    // Grow in powers of two without moving glyph origins or changing the
    // precision of normalized UVs. This shared texture is only read by the GPU.
    void grow(id<MTLDevice> device, int needed) {
        int next = std::max(256, height);
        while (next < needed) next *= 2;
        MTLTextureDescriptor* ad = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatR8Unorm
                                                                                      width:kAtlasSize
                                                                                     height:next
                                                                                  mipmapped:NO];
        ad.usage = MTLTextureUsageShaderRead;
        ad.storageMode = MTLStorageModeShared;
        auto grown = [device newTextureWithDescriptor:ad];
        if (texture) {
            constexpr int rows = 64;
            std::vector<uint8_t> buffer(kAtlasSize * rows);
            for (int y = 0; y < height; y += rows) {
                const auto region = MTLRegionMake2D(0, y, kAtlasSize, rows);
                [texture getBytes:buffer.data() bytesPerRow:kAtlasSize fromRegion:region mipmapLevel:0];
                [grown replaceRegion:region mipmapLevel:0 withBytes:buffer.data() bytesPerRow:kAtlasSize];
            }
        }
        texture = grown;
        height = next;
    }
};

struct ImageTexture { id<MTLTexture> value = nil; };

static PlatformFont* bundledFont(const EmbeddedFonts& fonts, float size, uint8_t weight) {
    auto descriptorFrom = [](std::span<const unsigned char> data) {
        auto bytes = CFDataCreateWithBytesNoCopy(nullptr, data.data(), CFIndex(data.size()), kCFAllocatorNull);
        if (!bytes) return static_cast<CTFontDescriptorRef>(nullptr);
        auto descriptor = CTFontManagerCreateFontDescriptorFromData(bytes);
        CFRelease(bytes);
        return descriptor;
    };
    CTFontDescriptorRef primary = descriptorFrom(fonts.weights[weight]);
    if (!primary) return nil;
    CTFontDescriptorRef symbols = descriptorFrom(fonts.symbols);
    NSDictionary* attributes = symbols ? @{(__bridge NSString*)kCTFontCascadeListAttribute: @[(__bridge id)symbols]} : @{};
    CTFontDescriptorRef descriptor = CTFontDescriptorCreateCopyWithAttributes(primary, (__bridge CFDictionaryRef)attributes);
    PlatformFont* result = CFBridgingRelease(CTFontCreateWithFontDescriptor(descriptor, size, nullptr));
    CFRelease(descriptor);
    if (symbols) CFRelease(symbols);
    CFRelease(primary);
    return result;
}

struct SharedMetalState {
    id<MTLDevice> device = nil;
    id<MTLCommandQueue> queue = nil;
    id<MTLRenderPipelineState> pipeBackdrop = nil;
    id<MTLRenderPipelineState> pipeKawaseDown = nil;
    id<MTLRenderPipelineState> pipeKawaseUp = nil;
    id<MTLRenderPipelineState> pipePopupSource = nil;
    id<MTLRenderPipelineState> pipeGlass = nil;
    id<MTLRenderPipelineState> pipeImage = nil;
    id<MTLRenderPipelineState> pipeUIRect = nil;
    id<MTLRenderPipelineState> pipeBlit = nil;
    id<MTLRenderPipelineState> pipePunchout = nil;
    id<MTLRenderPipelineState> pipeToolbarReflection = nil;
    id<MTLRenderPipelineState> pipeColorText = nil;
    id<MTLRenderPipelineState> pipeText = nil;
    std::unordered_map<int, std::shared_ptr<SharedTextAtlas>> textAtlases;
    std::unordered_map<uint64_t, PlatformFont*> fontCache;
    detail::ImageCache<ImageTexture> imageCache;
    bool initialized = false;

    std::shared_ptr<SharedTextAtlas> atlasForScale(float scale) {
        int key = std::max(50, (int)std::round(scale * 100.0f));
        auto& atlas = textAtlases[key];
        if (!atlas) atlas = std::make_shared<SharedTextAtlas>();
        return atlas;
    }

    PlatformFont* fontFor(int size10, uint8_t weight, PlatformWeight nsWeight) {
        uint64_t key = (uint64_t(uint32_t(size10)) << 8) | uint64_t(weight);
        auto it = fontCache.find(key);
        if (it != fontCache.end()) return it->second;
        PlatformFont* f = nil;
        if (const auto* fonts = embeddedFonts(); fonts && weight < fonts->weights.size())
            f = bundledFont(*fonts, float(size10) * 0.1f, weight);
        if (!f) f = [PlatformFont systemFontOfSize:float(size10) * 0.1f weight:nsWeight];
        if (f) fontCache.emplace(key, f);
        return f;
    }
};

static SharedMetalState& sharedMetalState();

struct MetalRenderer::Impl {
    detail::FrameHistory history;
    detail::GlassInputCache inputCache;
    detail::GlassSlice lastSlice;
    bool constantInput = false;
    unsigned unchangedFrames = 0;
    id<MTLDevice> device = nil;
    id<MTLCommandQueue> queue = nil;
    CAMetalLayer* layer = nil;

    id<MTLRenderPipelineState> pipeBackdrop = nil;
    id<MTLRenderPipelineState> pipeKawaseDown = nil;
    id<MTLRenderPipelineState> pipeKawaseUp = nil;
    id<MTLRenderPipelineState> pipeGlass = nil;
    id<MTLRenderPipelineState> pipeUIRect = nil;
    id<MTLRenderPipelineState> pipeText = nil;
    id<MTLRenderPipelineState> pipeColorText = nil;
    id<MTLRenderPipelineState> pipePopupSource = nil;
    id<MTLRenderPipelineState> pipeBlit = nil;
    id<MTLRenderPipelineState> pipePunchout = nil;
    id<MTLRenderPipelineState> pipeToolbarReflection = nil;

    // midSceneTex holds the input of the final pass. sceneTex can serve as a
    // second target for deep scenes, a parent snapshot or toolbar scratch.
    id<MTLTexture> sceneTex = nil;
    id<MTLTexture> midSceneTex = nil;
    id<MTLTexture> constantTex = nil;
    using BlurTargets = std::array<id<MTLTexture>, detail::BlurPlan::TargetCount>;
    BlurTargets sceneBlur{}, popupBlur{};
    id<MTLTexture> popupSource = nil;
    bool hasParentSnapshot = false;
    bool embedded = false, solidParent = false;
    std::optional<detail::BlurRegion> parentBlur;
    bool parentPopover = false;
    Vec4 darkBevel{4.2f, .16f, .14f, 0};

    std::shared_ptr<SharedTextAtlas> atlas;
    detail::TextMetricsCache textMetrics;
    uint64_t metricsGeneration = 0;

    // Another window using this display scale can roll over the shared
    // atlas. Cold width probes must reserve their original texel positions.
    detail::TextMetricsCache& metrics() {
        if (atlas && metricsGeneration != atlas->generation) {
            textMetrics.clear();
            metricsGeneration = atlas->generation;
        }
        return textMetrics;
    }

    void releaseAtlas() {
        // The scale registry holds one reference in addition to live windows.
        if (atlas.use_count() == 2) atlas->releasePixels();
        atlas.reset();
    }
    ~Impl() { releaseAtlas(); }

    int pixelW = 0;
    int pixelH = 0;
    float scale = 2.0f;

    std::string pendingCapturePath;
    Vec4 behindWindowTint{0.0f, 0.0f, 0.0f, 0.0f};
    Vec4 activeListAmbientRimTint{0.0f, 0.0f, 0.0f, 0.0f};
    HDRFrameCompletion pendingHDRCompletion;

    id<MTLTexture> makeTexture(int w, int h, MTLPixelFormat fmt = MTLPixelFormatRGBA16Float) {
        w = std::max(1, w);
        h = std::max(1, h);
        MTLTextureDescriptor* desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:fmt
                                                                                        width:w
                                                                                       height:h
                                                                                    mipmapped:NO];
        desc.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
        desc.storageMode = MTLStorageModePrivate;
        return [device newTextureWithDescriptor:desc];
    }

    bool ensureTarget(id<MTLTexture> __strong& texture) {
        if (!texture) texture = makeTexture(pixelW, pixelH);
        return texture != nil;
    }

    void resetTargets(int pw, int ph) {
        pixelW = pw;
        pixelH = ph;
        sceneTex = midSceneTex = nil;
        hasParentSnapshot = false;
        sceneBlur = {};
    }

    static PlatformWeight fontWeight(FontWeight weight) {
        PlatformWeight nsWeight = PlatformWeightRegular;
        switch (weight) {
            case FontWeight::Regular:  nsWeight = PlatformWeightRegular;  break;
            case FontWeight::Medium:   nsWeight = PlatformWeightMedium;   break;
            case FontWeight::Semibold: nsWeight = PlatformWeightSemibold; break;
            case FontWeight::Bold:     nsWeight = PlatformWeightBold;     break;
        }
        return nsWeight;
    }

    CTLineRef createLine(const std::string& text, int size10, FontWeight weight,
                         TextCoverage coverage, float rasterScale) {
        const auto nsWeight = fontWeight(weight);
        PlatformFont* font = sharedMetalState().fontFor(size10, (uint8_t)weight, nsWeight);
        NSString* str = [NSString stringWithUTF8String:text.c_str()];
        if (!str) str = @"";
        NSDictionary* attrs = @{
            NSFontAttributeName: font,
            NSForegroundColorAttributeName: [PlatformColor whiteColor]
        };
        // Strengthen the ink without changing glyph advances or truncation.
        if ((coverage == TextCoverage::Toolbar || coverage == TextCoverage::OverlayToolbar) &&
            rasterScale >= 1.5f && weight == FontWeight::Regular) {
            attrs = @{ NSFontAttributeName: font, NSForegroundColorAttributeName: [PlatformColor whiteColor],
                       NSStrokeWidthAttributeName: @(coverage == TextCoverage::OverlayToolbar ? -1.30 : -0.94) };
        }
        NSAttributedString* astr = [[NSAttributedString alloc] initWithString:str attributes:attrs];
        return CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)astr);
    }

    const CachedTextRun& prepareText(const std::string& text, float sizePt, FontWeight weight,
                                     TextCoverage coverage, bool measureOnly = false) {
        if (!atlas) atlas = sharedMetalState().atlasForScale(scale);
        constexpr int kAtlasSize = SharedTextAtlas::kAtlasSize;
        int size10 = (int)std::round(sizePt * 10.0f);
        TextLookup lookup{text, size10, (uint8_t)weight, coverage};
        auto it = atlas->cache.find(lookup);
        if (it != atlas->cache.end() && (it->second.ready || measureOnly)) return it->second;
        auto* existing = it == atlas->cache.end() ? nullptr : &it->second;
        const float rasterScale = existing ? existing->rasterScale : scale;
        if (existing) sizePt = existing->sizePt;
        auto reserveRun = [&](int w, int h) -> CachedTextRun& {
            if (existing) return *existing;
            return atlas->place({text, size10, (uint8_t)weight, coverage}, w, h, rasterScale, sizePt);
        };

        // Use the same analytic masks as GL and D3D for library artwork.
        if (text.rfind("sf:", 0) == 0 || text.rfind("lg:", 0) == 0) {
            std::vector<uint8_t> alpha;
            int wPx = 0, hPx = 0;
            if (text.rfind("lg:", 0) == 0) {
                sficons::rasterizeSymbol(text.substr(3), sizePt, rasterScale, alpha, wPx, hPx);
            } else {
                NSString* symName = [NSString stringWithUTF8String:text.c_str() + 3];
#if TARGET_OS_IOS
                UIImageSymbolWeight symbolWeight = weight == FontWeight::Bold ? UIImageSymbolWeightBold :
                    weight == FontWeight::Semibold ? UIImageSymbolWeightSemibold :
                    weight == FontWeight::Medium ? UIImageSymbolWeightMedium : UIImageSymbolWeightRegular;
                auto cfg = [UIImageSymbolConfiguration configurationWithPointSize:sizePt weight:symbolWeight];
                UIImage* img = [UIImage systemImageNamed:symName withConfiguration:cfg];
#else
                const auto nsWeight = fontWeight(weight);
                NSImageSymbolConfiguration* cfg = [NSImageSymbolConfiguration configurationWithPointSize:sizePt weight:nsWeight];
                NSImage* img = [[NSImage imageWithSystemSymbolName:symName accessibilityDescription:nil] imageWithSymbolConfiguration:cfg];
#endif
                if (img) {
                    CGSize sz = img.size;
                    constexpr float padPt = textPaddingPt;
                    wPx = std::max(2, (int)std::ceil((sz.width + padPt * 2.0) * rasterScale));
                    hPx = std::max(2, (int)std::ceil((sz.height + padPt * 2.0) * rasterScale));
                    std::vector<uint8_t> rgba((size_t)wPx * hPx * 4, 0);
                    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
                    CGContextRef ctx = CGBitmapContextCreate(rgba.data(), wPx, hPx, 8, wPx * 4, cs,
                                                             (uint32_t)kCGImageAlphaPremultipliedLast | (uint32_t)kCGBitmapByteOrder32Big);
                    CGContextScaleCTM(ctx, rasterScale, rasterScale);
#if TARGET_OS_IOS
                    CGContextTranslateCTM(ctx,0,CGFloat(hPx)/rasterScale);
                    CGContextScaleCTM(ctx,1,-1);
                    UIGraphicsPushContext(ctx);
                    [img drawInRect:CGRectMake(padPt,padPt,sz.width,sz.height)];
                    UIGraphicsPopContext();
#else
                    NSGraphicsContext* prev = [NSGraphicsContext currentContext];
                    [NSGraphicsContext setCurrentContext:[NSGraphicsContext graphicsContextWithCGContext:ctx flipped:NO]];
                    [img drawInRect:NSMakeRect(padPt, padPt, sz.width, sz.height) fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1.0];
                    [NSGraphicsContext setCurrentContext:prev];
#endif
                    CGContextRelease(ctx);
                    CGColorSpaceRelease(cs);

                    alpha.resize((size_t)wPx * hPx);
                    for (size_t i = 0; i < alpha.size(); ++i) alpha[i] = rgba[i * 4 + 3];
                } else {
                    sficons::rasterizeSymbol(text.substr(3), sizePt, rasterScale, alpha, wPx, hPx);
                }
            }
            auto& run = reserveRun(wPx, hPx);
            atlas->upload(device, run, alpha.data());
            return run;
        }

        CTLineRef line = createLine(text, size10, weight, coverage, rasterScale);
        CGFloat ascent = 0, descent = 0, leading = 0;
        double widthPt = CTLineGetTypographicBounds(line, &ascent, &descent, &leading);

        constexpr float padPt = textPaddingPt;
        int wPx = std::clamp(int(std::ceil((widthPt + padPt * 2.0) * rasterScale)), 2, kAtlasSize - 4);
        int hPx = std::max(2, (int)std::ceil((ascent + descent + padPt * 2.0) * rasterScale));
        hPx = std::min(hPx, kAtlasSize - 4);

        // A width probe reserves the original texel coordinates. Skipping that
        // reservation changes bilinear interpolation at fractional scales.
        auto& run = reserveRun(wPx, hPx);
        if (measureOnly) {
            CFRelease(line);
            return run;
        }
        wPx = run.w;
        hPx = run.h;

        CFArrayRef runs = CTLineGetGlyphRuns(line);
        bool hasColor = false;
        for (CFIndex i = 0; i < CFArrayGetCount(runs); ++i) {
            auto glyphs = (CTRunRef)CFArrayGetValueAtIndex(runs, i);
            auto fontRef = (CTFontRef)CFDictionaryGetValue(CTRunGetAttributes(glyphs), kCTFontAttributeName);
            if (fontRef && (CTFontGetSymbolicTraits(fontRef) & kCTFontTraitColorGlyphs)) {
                hasColor = true;
                break;
            }
        }
        const bool smooth = coverage == TextCoverage::Standard ||
                            (coverage != TextCoverage::MobileLabel && rasterScale < 1.5f);
        if (hasColor) {
            // Preserve emoji in tab titles. Ordinary white glyphs in the same
            // line are tinted by color_text_frag at draw time.
            std::vector<uint8_t> rgba((size_t)wPx * hPx * 4);
            auto cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
            auto ctx = CGBitmapContextCreate(rgba.data(), wPx, hPx, 8, wPx*4, cs,
                (uint32_t)kCGImageAlphaPremultipliedLast | (uint32_t)kCGBitmapByteOrder32Big);
            CGContextSetShouldSmoothFonts(ctx, smooth);
            CGContextScaleCTM(ctx, rasterScale, rasterScale);
            CGContextSetTextPosition(ctx, padPt, descent + padPt);
            CTLineDraw(line, ctx);
            CGContextRelease(ctx);
            CGColorSpaceRelease(cs);
            CFRelease(line);
            auto desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                width:wPx height:hPx mipmapped:NO];
            desc.storageMode = MTLStorageModeShared;
            run.colorLine = [device newTextureWithDescriptor:desc];
            [run.colorLine replaceRegion:MTLRegionMake2D(0,0,wPx,hPx) mipmapLevel:0
                               withBytes:rgba.data() bytesPerRow:wPx*4];
            run.ready = true;
            return run;
        }
        std::vector<uint8_t> pixels((size_t)wPx * hPx, 0);
        CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
        CGContextRef ctx = CGBitmapContextCreate(pixels.data(), wPx, hPx, 8, wPx, gray, kCGImageAlphaNone);
        CGContextSetAllowsAntialiasing(ctx, true);
        CGContextSetShouldAntialias(ctx, true);
        // Use grayscale coverage for Retina masks. Subpixel smoothing on a gray
        // bitmap overweights small regular labels after the second compositing pass.
        CGContextSetAllowsFontSmoothing(ctx, smooth);
        CGContextSetShouldSmoothFonts(ctx, smooth);
        CGContextScaleCTM(ctx, rasterScale, rasterScale);
        CGContextSetTextPosition(ctx, padPt, descent + padPt);
        CTLineDraw(line, ctx);
        CGContextRelease(ctx);
        CGColorSpaceRelease(gray);
        CFRelease(line);

        atlas->upload(device, run, pixels.data());
        return run;
    }

    bool runBlurPyramid(id<MTLCommandBuffer> cb, id<MTLTexture> source, BlurTargets& blur,
                        detail::BlurRegion region = {}, bool popover = false) {
        const int w = int(source.width), h = int(source.height);
        const detail::BlurPlan plan(w, h, scale, region, popover, true);
        auto rp = [MTLRenderPassDescriptor renderPassDescriptor];
        auto color = rp.colorAttachments[0];
        color.loadAction = MTLLoadActionDontCare;
        color.storeAction = MTLStoreActionStore;
        for (const auto& p : plan.steps()) {
            if (!blur[p.dst]) {
                // QuarterA has already been consumed by EighthA before
                // upsampling writes QuarterB, in every deep kernel.
                const int div = detail::BlurPlan::divisor(p.dst);
                blur[p.dst] = p.dst == detail::BlurPlan::QuarterB
                    ? blur[detail::BlurPlan::QuarterA] : makeTexture(w / div, h / div);
                if (!blur[p.dst]) return false;
            }
            auto src = p.src == detail::BlurPlan::Source ? source : blur[p.src];
            color.texture = blur[p.dst];
            auto enc = [cb renderCommandEncoderWithDescriptor:rp];
            [enc setRenderPipelineState:p.up ? pipeKawaseUp : pipeKawaseDown];
            [enc setFragmentTexture:src atIndex:0];
            BlurParamsGPU bp{1.f / src.width, 1.f / src.height, p.offset, 0.f};
            [enc setFragmentBytes:&bp length:sizeof(bp) atIndex:0];
            p.drawRegions([&](int x0, int y0, int x1, int y1) {
                [enc setScissorRect:MTLScissorRect{NSUInteger(x0), NSUInteger(y0),
                                                   NSUInteger(x1 - x0), NSUInteger(y1 - y0)}];
                [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
            });
            [enc endEncoding];
        }
        return true;
    }

    void encodeTexts(id<MTLRenderCommandEncoder> enc,
                     std::span<const DrawList::TextCall> calls,
                     int tier, float vpW, float vpH, std::span<const DrawList::TextTint> masks,
                     Vec2 offset = {}) {
        if (calls.empty()) return;
        id<MTLTexture> bound = nil;
        TextUniformsGPU tu{vpW, vpH};
        uint16_t activeTint = 0;
        const MTLScissorRect full{0, 0, NSUInteger(pixelW), NSUInteger(pixelH)};
        MTLScissorRect active = full;
        // Keep inline vertex data below Metal's 4 KiB limit. Preserve draw
        // order and flush before a clip, color line or atlas page change.
        constexpr size_t capacity = 4096 / (6 * sizeof(TextVertexGPU)) * 6;
        TextVertexGPU vertices[capacity];
        size_t count = 0;
        auto flush = [&] {
            if (!count) return;
            [enc setVertexBytes:vertices length:count * sizeof(TextVertexGPU) atIndex:0];
            [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:count];
            count = 0;
        };
        for (const auto& tc : calls) {
            if (tc.tier != tier || tc.text.empty()) continue;
            auto coverage = TextCoverage::Standard;
            if (tc.mobileLabel) coverage = TextCoverage::MobileLabel;
            else if (tc.toolbarCoverage)
                coverage = tc.tier == 2 ? TextCoverage::OverlayToolbar : TextCoverage::Toolbar;
            const CachedTextRun& run = prepareText(tc.text, tc.sizePt, tc.weight, coverage);
            float dsX = tc.drawScale > 0.01f ? tc.drawScale : 1.0f;
            float dsY = tc.drawScaleY > 0.01f ? tc.drawScaleY : dsX;
            float wPt = run.wPt * dsX;
            float hPt = run.hPt * dsY;
            float x0 = tc.x;
            if (tc.align == 1) x0 -= wPt * 0.5f;
            else if (tc.align == 2) x0 -= wPt;
            float y0 = tc.y - hPt * 0.5f;
            if (tc.mobileLabel) {
                // The leading and trailing anchors refer to the line, excluding atlas padding.
                x0 += (tc.align - 1) * textPaddingPt * dsX;
                y0 -= dsY;
            }
            if (tc.snapToPixels && std::fabs(dsX - 1.0f) < 0.001f && std::fabs(dsY - 1.0f) < 0.001f) {
                x0 = std::round(x0 * scale) / scale;
                y0 = std::round(y0 * scale) / scale;
            }
            float x1 = x0 + wPt;
            float y1 = y0 + hPt;
            if (x1 < 0.0f || x0 > vpW || y1 < 0.0f || y0 > vpH) continue;

            MTLScissorRect sc = full;
            if (tc.clipRect.z > 0.0f && tc.clipRect.w > 0.0f) {
                if (x1 < tc.clipRect.x || x0 > tc.clipRect.x + tc.clipRect.z ||
                    y1 < tc.clipRect.y || y0 > tc.clipRect.y + tc.clipRect.w) continue;
                sc.x = (NSUInteger)std::max(0.0f, tc.clipRect.x * scale);
                sc.y = (NSUInteger)std::max(0.0f, tc.clipRect.y * scale);
                if (sc.x >= full.width || sc.y >= full.height) continue;
                sc.width  = (NSUInteger)std::min((float)pixelW - sc.x, tc.clipRect.z * scale);
                sc.height = (NSUInteger)std::min((float)pixelH - sc.y, tc.clipRect.w * scale);
                if (sc.width == 0 || sc.height == 0) continue;
            }

            id<MTLTexture> source = run.colorLine ?: atlas->texture;
            const bool clipChanged = sc.x != active.x || sc.y != active.y ||
                                     sc.width != active.width || sc.height != active.height;
            if (tc.tint != activeTint || !bound) {
                flush();
                activeTint = tc.tint;
                std::array<Vec4, 3> tint{};
                if (tc.tint && tc.tint <= masks.size()) {
                    const auto& mask = masks[tc.tint - 1];
                    const auto& box = mask.frame;
                    tint = {{{box.x - offset.x, box.y - offset.y, box.w, box.h}, mask.color,
                             {mask.radius, 1.f / scale, 0, 0}}};
                }
                [enc setFragmentBytes:tint.data() length:sizeof(tint) atIndex:0];
            }
            if (count == capacity || clipChanged || bound != source) flush();
            if (clipChanged) {
                [enc setScissorRect:sc];
                active = sc;
            }
            if (bound != source) {
                [enc setRenderPipelineState:run.colorLine ? pipeColorText : pipeText];
                [enc setVertexBytes:&tu length:sizeof(tu) atIndex:1];
                [enc setFragmentTexture:source atIndex:0];
                bound = source;
            }
            const float u0 = run.colorLine ? 0.f : float(run.x) / SharedTextAtlas::kAtlasSize;
            const float v0 = run.colorLine ? 0.f : float(run.y) / atlas->height;
            const float u1 = run.colorLine ? 1.f : float(run.x + run.w) / SharedTextAtlas::kAtlasSize;
            const float v1 = run.colorLine ? 1.f : float(run.y + run.h) / atlas->height;
            TextVertexGPU q[6] = {
                {x0, y0, u0, v0, tc.color.x, tc.color.y, tc.color.z, tc.color.w},
                {x1, y0, u1, v0, tc.color.x, tc.color.y, tc.color.z, tc.color.w},
                {x0, y1, u0, v1, tc.color.x, tc.color.y, tc.color.z, tc.color.w},
                {x1, y0, u1, v0, tc.color.x, tc.color.y, tc.color.z, tc.color.w},
                {x1, y1, u1, v1, tc.color.x, tc.color.y, tc.color.z, tc.color.w},
                {x0, y1, u0, v1, tc.color.x, tc.color.y, tc.color.z, tc.color.w},
            };
            std::memcpy(vertices + count, q, sizeof(q));
            count += 6;
        }
        flush();
        if (active.width != full.width || active.height != full.height) [enc setScissorRect:full];
    }

    bool setScissorBounds(id<MTLRenderCommandEncoder> enc, float x0, float y0, float x1, float y1, Vec4 clip) {
        if (clip.z > 0.0f && clip.w > 0.0f) {
            x0 = std::max(x0, clip.x);
            y0 = std::max(y0, clip.y);
            x1 = std::min(x1, clip.x + clip.z);
            y1 = std::min(y1, clip.y + clip.w);
        }
        int px0 = std::max(0, (int)std::floor(x0 * scale));
        int py0 = std::max(0, (int)std::floor(y0 * scale));
        int px1 = std::min(pixelW, (int)std::ceil(x1 * scale));
        int py1 = std::min(pixelH, (int)std::ceil(y1 * scale));
        if (px1 <= px0 || py1 <= py0) return false;
        MTLScissorRect sc{(NSUInteger)px0, (NSUInteger)py0, (NSUInteger)(px1 - px0), (NSUInteger)(py1 - py0)};
        [enc setScissorRect:sc];
        return true;
    }

    id<MTLRenderPipelineState> pipeImage = nil;

    void drawImage(id<MTLRenderCommandEncoder> enc, const Image& image, const detail::ImageUniforms& u) {
        auto r = u.frame;
        if (!setScissorBounds(enc,r.x,r.y,r.x+r.z,r.y+r.w,u.clipRect)) return;
        if (auto surf = image.nativeSurface()) {
            if (!surf->serializedOnRendererQueue()) surf->waitReady();
            if (void* mt = surf->metalTexture()) {
                id<MTLTexture> nativeTex = (__bridge id<MTLTexture>)mt;
                [enc setRenderPipelineState:pipeImage];
                [enc setFragmentTexture:nativeTex atIndex:0];
                [enc setFragmentBytes:&u length:sizeof(u) atIndex:0];
                [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
                [enc setScissorRect:MTLScissorRect{0,0,(NSUInteger)pixelW,(NSUInteger)pixelH}];
                return;
            }
        }
        auto texture = sharedMetalState().imageCache.get(image,[&](ImageTexture& tex, const detail::ImageData& data) {
            // A previous command buffer may still be sampling the old revision.
            auto desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                           width:data.width height:data.height mipmapped:NO];
            desc.usage = MTLTextureUsageShaderRead;
            tex.value = [device newTextureWithDescriptor:desc];
            if (!tex.value) return false;
            [tex.value replaceRegion:MTLRegionMake2D(0,0,data.width,data.height) mipmapLevel:0
                           withBytes:data.pixels.data() bytesPerRow:data.width*4];
            return true;
        });
        if (texture) {
            [enc setRenderPipelineState:pipeImage];
            [enc setFragmentTexture:texture->value atIndex:0];
            [enc setFragmentBytes:&u length:sizeof(u) atIndex:0];
            [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        }
        [enc setScissorRect:MTLScissorRect{0,0,(NSUInteger)pixelW,(NSUInteger)pixelH}];
    }

    void drawLayer(id<MTLRenderCommandEncoder> enc, std::span<const UIRectCmdGPU> rects,
                   std::span<const ImageCall> images, ImageLayer layer, Rect viewport, size_t rectOffset = 0) {
        detail::drawLayer(rects,images,layer,viewport,
            [&](auto batch) { drawUIRectsCulled(enc, batch); },
            [&](const Image& image, const detail::ImageUniforms& u) { drawImage(enc, image,u); }, rectOffset);
    }

    void drawUIRectsCulled(id<MTLRenderCommandEncoder> enc, std::span<const UIRectCmdGPU> rects) {
        if (rects.empty()) return;
        [enc setRenderPipelineState:pipeUIRect];
        for (const auto& r : rects) {
            float pad = std::max(r.shadowBlur * 2.2f + std::fabs(r.shadowOffsetY) + r.borderWidth + 6.0f, 6.0f);
            if (!setScissorBounds(enc, r.x - pad, r.y - pad, r.x + r.w + pad, r.y + r.h + pad, r.clipRect)) continue;
            [enc setFragmentBytes:&r length:sizeof(r) atIndex:0];
            [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        }
        MTLScissorRect full{0, 0, (NSUInteger)pixelW, (NSUInteger)pixelH};
        [enc setScissorRect:full];
    }

    void drawGlassCulled(id<MTLRenderCommandEncoder> enc, const std::vector<GlassCmdGPU>& cmds,
                         id<MTLTexture> sharp, id<MTLTexture> blurMed, id<MTLTexture> blurHeavy,
                         Vec4 sourceRect = {}, id<MTLTexture> localFrost = nil) {
        if (cmds.empty()) return;
        [enc setRenderPipelineState:pipeGlass];
        std::array<Vec4, 2> pass{sourceRect, darkBevel};
        [enc setFragmentBytes:pass.data() length:sizeof(pass) atIndex:1];
        [enc setFragmentTexture:sharp atIndex:0];
        [enc setFragmentTexture:blurMed atIndex:1];
        [enc setFragmentTexture:blurHeavy atIndex:2];
        [enc setFragmentTexture:(localFrost ? localFrost : blurHeavy) atIndex:3];
        for (const auto& g : cmds) {
            const auto b = detail::metalRasterBounds(g, pixelW, pixelH, scale);
            if (!setScissorBounds(enc, b.x0, b.y0, b.x1, b.y1, g.clipRect)) continue;
            GlassCmdGPU resolved = g;
            resolved.ambientRimTint = detail::resolveGlassAmbientRimTint(g, activeListAmbientRimTint, behindWindowTint);
            [enc setFragmentBytes:&resolved length:sizeof(resolved) atIndex:0];
            [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        }
        MTLScissorRect full{0, 0, (NSUInteger)pixelW, (NSUInteger)pixelH};
        [enc setScissorRect:full];
    }

    static float halfToFloat(uint16_t h) {
        uint32_t sign = (uint32_t)(h & 0x8000u) << 16;
        uint32_t exp  = (h >> 10) & 0x1Fu;
        uint32_t mant = h & 0x03FFu;
        uint32_t bits = 0;
        if (exp == 0) {
            if (mant == 0) {
                bits = sign;
            } else {
                exp = 127 - 14;
                while ((mant & 0x0400u) == 0) { mant <<= 1; --exp; }
                mant &= 0x03FFu;
                bits = sign | (exp << 23) | (mant << 13);
            }
        } else if (exp == 31) {
            bits = sign | 0x7F800000u | (mant << 13);
        } else {
            bits = sign | ((exp + (127 - 15)) << 23) | (mant << 13);
        }
        float out = 0.0f;
        std::memcpy(&out, &bits, sizeof(out));
        return out;
    }

    HDRFrameStats captureTexture(id<MTLTexture> tex, const std::string& path) {
        int w = (int)tex.width;
        int h = (int)tex.height;
        std::vector<uint8_t> rgba;
        HDRFrameStats stats{w,h,0,0,true};
        if (tex.pixelFormat == MTLPixelFormatRGBA16Float) {
            // Statistics need no SDR copy. Bound the FP16 readback even for
            // large windows, keeping the same row order and conversion.
            if (!path.empty()) rgba.resize(size_t(w) * h * 4);
            const int rows = std::min(h, 64);
            std::vector<uint16_t> fp16(size_t(w) * rows * 4);
            for (int y = 0; y < h; y += rows) {
                const int count = std::min(rows, h - y);
                [tex getBytes:fp16.data() bytesPerRow:NSUInteger(w) * 8
                    fromRegion:MTLRegionMake2D(0, y, w, count) mipmapLevel:0];
                for (size_t i = 0; i < size_t(w) * count * 4; i += 4) {
                    float r = halfToFloat(fp16[i]);
                    float g = halfToFloat(fp16[i + 1]);
                    float b = halfToFloat(fp16[i + 2]);
                    const float peak = std::max(r, std::max(g, b));
                    stats.maxRGB = std::max(stats.maxRGB, peak);
                    if (peak > 1.0f) ++stats.pixelsAboveSDR;
                    if (rgba.empty()) continue;
                    const size_t j = size_t(y) * w * 4 + i;
                    const float a = std::clamp(halfToFloat(fp16[i + 3]), 0.f, 1.f);
                    const auto a8 = uint8_t(a * 255.f + .5f);
                    rgba[j] = std::min(a8, uint8_t(std::clamp(r * 255.f + .5f, 0.f, 255.f)));
                    rgba[j + 1] = std::min(a8, uint8_t(std::clamp(g * 255.f + .5f, 0.f, 255.f)));
                    rgba[j + 2] = std::min(a8, uint8_t(std::clamp(b * 255.f + .5f, 0.f, 255.f)));
                    rgba[j + 3] = a8;
                }
            }
            if (std::getenv("LG_LOG_HDR")) {
                fprintf(stderr, "[LG_HDR] %s maxRGB=%.3f\n", path.c_str(), stats.maxRGB);
            }
        } else {
            rgba.resize(size_t(w) * h * 4);
            [tex getBytes:rgba.data() bytesPerRow:(NSUInteger)w * 4 fromRegion:MTLRegionMake2D(0, 0, w, h) mipmapLevel:0];
            // Convert BGRA -> RGBA
            for (size_t i = 0; i < rgba.size(); i += 4) {
                std::swap(rgba[i], rgba[i + 2]);
                stats.maxRGB = std::max(stats.maxRGB, float(std::max({rgba[i],rgba[i+1],rgba[i+2]}))/255.f);
                rgba[i + 3] = 255;
            }
        }
        if (path.empty()) return stats;
        CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
        CGContextRef ctx = CGBitmapContextCreate(rgba.data(), w, h, 8, w * 4, cs,
                                                 (uint32_t)kCGImageAlphaPremultipliedLast | (uint32_t)kCGBitmapByteOrder32Big);
        CGImageRef cg = CGBitmapContextCreateImage(ctx);
        NSURL* url = [NSURL fileURLWithPath:[NSString stringWithUTF8String:path.c_str()]];
        CGImageDestinationRef dst = CGImageDestinationCreateWithURL((__bridge CFURLRef)url,
                                                                    (__bridge CFStringRef)UTTypePNG.identifier, 1, NULL);
        if (dst) {
            CGImageDestinationAddImage(dst, cg, NULL);
            CGImageDestinationFinalize(dst);
            CFRelease(dst);
        }
        CGImageRelease(cg);
        CGContextRelease(ctx);
        CGColorSpaceRelease(cs);
        return stats;
    }
};

MetalRenderer::MetalRenderer() : impl_(new Impl()) {}
MetalRenderer::~MetalRenderer() { delete impl_; }

static SharedMetalState& sharedMetalState() {
    static SharedMetalState s;
    if (s.initialized) return s;
    s.device = MTLCreateSystemDefaultDevice();
    if (!s.device) return s;
    s.queue = [s.device newCommandQueue];

    NSString* execDir = [[[NSBundle mainBundle] executablePath] stringByDeletingLastPathComponent];
#ifdef SWIFTPM_MODULE_BUNDLE
    NSBundle* resources = SWIFTPM_MODULE_BUNDLE;
#else
    NSBundle* resources = [NSBundle mainBundle];
#endif
    NSString* bundleRes = [resources pathForResource:@"shaders" ofType:@"metal"];
    NSMutableArray<NSString*>* candidates = [NSMutableArray array];
    if (bundleRes) [candidates addObject:bundleRes];
    [candidates addObjectsFromArray:@[
        [execDir stringByAppendingPathComponent:@"shaders.metal"],
        [execDir stringByAppendingPathComponent:@"../Resources/shaders.metal"],
        [execDir stringByAppendingPathComponent:@"../src/shaders.metal"],
        [execDir stringByAppendingPathComponent:@"src/shaders.metal"],
        @"src/shaders.metal"
    ]];
    NSString* src = nil;
    for (NSString* p in candidates) {
        if ([[NSFileManager defaultManager] fileExistsAtPath:p]) {
            src = [NSString stringWithContentsOfFile:p encoding:NSUTF8StringEncoding error:nil];
            if (src) break;
        }
    }
    if (!src) {
        fprintf(stderr, "Failed to find shaders.metal\n");
        return s;
    }

    NSError* err = nil;
    MTLCompileOptions* options = [MTLCompileOptions new];
    options.preprocessorMacros = @{@"LG_VIBRANT_MATERIAL": @(defaultMaterialStyle() == MaterialStyle::Vibrant ? 1 : 0)};
    id<MTLLibrary> lib = [s.device newLibraryWithSource:src options:options error:&err];
    if (!lib) {
        fprintf(stderr, "Metal shader compile error: %s\n", [[err localizedDescription] UTF8String]);
        return s;
    }

    auto makePipe = [&](NSString* vfn, NSString* ffn, bool alphaBlend, MTLVertexDescriptor* vdesc = nil) -> id<MTLRenderPipelineState> {
        MTLRenderPipelineDescriptor* d = [[MTLRenderPipelineDescriptor alloc] init];
        d.vertexFunction = [lib newFunctionWithName:vfn];
        d.fragmentFunction = [lib newFunctionWithName:ffn];
        d.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA16Float;
        if (vdesc) d.vertexDescriptor = vdesc;
        if (alphaBlend) {
            d.colorAttachments[0].blendingEnabled = YES;
            d.colorAttachments[0].rgbBlendOperation = MTLBlendOperationAdd;
            d.colorAttachments[0].alphaBlendOperation = MTLBlendOperationAdd;
            d.colorAttachments[0].sourceRGBBlendFactor = MTLBlendFactorSourceAlpha;
            d.colorAttachments[0].destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
            d.colorAttachments[0].sourceAlphaBlendFactor = MTLBlendFactorOne;
            d.colorAttachments[0].destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
        }
        NSError* pe = nil;
        id<MTLRenderPipelineState> p = [s.device newRenderPipelineStateWithDescriptor:d error:&pe];
        if (!p) fprintf(stderr, "Pipeline error (%s): %s\n", [ffn UTF8String], [[pe localizedDescription] UTF8String]);
        return p;
    };

    s.pipeBackdrop    = makePipe(@"fullscreen_vert", @"backdrop_frag", false);
    s.pipeKawaseDown  = makePipe(@"fullscreen_vert", @"kawase_down_frag", false);
    s.pipeKawaseUp    = makePipe(@"fullscreen_vert", @"kawase_up_frag", false);
    s.pipePopupSource = makePipe(@"fullscreen_vert", @"popup_source_frag", false);
    {
        // Dual-source blend for pipeGlass: replaces sharp underlying pixels inside glass
        // with blurred translucent premultiplied RGBA while keeping Porter-Duff outer shadows.
        MTLRenderPipelineDescriptor* d = [[MTLRenderPipelineDescriptor alloc] init];
        d.vertexFunction = [lib newFunctionWithName:@"fullscreen_vert"];
        d.fragmentFunction = [lib newFunctionWithName:@"glass_frag"];
        d.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA16Float;
        d.colorAttachments[0].blendingEnabled = YES;
        d.colorAttachments[0].rgbBlendOperation = MTLBlendOperationAdd;
        d.colorAttachments[0].alphaBlendOperation = MTLBlendOperationAdd;
        d.colorAttachments[0].sourceRGBBlendFactor = MTLBlendFactorOne;
        d.colorAttachments[0].destinationRGBBlendFactor = MTLBlendFactorOneMinusSource1Alpha;
        d.colorAttachments[0].sourceAlphaBlendFactor = MTLBlendFactorOne;
        d.colorAttachments[0].destinationAlphaBlendFactor = MTLBlendFactorOneMinusSource1Alpha;
        NSError* pe = nil;
        s.pipeGlass = [s.device newRenderPipelineStateWithDescriptor:d error:&pe];
        if (!s.pipeGlass) fprintf(stderr, "Pipeline error (glass_frag dual): %s\n", [[pe localizedDescription] UTF8String]);
    }
    s.pipeImage       = makePipe(@"fullscreen_vert", @"image_frag", true);
    s.pipeUIRect      = makePipe(@"fullscreen_vert", @"ui_rect_frag", true);

    NSString* blitSrc =
        @"#include <metal_stdlib>\nusing namespace metal;\n"
         "struct Out { float4 pos [[position]]; float2 uv; };\n"
         "vertex Out bvert(uint id [[vertex_id]]) { float2 p[3]={float2(-1,-1),float2(3,-1),float2(-1,3)}; Out o; o.pos=float4(p[id],0,1); o.uv=float2(p[id].x*0.5+0.5,0.5-p[id].y*0.5); return o; }\n"
         "fragment float4 bfrag(Out in [[stage_in]], texture2d<float> t [[texture(0)]]) { constexpr sampler s(filter::nearest); return t.sample(s, in.uv); }\n"
         "fragment float4 punchfrag() { return float4(0.0); }\n";
    id<MTLLibrary> blitLib = [s.device newLibraryWithSource:blitSrc options:nil error:nil];
    {
        MTLRenderPipelineDescriptor* d = [[MTLRenderPipelineDescriptor alloc] init];
        d.vertexFunction = [blitLib newFunctionWithName:@"bvert"];
        d.fragmentFunction = [blitLib newFunctionWithName:@"bfrag"];
        d.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA16Float;
        s.pipeBlit = [s.device newRenderPipelineStateWithDescriptor:d error:nil];
        d.fragmentFunction = [blitLib newFunctionWithName:@"punchfrag"];
        s.pipePunchout = [s.device newRenderPipelineStateWithDescriptor:d error:nil];
    }
    s.pipeToolbarReflection = makePipe(@"toolbar_refl_vert", @"toolbar_refl_frag", false);

    MTLVertexDescriptor* tvd = [[MTLVertexDescriptor alloc] init];
    tvd.attributes[0].format = MTLVertexFormatFloat2;
    tvd.attributes[0].offset = 0;
    tvd.attributes[0].bufferIndex = 0;
    tvd.attributes[1].format = MTLVertexFormatFloat2;
    tvd.attributes[1].offset = 8;
    tvd.attributes[1].bufferIndex = 0;
    tvd.attributes[2].format = MTLVertexFormatFloat4;
    tvd.attributes[2].offset = 16;
    tvd.attributes[2].bufferIndex = 0;
    tvd.layouts[0].stride = sizeof(TextVertexGPU);
    s.pipeColorText = makePipe(@"text_vert", @"color_text_frag", true, tvd);
    s.pipeText = makePipe(@"text_vert", @"text_frag", true, tvd);

    s.initialized = s.pipeBackdrop && s.pipePopupSource && s.pipeGlass && s.pipeImage &&
                    s.pipeUIRect && s.pipeText && s.pipeColorText && s.pipeToolbarReflection;
    return s;
}

void* sharedMetalDeviceHandle() {
    return (__bridge void*)sharedMetalState().device;
}

void* sharedMetalCommandQueueHandle() {
    return (__bridge void*)sharedMetalState().queue;
}

bool MetalRenderer::init(void* caMetalLayer, float scaleFactor) {
    auto& shared = sharedMetalState();
    if (!shared.initialized || !shared.device) return false;
    impl_->device = shared.device;
    impl_->queue = shared.queue;
    impl_->layer = (__bridge CAMetalLayer*)caMetalLayer;
    impl_->layer.device = impl_->device;
    impl_->layer.pixelFormat = MTLPixelFormatRGBA16Float;
    impl_->layer.wantsExtendedDynamicRangeContent = YES;
    if (CGColorSpaceRef extCS = CGColorSpaceCreateWithName(kCGColorSpaceExtendedSRGB)) {
        impl_->layer.colorspace = extCS;
        CGColorSpaceRelease(extCS);
    }
    impl_->layer.maximumDrawableCount = 3;
#if TARGET_OS_OSX
    impl_->layer.displaySyncEnabled = YES;
#endif
    impl_->layer.framebufferOnly = NO; // allows clean readback for metrology captures
    impl_->scale = scaleFactor > 0.0f ? scaleFactor : 2.0f;
    impl_->textMetrics.clear();
    impl_->atlas = shared.atlasForScale(impl_->scale);

    impl_->pipeBackdrop    = shared.pipeBackdrop;
    impl_->pipeKawaseDown  = shared.pipeKawaseDown;
    impl_->pipeKawaseUp    = shared.pipeKawaseUp;
    impl_->pipePopupSource = shared.pipePopupSource;
    impl_->pipeGlass       = shared.pipeGlass;
    impl_->pipeImage       = shared.pipeImage;
    impl_->pipeUIRect      = shared.pipeUIRect;
    impl_->pipeBlit              = shared.pipeBlit;
    impl_->pipePunchout          = shared.pipePunchout;
    impl_->pipeToolbarReflection = shared.pipeToolbarReflection;
    impl_->pipeColorText         = shared.pipeColorText;
    impl_->pipeText              = shared.pipeText;

    return impl_->pipeBackdrop && impl_->pipePopupSource && impl_->pipeGlass && impl_->pipeImage &&
           impl_->pipeUIRect && impl_->pipeText && impl_->pipeColorText && impl_->pipeToolbarReflection;
}

void MetalRenderer::resize(int pixelW, int pixelH, float scaleFactor) {
    invalidateFrame();
    float nextScale = scaleFactor > 0.0f ? scaleFactor : 2.0f;
    if (nextScale != impl_->scale || !impl_->atlas) {
        impl_->scale = nextScale;
        impl_->textMetrics.clear();
        impl_->releaseAtlas();
        impl_->atlas = sharedMetalState().atlasForScale(nextScale);
    }
    pixelW = std::max(2, pixelW);
    pixelH = std::max(2, pixelH);
    const CGSize size = CGSizeMake(pixelW, pixelH);
    if (!CGSizeEqualToSize(impl_->layer.drawableSize, size))
        impl_->layer.drawableSize = size;
    if (impl_->pixelW != pixelW || impl_->pixelH != pixelH)
        impl_->resetTargets(pixelW, pixelH);
}

float MetalRenderer::measureTextWidth(const std::string& text, float sizePt, FontWeight weight) {
    return impl_->metrics().measure(text, sizePt, weight, [&] {
        const auto& run = impl_->prepareText(text, sizePt, weight, TextCoverage::Standard, true);
        return std::max(0.0f, run.wPt - 2 * textPaddingPt);
    });
}

std::string MetalRenderer::fitText(const std::string& text, float width, float sizePt, FontWeight weight) {
    return impl_->metrics().fit(text, width, sizePt, weight, [&](const std::string& label) {
        return measureTextWidth(label, sizePt, weight);
    });
}

TextMetricsStats MetalRenderer::textMetricsStats() const {
    return impl_->metrics().stats();
}

bool MetalRenderer::measureNextFrameHDR(HDRFrameCompletion completion) {
    if (!completion || impl_->pendingHDRCompletion) return false;
    impl_->pendingHDRCompletion = std::move(completion);
    return true;
}

bool MetalRenderer::captureNextFrameToPNG(const std::string& path) {
    impl_->pendingCapturePath = path;
    return true;
}

void MetalRenderer::setDarkBevel(float radius, float strength, float verticalGain) {
    Vec4 next{std::max(.01f, radius), strength, verticalGain, 0};
    if (next == impl_->darkBevel) return;
    impl_->darkBevel = next;
    invalidateFrame();
}

bool MetalRenderer::setPopupBackdrop(Vec4 color, const Image& image, Rect frame, ImageScale scale) {
    if (!impl_->queue || impl_->pixelW < 2 || impl_->pixelH < 2) return false;
    invalidateFrame();
    impl_->hasParentSnapshot = false;
    impl_->embedded = true;
    impl_->solidParent = !image;
    impl_->parentBlur.reset();
    if (!image) {
        // A uniform background has the same value at every blur tap.
        impl_->sceneTex = nil;
        impl_->sceneBlur = {};
        if (!impl_->constantTex) impl_->constantTex = impl_->makeTexture(1, 1);
        if (!impl_->constantTex) return false;
    } else if (!impl_->ensureTarget(impl_->sceneTex)) return false;
    auto cb = [impl_->queue commandBuffer];
    auto pass = [MTLRenderPassDescriptor renderPassDescriptor];
    auto attachment = pass.colorAttachments[0];
    attachment.texture = image ? impl_->sceneTex : impl_->constantTex;
    attachment.loadAction = MTLLoadActionClear;
    attachment.clearColor = MTLClearColorMake(color.x, color.y, color.z, color.w);
    attachment.storeAction = MTLStoreActionStore;
    auto encoder = [cb renderCommandEncoderWithDescriptor:pass];
    if (!encoder) return false;
    if (image) {
        sharedMetalState().imageCache.prune();
        Rect viewport{0, 0, impl_->pixelW / impl_->scale, impl_->pixelH / impl_->scale};
        if (frame.w <= 0 || frame.h <= 0) frame = viewport;
        ImageCall call{image, frame, {.layer = ImageLayer::Backdrop, .scale = scale}, 0};
        impl_->drawLayer(encoder, {}, {&call, 1}, ImageLayer::Backdrop, viewport);
    }
    [encoder endEncoding];
    [cb commit];
    impl_->hasParentSnapshot = true;
    return true;
}

// Draw a child panel without a backdrop blit, retaining transparency outside
// the silhouette. The window and child share the command queue and glyph atlas.
void MetalRenderer::renderPopup(void* handle, const DrawList& popup) {
    const Rect b = popup.popupFrame;
    const bool captureOnly = (!handle && !impl_->pendingCapturePath.empty());
    auto parent = impl_->solidParent ? impl_->constantTex : impl_->sceneTex;
    if ((!handle && !captureOnly) || b.w <= 0 || b.h <= 0 || !impl_->hasParentSnapshot || !parent) return;
    int pw = (int)std::round(b.w * impl_->scale), ph = (int)std::round(b.h * impl_->scale);
    if (pw <= 0 || ph <= 0) return;
    const bool full = !b.x && !b.y && pw == impl_->pixelW && ph == impl_->pixelH;
    const bool reusable = impl_->embedded && full && handle == (__bridge void*)impl_->layer &&
                          !hasPendingCapture() && !impl_->layer.presentsWithTransaction;
    if (reusable && impl_->history.matches(popup)) return;
    impl_->activeListAmbientRimTint = popup.ambientRimTint;
    if (impl_->embedded && handle) impl_->history.invalidate();
    id<CAMetalDrawable> target = nil;
    id<MTLTexture> targetTex = nil;
    if (captureOnly) {
        MTLTextureDescriptor* td = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA16Float
                                                                                      width:(NSUInteger)pw
                                                                                     height:(NSUInteger)ph
                                                                                  mipmapped:NO];
        td.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
        td.storageMode = MTLStorageModeShared;
        targetTex = [impl_->device newTextureWithDescriptor:td];
        if (!targetTex) return;
    } else {
        CAMetalLayer* layer = (__bridge CAMetalLayer*)handle;
        if (!layer.device) {
            layer.device = impl_->device;
            layer.pixelFormat = impl_->layer.pixelFormat;
            layer.colorspace = impl_->layer.colorspace;
            layer.wantsExtendedDynamicRangeContent = impl_->layer.wantsExtendedDynamicRangeContent;
            layer.opaque = NO;
        }
        // A later glass layer may need to sample the previous contents.
        if (layer.framebufferOnly) layer.framebufferOnly = NO;
        if (layer.drawableSize.width != pw || layer.drawableSize.height != ph)
            layer.drawableSize = CGSizeMake(pw, ph);
        target = [layer nextDrawable];
        if (!target) return;
        targetTex = target.texture;
    }
    auto cb = [impl_->queue commandBuffer];
    auto rp = [MTLRenderPassDescriptor renderPassDescriptor];
    rp.colorAttachments[0].texture = targetTex;
    rp.colorAttachments[0].loadAction = MTLLoadActionClear;
    rp.colorAttachments[0].clearColor = MTLClearColorMake(0,0,0,0);
    rp.colorAttachments[0].storeAction = MTLStoreActionStore;
    id<MTLRenderCommandEncoder> enc = nil;
    auto beginPass = [&]() {
        if (!enc) enc = [cb renderCommandEncoderWithDescriptor:rp];
    };
    // Leave the main drawable dimensions intact after scissoring this pass.
    int oldW = impl_->pixelW, oldH = impl_->pixelH;
    impl_->pixelW = pw;
    impl_->pixelH = ph;
    auto clip = [&](Vec4& r) {
        if (r.z > 0) { r.x -= b.x; r.y -= b.y; }
    };
    std::vector<DrawList::TextCall> shifted;
    if (b.x || b.y) {
        shifted = popup.texts;
        for (auto& t : shifted) { t.x -= b.x; t.y -= b.y; clip(t.clipRect); }
    }
    const auto& labels = shifted.empty() ? popup.texts : shifted;
    const Vec4 parentRect{b.x, b.y, oldW / impl_->scale, oldH / impl_->scale};
    bool failed = false;
    auto snapshot = [&](bool popoverBlur, detail::BlurRegion region) {
        [enc endEncoding];
        enc = nil;
        rp.colorAttachments[0].loadAction = MTLLoadActionLoad;
        // Keep the actual drawable transparent outside the panel. Only the
        // sampling texture includes the parent, even beyond its window edge.
        if (!impl_->popupSource || impl_->popupSource.width != targetTex.width ||
            impl_->popupSource.height != targetTex.height) {
            impl_->popupSource = impl_->makeTexture(pw, ph);
            impl_->popupBlur = {};
            if (!impl_->popupSource) return false;
        }
        auto pass = [MTLRenderPassDescriptor renderPassDescriptor];
        pass.colorAttachments[0].texture = impl_->popupSource;
        pass.colorAttachments[0].loadAction = MTLLoadActionDontCare;
        pass.colorAttachments[0].storeAction = MTLStoreActionStore;
        auto copy = [cb renderCommandEncoderWithDescriptor:pass];
        Vec4 crop{b.x / parentRect.z, b.y / parentRect.w, b.w / parentRect.z, b.h / parentRect.w};
        [copy setRenderPipelineState:impl_->pipePopupSource];
        [copy setFragmentTexture:parent atIndex:0];
        [copy setFragmentTexture:targetTex atIndex:1];
        [copy setFragmentBytes:&crop length:sizeof(crop) atIndex:0];
        [copy drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        [copy endEncoding];
        return region.empty() || impl_->runBlurPyramid(cb, impl_->popupSource, impl_->popupBlur, region, popoverBlur);
    };
    auto glass = [&](std::span<const GlassCmdGPU> commands) {
        for (auto& batch : detail::splitIntoDepthLayers(commands)) {
            for (auto& g : batch) {
                g.viewportW = b.w; g.viewportH = b.h;
                g.pointerX -= b.x; g.pointerY -= b.y;
                clip(g.clipRect);
                for (unsigned j=0; j<g.shapeCount && j<kMaxShapesPerGroup; ++j) {
                    g.shapes[j].cx -= b.x; g.shapes[j].cy -= b.y;
                }
            }
            const bool local = enc != nil;
            const bool popoverBlur = defaultMaterialStyle() == MaterialStyle::Vibrant &&
                std::any_of(batch.begin(), batch.end(), [](const GlassCmdGPU& g) { return g.menuSurface != 0u; });
            if (failed) return;
            // Only the first layer without local content samples the parent
            // directly. Later layers blur the smaller, composited popup.
            auto region = full || local ? detail::BlurRegion::forLayer(batch, pw, ph, impl_->scale)
                                        : detail::BlurRegion::forPopup(batch, b, parentRect.z, parentRect.w);
            if (local) {
                if (!snapshot(popoverBlur, region)) { failed = true; return; }
            } else if (!impl_->solidParent && !region.empty()) {
                const auto& cached = impl_->parentBlur;
                const bool reuse = impl_->embedded && cached && impl_->parentPopover == popoverBlur &&
                                   (cached->deep || !region.deep) && cached->covers(region);
                if (!reuse) {
                    if (!impl_->runBlurPyramid(cb, parent, impl_->sceneBlur, region, popoverBlur)) {
                        failed = true;
                        return;
                    }
                    if (impl_->embedded) {
                        impl_->parentBlur = region;
                        impl_->parentPopover = popoverBlur;
                    }
                }
            }
            beginPass();
            const auto& blur = local ? impl_->popupBlur : impl_->sceneBlur;
            auto sharp = local ? impl_->popupSource : parent;
            const bool skip = region.empty() || (!local && impl_->solidParent);
            auto medium = skip ? sharp : blur[detail::BlurPlan::HalfB];
            auto heavy = skip || !region.deep ? medium : blur[detail::BlurPlan::QuarterB];
            auto frost = skip || !region.deep ? medium : blur[detail::BlurPlan::EighthB];
            impl_->drawGlassCulled(enc, batch, sharp, medium, heavy, local ? Vec4{} : parentRect, frost);
        }
    };
    auto ui = [&](std::span<const UIRectCmdGPU> commands, std::span<const ImageCall> images,
                  std::span<const DrawList::TextCall> texts, ImageLayer level, int tier, size_t rectOffset = 0) {
        if (commands.empty() &&
            std::none_of(images.begin(), images.end(), [&](const auto& i) { return i.style.layer == level; }) &&
            std::none_of(texts.begin(), texts.end(), [&](const auto& t) { return t.tier == tier; })) return;
        std::vector<UIRectCmdGPU> rects(commands.begin(), commands.end());
        for (auto& r : rects) {
            r.viewportW = b.w; r.viewportH = b.h;
            r.x -= b.x; r.y -= b.y; clip(r.clipRect);
        }
        beginPass();
        impl_->drawLayer(enc, rects, images, level, b, rectOffset);
        impl_->encodeTexts(enc, texts, tier, b.w, b.h, popup.textTints, {b.x, b.y});
    };
    ui(popup.backdropRects, popup.images, labels, ImageLayer::Backdrop, 0);
    glass(popup.glassMain);
    ui(popup.uiMainRects, popup.images, labels, ImageLayer::Main, 1);
    glass(popup.glassChrome);
    for (const auto& group : detail::overlayGroups(popup)) {
        glass(group.glass);
        auto texts = std::span(labels).subspan(group.textOffset, group.texts.size());
        ui(group.rects, group.images, texts, ImageLayer::Overlay, 2, group.rectOffset);
    }
    glass(popup.glassTopLens);
    beginPass(); // Clear an empty popup.
    impl_->pixelW = oldW;
    impl_->pixelH = oldH;
    [enc endEncoding];
    if (failed) {
        impl_->parentBlur.reset();
        return;
    }
    if (captureOnly) {
        [cb commit];
        [cb waitUntilCompleted];
        auto path = std::exchange(impl_->pendingCapturePath, {});
        if (cb.status == MTLCommandBufferStatusCompleted && !path.empty()) {
            impl_->captureTexture(targetTex, path);
        }
        return;
    }
    [cb presentDrawable:target];
    [cb commit];
    if (reusable) impl_->history.remember(popup);
}

void MetalRenderer::invalidateFrame() { impl_->history.invalidate(); }

void MetalRenderer::setBehindWindowTint(Vec4 tint) {
    if (!std::isfinite(tint.x) || !std::isfinite(tint.y) || !std::isfinite(tint.z) || !std::isfinite(tint.w))
        tint = {0.0f, 0.0f, 0.0f, 0.0f};
    if (std::fabs(tint.x - impl_->behindWindowTint.x) < 0.002f &&
        std::fabs(tint.y - impl_->behindWindowTint.y) < 0.002f &&
        std::fabs(tint.z - impl_->behindWindowTint.z) < 0.002f &&
        std::fabs(tint.w - impl_->behindWindowTint.w) < 0.002f) return;
    impl_->behindWindowTint = tint;
    impl_->history.invalidate();
}

Vec4 MetalRenderer::behindWindowTint() const {
    return impl_->behindWindowTint;
}

bool MetalRenderer::hasPendingCapture() const {
    return !impl_->pendingCapturePath.empty() || bool(impl_->pendingHDRCompletion);
}

bool MetalRenderer::canPauseDisplayLink() const {
    // A failed drawable acquisition must retry even when the app is idle.
    return impl_->history.valid() && !hasPendingCapture();
}

void MetalRenderer::releaseTransientResources() {
    // The compositor owns the last presented drawable. Discard only scratch
    // storage and the keys that would otherwise authorize sampling it again.
    if (impl_->hasParentSnapshot) {
        if (impl_->embedded) {
            impl_->popupSource = nil;
            impl_->popupBlur = {};
            impl_->parentBlur.reset();
            impl_->sceneBlur = {};
        }
        return;
    }
    impl_->inputCache = {};
    impl_->sceneTex = impl_->midSceneTex = impl_->constantTex = impl_->popupSource = nil;
    impl_->sceneBlur = {};
    impl_->popupBlur = {};
}

bool MetalRenderer::renderIfChanged(const DrawList& list) {
    if (impl_->embedded) invalidateFrame();
    // Overflow panels use intermediate targets left by this exact frame.
    const bool reusable = !hasPendingCapture() && !(list.popupTarget && list.popupTarget->popupFrame.w > 0)
                          && !impl_->layer.presentsWithTransaction;
    if (reusable && impl_->history.matches(list)) {
        // Some hosts keep ticking for timers even when no pixels change.
        if (++impl_->unchangedFrames == 120) releaseTransientResources();
        return false;
    }
    impl_->inputCache.ready = reusable &&
        impl_->history.matchesInput(list, impl_->inputCache.source, impl_->lastSlice);
    if (!renderImmediate(list, false, {})) return false;
    if (reusable) impl_->history.remember(list);
    return true;
}

void MetalRenderer::render(const DrawList& list) {
    renderImmediate(list, false, {});
}

bool MetalRenderer::renderImmediate(const DrawList& list,
                                    bool waitForCompletion,
                                    std::function<void(bool completed)> onCompleted) {
    impl_->unchangedFrames = 0;
    impl_->activeListAmbientRimTint = list.ambientRimTint;
    impl_->hasParentSnapshot = false;
    impl_->embedded = impl_->solidParent = false;
    impl_->parentBlur.reset();
    const bool reuseInput = std::exchange(impl_->inputCache.ready, false);
    invalidateFrame();
    sharedMetalState().imageCache.prune();
    @autoreleasepool {
        if (impl_->pixelW < 2 || impl_->pixelH < 2) return false;
        id<CAMetalDrawable> drawable = [impl_->layer nextDrawable];
        if (!drawable) return false;

        float vpW = list.backdrop.viewportW;
        float vpH = list.backdrop.viewportH;

        id<MTLCommandBuffer> cb = [impl_->queue commandBuffer];
        if (!cb) return false;

        const bool hasPopup = list.popupTarget && list.popupTarget->popupFrame.w > 0;
        const bool hasPunchout = list.underlayPunchoutRect.w > 0.f && list.underlayPunchoutRect.h > 0.f && impl_->pipePunchout != nil;
        if (!hasPopup && impl_->popupSource) {
            impl_->popupSource = nil;
            impl_->popupBlur = {};
        }
        if ((hasPopup || hasPunchout) && !impl_->ensureTarget(impl_->sceneTex)) return false;
        id<MTLTexture> output = (hasPopup && !hasPunchout) ? impl_->sceneTex : drawable.texture;
        detail::ScenePlan plan(list);
        const bool compositeInput = plan.count && plan.input == detail::GlassInput::None;
        const bool resume = compositeInput && reuseInput && impl_->inputCache.source == detail::GlassInput::Composite &&
                            impl_->lastSlice == plan.last;
        impl_->lastSlice = plan.last;

        // A single unadorned solid canvas has the same value at every tap of
        // every Kawase pass. Render that value through the original FP16 shader.
        const bool constant = detail::constantGlassInput(list, plan.input);
        const bool reuse = reuseInput && constant == impl_->constantInput;
        impl_->constantInput = constant;
        if (constant) {
            if (!impl_->constantTex) impl_->constantTex = impl_->makeTexture(1, 1);
            if (!impl_->constantTex) return false;
        } else if (plan.count && !impl_->ensureTarget(impl_->midSceneTex)) return false;
        // Repeatedly sampling a display surface costs bandwidth during a
        // full redraw. Use a second private target for deep stacks only.
        // Allocation failure falls back to the shader-readable drawable.
        const bool privatePair = plan.count > 2 && !resume && !hasPopup && impl_->ensureTarget(impl_->sceneTex);
        id<MTLTexture> alternate = privatePair ? impl_->sceneTex : output;
        // Choose the initial target so the last pass always reads midSceneTex
        // unless the input is a solid color.
        id<MTLTexture> current = constant ? impl_->constantTex :
            (resume || plan.count % 2 ? impl_->midSceneTex : alternate);
        id<MTLRenderCommandEncoder> enc = nil;
        auto begin = [&](id<MTLTexture> target, MTLLoadAction load = MTLLoadActionDontCare,
                         MTLClearColor clear = MTLClearColorMake(0, 0, 0, 0)) {
            auto rp = [MTLRenderPassDescriptor renderPassDescriptor];
            rp.colorAttachments[0].texture = target;
            rp.colorAttachments[0].loadAction = load;
            rp.colorAttachments[0].clearColor = clear;
            rp.colorAttachments[0].storeAction = MTLStoreActionStore;
            return [cb renderCommandEncoderWithDescriptor:rp];
        };
        // After a copy, the two targets differ only inside the scissors of
        // subsequent draws. Small consecutive glass passes can synchronize
        // those rectangles instead of resampling the whole window.
        std::span<const GlassCmdGPU> changes;
        auto copyScene = [&](id<MTLTexture> source, id<MTLTexture> target) {
            enc = begin(target, changes.empty() ? MTLLoadActionDontCare : MTLLoadActionLoad);
            [enc setRenderPipelineState:impl_->pipeBlit];
            [enc setFragmentTexture:source atIndex:0];
            if (changes.empty()) {
                [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
            } else {
                for (const auto& g : changes) {
                    const auto b = detail::metalRasterBounds(g, impl_->pixelW, impl_->pixelH, impl_->scale);
                    if (impl_->setScissorBounds(enc, b.x0, b.y0, b.x1, b.y1, g.clipRect))
                        [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
                }
                [enc setScissorRect:MTLScissorRect{0, 0, NSUInteger(impl_->pixelW), NSUInteger(impl_->pixelH)}];
            }
        };
        auto ui = [&](std::span<const UIRectCmdGPU> rects, std::span<const ImageCall> images,
                      std::span<const DrawList::TextCall> texts, ImageLayer level, int tier, size_t offset) {
            if (!enc) return;
            changes = {};
            impl_->drawLayer(enc, rects, images, level, {0,0,vpW,vpH}, offset);
            impl_->encodeTexts(enc, texts, tier, vpW, vpH, list.textTints);
        };
        bool failed = false;
        auto reflectToolbar = [&](id<MTLTexture> baseTarget, id<MTLTexture> destination) {
            detail::BlurRegion reflRegion{1.f, 1.f, 0.f, 0.f, false};
            const float invW = vpW > 0.f ? 1.f / vpW : 0.f;
            const float invH = vpH > 0.f ? 1.f / vpH : 0.f;
            for (const auto& cmd : list.toolbarReflections) {
                const float pad = 28.f + cmd.refractionDepth + cmd.frost;
                reflRegion.left   = std::min(reflRegion.left,   std::clamp((cmd.x - pad) * invW, 0.f, 1.f));
                reflRegion.top    = std::min(reflRegion.top,    std::clamp((cmd.y - pad) * invH, 0.f, 1.f));
                reflRegion.right  = std::max(reflRegion.right,  std::clamp((cmd.x + cmd.w + pad) * invW, 0.f, 1.f));
                reflRegion.bottom = std::max(reflRegion.bottom, std::clamp((cmd.y + cmd.h + cmd.fadeBottom + pad) * invH, 0.f, 1.f));
                if (cmd.frost > 4.0f) reflRegion.deep = true;
            }
            if (!reflRegion.empty() &&
                !impl_->runBlurPyramid(cb, baseTarget, impl_->sceneBlur, reflRegion, false)) {
                failed = true;
                return false;
            }
            changes = {};
            copyScene(baseTarget, destination);
            id<MTLTexture> medTex = reflRegion.empty() ? baseTarget : impl_->sceneBlur[detail::BlurPlan::HalfB];
            id<MTLTexture> hvyTex = (reflRegion.deep && !reflRegion.empty()) ? impl_->sceneBlur[detail::BlurPlan::QuarterB] : medTex;
            [enc setRenderPipelineState:impl_->pipeToolbarReflection];
            [enc setFragmentTexture:baseTarget atIndex:0];
            [enc setFragmentTexture:medTex atIndex:1];
            [enc setFragmentTexture:hvyTex atIndex:2];
            const MTLScissorRect full{0, 0, (NSUInteger)impl_->pixelW, (NSUInteger)impl_->pixelH};
            for (const auto& cmd : list.toolbarReflections) {
                if (cmd.opacity <= 0.001f || cmd.w <= 0.f || cmd.h <= 0.f) continue;
                const int x0 = std::clamp((int)std::floor(cmd.x * impl_->scale), 0, impl_->pixelW);
                const int y0 = std::clamp((int)std::floor(cmd.y * impl_->scale), 0, impl_->pixelH);
                const int x1 = std::clamp((int)std::ceil((cmd.x + cmd.w) * impl_->scale), 0, impl_->pixelW);
                const int y1 = std::clamp((int)std::ceil((cmd.y + cmd.h + std::max(cmd.fadeBottom, 0.f)) * impl_->scale), 0, impl_->pixelH);
                if (x1 <= x0 || y1 <= y0) continue;
                [enc setScissorRect:MTLScissorRect{(NSUInteger)x0, (NSUInteger)y0, (NSUInteger)(x1 - x0), (NSUInteger)(y1 - y0)}];
                [enc setFragmentBytes:&cmd length:sizeof(cmd) atIndex:0];
                [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
            }
            [enc setScissorRect:full];
            return true;
        };
        bool usedScratch = false;
        auto backdrop = [&](bool, detail::GlassInput input) {
            if (impl_->inputCache.begin(input, reuse)) return true;
            const bool hasRefl = !list.toolbarReflections.empty();
            // Render the backdrop into the other target. The reflection is the
            // first sampled pass and leaves the rest of the plan unchanged.
            auto baseTarget = current;
            if (hasRefl) {
                if (!impl_->ensureTarget(impl_->midSceneTex)) { failed = true; return false; }
                baseTarget = current == impl_->midSceneTex ? alternate : impl_->midSceneTex;
            }
            enc = begin(baseTarget);
            [enc setRenderPipelineState:impl_->pipeBackdrop];
            [enc setFragmentBytes:&list.backdrop length:sizeof(list.backdrop) atIndex:0];
            [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
            ui(list.backdropRects, list.images, list.texts, ImageLayer::Backdrop, 0, 0);
            if (hasRefl) {
                [enc endEncoding];
                enc = nil;
                if (!reflectToolbar(baseTarget, current)) return false;
            }
            return false;
        };
        auto glass = [&](const std::vector<GlassCmdGPU>& layer, const detail::ToolbarFrost* frost,
                         bool popover, bool last) {
            if (failed) return;
            [enc endEncoding];
            enc = nil;
            if (last && compositeInput) impl_->inputCache.begin(detail::GlassInput::Composite, resume);
            const auto region = constant ? detail::BlurRegion{1, 1, 0, 0, false}
                : detail::BlurRegion::forLayer(layer, impl_->pixelW, impl_->pixelH, impl_->scale);
            if (impl_->inputCache.needsBlur(region, popover) &&
                !impl_->runBlurPyramid(cb, current, impl_->sceneBlur, region, popover)) {
                failed = true;
                return;
            }
            auto target = last ? output : (current == alternate ? impl_->midSceneTex : alternate);
            if (last && privatePair) changes = {}; // First write to the drawable.
            // A popup or private intermediate leaves the drawable available
            // for horizontal frost. Never sample the active render target.
            const bool hasFrost = frost && !frost->horizontal.empty();
            usedScratch |= hasFrost;
            id<MTLTexture> scratch = hasPopup || (privatePair && !last) ? drawable.texture : impl_->sceneTex;
            if (hasFrost && impl_->inputCache.needsHorizontal(frost->horizontal)) {
                if (!scratch) {
                    if (!impl_->ensureTarget(impl_->sceneTex)) { failed = true; return; }
                    scratch = impl_->sceneTex;
                }
                auto blur = begin(scratch, MTLLoadActionClear);
                impl_->drawGlassCulled(blur, frost->horizontal, current, current, current);
                [blur endEncoding];
            }
            if (constant && !list.backdrop.darkMode) {
                const double white = list.backdrop.style == uint32_t(BackdropStyle::PureSurface) ? 1 : 0;
                enc = begin(target, MTLLoadActionClear, MTLClearColorMake(white, white, white, white));
            } else copyScene(current, target);
            auto medium = region.empty() ? current : impl_->sceneBlur[detail::BlurPlan::HalfB];
            auto heavy = region.deep && !region.empty() ? impl_->sceneBlur[detail::BlurPlan::QuarterB] : medium;
            auto localFrost = region.deep && !region.empty() ? impl_->sceneBlur[detail::BlurPlan::EighthB] : medium;
            impl_->drawGlassCulled(enc, layer, current, medium, heavy, {}, localFrost);
            if (hasFrost) impl_->drawGlassCulled(enc, frost->vertical, current, scratch, current);
            changes = {};
            if (!last && !hasFrost && layer.size() <= 8) {
                float area = 0;
                for (const auto& g : layer) {
                    const auto b = detail::rasterBounds(g);
                    area += (b.x1 - b.x0) * (b.y1 - b.y0);
                }
                if (area < .5f * vpW * vpH) changes = layer;
            }
            current = target;
        };
        if (hasPunchout) {
            if (!impl_->ensureTarget(impl_->midSceneTex)) return false;
            id<MTLTexture> sceneCur = (plan.count % 2 == 1) ? impl_->midSceneTex : impl_->sceneTex;
            bool drawToFg = false;
            bool drawToScene = false;
            auto punchDrawable = [&]() {
                auto fgEnc = begin(drawable.texture, MTLLoadActionDontCare);
                [fgEnc setRenderPipelineState:impl_->pipeBlit];
                [fgEnc setFragmentTexture:sceneCur atIndex:0];
                [fgEnc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
                const int x0 = std::clamp(int(std::round(list.underlayPunchoutRect.x * impl_->scale)), 0, impl_->pixelW);
                const int y0 = std::clamp(int(std::round(list.underlayPunchoutRect.y * impl_->scale)), 0, impl_->pixelH);
                const int x1 = std::clamp(int(std::round(list.underlayPunchoutRect.right() * impl_->scale)), 0, impl_->pixelW);
                const int y1 = std::clamp(int(std::round(list.underlayPunchoutRect.bottom() * impl_->scale)), 0, impl_->pixelH);
                if (x1 > x0 && y1 > y0) {
                    [fgEnc setScissorRect:MTLScissorRect{NSUInteger(x0), NSUInteger(y0), NSUInteger(x1 - x0), NSUInteger(y1 - y0)}];
                    [fgEnc setRenderPipelineState:impl_->pipePunchout];
                    [fgEnc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
                    [fgEnc setScissorRect:MTLScissorRect{0, 0, NSUInteger(impl_->pixelW), NSUInteger(impl_->pixelH)}];
                }
                [fgEnc endEncoding];
                drawToFg = true;
                drawToScene = (plan.count > 0 || hasPopup);
            };
            auto pBackdrop = [&](bool, detail::GlassInput) {
                if (enc) { [enc endEncoding]; enc = nil; }
                const bool hasRefl = !list.toolbarReflections.empty();
                id<MTLTexture> otherTex = (sceneCur == impl_->midSceneTex) ? impl_->sceneTex : impl_->midSceneTex;
                id<MTLTexture> baseTarget = hasRefl ? otherTex : sceneCur;
                enc = begin(baseTarget, MTLLoadActionDontCare);
                [enc setRenderPipelineState:impl_->pipeBackdrop];
                [enc setFragmentBytes:&list.backdrop length:sizeof(list.backdrop) atIndex:0];
                [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
                impl_->drawLayer(enc, list.backdropRects, list.images, ImageLayer::Backdrop, {0,0,vpW,vpH}, 0);
                impl_->encodeTexts(enc, list.texts, 0, vpW, vpH, list.textTints);
                [enc endEncoding];
                enc = nil;
                if (hasRefl) {
                    if (!reflectToolbar(baseTarget, sceneCur)) return false;
                    [enc endEncoding];
                    enc = nil;
                }
                punchDrawable();
                return false;
            };
            auto pGlass = [&](const std::vector<GlassCmdGPU>& layer, const detail::ToolbarFrost* frost,
                              bool popover, bool last) {
                if (failed) return;
                if (enc) { [enc endEncoding]; enc = nil; }
                const auto region = detail::BlurRegion::forLayer(layer, impl_->pixelW, impl_->pixelH, impl_->scale);
                if (!impl_->runBlurPyramid(cb, sceneCur, impl_->sceneBlur, region, popover)) {
                    failed = true;
                    return;
                }
                const bool hasFrost = frost && !frost->horizontal.empty();
                id<MTLTexture> scratch = nil;
                if (hasFrost) {
                    scratch = impl_->makeTexture(impl_->pixelW, impl_->pixelH);
                    if (!scratch) { failed = true; return; }
                    auto blur = begin(scratch, MTLLoadActionClear);
                    impl_->drawGlassCulled(blur, frost->horizontal, sceneCur, sceneCur, sceneCur);
                    [blur endEncoding];
                }
                auto medium = region.empty() ? sceneCur : impl_->sceneBlur[detail::BlurPlan::HalfB];
                auto heavy = region.deep && !region.empty() ? impl_->sceneBlur[detail::BlurPlan::QuarterB] : medium;
                auto localFrost = region.deep && !region.empty() ? impl_->sceneBlur[detail::BlurPlan::EighthB] : medium;

                {
                    auto fgEnc = begin(drawable.texture, MTLLoadActionLoad);
                    impl_->drawGlassCulled(fgEnc, layer, sceneCur, medium, heavy, {}, localFrost);
                    if (hasFrost) impl_->drawGlassCulled(fgEnc, frost->vertical, sceneCur, scratch, sceneCur);
                    [fgEnc endEncoding];
                }

                if (!last || hasPopup) {
                    id<MTLTexture> sceneNext = (sceneCur == impl_->midSceneTex) ? impl_->sceneTex : impl_->midSceneTex;
                    changes = {};
                    copyScene(sceneCur, sceneNext);
                    impl_->drawGlassCulled(enc, layer, sceneCur, medium, heavy, {}, localFrost);
                    if (hasFrost) impl_->drawGlassCulled(enc, frost->vertical, sceneCur, scratch, sceneCur);
                    [enc endEncoding];
                    enc = nil;
                    sceneCur = sceneNext;
                    drawToScene = true;
                } else {
                    drawToScene = false;
                }
            };
            auto pUI = [&](std::span<const UIRectCmdGPU> rects, std::span<const ImageCall> images,
                           std::span<const DrawList::TextCall> texts, ImageLayer level, int tier, size_t offset) {
                if (enc) { [enc endEncoding]; enc = nil; }
                if (!drawToFg && !drawToScene) return;
                bool hasTierText = false;
                for (const auto& tc : texts) { if (tc.tier == tier) { hasTierText = true; break; } }
                bool hasLevelImg = false;
                for (size_t i = offset; i < images.size(); ++i) { if (images[i].style.layer == level) { hasLevelImg = true; break; } }
                if (rects.empty() && !hasTierText && !hasLevelImg) return;
                if (drawToFg) {
                    auto fgEnc = begin(drawable.texture, MTLLoadActionLoad);
                    impl_->drawLayer(fgEnc, rects, images, level, {0,0,vpW,vpH}, offset);
                    impl_->encodeTexts(fgEnc, texts, tier, vpW, vpH, list.textTints);
                    [fgEnc endEncoding];
                }
                if (drawToScene) {
                    auto scEnc = begin(sceneCur, MTLLoadActionLoad);
                    impl_->drawLayer(scEnc, rects, images, level, {0,0,vpW,vpH}, offset);
                    impl_->encodeTexts(scEnc, texts, tier, vpW, vpH, list.textTints);
                    [scEnc endEncoding];
                }
            };
            plan.composite(list, pBackdrop, pGlass, pUI, false);
            if (enc) { [enc endEncoding]; enc = nil; }
            if (failed) return false;
            if (hasPopup) {
                if (sceneCur != impl_->sceneTex) {
                    changes = {};
                    copyScene(sceneCur, impl_->sceneTex);
                    [enc endEncoding];
                    enc = nil;
                }
                impl_->hasParentSnapshot = true;
            }
        } else {
            plan.composite(list, backdrop, glass, ui, resume);
            if (failed) return false;
            [enc endEncoding];

            if (!hasPopup && !usedScratch && !privatePair) {
                impl_->sceneTex = nil;
                impl_->inputCache.horizontal.reset();
            }
            if (hasPopup) {
                impl_->hasParentSnapshot = true;
                copyScene(impl_->sceneTex, drawable.texture);
                [enc endEncoding];
            }
        }
        if (onCompleted && !waitForCompletion) {
            auto cbFn = std::make_shared<std::function<void(bool)>>(std::move(onCompleted));
            [cb addCompletedHandler:^(id<MTLCommandBuffer> completedBuf) {
                bool ok = (completedBuf.status == MTLCommandBufferStatusCompleted);
                if (*cbFn) (*cbFn)(ok);
            }];
        }
        const bool needsCapture = !impl_->pendingCapturePath.empty() || bool(impl_->pendingHDRCompletion);
        if (needsCapture) {
            // Read the FP16 scene before giving the drawable to the compositor.
            // Presentation can change the values used for SDR/HDR measurements.
            [cb commit];
        } else if (impl_->layer.presentsWithTransaction) {
            // Present within the transaction that also changed the window
            // geometry. Presenting via the command buffer is asynchronous.
            [cb commit];
            [cb waitUntilScheduled];
            [drawable present];
        } else {
            [cb presentDrawable:drawable];
            [cb commit];
        }

        if (waitForCompletion || needsCapture) {
            [cb waitUntilCompleted];
            bool ok = (cb.status == MTLCommandBufferStatusCompleted);
            if (needsCapture) {
                auto path = std::exchange(impl_->pendingCapturePath, {});
                auto stats = ok ? impl_->captureTexture(drawable.texture, path) : HDRFrameStats{};
                if (ok) [drawable present];
                auto complete = std::exchange(impl_->pendingHDRCompletion, {});
                if (complete) complete(stats);
            }
            if (waitForCompletion && onCompleted) onCompleted(ok);
            return ok;
        }
        return true;
    }
}

} // namespace lg
