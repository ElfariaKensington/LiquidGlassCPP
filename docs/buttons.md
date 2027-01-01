# Buttons & action menus

> **Branch:** `ios` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/buttons) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Start with a configuration preset. Keep actions on the button and appearance in its configuration.

## Add a symbol
~~~cpp
auto& share = app.add<lg::ios::Button>({24, 88, 190, 52});
share.configuration = lg::ios::ButtonConfiguration::glass();
share.configuration.title = "Share";
share.configuration.image = "sf:square.and.arrow.up";
share.configuration.imagePadding = 8;
share.config.onClick = [&] { app.setWindowTitle("Share requested"); };
~~~

<details>
<summary>Full compilable program</summary>

~~~cpp
#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    auto& share = app.add<lg::ios::Button>({24, 88, 190, 52});
    share.configuration = lg::ios::ButtonConfiguration::glass();
    share.configuration.title = "Share";
    share.configuration.image = "sf:square.and.arrow.up";
    share.configuration.imagePadding = 8;
    share.config.onClick = [&] { app.setWindowTitle("Share requested"); };
    return lg::runPlatformApp(app);
}
~~~

</details>

For a primary action try `prominentGlass()`. Check a long title and a missing icon. Provide an accessible name for icon-only actions.

## Attach a menu to a bar item
~~~cpp
auto& bar = app.add<lg::ios::NavigationBar>({16, 72, 332, 52});
bar.title = "Library";
bar.setItems({
    {.id="options", .image="sf:ellipsis",
     .menu={{.label="Light", .action=[&] { app.setDarkMode(false); }},
            {.label="Dark", .action=[&] { app.setDarkMode(true); }}}}
});
~~~

<details>
<summary>Full compilable program</summary>

~~~cpp
#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    auto& bar = app.add<lg::ios::NavigationBar>({16, 72, 332, 52});
    bar.title = "Library";
    bar.setItems({
        {.id="options", .image="sf:ellipsis",
         .menu={{.label="Light", .action=[&] { app.setDarkMode(false); }},
                {.label="Dark", .action=[&] { app.setDarkMode(true); }}}}
    });
    return lg::runPlatformApp(app);
}
~~~

</details>

The presenter owns menu input. Keep item IDs stable when updating the bar. For an independent menu see [Menu](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/api-ios-menu) and [MorphingMenu](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/api-ios-morphingmenu).
