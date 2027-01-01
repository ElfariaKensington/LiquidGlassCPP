# Build an audio settings panel

> **Branch:** `main` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/project) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Connect a switch, a slider and a reset button to a single readout. This exercise simulates an audio preference. It leaves the computer’s sound settings alone.

## Run the example
Create the [Reader CMake project](./link.md) and replace its `main.cpp` with this program. Build and launch Reader again.

~~~cpp
#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    app.window.title = "Audio settings";
    app.window.defaultWidth = 440;
    app.window.defaultHeight = 364;
    int volume = 40;
    bool playing = true;

    auto& summary = app.layer([&](const auto& c, auto& out, lg::Renderer&) {
        const auto text = playing ? "Volume " + std::to_string(volume) + "%" : "Muted";
        lg::putTextCmd(c, out, text, 24, 68.f, 18,
            lg::FontWeight::Semibold, lg::themeFor(c).textPrimary);
    });
    auto& enabled = app.add<lg::Switch>();
    auto& level = app.add<lg::Slider>();
    auto& reset = app.button("Reset", {}, [] {});
    enabled.setValue(true);
    level.setRange(0, 100, 5);
    level.setValue(40);

    level.onChange = [&](float v) {
        volume = int(v);
        app.invalidate(summary);
    };
    enabled.onCommit = [&](bool on) {
        playing = on;
        level.setEnabled(on);
        app.invalidate(level);
        app.invalidate(summary);
    };
    reset.config.onClick = [&] {
        volume = 40;
        playing = true;
        enabled.setValue(true);
        level.setEnabled(true);
        level.setValue(40);
        app.invalidate(enabled);
        app.invalidate(level);
        app.invalidate(summary);
    };
    app.layout = [&](float w, float) {
        const float top = 68.f;
        enabled.frame = {w - 78, top - 12, 0, 0};
        level.frame = {24, top + 36, w - 48, 44};
        reset.frame = {24, top + 106, w - 48, 46};
    };
    return lg::runPlatformApp(app);
}
~~~

## How state moves
1. **Start at 40%**. The two variables hold the state. The layer reads them to display a short label. It stays cached until something changes.
2. **Drag the slider**. `onChange` updates the number while you move. Invalidating `summary` refreshes only the label. For an expensive save operation use `onCommit`.
3. **Mute**. The switch changes `playing`. The slider keeps its previous value while disabled. Invalidate both the slider and the dependent label.
4. **Reset**. Programmatic changes are silent. Restore the two variables and the controls together, then explicitly refresh the three affected parts.

## Understand the layout
The switch reads its width and height from its configuration. The last two zeroes in its frame let the control use those sizes. On `main` the one-argument `setValue` initializes the control. The 24-point margins leave `w - 48` for each full-width control. Layout can run repeatedly without allocating new controls or callbacks.

## Check your result
| Interaction | Expected result |
| --- | --- |
| Drag the slider to 65 | The label follows the slider in steps of five |
| Turn the switch off | The label reads Muted and the slider stops accepting input |
| Turn it on again | The last volume returns |
| Choose Reset while muted | The slider is enabled and the label reads Volume 40% |
| Drag Reset outside and release | The preference remains unchanged |

## Extend it
Add [a segmented control](./values.md) for three presets. A preset should update both the stored number and the visible slider. Keep the same callbacks for manual edits.

Try the same project in [desktop C++](./project.md), [mobile C++](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/project) or [HTML](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/project).
