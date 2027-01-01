# Read values and handle events

> **Branch:** `web` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/events) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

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
