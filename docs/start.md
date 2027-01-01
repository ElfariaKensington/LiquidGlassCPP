# Your first desktop app

> **Branch:** `main` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/start) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Create a native C++20 window with a glass button. Click the bookmark and the title changes. GlassApp handles the event loop, drawing and input.

## Build the starter
Use CMake 3.20 or newer with a C++20 compiler. Start at the project root on `main`. Each branch needs its own build directory.

~~~sh
cmake -S . -B build-main -DCMAKE_BUILD_TYPE=Release -DLG_BUILD_STARTER=ON
cmake --build build-main --config Release --target GlassStarter
~~~

| System | Launch |
| --- | --- |
| macOS | `open build-main/GlassStarter.app` |
| Windows • Visual Studio | `.\build-main\Release\GlassStarter.exe` |
| Linux | `./build-main/GlassStarter` |

You should see a reading list. Drag the button, release it and resize the window. If the build fails, check [platform dependencies](./build.md).

## Make a button
Use this complete `main.cpp` in [your own CMake target](./link.md). You can also try it in a disposable copy of `examples/starter.cpp` and rebuild the starter.

~~~cpp
#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    app.window.title = "Reading list";
    app.window.defaultWidth = 480;
    app.window.defaultHeight = 320;
    auto& save = app.button("Save", {40, 86, 126, 40}, [&] {
        app.setWindowTitle("Bookmark saved");
    });
    save.config.icon = "sf:bookmark";
    return lg::runPlatformApp(app);
}
~~~

## Follow a click
1. `GlassApp` owns the button. Keep its reference to update the label or appearance.
2. The four numbers mean **x, y, width, height** in logical points measured from the top left.
3. The action runs on activation. `runPlatformApp` delivers events and advances the springs until they settle.

## Next steps
- [Add preferences](./values.md) with a switch and a slider.
- [Lay out a row](./layout.md) and refresh one label.
- [Choose a control](./controls.md) or browse the [API index](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/api).
