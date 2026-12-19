// Shared by the three renderer implementations.
#pragma once
#include "renderer.hpp"
#include <map>

namespace lg::detail {
template<class T> class ImageCache {
    using Key = std::weak_ptr<ImageData>;
    struct Entry { T texture{}; uint64_t revision = 0; };
    std::map<Key,Entry,std::owner_less<Key>> entries_;
public:
    void prune() { std::erase_if(entries_, [](const auto& p) { return p.first.expired(); }); }

    template<class Upload> T* get(const Image& image, Upload upload) {
        if (!image.data_) return nullptr;
        auto& entry = entries_[image.data_];
        const auto& data = *image.data_;
        if (entry.revision != data.revision) {
            if (!upload(entry.texture,data)) return nullptr;
            entry.revision = data.revision;
        }
        return &entry.texture;
    }
};

struct alignas(16) ImageUniforms {
    Vec4 frame, uv, tint, viewportRadius, limits, clipRect;
};

inline ImageUniforms imageUniforms(const ImageCall& call, float w, float h) {
    const auto& style = call.style;
    Rect dst = call.frame;
    const float iw = float(call.image.width()), ih = float(call.image.height());
    Rect src = style.source;
    if (src.w == 0 && src.h == 0) src = {0,0,iw,ih};
    const float ratio = (dst.w / dst.h) / (src.w / src.h);
    auto shrink = [](float& pos, float& length, float scale) {
        pos += length*(1-scale)*.5f;
        length *= scale;
    };
    if (style.scale == ImageScale::Fit) {
        if (ratio > 1) shrink(dst.x,dst.w,1/ratio);
        else shrink(dst.y,dst.h,ratio);
    } else if (style.scale == ImageScale::Fill) {
        if (ratio > 1) shrink(src.y,src.h,1/ratio);
        else shrink(src.x,src.w,ratio);
    }
    auto tint = style.tint;
    tint.w *= clampf(style.opacity,0,1);
    float radius = clampf(style.radius,0,.5f*std::min(dst.w,dst.h));
    float dx = .5f*std::min(src.w,1.f), dy = .5f*std::min(src.h,1.f);
    return {{dst.x,dst.y,dst.w,dst.h}, {src.x/iw,src.y/ih,src.w/iw,src.h/ih}, tint,
            {w,h,radius,call.dark ? -call.inactive : call.inactive},
            {(src.x+dx)/iw,(src.y+dy)/ih,(src.right()-dx)/iw,(src.bottom()-dy)/ih},style.clipRect};
}

// Preserve submission order with rectangles in each tier. Text follows both.
template<class Rects, class Bitmap>
void drawLayer(std::span<const UIRectCmdGPU> rects, const std::vector<ImageCall>& images,
               ImageLayer layer, Rect viewport, Rects emitRects, Bitmap emitImage) {
    size_t cursor = 0;
    for (const auto& call : images) {
        if (call.style.layer != layer || !call.image || call.style.opacity <= 0) continue;
        size_t end = std::clamp(call.afterRects,cursor,rects.size());
        if (end > cursor) emitRects(rects.subspan(cursor,end-cursor));
        cursor = end;
        auto u = imageUniforms(call,viewport.w,viewport.h);
        u.frame.x -= viewport.x;
        u.frame.y -= viewport.y;
        u.clipRect.x -= viewport.x;
        u.clipRect.y -= viewport.y;
        emitImage(call.image,u);
    }
    if (cursor < rects.size()) emitRects(rects.subspan(cursor));
}
} // namespace lg::detail
