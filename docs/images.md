# Use your own backdrop

> **Branch:** `web` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/images) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

The shader samples pixels inside its own surface. An image styled behind the host in CSS is outside that texture.

## Load a file
~~~html
<lg-surface src="cover.png" theme="dark">
  <lg-button clear foreground="#ffffff">Listen</lg-button>
</lg-surface>
~~~

Serve the PNG from a URL that the browser can fetch. For local testing use an HTTP server. Attach `lg-error` directly to the host and inspect `event.detail` if decoding fails.

## Supply a canvas
~~~js
const host = document.querySelector("lg-surface");
function paint() {
  const c = document.createElement("canvas");
  c.width = 960;
  c.height = 480;
  const g = c.getContext("2d");
  const wash = g.createLinearGradient(0, 0, 960, 480);
  wash.addColorStop(0, "#27467e");
  wash.addColorStop(1, "#43d6bd");
  g.fillStyle = wash;
  g.fillRect(0, 0, 960, 480);
  host.setBackdrop(g.getImageData(0, 0, 960, 480));
}
if (host.hasAttribute("ready")) paint();
else host.addEventListener("lg-ready", paint, {once: true});
~~~

Update the texture when its pixels or the crop change. Keep it stable during unrelated pointer motion. A canvas containing cross-origin images needs permission to read their pixels.
