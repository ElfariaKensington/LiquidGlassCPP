# Test and profile a build

> **Branch:** `main` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/testing) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Verify the starter first, then measure the effect of your own controls.

## Run the tests
~~~sh
cmake -S . -B check-main -DCMAKE_BUILD_TYPE=Release -DLG_BUILD_TESTS=ON -DLG_BUILD_STARTER=ON
cmake --build check-main --config Release --parallel 4
ctest --test-dir check-main -C Release --output-on-failure
~~~

## Measure work
Inspect `app.stats()` after a frame. Compare `lastRebuilt`, `componentReuses` and `lastBuildMs`. A static label should remain cached while an unrelated slider moves. Check `app.images.stats()` for cache pressure.

## Let the window sleep
~~~cpp
auto& status = app.button("Starting", {32, 72, 146, 38}, [] {});
app.wakeAfter(1.0, [&] {
    status.config.label = "Ready";
    app.invalidate(status);
});
~~~

<details>
<summary>Full compilable program</summary>

~~~cpp
#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    auto& status = app.button("Starting", {32, 72, 146, 38}, [] {});
    app.wakeAfter(1.0, [&] {
        status.config.label = "Ready";
        app.invalidate(status);
    });
    return lg::runPlatformApp(app);
}
~~~

</details>

`wakeAfter` is a replaceable deadline. Return `false` from an `app.animate` callback when finished. For an external producer use `wakeCallback()` and deliver model changes on the UI thread.
