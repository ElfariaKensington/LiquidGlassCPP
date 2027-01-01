# Troubleshooting

> **Branch:** `main` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/troubleshooting) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Use the starter in the same configuration as your app for comparison.

## The window is empty
Check the [shader location](./link.md) and revision. Verify the viewport and control frame both have a positive size.

## A button ignores input
Check for a one-shot drawing command. Use `app.button` for actions. Check whether a modal or later registered control covers the target.

## A label stays stale
Update the model before `app.invalidate(label)`. A worker must wake the UI thread. Check the lifetime of captured references.

## A drag gets stuck
Send the matching release to the owner even outside its frame. Deliver cancellation and focus loss. Let the spring tick after release.

## A type fails in app.add
Review the [five managed types](./controls.md). Standalone fields, menus and tables require explicit routing on this branch.
