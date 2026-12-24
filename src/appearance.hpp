#pragma once
#include <array>
#include <span>
#include <string>
#include <utility>

namespace lg {

// A host can supply static font data before it creates its first renderer.
// The byte ranges must remain valid for the lifetime of the process.
struct EmbeddedFonts {
    // Regular, medium, semibold, bold. A separate face supplies missing symbols.
    std::array<std::span<const unsigned char>, 4> weights{};
    std::span<const unsigned char> symbols{};
    std::wstring family;
    std::wstring symbolFamily;

    bool complete() const {
        for (auto face : weights) if (face.empty()) return false;
        return !symbols.empty() && !family.empty() && !symbolFamily.empty();
    }
};

enum class MaterialStyle { Standard, Vibrant };

namespace detail {
inline EmbeddedFonts& fontStorage() {
    static EmbeddedFonts fonts;
    return fonts;
}
inline MaterialStyle initialMaterialStyle = MaterialStyle::Standard;
} // namespace detail

// Call during single-threaded startup. Font atlases and layouts are cached.
inline bool setEmbeddedFonts(EmbeddedFonts fonts) {
    auto& installed = detail::fontStorage();
    if (!fonts.complete() || !installed.weights.front().empty()) return false;
    installed = std::move(fonts);
    return true;
}

inline const EmbeddedFonts* embeddedFonts() {
    const auto& fonts = detail::fontStorage();
    return fonts.weights.front().empty() ? nullptr : &fonts;
}

// Existing contexts retain their selection when a new default is set.
inline void setDefaultMaterialStyle(MaterialStyle style) {
    detail::initialMaterialStyle = style;
}

inline MaterialStyle defaultMaterialStyle() {
    return detail::initialMaterialStyle;
}

} // namespace lg
