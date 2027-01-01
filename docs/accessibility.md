# Keyboard & accessibility

> **Branch:** `web` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/accessibility) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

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
