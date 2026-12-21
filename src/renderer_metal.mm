#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#import <Cocoa/Cocoa.h>
#import <CoreText/CoreText.h>
#import <ImageIO/ImageIO.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include "renderer.hpp"
#include "image_renderer.inl"
#include "sf_icons.hpp"
#include <unordered_map>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace lg {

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
        ++dst.revision;
        return image;
    }
}

namespace {

void glassCmdBounds(const GlassCmdGPU& g, float& x0, float& y0, float& x1, float& y1) {
    x0 = 1e9f; y0 = 1e9f; x1 = -1e9f; y1 = -1e9f;
    uint32_t n = std::min<uint32_t>(g.shapeCount, (uint32_t)kMaxShapesPerGroup);
    if (n == 0) { x0 = y0 = x1 = y1 = 0.0f; return; }
    for (uint32_t i = 0; i < n; ++i) {
        const auto& s = g.shapes[i];
        float hw = s.hx * std::max(s.scale, 1.0f) * std::max(s.stretchX, 1.0f);
        float hh = s.hy * std::max(s.scale, 1.0f) * std::max(s.stretchY, 1.0f);
        x0 = std::min(x0, s.cx - hw);
        y0 = std::min(y0, s.cy - hh);
        x1 = std::max(x1, s.cx + hw);
        y1 = std::max(y1, s.cy + hh);
    }
}

bool glassBoundsOverlap(const GlassCmdGPU& a, const GlassCmdGPU& b) {
    float ax0, ay0, ax1, ay1, bx0, by0, bx1, by1;
    glassCmdBounds(a, ax0, ay0, ax1, ay1);
    glassCmdBounds(b, bx0, by0, bx1, by1);
    return (ax0 < bx1 + 2.0f) && (ax1 + 2.0f > bx0) &&
           (ay0 < by1 + 2.0f) && (ay1 + 2.0f > by0);
}

// Splits a glass command list into sequential non-overlapping depth layers
// so any glass drawn over another glass refracts strictly 1 layer underneath.
std::vector<std::vector<GlassCmdGPU>> splitIntoDepthLayers(std::span<const GlassCmdGPU> cmds) {
    std::vector<std::vector<GlassCmdGPU>> layers;
    for (const auto& cmd : cmds) {
        if (layers.empty()) {
            layers.push_back({cmd});
            continue;
        }
        bool overlapsCurrent = false;
        for (const auto& prev : layers.back()) {
            if (glassBoundsOverlap(prev, cmd)) {
                overlapsCurrent = true;
                break;
            }
        }
        if (overlapsCurrent) {
            layers.push_back({cmd});
        } else {
            layers.back().push_back(cmd);
        }
    }
    return layers;
}

} // namespace

struct TextRunKey {
    std::string text;
    int size10; // sizePt * 10
    uint8_t weight;
    uint8_t toolbarCoverage;
    bool operator==(const TextRunKey& o) const {
        return size10 == o.size10 && weight == o.weight && toolbarCoverage == o.toolbarCoverage && text == o.text;
    }
};

struct TextRunKeyHash {
    size_t operator()(const TextRunKey& k) const {
        size_t h = std::hash<std::string>{}(k.text);
        h ^= (size_t)k.size10 * 2654435761u + 0x9e3779b9 + (h << 6) + (h >> 2);
        h ^= (size_t)k.toolbarCoverage << 16;
        h ^= (size_t)k.weight * 1315423911u;
        return h;
    }
};

struct CachedTextRun {
    float u0, v0, u1, v1;
    float wPt, hPt;
    float baselineOffsetPt;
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
    id<MTLTexture> texture = nil;
    int penX = 2;
    int penY = 2;
    int rowH = 0;
    std::unordered_map<TextRunKey, CachedTextRun, TextRunKeyHash> cache;

    void allocateTexture(id<MTLDevice> device) {
        MTLTextureDescriptor* ad = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatR8Unorm
                                                                                      width:kAtlasSize
                                                                                     height:kAtlasSize
                                                                                  mipmapped:NO];
        ad.usage = MTLTextureUsageShaderRead;
        ad.storageMode = MTLStorageModeShared;
        texture = [device newTextureWithDescriptor:ad];
        penX = 2;
        penY = 2;
        rowH = 0;
        cache.clear();
    }
};

struct ImageTexture { id<MTLTexture> value = nil; };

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
    id<MTLRenderPipelineState> pipeColorText = nil;
    id<MTLRenderPipelineState> pipeText = nil;
    std::unordered_map<int, std::unique_ptr<SharedTextAtlas>> textAtlases;
    std::unordered_map<uint64_t, NSFont*> fontCache;
    detail::ImageCache<ImageTexture> imageCache;
    bool initialized = false;

    SharedTextAtlas& atlasForScale(float scale) {
        int key = std::max(50, (int)std::round(scale * 100.0f));
        auto& ptr = textAtlases[key];
        if (!ptr) {
            ptr = std::make_unique<SharedTextAtlas>();
            ptr->allocateTexture(device);
        }
        return *ptr;
    }

    NSFont* fontFor(int size10, uint8_t weight, NSFontWeight nsWeight) {
        uint64_t key = (uint64_t(uint32_t(size10)) << 8) | uint64_t(weight);
        auto it = fontCache.find(key);
        if (it != fontCache.end()) return it->second;
        NSFont* f = [NSFont systemFontOfSize:float(size10) * 0.1f weight:nsWeight];
        if (f) fontCache.emplace(key, f);
        return f;
    }
};

