# Switches, sliders & segments

> **Branch:** `ios` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/values) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

The iOS wrappers provide touch metrics, press lift and animated return. Initialize once to avoid resetting an active drag.

## Wire a preference
~~~cpp
auto& enabled = app.add<lg::ios::Switch>({24, 92, 64, 28});
auto& gain = app.add<lg::ios::Slider>({24, 152, 266, 44});
enabled.setOn(true, false);
gain.setRange(0, 100, 5);
gain.setValue(50, false);
enabled.onCommit = [&](bool on) {
    gain.setEnabled(on);
    app.invalidate(gain);
};
~~~

<details>
<summary>Full compilable program</summary>

~~~cpp
#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    auto& enabled = app.add<lg::ios::Switch>({24, 92, 64, 28});
    auto& gain = app.add<lg::ios::Slider>({24, 152, 266, 44});
    enabled.setOn(true, false);
    gain.setRange(0, 100, 5);
    gain.setValue(50, false);
    enabled.onCommit = [&](bool on) {
        gain.setEnabled(on);
        app.invalidate(gain);
    };
    return lg::runPlatformApp(app);
}
~~~

</details>

`setOn(value, animated)` is the mobile convenience method. Read `isOn()` for its current state. Use `onChange` for previews and `onCommit` for the value you intend to save.

## Pick a segment
~~~cpp
auto& group = app.add<lg::ios::SegmentedControl>({20, 94, 304, 38});
group.labels = {"Day", "Week", "Month"};
group.setValue(1, false);
group.onCommit = [&](int i) { app.setWindowTitle(group.labels.at(i)); };
~~~

<details>
<summary>Full compilable program</summary>

~~~cpp
#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    auto& group = app.add<lg::ios::SegmentedControl>({20, 94, 304, 38});
    group.labels = {"Day", "Week", "Month"};
    group.setValue(1, false);
    group.onCommit = [&](int i) { app.setWindowTitle(group.labels.at(i)); };
    return lg::runPlatformApp(app);
}
~~~

</details>

## Touch and keyboard
Dragging can preview a different selection before commit. Test cancellation and reduced motion. These mobile controls opt out of the focus ring by default. Enable `showsFocusRing` where a keyboard outline is useful.
