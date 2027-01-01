# Your first iOS control

> **Branch:** `ios` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/start) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Build a button that changes its label when tapped. The portable controls run on a desktop for quick iteration and on iOS through the platform host.

## Pick a path
| You want… | Use |
| --- | --- |
| One C++ screen on a phone and desktop | `lg::GlassApp` with `lg::ios` controls |
| A C++ surface inside a UIKit hierarchy | [makeView](./uikit.md) from Objective-C++ |
| Actual system controls managed by UIKit | [Native adapters](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/native) |
| Touch-style controls on an HTML page | [Web quickstart](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/start) |

## Run the gallery
From an `ios` checkout, use a desktop toolchain for the fastest first run. Use the [iOS build guide](./build.md) for Simulator or device builds.

~~~sh
cmake -S . -B ios-preview -DCMAKE_BUILD_TYPE=Release -DLG_BUILD_IOS_EXAMPLE=ON
cmake --build ios-preview --config Release --target GlassPhone
./ios-preview/GlassPhone
~~~

The last command assumes a single-configuration Unix build. The gallery contains tabs, a search bar, menus, a popover, a sheet and an alert.

## Create a working button
Use this as your application entry point. The button stays above the bottom safe area as the viewport changes.

~~~cpp
#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    auto& save = app.add<lg::ios::Button>();
    save.configuration = lg::ios::ButtonConfiguration::prominentGlass();
    save.configuration.image = "sf:bookmark";
    save.configuration.title = "Save";
    bool saved = false;
    save.config.onClick = [&] {
        saved = !saved;
        save.configuration.title = saved ? "Saved" : "Save";
        app.invalidate(save);
    };
    app.layout = [&](float w, float h) {
        save.frame = {20, h - app.safeArea.bottom - 72, w - 40, 52};
    };
    return lg::runPlatformApp(app);
}
~~~

## What to change next
Edit `configuration` for presentation and `config.onClick` for the action. Register once, then change frames in `layout`. Read [safe areas](./layout.md) for landscape, [buttons](./buttons.md) for menus or [the API index](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/api) for all types.