static SharedMetalState& sharedMetalState();

struct MetalRenderer::Impl {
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

    // Offscreen textures for multi-tier 1-layer-behind optical compositing + 4-level Kawase blur pyramid
    id<MTLTexture> sceneTex = nil;
    id<MTLTexture> midSceneTex = nil;
    id<MTLTexture> chromeSceneTex = nil;
    struct BlurTargets {
        id<MTLTexture> halfA, halfB, quarterA, quarterB, eighthA, eighthB, sixteenthA, sixteenthB,
            thirtySecondA, thirtySecondB;
    };
    BlurTargets sceneBlur{}, popupBlur{};
    id<MTLTexture> popupSource = nil;

    // Shared CoreText atlas pointer (keyed by backing scale in SharedMetalState)
    SharedTextAtlas* atlas = nullptr;

    int pixelW = 0;
    int pixelH = 0;
    float scale = 2.0f;

    std::string pendingCapturePath;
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

    BlurTargets makeBlurTargets(int w, int h) {
        return {makeTexture(w / 2, h / 2),   makeTexture(w / 2, h / 2),
                makeTexture(w / 4, h / 4),   makeTexture(w / 4, h / 4),
                makeTexture(w / 8, h / 8),   makeTexture(w / 8, h / 8),
                makeTexture(w / 16, h / 16), makeTexture(w / 16, h / 16),
                makeTexture(w / 32, h / 32), makeTexture(w / 32, h / 32)};
    }

    void rebuildTargets(int pw, int ph) {
        pixelW = std::max(2, pw);
        pixelH = std::max(2, ph);
        sceneTex       = makeTexture(pixelW, pixelH);
        midSceneTex    = makeTexture(pixelW, pixelH);
        chromeSceneTex = makeTexture(pixelW, pixelH);
        sceneBlur = makeBlurTargets(pixelW, pixelH);
    }

