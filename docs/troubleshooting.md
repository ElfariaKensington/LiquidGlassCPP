# Troubleshooting

> **Branch:** `web` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/troubleshooting) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Use this checklist when a tag looks like ordinary HTML or stays empty.

## No controls appear
Check the script URL, WebGL 2 support, direct child placement and a positive surface size. Look for the `ready` attribute. Hidden surfaces initialize when they receive layout space.

## WASM fails to load
For split output, publish the matching pair from the same build. Verify the response is a binary with `application/wasm`. A fallback HTML page returned for the binary URL prevents startup.

## A button has no refraction
Supply a [backdrop](./images.md) inside the surface. Try `backdrop="grid"`. Verify the button is over a visible texture.

## A switch will not turn off
Remove the Boolean attribute or set `element.checked = false`. The string `"false"` still counts as present.

## A popover is cut off
Give the surface more space. Set `anchor` to the correct element ID and call `refresh()` after changing the anchor position.

## A close event is missing
Attach the listener directly to the presenting tag. Use `event.detail` for the selected action ID and check for −1 when the user dismisses the panel.
