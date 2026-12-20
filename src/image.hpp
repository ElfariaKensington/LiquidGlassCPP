#pragma once
#include "math_types.hpp"
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <span>
#include <vector>

namespace lg {

enum class PixelFormat { RGBA8, BGRA8, PremultipliedRGBA8, PremultipliedBGRA8 };
enum class ImageScale { Fit, Fill, Stretch };
enum class ImageLayer { Backdrop, Main, Overlay };

struct ImageStyle {
    ImageLayer layer = ImageLayer::Main;
    ImageScale scale = ImageScale::Fit;
    float opacity = 1;
    float radius = 0;
    Vec4 clipRect{}; // logical points, zero for no additional clip
    Vec4 tint{1,1,1,1};
    Rect source{}; // top-left pixel coordinates, zero for the whole image
};

namespace detail {
inline bool validImageSize(size_t w, size_t h) {
    return w && h && w <= 16384 && h <= 16384 && w*h <= 64u*1024*1024;
}
struct ImageData {
    int width, height;
    uint64_t revision = 0;
    std::vector<uint8_t> pixels; // premultiplied RGBA, top row first
};
template<class T> class ImageCache;
}

// Copies share pixels. Update on the rendering thread before building the frame.
class Image {
    std::shared_ptr<detail::ImageData> data_;
    template<class T> friend class detail::ImageCache;
    friend Image loadImage(std::span<const uint8_t>);
public:
    explicit operator bool() const { return bool(data_); }
    int width() const { return data_ ? data_->width : 0; }
    int height() const { return data_ ? data_->height : 0; }
    std::span<const uint8_t> pixels() const {
        return data_ ? std::span<const uint8_t>(data_->pixels) : std::span<const uint8_t>{};
    }

    // A failed update preserves the previous pixels. Use fromPixels again on resize.
    bool update(std::span<const uint8_t> bytes, PixelFormat format = PixelFormat::RGBA8, size_t stride = 0) {
        if (!data_) return false;
        const size_t row = size_t(width())*4;
        if (!stride) stride = row;
        if (stride < row || bytes.size() < row || size_t(height()-1) > (bytes.size()-row)/stride) return false;
        const bool bgra = format == PixelFormat::BGRA8 || format == PixelFormat::PremultipliedBGRA8;
        const bool premultiplied = format == PixelFormat::PremultipliedRGBA8 || format == PixelFormat::PremultipliedBGRA8;
        auto& pixels = data_->pixels;
        pixels.resize(row*height());
        for (int y=0; y<height(); ++y) {
            auto src = bytes.data()+y*stride;
            auto dst = pixels.data()+y*row;
            if (format == PixelFormat::PremultipliedRGBA8) {
                std::memcpy(dst,src,row);
                continue;
            }
            for (size_t x=0; x<row; x+=4) {
                const auto* p = src+x;
                auto channel = [&](int i) { return premultiplied ? p[i] : uint8_t((p[i]*p[3]+127)/255); };
                dst[x] = channel(bgra ? 2 : 0);
                dst[x+1] = channel(1);
                dst[x+2] = channel(bgra ? 0 : 2);
                dst[x+3] = p[3];
            }
        }
        ++data_->revision;
        return true;
    }

    static Image fromPixels(int w, int h, std::span<const uint8_t> bytes,
                            PixelFormat format = PixelFormat::RGBA8, size_t stride = 0) {
        if (!detail::validImageSize(w,h)) return {};
        Image result;
        result.data_ = std::make_shared<detail::ImageData>();
        result.data_->width=w;
        result.data_->height=h;
        if (!result.update(bytes,format,stride)) return {};
        return result;
    }
};

// PNG is supported on all backends. Input bytes may be released after return.
Image loadImage(std::span<const uint8_t> encoded);
inline Image loadImageFile(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    const std::streamoff size = stream.tellg();
    if (size <= 0 || size > 128*1024*1024) return {};
    std::vector<uint8_t> encoded(static_cast<size_t>(size));
    if (!stream.seekg(0).read(reinterpret_cast<char*>(encoded.data()),size)) return {};
    return loadImage(encoded);
}

struct ImageCall {
    Image image;
    Rect frame;
    ImageStyle style;
    size_t afterRects;
    float inactive = 0;
    bool dark = false;
};
} // namespace lg
