# Glass materials & shapes

> **Branch:** `ios` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/glass) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Glass is a value. Keep a base material and make variants for specific surfaces.

## Add contact feedback
~~~cpp
app.backdrop = lg::BackdropStyle::TahoeMesh;
auto& card = app.add<lg::ios::GlassEffectView>({24, 92, 272, 116});
card.material = lg::ios::Glass::regular()
    .tint(lg::Vec4::hex(0x45aadd, .12f)).interactive();
card.shape = lg::ios::GlassShape::rect(24);
app.add<lg::ios::Switch>({198, 136, 64, 28});
~~~

<details>
<summary>Full compilable program</summary>

~~~cpp
#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    app.backdrop = lg::BackdropStyle::TahoeMesh;
    auto& card = app.add<lg::ios::GlassEffectView>({24, 92, 272, 116});
    card.material = lg::ios::Glass::regular()
        .tint(lg::Vec4::hex(0x45aadd, .12f)).interactive();
    card.shape = lg::ios::GlassShape::rect(24);
    app.add<lg::ios::Switch>({198, 136, 64, 28});
    return lg::runPlatformApp(app);
}
~~~

</details>

Register the switch last so it receives the gesture inside its own hit area. Drag the remaining padding to test the surface.

## Choose a shape
| Factory | Result |
| --- | --- |
| `capsule()` | Fully rounded ends |
| `circle()` | Circle inscribed in the frame |
| `rect(radius)` | Rounded rectangle |

Use `Glass::regular()` for a softened backdrop, `clear()` for a more transparent view or `identity()` to remove the material. A passive or identity surface lets input pass through.
