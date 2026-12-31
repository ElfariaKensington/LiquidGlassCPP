#pragma once
#include "paint.hpp"

namespace music {
// Small static textures generated once, shared by light and dark appearances.
inline Image avatarFill() {
    std::vector<uint8_t> bytes(96 * 96 * 4, 255);
    for (int y = 0; y < 96; y++)
        for (int x = 0; x < 96; x++) {
            float f = y / 95.f;
            int offset = 4 * (y * 96 + x);
            bytes[offset + 0] = uint8_t(167 - 51 * f);
            bytes[offset + 1] = uint8_t(196 - 66 * f);
            bytes[offset + 2] = uint8_t(234 - 47 * f);
        }
    return Image::fromPixels(96, 96, bytes);
}
inline Image offerFill() {
    constexpr int size = 320;
    std::vector<uint8_t> bytes(size * size * 4, 255);
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++) {
            float dx = x / float(size) - .5f, dy = y / float(size) - .43f;
            int k = 4 * (y * size + x);
            float grain = (x * 17 + y * 91 + x * y * 43) % 13 * .27f;
            auto value = uint8_t(3 + std::min(28.f, 56 * (dx * dx + dy * dy)) + grain);
            bytes[k] = bytes[k + 1] = value;
            bytes[k + 2] = value + 1;
        }
    return Image::fromPixels(size, size, bytes);
}
// A white double note drawn in normalized banner coordinates.
inline Image noteMark() {
    constexpr int size = 360;
    std::vector<uint8_t> bytes(size * size * 4, 255);
    auto rounded = [](float x, float y, float w, float h, float r) {
        float dx = x - clampf(x, r, w - r), dy = y - clampf(y, r, h - r);
        return dx * dx + dy * dy <= r * r;
    };
    for (int j = 0; j < size; ++j)
        for (int i = 0; i < size; ++i) {
            float x = i / 3.f, y = j / 2.72f;
            float skew = y + .2f * (x - 100);
            bool stem = rounded(x - 33, skew - 3, 69, 20, 4) || rounded(x - 33, skew - 14, 6, 84, 3) ||
                        rounded(x - 96, skew - 10, 6, 86, 3);
            bool heads = rounded(x - 9, skew - 86, 30, 24, 10) || rounded(x - 72, skew - 86, 30, 24, 10);
            bytes[4 * (j * size + i) + 3] = (stem || heads) ? 255 : 0;
        }
    return Image::fromPixels(size, size, bytes);
}
} // namespace music
