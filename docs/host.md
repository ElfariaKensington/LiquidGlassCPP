# Route input in a custom host

> **Branch:** `main` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/host) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Fields, pop-ups and tables expose event methods. Create them as persistent members of the host.

## Three steps
1. **Deliver input.** Give an open modal first refusal. Route captured drags and releases to the original owner.
2. **Advance time.** Tick in seconds. Continue through the rebound and honor reduced motion.
3. **Record a frame.** Supply a context with the viewport in points, active window state and a fresh draw list.

## One pass with a slider
This fragment illustrates a single press. Keep the slider between calls and replace the example event with the real stream.

~~~cpp
lg::Slider slider;
slider.animated = true;
slider.frame = {24, 76, 240, 32};
slider.setRange(0, 100, 1);
lg::ElementContext ctx;
ctx.vpW = 360;
ctx.vpH = 240;
ctx.windowActive = true;
auto event = lg::InputEvent::signal(lg::InputEvent::MouseDown);
event.x = 120;
event.y = 90;
slider.input(event);
slider.tick(1.f / 60, ctx.reducedMotion);
lg::DrawList list;
slider.draw(ctx, list);
~~~

## Finish the gesture
Send `MouseUp` on normal release, `PointerLeave` when the pointer leaves, `Cancel` on lost capture and `FocusLost` on deactivation. Check [PlatformApp](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/api-platformapp) for callbacks and [InputEvent](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/api-inputevent) for fields.
