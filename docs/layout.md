# Layout & sizing

> **Branch:** `web` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/layout) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

The browser lays out each element. The library uses those rectangles to place interactive controls on a shared WebGL canvas.

## Put two values in a grid
~~~html
<lg-surface id="settings" platform="ios" backdrop="mesh">
  <lg-switch aria-label="Preview" checked></lg-switch>
  <lg-slider aria-label="Volume" value="0.6"></lg-slider>
</lg-surface>
<style>
  #settings {
    display: grid;
    grid-template-columns: auto minmax(0, 1fr);
    gap: 18px;
    padding: 32px;
  }
  #settings lg-slider { width: 100%; min-width: 0; }
</style>
~~~

## Keep controls discoverable
A wrapper around the switch or slider takes it out of the surface’s direct children. Put layout rules on the host and tags. Keep ordinary headings and descriptions outside the canvas or use CSS to arrange them as siblings.

## Move without resizing
The host watches children, attributes and sizes. If an external CSS change moves an element without changing its size, request a layout refresh after the move.

~~~js
const settings = document.querySelector("#settings");
requestAnimationFrame(() => settings.refresh());
~~~

## Leave room
Provide padding for stretched buttons and lifted thumbs. Give presentation surfaces enough height. Each canvas clips at its own boundary. Reuse one surface for related controls to limit context allocations.
