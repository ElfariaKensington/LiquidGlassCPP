# Materials, color & HDR

> **Branch:** `web` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/material) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Use a detailed surface backdrop to evaluate glass. A uniform color can hide refraction even when the shader is running.

## Tune a surface
~~~html
<lg-surface backdrop="mesh" platform="ios">
  <lg-button prism tint="#17305622" foreground="#ffffff">Save</lg-button>
  <lg-glass radius="22" frost="0.2" refraction="22">Details</lg-glass>
</lg-surface>
~~~

| Attribute | Use |
| --- | --- |
| `clear` | Clear material where supported |
| `prism` | Chromatic Prism preset with 4.2 logical pixels of dispersion |
| `dispersion` | Override spectral separation. Zero disables the split |
| `radius` | Corner radius in logical pixels |
| `frost` | Blur mix between 0 and 1 |
| `refraction` | Bending strength in logical pixels |
| `tint`, `foreground` | Hex colors using `#RRGGBB` or `#RRGGBBAA` |
| `raised`, `matte` | Increase the shadow or suppress rim highlights |
| `overlay` | Draw a control above underlying glass |

## Smooth color changes
Buttons, fields, search, tabs and toolbars interpolate valid foreground changes over 160 ms. Reduced motion applies the final color immediately. Invalid hex or removing the attribute restores the default. Use explicit hex colors for both endpoints.

## Pointer reflections
The highlight follows the cursor beyond the resting frame. Prism keeps its refraction as the local light moves. To keep one neighboring control visible through another during a drag, place the upper control on `overlay` before the gesture begins.

## Check extended output
Embedded surfaces can use floating-point WebGL targets and WebGPU extended presentation when the browser, context and display support them. Use a secure context. SDR still shows a moving highlight. Standard screenshots can clip brightness above white.
