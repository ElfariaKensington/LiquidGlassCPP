# Navigation bars & toolbars

> **Branch:** `ios` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/bars) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

A navigation bar gives a screen its title and leading actions. Use a toolbar for a row of commands.

## Build a command row
~~~cpp
auto& bar = app.add<lg::ios::Toolbar>({16, 92, 350, 52});
bar.setItems({
    {.id="back", .title="Back", .image="sf:chevron.left",
     .action=[&] { app.setWindowTitle("Previous"); }},
    {.id="next", .title="Next", .image="sf:chevron.right",
     .action=[&] { app.setWindowTitle("Next"); }}
});
~~~

<details>
<summary>Full compilable program</summary>

~~~cpp
#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    auto& bar = app.add<lg::ios::Toolbar>({16, 92, 350, 52});
    bar.setItems({
        {.id="back", .title="Back", .image="sf:chevron.left",
         .action=[&] { app.setWindowTitle("Previous"); }},
        {.id="next", .title="Next", .image="sf:chevron.right",
         .action=[&] { app.setWindowTitle("Next"); }}
    });
    return lg::runPlatformApp(app);
}
~~~

</details>

## Handle a narrow layout
Use `visibilityPriority` to determine which items survive when space is tight. A named group moves together. Supply an accessible label and a stable ID for every command. Get the current item with `find` and update it with `replace`.

## Respond to scrolling
Feed changes from the active scroll view into `observeScroll` and invalidate the affected bar. Consult [BarMinimization](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/api-ios-barminimization) for restoration and safe area policy. See [ScrollEdgeEffect](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/api-ios-scrolledgeeffect) for treatment of the content edge.