    const CachedTextRun& getOrRasterizeText(const std::string& text, float sizePt, FontWeight weight, uint8_t toolbarCoverage = 0) {
        auto& shared = sharedMetalState();
        if (!atlas) atlas = &shared.atlasForScale(scale);
        constexpr int kAtlasSize = SharedTextAtlas::kAtlasSize;
        int size10 = (int)std::round(sizePt * 10.0f);
        TextRunKey key{text, size10, (uint8_t)weight, toolbarCoverage};
        auto it = atlas->cache.find(key);
        if (it != atlas->cache.end()) return it->second;

        NSFontWeight nsWeight = NSFontWeightRegular;
        switch (weight) {
            case FontWeight::Regular:  nsWeight = NSFontWeightRegular;  break;
            case FontWeight::Medium:   nsWeight = NSFontWeightMedium;   break;
            case FontWeight::Semibold: nsWeight = NSFontWeightSemibold; break;
            case FontWeight::Bold:     nsWeight = NSFontWeightBold;     break;
        }

        // Use the same analytic masks as GL and D3D for library artwork.
        if (text.rfind("sf:", 0) == 0 || text.rfind("lg:", 0) == 0) {
            std::vector<uint8_t> alpha;
            int wPx = 0, hPx = 0;
            if (text.rfind("lg:", 0) == 0) {
                sficons::rasterizeSymbol(text.substr(3), sizePt, scale, alpha, wPx, hPx);
            } else {
                NSString* symName = [NSString stringWithUTF8String:text.c_str() + 3];
                NSImageSymbolConfiguration* cfg = [NSImageSymbolConfiguration configurationWithPointSize:sizePt weight:nsWeight];
                NSImage* img = [[NSImage imageWithSystemSymbolName:symName accessibilityDescription:nil] imageWithSymbolConfiguration:cfg];
                if (img) {
                    NSSize sz = img.size;
                    float padPt = 2.0f;
                    wPx = std::max(2, (int)std::ceil((sz.width + padPt * 2.0) * scale));
                    hPx = std::max(2, (int)std::ceil((sz.height + padPt * 2.0) * scale));
                    std::vector<uint8_t> rgba((size_t)wPx * hPx * 4, 0);
                    CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
                    CGContextRef ctx = CGBitmapContextCreate(rgba.data(), wPx, hPx, 8, wPx * 4, cs,
                                                             (uint32_t)kCGImageAlphaPremultipliedLast | (uint32_t)kCGBitmapByteOrder32Big);
                    CGContextScaleCTM(ctx, scale, scale);
                    NSGraphicsContext* prev = [NSGraphicsContext currentContext];
                    [NSGraphicsContext setCurrentContext:[NSGraphicsContext graphicsContextWithCGContext:ctx flipped:NO]];
                    [img drawInRect:NSMakeRect(padPt, padPt, sz.width, sz.height) fromRect:NSZeroRect operation:NSCompositingOperationSourceOver fraction:1.0];
                    [NSGraphicsContext setCurrentContext:prev];
                    CGContextRelease(ctx);
                    CGColorSpaceRelease(cs);

                    alpha.resize((size_t)wPx * hPx);
                    for (size_t i = 0; i < alpha.size(); ++i) alpha[i] = rgba[i * 4 + 3];
                } else {
                    sficons::rasterizeSymbol(text.substr(3), sizePt, scale, alpha, wPx, hPx);
                }
            }
            if (atlas->penX + wPx + 2 >= kAtlasSize) { atlas->penX = 2; atlas->penY += atlas->rowH + 2; atlas->rowH = 0; }
            if (atlas->penY + hPx + 2 >= kAtlasSize) { atlas->allocateTexture(device); }

            [atlas->texture replaceRegion:MTLRegionMake2D(atlas->penX, atlas->penY, wPx, hPx) mipmapLevel:0 withBytes:alpha.data() bytesPerRow:wPx];

            CachedTextRun run{};
            run.u0 = (float)atlas->penX / kAtlasSize;
            run.v0 = (float)atlas->penY / kAtlasSize;
            run.u1 = (float)(atlas->penX + wPx) / kAtlasSize;
            run.v1 = (float)(atlas->penY + hPx) / kAtlasSize;
            run.wPt = wPx / scale;
            run.hPt = hPx / scale;
            run.baselineOffsetPt = run.hPt * 0.5f;
            atlas->penX += wPx + 2;
            atlas->rowH = std::max(atlas->rowH, hPx);
            auto [insIt, _] = atlas->cache.emplace(std::move(key), run);
            return insIt->second;
        }

        NSFont* font = shared.fontFor(size10, (uint8_t)weight, nsWeight);
        NSString* str = [NSString stringWithUTF8String:text.c_str()];
        if (!str) str = @"";
        NSDictionary* attrs = @{
            NSFontAttributeName: font,
            NSForegroundColorAttributeName: [NSColor whiteColor]
        };
        // Strengthen the ink without changing glyph advances or truncation.
        if (toolbarCoverage && scale >= 1.5f && weight == FontWeight::Regular) {
            attrs = @{ NSFontAttributeName: font, NSForegroundColorAttributeName: [NSColor whiteColor],
                       NSStrokeWidthAttributeName: @(toolbarCoverage == 2 ? -1.30 : -0.94) };
        }
        NSAttributedString* astr = [[NSAttributedString alloc] initWithString:str attributes:attrs];
        CTLineRef line = CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)astr);
        CGFloat ascent = 0, descent = 0, leading = 0;
        double widthPt = CTLineGetTypographicBounds(line, &ascent, &descent, &leading);

        float padPt = 2.0f;
        int wPx = std::max(2, (int)std::ceil((widthPt + padPt * 2.0) * scale));
        int hPx = std::max(2, (int)std::ceil((ascent + descent + padPt * 2.0) * scale));
        wPx = std::min(wPx, kAtlasSize - 4);
        hPx = std::min(hPx, kAtlasSize - 4);

        if (atlas->penX + wPx + 2 >= kAtlasSize) {
            atlas->penX = 2;
            atlas->penY += atlas->rowH + 2;
            atlas->rowH = 0;
        }
        if (atlas->penY + hPx + 2 >= kAtlasSize) {
            // Allocate a fresh atlas texture so in-flight GPU work never reads overwritten glyphs.
            atlas->allocateTexture(device);
        }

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
        if (hasColor) {
            // Preserve emoji in tab titles. Ordinary white glyphs in the same
            // line are tinted by color_text_frag at draw time.
            std::vector<uint8_t> rgba((size_t)wPx * hPx * 4);
            auto cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
            auto ctx = CGBitmapContextCreate(rgba.data(), wPx, hPx, 8, wPx*4, cs,
                (uint32_t)kCGImageAlphaPremultipliedLast | (uint32_t)kCGBitmapByteOrder32Big);
            CGContextSetShouldSmoothFonts(ctx, !toolbarCoverage || scale < 1.5f);
            CGContextScaleCTM(ctx, scale, scale);
            CGContextSetTextPosition(ctx, padPt, descent + padPt);
            CTLineDraw(line, ctx);
            CGContextRelease(ctx);
            CGColorSpaceRelease(cs);
            CFRelease(line);
            auto desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                width:wPx height:hPx mipmapped:NO];
            desc.storageMode = MTLStorageModeShared;
            CachedTextRun run{};
            run.colorLine = [device newTextureWithDescriptor:desc];
            [run.colorLine replaceRegion:MTLRegionMake2D(0,0,wPx,hPx) mipmapLevel:0
                               withBytes:rgba.data() bytesPerRow:wPx*4];
            run.u1 = run.v1 = 1;
            run.wPt = wPx / scale;
            run.hPt = hPx / scale;
            // Charge these lines against the same pixel budget as mask runs.
            atlas->penX += wPx + 2;
            atlas->rowH = std::max(atlas->rowH, hPx);
            return atlas->cache.emplace(std::move(key), run).first->second;
        }
        std::vector<uint8_t> pixels((size_t)wPx * hPx, 0);
        CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
        CGContextRef ctx = CGBitmapContextCreate(pixels.data(), wPx, hPx, 8, wPx, gray, kCGImageAlphaNone);
        CGContextSetAllowsAntialiasing(ctx, true);
        CGContextSetShouldAntialias(ctx, true);
        // Use grayscale coverage for Retina masks. Subpixel smoothing on a gray
        // bitmap overweights small regular labels after the second compositing pass.
        CGContextSetAllowsFontSmoothing(ctx, !toolbarCoverage || scale < 1.5f);
        CGContextSetShouldSmoothFonts(ctx, !toolbarCoverage || scale < 1.5f);
        CGContextScaleCTM(ctx, scale, scale);
        CGContextSetTextPosition(ctx, padPt, descent + padPt);
        CTLineDraw(line, ctx);
        CGContextRelease(ctx);
        CGColorSpaceRelease(gray);
        CFRelease(line);

        MTLRegion region = MTLRegionMake2D(atlas->penX, atlas->penY, wPx, hPx);
        [atlas->texture replaceRegion:region mipmapLevel:0 withBytes:pixels.data() bytesPerRow:wPx];

        CachedTextRun run{};
        run.u0 = (float)atlas->penX / kAtlasSize;
        run.v0 = (float)atlas->penY / kAtlasSize;
        run.u1 = (float)(atlas->penX + wPx) / kAtlasSize;
        run.v1 = (float)(atlas->penY + hPx) / kAtlasSize;
        run.wPt = wPx / scale;
        run.hPt = hPx / scale;
        run.baselineOffsetPt = (float)(ascent + padPt);

        atlas->penX += wPx + 2;
        atlas->rowH = std::max(atlas->rowH, hPx);

        auto [insIt, _] = atlas->cache.emplace(std::move(key), run);
        return insIt->second;
    }

    void runBlurPyramid(id<MTLCommandBuffer> cb, id<MTLTexture> sourceTex, const BlurTargets& blur, bool popover = false) {
        const auto& [blurHalfA, blurHalfB, blurQuarterA, blurQuarterB,
                     blurEighthA, blurEighthB, blurSixteenthA, blurSixteenthB,
                     blur32A, blur32B] = blur;
        auto encodePass = [&](id<MTLTexture> dst, id<MTLTexture> src, id<MTLRenderPipelineState> pipe, float offset) {
            MTLRenderPassDescriptor* rp = [MTLRenderPassDescriptor renderPassDescriptor];
            rp.colorAttachments[0].texture = dst;
            rp.colorAttachments[0].loadAction = MTLLoadActionDontCare;
            rp.colorAttachments[0].storeAction = MTLStoreActionStore;
            id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:rp];
            [enc setRenderPipelineState:pipe];
            [enc setFragmentTexture:src atIndex:0];
            BlurParamsGPU bp{1.0f / (float)src.width, 1.0f / (float)src.height, offset, 0.0f};
            [enc setFragmentBytes:&bp length:sizeof(bp) atIndex:0];
            [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
            [enc endEncoding];
        };

        // 1. Half-res blur (~3pt radius: Regular-Small toolbar pills & Clear)
        encodePass(blurHalfA, sourceTex, pipeKawaseDown, 1.5f);
        encodePass(blurHalfB, blurHalfA, pipeKawaseUp,   1.5f);

        // 2. Deep 5-level Kawase pyramid (~36-40pt silky Gaussian radius at 2x Retina:
        //    macOS 27 NSGlassEffectView popovers, menus, panels, sidebars)
        encodePass(blurQuarterA,   blurHalfB,      pipeKawaseDown, 1.8f);
        encodePass(blurEighthA,    blurQuarterA,   pipeKawaseDown, 2.0f);
        if (popover) {
            auto pass = [&](auto pipe, auto src, auto dst, float offset) { encodePass(dst, src, pipe, offset); };
            detail::finishPopoverBlur(scale, pass, pipeKawaseDown, pipeKawaseUp, blurEighthA, blurEighthB,
                                      blurSixteenthA, blurSixteenthB, blurQuarterB);
            return;
        }
        encodePass(blurSixteenthA, blurEighthA,    pipeKawaseDown, 2.0f);
        encodePass(blur32A,        blurSixteenthA, pipeKawaseDown, 2.0f);
        encodePass(blur32B,        blur32A,        pipeKawaseUp,   2.0f);
        encodePass(blur32A,        blur32B,        pipeKawaseUp,   2.2f);
        encodePass(blurSixteenthB, blur32A,        pipeKawaseUp,   2.2f);
        encodePass(blurEighthB,    blurSixteenthB, pipeKawaseUp,   2.0f);
        encodePass(blurQuarterB,   blurEighthB,    pipeKawaseUp,   1.8f);
    }

    void encodeTexts(id<MTLRenderCommandEncoder> enc,
                     std::span<const DrawList::TextCall> calls,
                     int tier, float vpW, float vpH) {
        id<MTLTexture> bound = nil;
        TextUniformsGPU tu{vpW, vpH};
        for (const auto& tc : calls) {
            if (tc.tier != tier || tc.text.empty()) continue;
            const CachedTextRun& run = getOrRasterizeText(tc.text, tc.sizePt, tc.weight, tc.toolbarCoverage ? (tc.tier == 2 ? 2 : 1) : 0);
            float ds = tc.drawScale > 0.01f ? tc.drawScale : 1.0f;
            float wPt = run.wPt * ds;
            float hPt = run.hPt * ds;
            float x0 = tc.x;
            if (tc.align == 1) x0 -= wPt * 0.5f;
            else if (tc.align == 2) x0 -= wPt;
            float y0 = tc.y - hPt * 0.5f;
            if (tc.snapToPixels && std::fabs(ds - 1.0f) < 0.001f) {
                x0 = std::round(x0 * scale) / scale;
                y0 = std::round(y0 * scale) / scale;
            }
            float x1 = x0 + wPt;
            float y1 = y0 + hPt;
            if (x1 < 0.0f || x0 > vpW || y1 < 0.0f || y0 > vpH) continue;

            if (tc.clipRect.z > 0.0f && tc.clipRect.w > 0.0f) {
                if (x1 < tc.clipRect.x || x0 > tc.clipRect.x + tc.clipRect.z ||
                    y1 < tc.clipRect.y || y0 > tc.clipRect.y + tc.clipRect.w) continue;
                MTLScissorRect sc;
                sc.x = (NSUInteger)std::max(0.0f, tc.clipRect.x * scale);
                sc.y = (NSUInteger)std::max(0.0f, tc.clipRect.y * scale);
                sc.width  = (NSUInteger)std::min((float)pixelW - sc.x, tc.clipRect.z * scale);
                sc.height = (NSUInteger)std::min((float)pixelH - sc.y, tc.clipRect.w * scale);
                if (sc.width == 0 || sc.height == 0) continue;
                [enc setScissorRect:sc];
            } else {
                MTLScissorRect full{0, 0, (NSUInteger)pixelW, (NSUInteger)pixelH};
                [enc setScissorRect:full];
            }

            id<MTLTexture> source = run.colorLine ?: atlas->texture;
            if (bound != source) {
                [enc setRenderPipelineState:run.colorLine ? pipeColorText : pipeText];
                [enc setVertexBytes:&tu length:sizeof(tu) atIndex:1];
                [enc setFragmentTexture:source atIndex:0];
                bound = source;
            }
            TextVertexGPU q[6] = {
                {x0, y0, run.u0, run.v0, tc.color.x, tc.color.y, tc.color.z, tc.color.w},
                {x1, y0, run.u1, run.v0, tc.color.x, tc.color.y, tc.color.z, tc.color.w},
                {x0, y1, run.u0, run.v1, tc.color.x, tc.color.y, tc.color.z, tc.color.w},
                {x1, y0, run.u1, run.v0, tc.color.x, tc.color.y, tc.color.z, tc.color.w},
                {x1, y1, run.u1, run.v1, tc.color.x, tc.color.y, tc.color.z, tc.color.w},
                {x0, y1, run.u0, run.v1, tc.color.x, tc.color.y, tc.color.z, tc.color.w},
            };
            [enc setVertexBytes:q length:sizeof(q) atIndex:0];
            [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:6];
        }
        MTLScissorRect full{0, 0, (NSUInteger)pixelW, (NSUInteger)pixelH};
        [enc setScissorRect:full];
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
            surf->waitReady();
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
                         Vec4 sourceRect = {}) {
        if (cmds.empty()) return;
        [enc setRenderPipelineState:pipeGlass];
        [enc setFragmentBytes:&sourceRect length:sizeof(sourceRect) atIndex:1];
        [enc setFragmentTexture:sharp atIndex:0];
        [enc setFragmentTexture:blurMed atIndex:1];
        [enc setFragmentTexture:blurHeavy atIndex:2];
        for (const auto& g : cmds) {
            float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
            uint32_t cnt = std::min(g.shapeCount, (uint32_t)kMaxShapesPerGroup);
            for (uint32_t i = 0; i < cnt; ++i) {
                const auto& s = g.shapes[i];
                float sx = std::max(0.5f, s.scale * s.stretchX);
                float sy = std::max(0.5f, s.scale * s.stretchY);
                x0 = std::min(x0, s.cx - s.hx * sx);
                x1 = std::max(x1, s.cx + s.hx * sx);
                y0 = std::min(y0, s.cy - s.hy * sy);
                y1 = std::max(y1, s.cy + s.hy * sy);
            }
            float pad = std::max({g.shadowBlur * 2.3f + std::fabs(g.shadowOffsetY) + 10.0f, g.mergeSmoothness + 12.0f, 12.0f});
            if (!setScissorBounds(enc, x0 - pad, y0 - pad, x1 + pad, y1 + pad, g.clipRect)) continue;
            [enc setFragmentBytes:&g length:sizeof(g) atIndex:0];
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
        std::vector<uint8_t> rgba((size_t)w * h * 4);
        HDRFrameStats stats{w,h,0,0,true};
        if (tex.pixelFormat == MTLPixelFormatRGBA16Float) {
            std::vector<uint16_t> fp16((size_t)w * h * 4);
            [tex getBytes:fp16.data() bytesPerRow:(NSUInteger)w * 8 fromRegion:MTLRegionMake2D(0, 0, w, h) mipmapLevel:0];
            for (size_t i = 0; i < (size_t)w * h * 4; i += 4) {
                float r = halfToFloat(fp16[i + 0]);
                float g = halfToFloat(fp16[i + 1]);
                float b = halfToFloat(fp16[i + 2]);
                const float peak = std::max(r, std::max(g, b));
                stats.maxRGB = std::max(stats.maxRGB, peak);
                if (peak > 1.0f) ++stats.pixelsAboveSDR;
                rgba[i + 0] = (uint8_t)std::clamp(r * 255.0f + 0.5f, 0.0f, 255.0f);
                rgba[i + 1] = (uint8_t)std::clamp(g * 255.0f + 0.5f, 0.0f, 255.0f);
                rgba[i + 2] = (uint8_t)std::clamp(b * 255.0f + 0.5f, 0.0f, 255.0f);
                rgba[i + 3] = 255;
            }
            if (std::getenv("LG_LOG_HDR")) {
                fprintf(stderr, "[LG_HDR] %s maxRGB=%.3f\n", path.c_str(), stats.maxRGB);
            }
        } else {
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
    NSString* bundleRes = [[NSBundle mainBundle] pathForResource:@"shaders" ofType:@"metal"];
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
    id<MTLLibrary> lib = [s.device newLibraryWithSource:src options:nil error:&err];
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
    s.pipeGlass       = makePipe(@"fullscreen_vert", @"glass_frag", true);
    s.pipeImage       = makePipe(@"fullscreen_vert", @"image_frag", true);
    s.pipeUIRect      = makePipe(@"fullscreen_vert", @"ui_rect_frag", true);

    NSString* blitSrc =
        @"#include <metal_stdlib>\nusing namespace metal;\n"
         "struct Out { float4 pos [[position]]; float2 uv; };\n"
         "vertex Out bvert(uint id [[vertex_id]]) { float2 p[3]={float2(-1,-1),float2(3,-1),float2(-1,3)}; Out o; o.pos=float4(p[id],0,1); o.uv=float2(p[id].x*0.5+0.5,0.5-p[id].y*0.5); return o; }\n"
         "fragment float4 bfrag(Out in [[stage_in]], texture2d<float> t [[texture(0)]]) { constexpr sampler s(filter::nearest); return t.sample(s, in.uv); }\n";
    id<MTLLibrary> blitLib = [s.device newLibraryWithSource:blitSrc options:nil error:nil];
    {
        MTLRenderPipelineDescriptor* d = [[MTLRenderPipelineDescriptor alloc] init];
        d.vertexFunction = [blitLib newFunctionWithName:@"bvert"];
        d.fragmentFunction = [blitLib newFunctionWithName:@"bfrag"];
        d.colorAttachments[0].pixelFormat = MTLPixelFormatRGBA16Float;
        s.pipeBlit = [s.device newRenderPipelineStateWithDescriptor:d error:nil];
    }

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
                    s.pipeUIRect && s.pipeText && s.pipeColorText;
    return s;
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
    impl_->layer.displaySyncEnabled = YES;
    impl_->layer.framebufferOnly = NO; // allows clean readback for metrology captures
    impl_->scale = scaleFactor > 0.0f ? scaleFactor : 2.0f;
    impl_->atlas = &shared.atlasForScale(impl_->scale);

    impl_->pipeBackdrop    = shared.pipeBackdrop;
    impl_->pipeKawaseDown  = shared.pipeKawaseDown;
    impl_->pipeKawaseUp    = shared.pipeKawaseUp;
    impl_->pipePopupSource = shared.pipePopupSource;
    impl_->pipeGlass       = shared.pipeGlass;
    impl_->pipeImage       = shared.pipeImage;
    impl_->pipeUIRect      = shared.pipeUIRect;
    impl_->pipeBlit        = shared.pipeBlit;
    impl_->pipeColorText   = shared.pipeColorText;
    impl_->pipeText        = shared.pipeText;

    return impl_->pipeBackdrop && impl_->pipePopupSource && impl_->pipeGlass && impl_->pipeImage && impl_->pipeUIRect && impl_->pipeText && impl_->pipeColorText;
}

void MetalRenderer::resize(int pixelW, int pixelH, float scaleFactor) {
    float nextScale = scaleFactor > 0.0f ? scaleFactor : 2.0f;
    if (nextScale != impl_->scale || !impl_->atlas) {
        impl_->scale = nextScale;
        impl_->atlas = &sharedMetalState().atlasForScale(impl_->scale);
    }
    pixelW = std::max(2, pixelW);
    pixelH = std::max(2, pixelH);
    const CGSize size = CGSizeMake(pixelW, pixelH);
    if (!CGSizeEqualToSize(impl_->layer.drawableSize, size))
        impl_->layer.drawableSize = size;
    if (!impl_->sceneTex || impl_->pixelW != pixelW || impl_->pixelH != pixelH)
        impl_->rebuildTargets(pixelW, pixelH);
}

float MetalRenderer::measureTextWidth(const std::string& text, float sizePt, FontWeight weight) {
    if (text.empty()) return 0.0f;
    const CachedTextRun& r = impl_->getOrRasterizeText(text, sizePt, weight);
    return std::max(0.0f, r.wPt - 4.0f);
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

// Draw a child panel without a backdrop blit, retaining transparency outside
// the silhouette. The window and child share the command queue and glyph atlas.
void MetalRenderer::renderPopup(void* handle, const DrawList& popup) {
    const Rect b = popup.popupFrame;
    if (!handle || b.w <= 0 || b.h <= 0 || !impl_->midSceneTex) return;
    CAMetalLayer* layer = (__bridge CAMetalLayer*)handle;
    if (!layer.device) {
        layer.device = impl_->device;
        layer.pixelFormat = impl_->layer.pixelFormat;
        layer.colorspace = impl_->layer.colorspace;
        layer.opaque = NO;
    }
    // A later glass layer may need to sample the previous contents.
    if (layer.framebufferOnly) layer.framebufferOnly = NO;
    int pw = (int)std::round(b.w * impl_->scale), ph = (int)std::round(b.h * impl_->scale);
    if (pw <= 0 || ph <= 0) return;
    if (layer.drawableSize.width != pw || layer.drawableSize.height != ph)
        layer.drawableSize = CGSizeMake(pw, ph);
    id<CAMetalDrawable> target = [layer nextDrawable];
    if (!target) return;
    auto cb = [impl_->queue commandBuffer];
    auto rp = [MTLRenderPassDescriptor renderPassDescriptor];
    rp.colorAttachments[0].texture = target.texture;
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
    auto labels = popup.texts;
    for (auto& t : labels) { t.x -= b.x; t.y -= b.y; clip(t.clipRect); }
    const Vec4 parentRect{b.x, b.y, oldW / impl_->scale, oldH / impl_->scale};
    auto snapshot = [&]() {
        [enc endEncoding];
        enc = nil;
        rp.colorAttachments[0].loadAction = MTLLoadActionLoad;
        // Keep the actual drawable transparent outside the panel. Only the
        // sampling texture includes the parent, even beyond its window edge.
        if (!impl_->popupSource || impl_->popupSource.width != target.texture.width ||
            impl_->popupSource.height != target.texture.height) {
            impl_->popupSource = impl_->makeTexture(pw, ph);
            impl_->popupBlur = impl_->makeBlurTargets(pw, ph);
        }
        auto pass = [MTLRenderPassDescriptor renderPassDescriptor];
        pass.colorAttachments[0].texture = impl_->popupSource;
        pass.colorAttachments[0].loadAction = MTLLoadActionDontCare;
        pass.colorAttachments[0].storeAction = MTLStoreActionStore;
        auto copy = [cb renderCommandEncoderWithDescriptor:pass];
        Vec4 crop{b.x / parentRect.z, b.y / parentRect.w, b.w / parentRect.z, b.h / parentRect.w};
        [copy setRenderPipelineState:impl_->pipePopupSource];
        [copy setFragmentTexture:impl_->sceneTex atIndex:0];
        [copy setFragmentTexture:target.texture atIndex:1];
        [copy setFragmentBytes:&crop length:sizeof(crop) atIndex:0];
        [copy drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        [copy endEncoding];
        impl_->runBlurPyramid(cb, impl_->popupSource, impl_->popupBlur);
    };
    auto glass = [&](std::span<const GlassCmdGPU> commands) {
        for (auto& batch : splitIntoDepthLayers(commands)) {
            for (auto& g : batch) {
                g.viewportW = b.w; g.viewportH = b.h;
                g.pointerX -= b.x; g.pointerY -= b.y;
                clip(g.clipRect);
                for (unsigned j=0; j<g.shapeCount && j<kMaxShapesPerGroup; ++j) {
                    g.shapes[j].cx -= b.x; g.shapes[j].cy -= b.y;
                }
            }
            const bool local = enc != nil;
            if (local) snapshot();
            beginPass();
            const auto& blur = local ? impl_->popupBlur : impl_->sceneBlur;
            impl_->drawGlassCulled(enc, batch, local ? impl_->popupSource : impl_->sceneTex,
                                   blur.halfB, blur.quarterB, local ? Vec4{} : parentRect);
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
        impl_->encodeTexts(enc, texts, tier, b.w, b.h);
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
    [cb presentDrawable:target];
    [cb commit];
}

void MetalRenderer::render(const DrawList& list) {
    renderImmediate(list, false, {});
}

bool MetalRenderer::renderImmediate(const DrawList& list,
                                    bool waitForCompletion,
                                    std::function<void(bool completed)> onCompleted) {
    sharedMetalState().imageCache.prune();
    @autoreleasepool {
        if (!impl_->sceneTex) return false;
        id<CAMetalDrawable> drawable = [impl_->layer nextDrawable];
        if (!drawable) return false;

        float vpW = list.backdrop.viewportW;
        float vpH = list.backdrop.viewportH;

        id<MTLCommandBuffer> cb = [impl_->queue commandBuffer];
        if (!cb) return false;

        // --- PASS 1: Backdrop + Scrolled Content -> sceneTex ---
        {
            MTLRenderPassDescriptor* rp = [MTLRenderPassDescriptor renderPassDescriptor];
            rp.colorAttachments[0].texture = impl_->sceneTex;
            rp.colorAttachments[0].loadAction = MTLLoadActionDontCare;
            rp.colorAttachments[0].storeAction = MTLStoreActionStore;
            id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:rp];

            [enc setRenderPipelineState:impl_->pipeBackdrop];
            [enc setFragmentBytes:&list.backdrop length:sizeof(list.backdrop) atIndex:0];
            [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];

            impl_->drawLayer(enc, list.backdropRects, list.images, ImageLayer::Backdrop, {0,0,vpW,vpH});
            impl_->encodeTexts(enc, list.texts, 0, vpW, vpH);
            [enc endEncoding];
        }

        // --- PASS 2: Multi-layer Main Liquid Glass (each overlapping layer refracts strictly 1 layer underneath) + Main UI ---
        auto mainLayers = splitIntoDepthLayers(list.glassMain);
        id<MTLTexture> curTex = impl_->midSceneTex;
        if (mainLayers.empty()) {
            MTLRenderPassDescriptor* rp = [MTLRenderPassDescriptor renderPassDescriptor];
            rp.colorAttachments[0].texture = impl_->midSceneTex;
            rp.colorAttachments[0].loadAction = MTLLoadActionDontCare;
            rp.colorAttachments[0].storeAction = MTLStoreActionStore;
            id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:rp];

            [enc setRenderPipelineState:impl_->pipeBlit];
            [enc setFragmentTexture:impl_->sceneTex atIndex:0];
            [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];

            impl_->drawLayer(enc, list.uiMainRects, list.images, ImageLayer::Main, {0,0,vpW,vpH});
            impl_->encodeTexts(enc, list.texts, 1, vpW, vpH);
            [enc endEncoding];
            curTex = impl_->midSceneTex;
        } else {
            id<MTLTexture> srcTex = impl_->sceneTex;
            for (size_t li = 0; li < mainLayers.size(); ++li) {
                bool isLast = (li + 1 == mainLayers.size());
                detail::ToolbarFrost frost(mainLayers[li]);
                if (!mainLayers[li].empty()) impl_->runBlurPyramid(cb, srcTex, impl_->sceneBlur);
                id<MTLTexture> dstTex = (srcTex == impl_->midSceneTex) ? impl_->chromeSceneTex : impl_->midSceneTex;
                // The third full-size target is idle until this layer is complete.
                id<MTLTexture> scratch = srcTex == impl_->sceneTex ? impl_->chromeSceneTex : impl_->sceneTex;
                if (!frost.horizontal.empty()) {
                    MTLRenderPassDescriptor* pre = [MTLRenderPassDescriptor renderPassDescriptor];
                    pre.colorAttachments[0].texture = scratch;
                    pre.colorAttachments[0].loadAction = MTLLoadActionClear;
                    pre.colorAttachments[0].storeAction = MTLStoreActionStore;
                    auto blur = [cb renderCommandEncoderWithDescriptor:pre];
                    impl_->drawGlassCulled(blur, frost.horizontal, srcTex, srcTex, srcTex);
                    [blur endEncoding];
                }

                MTLRenderPassDescriptor* rp = [MTLRenderPassDescriptor renderPassDescriptor];
                rp.colorAttachments[0].texture = dstTex;
                rp.colorAttachments[0].loadAction = MTLLoadActionDontCare;
                rp.colorAttachments[0].storeAction = MTLStoreActionStore;
                id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:rp];

                [enc setRenderPipelineState:impl_->pipeBlit];
                [enc setFragmentTexture:srcTex atIndex:0];
                [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];

                impl_->drawGlassCulled(enc, mainLayers[li], srcTex, impl_->sceneBlur.halfB, impl_->sceneBlur.quarterB);
                impl_->drawGlassCulled(enc, frost.vertical, srcTex, scratch, srcTex);
                if (isLast) {
                    impl_->drawLayer(enc, list.uiMainRects, list.images, ImageLayer::Main, {0,0,vpW,vpH});
                    impl_->encodeTexts(enc, list.texts, 1, vpW, vpH);
                }
                [enc endEncoding];
                srcTex = dstTex;
            }
            curTex = srcTex;
        }

        // --- PASS 2.5: Chrome Blur Layer (Docked Sidebar) ---
        id<MTLTexture> overlaySourceTex = curTex;
        if (!list.glassChrome.empty()) {
            impl_->runBlurPyramid(cb, curTex, impl_->sceneBlur);
            id<MTLTexture> dstTex = (curTex == impl_->midSceneTex) ? impl_->chromeSceneTex : impl_->midSceneTex;
            MTLRenderPassDescriptor* rp = [MTLRenderPassDescriptor renderPassDescriptor];
            rp.colorAttachments[0].texture = dstTex;
            rp.colorAttachments[0].loadAction = MTLLoadActionDontCare;
            rp.colorAttachments[0].storeAction = MTLStoreActionStore;
            id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:rp];

            [enc setRenderPipelineState:impl_->pipeBlit];
            [enc setFragmentTexture:curTex atIndex:0];
            [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];

            impl_->drawGlassCulled(enc, list.glassChrome, curTex, impl_->sceneBlur.halfB, impl_->sceneBlur.quarterB);
            [enc endEncoding];
            overlaySourceTex = dstTex;
        }

        // --- PASS 3: Priority-ordered Overlay Glass (Content, Top Lens, Panel, Popover, Menu, Alert, Tooltip) ---
        // Preserve the completed scene and its matching blur pyramid for an overflow panel.
        const bool hasPopup = list.popupTarget && list.popupTarget->popupFrame.w > 0;
        id<MTLTexture> pass3Target = hasPopup ? impl_->sceneTex : drawable.texture;
        id<MTLTexture> ovSrc = overlaySourceTex;
        auto passes = detail::overlayPasses(list, splitIntoDepthLayers);
        for (size_t i = 0; i < passes.size(); ++i) {
            const auto& pass = passes[i];
            bool isLast = i + 1 == passes.size();
            if (!pass.glass.empty()) impl_->runBlurPyramid(cb, ovSrc, impl_->sceneBlur, pass.usesPopoverBlur());
            id<MTLTexture> ovDst = isLast ? pass3Target :
                (ovSrc == impl_->midSceneTex ? impl_->chromeSceneTex : impl_->midSceneTex);
            MTLRenderPassDescriptor* rp = [MTLRenderPassDescriptor renderPassDescriptor];
            rp.colorAttachments[0].texture = ovDst;
            rp.colorAttachments[0].loadAction = MTLLoadActionDontCare;
            rp.colorAttachments[0].storeAction = MTLStoreActionStore;
            id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:rp];

            [enc setRenderPipelineState:impl_->pipeBlit];
            [enc setFragmentTexture:ovSrc atIndex:0];
            [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
            if (!pass.glass.empty())
                impl_->drawGlassCulled(enc, pass.glass, ovSrc, impl_->sceneBlur.halfB, impl_->sceneBlur.quarterB);
            impl_->drawLayer(enc, pass.rects, pass.images, ImageLayer::Overlay, {0,0,vpW,vpH}, pass.rectOffset);
            impl_->encodeTexts(enc, pass.texts, 2, vpW, vpH);
            [enc endEncoding];
            ovSrc = ovDst;
        }

        if (hasPopup) {
            impl_->runBlurPyramid(cb, impl_->sceneTex, impl_->sceneBlur);
            MTLRenderPassDescriptor* rp = [MTLRenderPassDescriptor renderPassDescriptor];
            rp.colorAttachments[0].texture = drawable.texture;
            rp.colorAttachments[0].loadAction = MTLLoadActionDontCare;
            rp.colorAttachments[0].storeAction = MTLStoreActionStore;
            id<MTLRenderCommandEncoder> enc = [cb renderCommandEncoderWithDescriptor:rp];

            [enc setRenderPipelineState:impl_->pipeBlit];
            [enc setFragmentTexture:impl_->sceneTex atIndex:0];
            [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
            [enc endEncoding];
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
