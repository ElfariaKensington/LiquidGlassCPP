# Tune the glass

> **Branch:** `main` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/material) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Start with default glass over a detailed backdrop. Change one setting at a time.

## Adjust a button
~~~cpp
app.backdrop = lg::BackdropStyle::TahoeMesh;
auto& play = app.button("Play", {44, 92, 144, 44}, [] {});
auto& glass = play.config.glass;
glass.variant = lg::GlassVariant::Clear;
glass.dispersion = 2.2f;
glass.refractionAmount = 18.f;
glass.fillColor = lg::Vec4::hex(0x146c93, .12f);
~~~

<details>
<summary>Full compilable program</summary>

~~~cpp
#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    app.backdrop = lg::BackdropStyle::TahoeMesh;
    auto& play = app.button("Play", {44, 92, 144, 44}, [] {});
    auto& glass = play.config.glass;
    glass.variant = lg::GlassVariant::Clear;
    glass.dispersion = 2.2f;
    glass.refractionAmount = 18.f;
    glass.fillColor = lg::Vec4::hex(0x146c93, .12f);
    return lg::runPlatformApp(app);
}
~~~

</details>

| Property | What changes |
| --- | --- |
| `refractionAmount` | Distance the background bends |
| `refractionHeight` | Width of the bevel |
| `dispersion` | Separation of red, green and blue edges |
| `blurMix` | Softness of the image behind the surface |
| `fillColor` | Face color and opacity |
| `rimHighlightAmount` | Edge brightness |
| `shadowAlpha` | Shadow strength |

Leave optional fields unset for material defaults. The second argument of `Vec4::hex` is opacity from 0 to 1. A plain background can hide refraction.

## Set drag behavior
~~~cpp
app.defaultDragStretchStyle = lg::DragStretchStyle::Classic;
auto& action = app.button("Try it", {32, 84, 148, 44}, [] {});
action.dragStretchStyle = lg::DragStretchStyle::Liquid;
~~~

<details>
<summary>Full compilable program</summary>

~~~cpp
#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    app.defaultDragStretchStyle = lg::DragStretchStyle::Classic;
    auto& action = app.button("Try it", {32, 84, 148, 44}, [] {});
    action.dragStretchStyle = lg::DragStretchStyle::Liquid;
    return lg::runPlatformApp(app);
}
~~~

</details>

Set the app default before creating controls. The original frame remains the hit target. Check a quick tap, a hold, both drag axes and release outside.

## Measure HDR
`displayHeadroom()` reports SDR-relative headroom. Use `Renderer::measureNextFrameHDR` and check the validity flag. An SDR PNG cannot establish peak display brightness.
