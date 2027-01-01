# Use glass in HTML

> **Branch:** `web` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/start) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Add one script and put your controls inside an lg-surface. The default bundle contains WebAssembly, shaders and symbols. You can use it in a plain HTML page.

## Get the script
Take `liquid-glass.js` from the documentation download or [build it from source](./build.md). Put it next to `index.html`. Load it once per document. You need a WebGL 2 browser.

## Make your first page
[Try it live in the interactive docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/start)

Save this as `index.html` next to `liquid-glass.js`. Download [liquid-glass.js](https://elfariakensington.github.io/LiquidGlassCPP/docs/liquid-glass.js).

~~~html
<!doctype html>
<html lang="en">
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>lg-surface example</title>
<style>
  body { margin: 0; font: 14px system-ui; color: #233554; background: #f3f7fe; }
  lg-surface { min-height: 164px; box-sizing: border-box; padding: 18px; }
  lg-surface > * { max-width: 100%; }
  output { display: block; padding: 12px; text-align: center; overflow-wrap: anywhere; }
</style>
<script defer src="liquid-glass.js"></script>
<lg-surface platform="ios" backdrop="mesh" theme="light">
  <lg-slider id="control" aria-label="Volume" value="0.4"></lg-slider>
  <lg-button id="apply" icon="checkmark">Apply</lg-button>
</lg-surface>
<output>Drag the slider, then choose Apply</output>
<script>
window.addEventListener("DOMContentLoaded", () => {
  const surface = document.querySelector("lg-surface");
  const show = text => document.querySelector("output").textContent = text;
  surface.addEventListener("lg-error", e => show(e.detail));
  const control = document.querySelector("#control");
  document.querySelector("#apply").onclick = () => {
    show("Volume " + Math.round(control.value * 100) + "%");
  };
});
</script>
</html>
~~~

## What happens
- `lg-surface` creates one canvas for its direct child controls.
- `platform="ios"` selects mobile metrics for controls with a mobile variant.
- `backdrop="mesh"` supplies pixels for the glass to refract.
- A regular DOM event connects the C++ control to your page.

## Keep going
Browse [all 28 controls](./controls.md), [supply your own backdrop](./images.md), [build a C++ canvas app](./canvas.md) or explore the [live Wayfare demo](https://elfariakensington.github.io/LiquidGlassCPP/). Each component page has an interactive example and a complete HTML file.
