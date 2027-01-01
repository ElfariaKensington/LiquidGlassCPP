@@Getting started|start|Use glass in HTML|Quickstart|install browser vanilla JavaScript custom element first page
Add one script and put your controls inside an lg-surface. The default bundle contains WebAssembly, shaders and symbols. You can use it in a plain HTML page.

## Get the script
Take `liquid-glass.js` from the documentation download or [build it from source](#web/build). Put it next to `index.html`. Load it once per document. You need a WebGL 2 browser.

## Make your first page
@@DEMO@@

## What happens
- `lg-surface` creates one canvas for its direct child controls.
- `platform="ios"` selects mobile metrics for controls with a mobile variant.
- `backdrop="mesh"` supplies pixels for the glass to refract.
- A regular DOM event connects the C++ control to your page.

## Keep going
Browse [all 28 controls](#web/controls), [supply your own backdrop](#web/images), [build a C++ canvas app](#web/canvas) or explore the [live Wayfare demo](https://elfariakensington.github.io/LiquidGlassCPP/). Each component page has an interactive example and a complete HTML file.
@@Getting started|build|Build and distribute the library|Build & packaging|Emscripten emcmake wasm single file runtime JS
If you have the default script, you can skip compilation. Build from source when you want a different packaging mode, a custom C++ target or a new renderer.

## Build the HTML package
Use an activated Emscripten SDK, CMake 3.20 or newer, and the `web` branch. The first build can fetch the Emscripten PNG port.

~~~sh
git clone --branch web https://github.com/ElfariaKensington/LiquidGlassCPP.git glass-web
cd glass-web
emcmake cmake -S . -B build-web -DCMAKE_BUILD_TYPE=Release -DLG_BUILD_DEMO=OFF
cmake --build build-web --parallel 4 --target LiquidGlassHTML
~~~

Copy `build-web/site/liquid-glass.js` to your site. The default one-file output embeds its WASM. A typical consumer does not need a package manager.

## Choose an output
| Option | Default | Effect |
| --- | --- | --- |
| `LG_WEB_SINGLE_FILE` | ON | Embed WASM in each generated script |
| `LG_BUILD_HTML` | ON | Generate custom elements |
| `LG_BUILD_DEMO` | ON | Add Wayfare and bundle its local photos using Python 3 |
| `LG_BUILD_STARTER` | OFF | Build a standalone C++ example |
| `LG_BUILD_TESTS` | OFF | Generate a browser test page |

## Serve a split build
Set `-DLG_WEB_SINGLE_FILE=OFF` in a fresh build directory. Publish the matching script and WASM together. Configure the server to return `application/wasm` for the binary. Serve the directory over HTTP for local testing.

~~~sh
python3 -m http.server 8080 --bind 127.0.0.1 --directory build-web/site
~~~

The package-only build has no homepage. Add your own `index.html` or enable the demo for a ready-made site.
@@Getting started|controls|HTML component catalog|Component catalog|all elements tags controls gallery
The web branch registers 28 control types and one surface. Pick a control for a live example, its event contract and a complete HTML file.

## Match a task
@@CATALOG@@

## Shared rules
- Put each control directly inside [lg-surface](#web/lg-surface). Use CSS on the surface for layout.
- Give an icon-only action an `aria-label`. Treat Boolean attributes as presence flags.
- Use [events](#web/events) for changes. Native HTML form submission does not automatically collect these controls.
- The underlying C++ API is larger than the registered HTML tag set. Use [the C++ index](#web/api) to explore it.
@@Essentials|layout|Layout & sizing|Layout & sizing|CSS flex grid nested wrapper position refresh responsive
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
@@Essentials|events|Read values and handle events|Events & state|input change checked open submit event.detail listener form
Use standard DOM listeners. Register them on the element that owns the action.

## Read the right property
| Controls | Read | Listen for |
| --- | --- | --- |
| Button, push | Action | `click` |
| Switch, checkbox, radio | `.checked` | `change` |
| Slider, segments, pages | Number in `.value` | `input` and `change` |
| Field, search, text area | String in `.value` | `input` and `change` |
| Date, time | Formatted string in `.value` | `change` |
| Toolbar, menu, navigation | Numeric item index | `change` |
| Alert, confirmation | Action index or −1 in `event.detail` | `close` |
| Outline | Group index in `event.detail` | `expand` or `collapse` |

## Separate preview from commit
~~~js
const level = document.querySelector("lg-slider");
const readout = document.querySelector("output");
level.addEventListener("input", () => {
  readout.value = Math.round(level.value * 100) + "%";
});
level.addEventListener("change", () => {
  localStorage.setItem("reader.volume", String(level.value));
});
~~~

`input` and `change` bubble. Attach `close`, `expand`, `collapse`, `submit`, `lg-ready` and `lg-error` directly. A committed choice can send both input and change. Avoid performing the same persistent write twice.

## Set state from JavaScript
~~~js
await customElements.whenDefined("lg-switch");
const toggle = document.querySelector("lg-switch");
toggle.checked = false;
toggle.disabled = true;
~~~

Run the example in a module or async function. `checked="false"` still sets a Boolean attribute. Use a property assignment or `removeAttribute("checked")`. For forms, copy the selected values into the payload explicitly.
@@Essentials|material|Materials, color & HDR|Materials & HDR|Prism halo reflection chromatic aberration dispersion focus ring tint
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
@@Essentials|images|Use your own backdrop|Backdrops & images|PNG src ImageData canvas setBackdrop lg-ready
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
@@Essentials|accessibility|Keyboard & accessibility|Keyboard access|focus Tab aria-label reduced motion keyboard contrast
Give every interactive control a meaningful name and test without a pointer.

## Label controls
~~~html
<lg-surface platform="ios" theme="light">
  <lg-button icon="plus" aria-label="Add note"></lg-button>
  <lg-switch aria-label="Show notes"></lg-switch>
</lg-surface>
~~~

## Check focus
Use Tab and Shift+Tab, then activate a button and edit a value. Pointer activation leaves no focus ring. Adjust the keyboard indicator for your backdrop.

~~~css
lg-surface { --lg-keyboard-color: #235ade; }
~~~

## Handle preferences
Keep a visible label or an accessible name when using only symbols. Try reduced motion, text input with composition and a keyboard-only close path. Test with the assistive technology you plan to support.
@@Operations|canvas|Run C++ in a canvas|C++ canvas host|standalone starter wasm WebGL
Use this route for a C++ application that owns its whole drawing area. HTML custom elements are the simpler route for an existing webpage.

## Build the starter
~~~sh
emcmake cmake -S . -B web-cpp -DCMAKE_BUILD_TYPE=Release -DLG_BUILD_STARTER=ON -DLG_BUILD_DEMO=OFF
cmake --build web-cpp --parallel 4
~~~

## Supply the host page
Put this page beside `starter.js` in `web-cpp/site`.

~~~html
<!doctype html>
<meta charset="utf-8">
<title>Reader</title>
<canvas id="canvas" style="width:100%;height:420px"></canvas>
<script src="starter.js"></script>
~~~

## Choose an entry point
The [starter source](#web/starter) calls `lg::runPlatformApp(app)`. See `web/CMakeLists.txt` for the target helper and link flags. The standalone route uses one SDR canvas and one primary pointer. Native UIKit views and operating-system menus require a native host.
@@Operations|testing|Test a web build|Testing & performance|fps performance WASM CMake tests.html
Use a clean output directory and run the browser tests with the same packaging mode you ship.

## Build the browser checks
~~~sh
emcmake cmake -S . -B check-web -DCMAKE_BUILD_TYPE=Release -DLG_BUILD_TESTS=ON
cmake --build check-web --parallel 4
python3 -m http.server 8080 --bind 127.0.0.1 --directory check-web/site
~~~

Visit `http://localhost:8080/tests.html`. The seven executables cover mobile controls, bars and presentation, render planning, control and value customization and WebGL rendering.

## Exercise the page
- Drag a lifted thumb beyond the surface, then release and re-enter.
- Cross a Prism edge and watch the opposite edge for a jump.
- Test keyboard input, a touch drag and loss of window focus.
- Resize while a panel is open and test a hidden surface after showing it.

## Profile
Group controls by surface, avoid replacing unchanged DOM nodes and reuse a backdrop across frames. Measure idle work separately from active drag and resize. Verify the output on an SDR and an extended-range setup if both matter.
@@Operations|troubleshooting|Troubleshooting|Troubleshooting|blank unstyled invisible failed wasm fetch event
Use this checklist when a tag looks like ordinary HTML or stays empty.

## No controls appear
Check the script URL, WebGL 2 support, direct child placement and a positive surface size. Look for the `ready` attribute. Hidden surfaces initialize when they receive layout space.

## WASM fails to load
For split output, publish the matching pair from the same build. Verify the response is a binary with `application/wasm`. A fallback HTML page returned for the binary URL prevents startup.

## A button has no refraction
Supply a [backdrop](#web/images) inside the surface. Try `backdrop="grid"`. Verify the button is over a visible texture.

## A switch will not turn off
Remove the Boolean attribute or set `element.checked = false`. The string `"false"` still counts as present.

## A popover is cut off
Give the surface more space. Set `anchor` to the correct element ID and call `refresh()` after changing the anchor position.

## A close event is missing
Attach the listener directly to the presenting tag. Use `event.detail` for the selected action ID and check for −1 when the user dismisses the panel.

