# Troubleshooting

> **Branch:** `ios` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/troubleshooting) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Start with the failure you can reproduce in the smallest app.

## No member named ios
Check the selected branch and include path. The desktop `main` checkout has a different public surface. Generate a fresh CMake build folder for `ios`.

## The screen opens but stays blank
Check the Metal resource in the app bundle, a positive host view size and the correct scene manifest. Give each presented sheet a viewport.

## Input reaches a view behind a modal
Register the presenter with the same host as the covered controls. Route input to a manually managed modal first. Keep the presenter alive through dismissal.

## Native and portable values disagree
UIKit conversions create independent objects. Bind callbacks to the same model or reapply the current configuration after a model change.

## A feature works in the gallery only
Open the gallery’s input and layout code. Check which changes it forwards to the bar, search field or safe area. A standalone host has to supply those events.
