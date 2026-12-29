# Building applications with LiquidGlassCPP

Read [the starter](examples/starter.cpp) before implementing a screen. Use the library target, matching headers and matching platform shader from the same revision. When vendoring, include this guide and the starter alongside the library. Rebuild the application after updating headers or the static library.

For iOS, also read the [iOS guide](IOS.md) and [Gallery](examples/ios/main.cpp). Keep phone and tablet layouts in points and account for safe areas and layout direction. Use `lg::ios::Button` for glass actions and `lg::ios::GlassEffectView` for touch-responsive material without an action. Run the iOS SDK compile checks when available and the desktop gallery captures for portable interaction checks.

## Keep glass interactive

- Start new windows with `lg::GlassApp` from `glass_app.hpp`. Register controls once and retain their references. Use `app.layout` to update frames in points.
- For a button use `app.button(...)` or `app.add<lg::GlassButton>()`. Supply custom icons, labels and badges through `config`, `drawLabel` or `drawOverlay`. Replacing `drawBackground` takes over the material.
- For contact feedback without an action use `app.add<lg::InteractiveGlass>()` and set `effect.content`. Give it the entire padded surface. Register child controls later so they win hit testing. Keep decorative surfaces passive.
- Use `app.add<lg::Switch>()`, `app.add<lg::Slider>()` and `app.add<lg::SegmentedControl>()` for animated value controls. Preserve the control's own drag, preview, commit, and cancellation rules.
- The low-level `draw*` functions and `GlassEffect::draw` only paint. A static command has no capture, pointer tracking or return spring. Avoid imitating the response with a tint, extra material or manual scale.
- For specialized hosts keep controls alive, update the viewport, display headroom, window activation, pointer position and down state, and forward input before drawing. Route open menus first. The original press owner receives moves outside its frame and the matching release. Deliver pointer leave, Escape, cancellation and focus loss. Hit test resting bounds. Tick in seconds through the return animation. Honor reduced motion, disabled controls and material overrides.

## Keep work proportional to the change

- Cache static artwork and text in `app.layer`. When an action changes a model, call `app.invalidate(dependentPart)` for each affected part. Reuse slots for scrolling content. Hide unused slots with `app.setVisible(part, false)`. Filter and sort on data or query changes.
- Schedule deadlines with `wakeAfter`, notify external producers through `wakeCallback()` and stop custom animations when settled. Keep the default static backdrop unless the design calls for motion. Reserve continuous ticking for actual time-dependent work.
- Preload with `app.images.request(path)`. Keep shared handles while visible. The decoder runs off the UI thread. Avoid loading files, probing the system or scanning assets while drawing. Use `renderer.fitText` for repeated label fitting.
- Preserve the requested appearance, scale, resolution, materials and animation. Measure before changing a renderer. Check `app.stats()`, `app.images.stats()` and `renderer.textMetricsStats()` at idle and while interacting.

## Verify before delivery

Build with `-DLG_BUILD_TESTS=ON -DLG_BUILD_STARTER=ON` and run CTest in Release. Exercise padding, hold, drag in both axes, drag out, re-entry, release inside and outside, quick clicks, focus loss, cancellation and reduced motion. Confirm one action on a valid click, no activation on cancellation, and a settled return. Compare resting and moving frames. Check idle builds, wake after asynchronous work, scrolling frame times and peak and retained memory on the target backend. Report any untested paths.
