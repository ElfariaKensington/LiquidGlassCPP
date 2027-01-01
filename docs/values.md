# Switches, sliders & segments

> **Branch:** `main` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/values) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Preview a number while dragging and save the final value on release.

## Make a preferences panel
~~~cpp
auto& enabled = app.add<lg::Switch>({32, 72, 0, 0});
auto& size = app.add<lg::Slider>({32, 120, 266, 32});
auto& style = app.add<lg::SegmentedControl>({32, 174, 266, 36});
enabled.setValue(true);
size.setRange(10, 30, 1);
size.setValue(16);
style.labels = {"Small", "Medium", "Large"};
style.setValue(1);
enabled.onCommit = [&](bool on) {
    size.setEnabled(on);
    app.invalidate(size);
};
size.onChange = [&](float n) {
    app.setWindowTitle("Size " + std::to_string(int(n)));
};
style.onCommit = [&](int index) {
    size.setValue(12.f + index * 4);
    app.invalidate(size);
};
~~~

<details>
<summary>Full compilable program</summary>

~~~cpp
#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    auto& enabled = app.add<lg::Switch>({32, 72, 0, 0});
    auto& size = app.add<lg::Slider>({32, 120, 266, 32});
    auto& style = app.add<lg::SegmentedControl>({32, 174, 266, 36});
    enabled.setValue(true);
    size.setRange(10, 30, 1);
    size.setValue(16);
    style.labels = {"Small", "Medium", "Large"};
    style.setValue(1);
    enabled.onCommit = [&](bool on) {
        size.setEnabled(on);
        app.invalidate(size);
    };
    size.onChange = [&](float n) {
        app.setWindowTitle("Size " + std::to_string(int(n)));
    };
    style.onCommit = [&](int index) {
        size.setValue(12.f + index * 4);
        app.invalidate(size);
    };
    return lg::runPlatformApp(app);
}
~~~

</details>

## Choose a callback
| Operation | Purpose |
| --- | --- |
| `setValue(value)` | Initialize silently |
| `onChange` | Reflect live edits when `continuous` is enabled |
| `onCommit` | Save a completed edit |
| `onEditingChanged` | Enter or leave temporary editing mode |

Cancellation can publish the original value again. Programmatic assignment is silent. Update dependent labels yourself.

## Change the range
Pass zero for the step to allow continuous values. Segment indices start at zero. Disable one option with `setSegmentEnabled(index, false)`.
