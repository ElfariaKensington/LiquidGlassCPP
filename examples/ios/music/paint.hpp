#pragma once
#include "glass_app.hpp"
#include "catalog.hpp"
#include <cctype>
#include <cstdio>
#include <filesystem>

namespace music {
using namespace lg;
using F = FontWeight;
using lg::Rect;

constexpr auto white = Vec4::hex(0xffffff);
constexpr auto black = Vec4::hex(0x000000);
constexpr auto red = Vec4::hex(0xfa233b);
constexpr auto dim = Vec4::hex(0xffffff, .65f);

inline Vec4 alpha(Vec4 c, float a) {
    c.w = a;
    return c;
}

inline Vec4 clip(Rect r) { return {r.x, r.y, r.w, r.h}; }

// Common drawing helpers. All content is on the backdrop, so the real tab bar
// can refract the scrolling covers. Only Now Playing goes on the overlay.
struct Ink {
    const ElementContext &c;
    DrawList &out;
    Renderer &renderer;
    bool overlay = false;
    Vec4 bounds{};
    Vec4 ink = c.darkMode ? white : black;
    Vec4 sub = c.darkMode ? Vec4::hex(0x98989d) : Vec4::hex(0x747479);
    Vec4 paper = c.darkMode ? black : white;
    Vec4 soft = c.darkMode ? Vec4::hex(0x262628) : Vec4::hex(0xf2f2f6);

    void box(Rect b, Vec4 fill, float radius = 0, float shadow = 0) {
        if (b.bottom() < -shadow || b.y > c.vpH + shadow || b.right() < 0 || b.x > c.vpW) return;
        auto &layer = overlay ? out.uiOverlayRects : out.backdropRects;
        layer.push_back(
            makeRectCmd(c, b, radius, fill, {}, 0, alpha(black, .21f), shadow, shadow * .38f, bounds));
    }
    void photo(const Image &im, Rect b, float radius, float opacity = 1) {
        if (b.bottom() < 0 || b.y > c.vpH || b.right() < 0 || b.x > c.vpW) return;
        if (im)
            out.drawImage(im, b,
                          {.layer = overlay ? ImageLayer::Overlay : ImageLayer::Backdrop,
                           .scale = ImageScale::Fill,
                           .opacity = opacity,
                           .radius = radius,
                           .clipRect = bounds});
        else
            box(b, soft, radius);
    }
    void text(const std::string &s, float x, float y, float size, F weight, Vec4 color, float width = 0,
              int align = 0) {
        if (y < -size || y > c.vpH + size) return;
        auto title = width > 0 ? renderer.fitText(s, width, size, weight) : s;
        putTextCmd(c, out, title, x, y, size, weight, color, align, overlay ? 2 : 0, bounds);
        out.texts.back().mobileLabel = true;
    }
    void icon(const std::string &s, float x, float y, float size, Vec4 color, F weight = F::Medium) {
        if (y < -size || y > c.vpH + size) return;
        putTextCmd(c, out, "sf:" + s, x, y, size, weight, color, 1, overlay ? 2 : 0, bounds);
    }
};

// A low frequency wash sampled from the current sleeve for the player.
// Cache one tiny texture per album rather than filtering full-size art every frame.
inline Image wash(const Image &image) {
    auto src = image.pixels();
    if (src.empty()) return {};
    constexpr int width = 48, height = 96;
    std::vector<uint8_t> rgba(width * height * 4, 255);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            float u = x / float(width), v = y / float(height);
            float sum[3]{}, total = 0;
            for (int j = 0; j < 20; ++j)
                for (int i = 0; i < 20; ++i) {
                    float sx = (i + .5f) / 20, sy = (j + .5f) / 20;
                    float dx = sx - u, dy = sy - v;
                    float weight = std::exp(-8.f * (dx * dx + dy * dy));
                    int k = 4 * (int(sy * image.height()) * image.width() + int(sx * image.width()));
                    for (int n = 0; n < 3; n++)
                        sum[n] += src[k + n] * weight;
                    total += weight;
                }
            float mean = (sum[0] + sum[1] + sum[2]) / (3 * total);
            for (int n = 0; n < 3; n++) {
                float color = mean + (sum[n] / total - mean) * 1.8f;
                rgba[4 * (y * width + x) + n] = uint8_t(clampf(22 + color * (.82f - .46f * v), 12, 195));
            }
        }
    return Image::fromPixels(width, height, rgba);
}

inline Image shade() {
    constexpr int size = 128;
    std::vector<uint8_t> pixels(size * size * 4);
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++) {
            float t = clampf((y / float(size) - .48f) / .52f, 0, 1);
            pixels[(y * size + x) * 4 + 3] = uint8_t(200 * t * t * (3 - 2 * t));
        }
    return Image::fromPixels(size, size, pixels);
}

inline std::string clockText(int seconds) {
    char t[20];
    std::snprintf(t, sizeof(t), "%d:%02d", seconds / 60, seconds % 60);
    return t;
}

inline std::string lower(std::string s) {
    for (char &ch : s)
        ch = char(std::tolower(static_cast<unsigned char>(ch)));
    return s;
}
} // namespace music
