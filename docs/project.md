# Build an audio settings panel

> **Branch:** `web` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/project) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Use one glass surface to edit a simulated volume setting. The switch disables the slider, the label previews changes and Reset restores both controls. This example leaves system audio untouched.

## Try it
Drag to 65, mute, then choose Reset. The slider should return to 40 and respond immediately.

[Try the interactive Audio settings panel live](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/project)

## Save a working page
Put the following file beside the library. Open `index.html` in a WebGL 2 browser.

Download [liquid-glass.js](https://elfariakensington.github.io/LiquidGlassCPP/docs/liquid-glass.js) from the published docs.

~~~html
<!doctype html>
<html lang="en">
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Audio settings</title>
<style>
  body { margin: 0; color: #233554; font: 15px system-ui; background: #f3f7fe; }
  lg-surface {
    display: grid;
    grid-template-columns: minmax(0, 1fr) 64px;
    gap: 22px;
    padding: 32px;
  }
  lg-slider, lg-button { grid-column: 1 / -1; width: 100%; }
  output { color: white; font-weight: 600; }
</style>
<script defer src="liquid-glass.js"></script>
<lg-surface platform="ios" theme="light" backdrop="mesh">
  <output>Volume 40%</output>
  <lg-switch id="sound" aria-label="Sound enabled" checked></lg-switch>
  <lg-slider id="level" min="0" max="100" step="5"
    value="40" aria-label="Volume"></lg-slider>
  <lg-button id="reset" prominent>Reset</lg-button>
</lg-surface>
<script>
window.addEventListener("DOMContentLoaded", () => {
  const sound = document.querySelector("#sound");
  const level = document.querySelector("#level");
  const readout = document.querySelector("output");

  function render() {
    level.disabled = !sound.checked;
    readout.textContent = sound.checked ? "Volume " + level.value + "%" : "Muted";
  }
  sound.addEventListener("change", render);
  level.addEventListener("input", render);
  document.querySelector("#reset").addEventListener("click", () => {
    sound.checked = true;
    level.value = 40;
    render();
  });
  render();
});
</script>
</html>
~~~

## How state moves
1. The deferred library upgrades the HTML elements before `DOMContentLoaded`. At this point their properties are ready.
2. A slider `input` updates the native HTML `output`. The switch sends `change` when its choice is committed.
3. Reset assigns both values in JavaScript and calls `render()` explicitly. Programmatic assignments do not fire user-edit events.
4. CSS places the controls on a grid. They remain direct children of the same `lg-surface`.

## Extend it
Use [a segmented control](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-segmented) for volume presets. Store their numbers in an array and assign `level.value = presets[choice.value]` when the selection changes. Call `render()` afterwards.

Build the same panel in [desktop C++](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/project) or [mobile C++](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/project).
