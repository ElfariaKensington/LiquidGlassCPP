# LiquidGlassCPP for the web

## Wayfare

Open [Wayfare](index.html) from the built site in a WebGL 2 browser. Search six itineraries by destination or stop, filter by terrain and duration, save favorites, and name and pack for individual trips. The planner saves these choices in the current browser. There are no accounts or bookings.

The website uses 28 HTML control types. The three-dot menu opens trip facts, a day-by-day sheet, the full photo and credits. Choose **View itinerary** for dates, group size, packing and notes. The collection supports cards, a comparison table and filters. The **Photography** links open the original images on Unsplash. The website bundles local copies under the [Unsplash License](https://unsplash.com/license).

## Use the controls in HTML

Copy the built `liquid-glass.js` beside your page. The default build embeds WebAssembly, shaders and symbol drawing. No build tool or framework is needed in the consuming site. Load the script once per document.

```html
<script defer src="liquid-glass.js"></script>

<lg-surface platform="ios" backdrop="mesh">
  <lg-button id="add" icon="plus">Add</lg-button>
  <lg-switch id="enabled" aria-label="Enabled" checked></lg-switch>
  <lg-slider id="level" aria-label="Level" value="0.7"></lg-slider>
</lg-surface>
<output id="readout"></output>

<script>
  const out = document.querySelector("#readout");
  const add = document.querySelector("#add");
  add.addEventListener("click", () => out.value = "Added");
  document.querySelector("#enabled").addEventListener("change", e => {
    add.disabled = !e.target.checked;
  });
  document.querySelector("#level").addEventListener("input", e => {
    out.value = Math.round(e.target.value * 100) + "%";
  });
</script>
```

Use `platform="desktop"` (default) or `platform="ios"` on a surface or individual control. Place the controls directly inside the surface. Lay them out with CSS, including flex or grid. Each surface shares a WebGL 2 canvas among its controls, so group related controls together.

| Element | Attributes and event behavior |
| --- | --- |
| `lg-surface` | `platform`, `theme="light\|dark\|auto"`, `backdrop="plain\|mesh\|sunset\|grid"`, optional `src="image.png"`. Emits `lg-ready` after painting and `lg-error` on startup or image errors. |
| `lg-button` | Text label, optional `icon`, `clear`, `prominent`, `font-size`, `icon-size` and `foreground`. Listen for `click`. |
| `lg-switch` | Use the `checked` attribute or boolean `.checked` property. |
| `lg-slider` | Numeric `value`, `min`, `max` and `step`. Defaults to the range 0–1. |
| `lg-segmented` | Separate `labels` with a vertical bar, as in `labels="Day\|Week\|Month"`. `value` is the selected zero-based index. |
| `lg-pages` | Set `count` and the zero-based `value`. The width follows the iOS dot spacing. Press or drag to reveal the glass capsule. The dots stay in place as the capsule fades and scales. |
| `lg-glass` | Touch-responsive material for a label or decoration. `clear` selects clear glass. |
| `lg-tabs` | iOS tab bar. Supply pipe-separated `labels`, optional `icons`, a numeric `value`, and optional `accent` and `selection` colors. |
| `lg-toolbar` | iOS toolbar. Supply pipe-separated `labels` and `icons`. Listen for `change` to read the action index. Add `selectable` to highlight the last choice. |
| `lg-field` | Editable single-line text with a string `value`, optional `icon` and `placeholder`. |
| `lg-search` | Search field with a clear button. Listen for `input` for live results and `submit` for Return. |
| `lg-checkbox` | Text content sets the label. Use `checked` or the boolean `.checked` property. |
| `lg-progress` | Read-only progress track with `value`, `min`, `max` and optional `foreground`. |
| `lg-menu` | Uses the iOS navigation bar's MorphingMenu. Set the trigger `icon`, pipe-separated action `labels` and `icons`. Optional text supplies a caption and `prominent` separates the first row. Listen for `change` to read the selected index. |
| `lg-sidebar` | iOS sidebar with the same attributes as `lg-tabs`. |
| `lg-navigation` | Navigation bar with a text title, action `labels` and `icons`. The first action leads. Listen for `change`. |
| `lg-textarea` | Multiline `value` and `placeholder`. Listen for `input` or `change`. |
| `lg-radio` | Use `checked` and group choices with a shared `name` within the surface. |
| `lg-push` | Desktop push button with a text label and a `click` event. |
| `lg-popup` | Desktop pop-up button. Supply pipe-separated `labels` and a zero-based `value`. |
| `lg-date`, `lg-time` | Editable date and time segments with string values in `YYYY-MM-DD` or `HH:mm` format. |
| `lg-table` | Supply column `labels`, optional `widths="auto\|auto\|56"` and a `.rows` array of cell arrays. Listen for `change` to read the selected row index. |
| `lg-outline` | Each array in `.rows` starts with a group name followed by its children. The `expand` and `collapse` events carry the group index in `detail`. |
| `lg-sheet`, `lg-popover`, `lg-cover` | Set `.open = true` to present inside the surface. Text supplies a title. Sheets and popovers accept pipe-separated `labels`. Set `anchor` to a control ID for popovers. Covers display the surface image. Listen for `close`. |
| `lg-alert`, `lg-confirm` | Use a text title, `message`, action `labels` and optional `destructive`. Set `.open = true`. The `close` event carries an action index or -1 in `detail`. |

The `prism` attribute selects the desktop Chromatic Prism preset, including 4.2 pixels of dispersion. Explicit optical attributes override those preset values. Wayfare uses it for the favorites button, photo tray and menu trigger. The menu itself retains the library's Menu material.

Pointer highlights follow the rim from inside and outside the controls, including the lifted selection. For extended brightness use a secure context, a high dynamic range display, WebGL floating-point targets and [WebGPU extended tone mapping](https://developer.mozilla.org/en-US/docs/Web/API/GPUCanvasContext/configure). Other browsers keep the moving highlight in SDR. Surfaces initially hidden by layout initialize when shown.

Use `dispersion` for color separation at the bevel, in logical pixels. Omitting it preserves the C++ material presets. Clear and Regular use 1.4 and the lifted lens uses 2.8. A value of 0 disables the split. The `lens` button material uses the dedicated sharp lens shader. Add `trailing` to place a button icon after its text.

Read `.value` on value controls. Listen for `input` as a value changes and `change` on commit. Use `disabled` or `.disabled` to disable a control. Give unlabeled controls an `aria-label`. Changes to attributes, text, children and element sizes update the rendered surface. Call `surface.refresh()` after moving children through external CSS without resizing them.

On `lg-button` and `lg-glass`, set `radius` and `refraction` in pixels, `frost` from 0 to 1, and `tint` as a hex color. Both `tint` and `foreground` accept `#RRGGBB` or `#RRGGBBAA`. Add `raised` for a shadow or `matte` to turn off rim highlights. Omit the attributes to inherit the control defaults. Use `overlay` for controls placed on a glass panel.

Buttons, fields, search bars, tabs and toolbars ease between valid `foreground` colors over 160 ms. A new change starts from the current visible color. Reduced motion applies the target immediately. Removing the attribute or passing invalid hex restores the default.

Keyboard navigation shows a small indicator below the focused control. Set the CSS property `--lg-keyboard-color` to adjust its contrast. Clicking or tapping a control leaves no focus ring.

The renderer samples the surface's own backdrop. HTML outside the canvas, including CSS backgrounds and arbitrary page content, is unavailable to its refraction shader. Supply a PNG through `src` for a custom backdrop. The image must be accessible to the browser's fetch API. After `lg-ready`, call `surface.setBackdrop(imageData)` with a canvas `ImageData` object to supply pixels directly.

## Build

Use CMake 3.20 or later with an activated Emscripten SDK. The website build uses Python 3 to bundle photos for offline use. The browser build was verified with Emscripten 7.0.5. The first build downloads the Emscripten libpng port.

```sh
emcmake cmake -S . -B build-web -DCMAKE_BUILD_TYPE=Release
cmake --build build-web --parallel 4
```

Serve `build-web/site` as static files or open the default build's `index.html` locally.

| CMake option | Default | Effect |
| --- | --- | --- |
| `LG_WEB_SINGLE_FILE` | ON | Embeds WebAssembly in each script. Turn off for separate `.wasm` files. Serve both files over HTTP with the `application/wasm` MIME type. |
| `LG_BUILD_HTML` | ON | Builds the HTML component library as `liquid-glass.js`. |
| `LG_BUILD_DEMO` | ON | Includes Wayfare when HTML components are enabled. |
| `LG_BUILD_STARTER` | OFF | Builds the existing C++ starter as `starter.js`. |
| `LG_BUILD_TESTS` | OFF | Builds `tests.html` and seven browser test executables. |

For the HTML package alone, configure with `-DLG_BUILD_DEMO=OFF` and build the `LiquidGlassHTML` target. Use a fresh build directory when switching packaging modes to avoid stale files.

## C++ applications

Link your own executable to the `LiquidGlass` CMake target. Include `glass_app.hpp` and run `lg::runPlatformApp(app)` as in the starter. The web backend handles browser events, pixel density, CSS resizing, system appearance, reduced motion, focus, text composition, pointer capture and frame scheduling. Give the host canvas an explicit CSS size. A minimal host for the starter is shown below.

```html
<canvas id="canvas" style="width:100%;height:360px"></canvas>
<script src="starter.js"></script>
```

The C++ API exposes the portable controls and drawing commands. The HTML tags cover the subset listed above. Standalone C++ applications use one SDR canvas and one primary pointer. Extended presentation is available on embedded HTML surfaces. The backend uses browser system fonts and decodes virtual filesystem PNG requests on the event loop. Native UIKit views, OS notification and authentication services, separate windows and system menus require a native host.

## Verification

Build with `-DLG_BUILD_TESTS=ON`, then open `site/tests.html` from that build. The runner exercises desktop controls, value controls, render planning, iOS controls, bars and presentation, then draws both control families through WebGL, measures text, checks PNG readback and validates asynchronous image loading. The native CTest suite uses its own build directory.
