# Images & live pixels

> **Branch:** `main` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/images) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Request static artwork once. The cache wakes the window when the image is available.

## Add a PNG
~~~cpp
const std::filesystem::path file = "cover.png";
app.images.request(file);
app.layer([&](const auto& c, auto& out, lg::Renderer&) {
    if (auto photo = app.images.request(file))
        out.drawImage(photo, {0, 0, c.vpW, c.vpH},
            {.layer = lg::ImageLayer::Backdrop, .scale = lg::ImageScale::Fill});
});
app.button("Listen", {24, 80, 148, 40}, [] {});
~~~

<details>
<summary>Full compilable program</summary>

~~~cpp
#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    const std::filesystem::path file = "cover.png";
    app.images.request(file);
    app.layer([&](const auto& c, auto& out, lg::Renderer&) {
        if (auto photo = app.images.request(file))
            out.drawImage(photo, {0, 0, c.vpW, c.vpH},
                {.layer = lg::ImageLayer::Backdrop, .scale = lg::ImageScale::Fill});
    });
    app.button("Listen", {24, 80, 148, 40}, [] {});
    return lg::runPlatformApp(app);
}
~~~

</details>

The sample reads `cover.png` from the working directory. Use a resolved resource path in a bundle. The built-in surface remains visible until the request completes.

## Supply pixels
~~~cpp
std::vector<uint8_t> pixels = {255, 80, 40, 255, 50, 120, 255, 255};
auto image = lg::Image::fromPixels(2, 1, pixels);
if (image) {
    pixels[1] = 140;
    image.update(pixels);
}
~~~

Reuse the handle when dimensions match. Create a new image on resize. Select the matching `PixelFormat` for BGRA or premultiplied alpha. Invalidate the layer displaying the image.
