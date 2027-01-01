# Group and animate glass

> **Branch:** `ios` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/groups) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

A group owns a set of material shapes. Give each a persistent ID so that movements can animate between layouts.

## Define two items
~~~cpp
using namespace lg::ios;
GlassEffectContainer group{14};
auto material = Glass::regular().tint(lg::Vec4::hex(0x66ccff, .18f));
group.update({
    {.id="left", .frame={20, 20, 48, 48}, .glass=material},
    {.id="right", .frame={74, 20, 48, 48}, .glass=material}
});
~~~

## Change the distance
Call `update` with the same IDs and new frames. Supply a playback duration such as `{.duration=.28f}` and the current reduced-motion preference. Duplicate explicit IDs reject an update. Use `spacing` to control proximity and `unionId` for a deliberate union of compatible material.

## Drive the animation
Keep the group alive. In a retained layer call `group.draw(context, list)`. Invalidate the layer on changes and use `app.animate` to tick while `group.needsAnimation()` is true. Group items consume supplied control state. Use [GlassEffectView](./glass.md) if the surface needs independent hit testing.
