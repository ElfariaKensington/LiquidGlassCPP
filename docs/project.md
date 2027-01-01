# Build an audio settings panel

> **Branch:** `ios` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/project) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Connect a switch, a slider and a reset button to a single readout. This exercise simulates an audio preference. It leaves the computer’s sound settings alone.

## Run the example
Use the portable controls from [the quickstart](./start.md). For a desktop preview use this file as the source of a separate executable linked against the `ios` branch. Package the Metal shader and scene manifest when [building for a phone](./build.md).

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
        lg::putTextCmd(c, out, text, 24, app.safeArea.top + 48.f, 18,
            lg::FontWeight::Semibold, lg::themeFor(c).textPrimary);
    });
    auto& enabled = app.add<lg::ios::Switch>();
    auto& level = app.add<lg::ios::Slider>();
    auto& reset = app.add<lg::ios::Button>();
    reset.configuration = lg::ios::ButtonConfiguration::prominentGlass();
    reset.configuration.title = "Reset";
    enabled.setOn(true, false);
    level.setRange(0, 100, 5);
    level.setValue(40, false);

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
        enabled.setOn(true, false);
        level.setEnabled(true);
        level.setValue(40, false);
        app.invalidate(enabled);
        app.invalidate(level);
        app.invalidate(summary);
    };
    app.layout = [&](float w, float) {
        const float top = app.safeArea.top + 48.f;
        enabled.frame = {w - 88, top - 14, 64, 28};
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
`app.safeArea.top` keeps the row below system content. The iOS switch has a 64 × 28 point track and a larger touch target. The explicit `false` in the initial assignments skips the start-up animation. The 24-point margins leave `w - 48` for each full-width control. Layout can run repeatedly without allocating new controls or callbacks.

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

Try the same project in [desktop C++](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/project), [mobile C++](./project.md) or [HTML](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/project).
