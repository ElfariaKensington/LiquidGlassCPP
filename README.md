# LiquidGlassCPP

A native C++20 GPU-accelerated Liquid Glass UI library and interactive showcase featuring multi-layer SDF refraction, Dual-Kawase blur pyramids, chromatic LensKnob dispersion, configurable HDR/EDR pointer-following shine, smooth spring physics, native frameless window chrome on **macOS**, **Windows** and **Linux**, and a UIKit + Metal host for **iOS and iPadOS 27**.

## Documentation & Live Demo

- **Interactive Multi-Branch Docs:** [https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/start](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/start) (searchable C++ API index, 29 interactive HTML component demos & guides across `main`, `ios`, and `web`)
- **Branch Guides & Examples:** [docs/README.md](docs/README.md)
- **Live Web Demo (Wayfare):** [https://elfariakensington.github.io/LiquidGlassCPP/](https://elfariakensington.github.io/LiquidGlassCPP/)

## Web

Build the Wayfare travel website and the [HTML components](web/README.md) with Emscripten. The default script includes WebAssembly, WebGL 2 shaders and both desktop and portable iOS controls.

```sh
emcmake cmake -S . -B build-web -DCMAKE_BUILD_TYPE=Release
cmake --build build-web
```

Open `build-web/site/index.html` to browse routes, save trips and plan a packing list. To use the controls in your own HTML, copy `liquid-glass.js` next to your page.

## iOS 27 and iPadOS 27

Use [the iOS guide](IOS.md) and [GlassPhone](examples/ios/main.cpp) for the mobile controls. The same C++ models work on desktop. Include `glass_app.hpp` for `lg::ios` controls, or `ios_native.hpp` in Objective-C++ for UIKit objects. The guide covers the Swift API index, iOS 27.1 vertical bars and 27.2 navigation title alignment.

## Start an application

Use [GlassApp](src/glass_app.hpp) and the [event-driven starter](examples/starter.cpp) for new applications. GlassApp owns control lifetimes, capture, focus, pointer-following shine, spring updates and retained drawing commands. A held control can sleep at equilibrium and resume on the next drag. The showcase deliberately exercises animated scenes.

```cpp
#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    app.window.title = "Bookmarks";
    auto& save = app.button("Save", {40, 80, 120, 38}, [&] {
        app.setWindowTitle("Saved");
    });
    save.config.icon = "sf:bookmark";
    return lg::runPlatformApp(app);
}
```

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DLG_BUILD_STARTER=ON -DLG_BUILD_TESTS=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Open `build/GlassStarter.app` on macOS, run `build/GlassStarter` on Linux or launch `build/Release/GlassStarter.exe` on Windows. The starter accepts an optional local PNG backdrop. See the [integration guide](CUSTOMIZATION.md#event-driven-windows) and [coding agent checklist](AGENTS.md). Ship the matching shader beside the executable.

| Intended behavior | Create once |
|---|---|
| Action with press, elastic drag and release | `app.button(label, frame, action)` |
| Custom touch-responsive surface without activation | `app.add<lg::InteractiveGlass>(frame)` |
| Animated value control | `app.add<lg::Slider>(frame)`, `Switch` or `SegmentedControl` |
| Sidebar selection with a draggable bubble | [`lg::SidebarSelectionDrag`](CUSTOMIZATION.md#dragging-a-selection) alongside the host's `SidebarLayout` |
| Static text, images or a passive panel | `app.layer(paint)` |

Use `drawLabel` for custom button content and `effect.content` on an interactive surface. The low-level drawing primitives paint the state you provide. They have no event loop of their own.

Interactive glass lifts and stretches with its content by default. Set `button.dragStretchStyle = lg::DragStretchStyle::Classic;` for the previous response. See [drag stretch](CUSTOMIZATION.md#drag-stretch) for app defaults and panel settings.

## Backends

| Platform | Architectures | GPU Backend | Typography & Icons | Window Chrome |
| --- | --- | --- | --- | --- |
| **iOS / iPadOS 27+** | `arm64` devices and simulators | Metal + `CAMetalLayer` | CoreText + UIKit symbols | Safe areas, scenes, touch, software keyboard and accessibility |
| **macOS 14+** | `arm64`, `x86_64`, `universal` | Metal (`RGBA16Float` Extended sRGB / EDR) | CoreText + SF Symbols | Frameless full-size content view + traffic lights |
| **Windows 10/11** | `x64`, `arm64` | Direct3D 11 (`R16G16B16A16_FLOAT` + scRGB HDR) | DirectWrite + analytic vector SF icons | Frameless rounded DWM window + traffic lights |
| **Linux** | `x86_64`, `arm64` | OpenGL 3.3 Core (`GL_RGBA16F`) | FreeType + Fontconfig + analytic vector SF icons | Frameless X11 window + traffic lights |

## Idle rendering

GlassApp skips settled application work before constructing another frame. The macOS and iOS hosts pause the display link. The Windows and Linux hosts keep pumping platform services and can skip settled app draws. Legacy `PlatformApp` subclasses keep their existing continuous tick contract.

The macOS and Windows window hosts reuse a presented frame when the draw commands and image revisions match. Updates through a shared image, resize, display changes, popup composition, immediate submissions and diagnostic captures still redraw. Custom hosts can use `renderer.renderIfChanged(list)` on these backends and call `renderer.invalidateFrame()` when a drawable needs repainting. The regular `render` and `renderImmediate` calls always submit.

On macOS, an event-driven window can also stop display ticks. Include `platform_macos.hpp` and call `lg::setMacDisplayLinkIdle(*this, true)` at the end of `buildDrawList` once the window has settled. Input, focus, resize and visibility changes wake the window. Call `lg::setMacDisplayLinkIdle(*this, false)` on the main thread when asynchronous content changes or a timer starts an animation. Keep ticks enabled for live video, animated backdrops, caret timers and message pumps that depend on `tick`. A paused window receives no periodic `tick` or `buildDrawList` calls.

## Library Highlights

- **Multi-layer Liquid Glass Optics:** Automatic depth-layer splitting so overlapping glass surfaces refract strictly one layer underneath (`Regular`, `Clear`, `Tinted`, `Menu`, `Dock`, `ControlPill`, `LensKnob`).
- **8-Shape SDF Liquid Morphing:** Smooth-min (`smin`) meniscus bridging via `lg::drawMorphContainer`.
- **Configurable HDR / EDR Touch Shine:** Independently enable/disable or tune hover shine, mouse-down touch shine, and maximum EDR headroom globally (`lg::ElementContext`, `lg::AppCustomization`) or per surface (`lg::GlassStyleOverride`).
- **Full Native Controls:** Switches and sliders with default liquid-gel drag wobble, calibrated LiftLayer toolbar segmented control, toolbar Liquid Glass Search Bar, frosted Liquid Glass Text Field with `lg::TextEditState` (word/line navigation, selection, clipboard Cut/Copy/Paste, Undo/Redo, click/drag/double/triple-click), over-button Glass Menus, bouncy SDF-beak Popovers, and a deeply customizable Docked/Floating Sidebar (`lg::SidebarConfig`) with an animated sidebar-owned hide/show toggle button.

## Independent elements

Include `elements.hpp` and link the C++20 `LiquidGlass` target. Keep the adjacent `.inl` files with the headers. Ship the matching `shaders.metal`, `shaders.hlsl` or `shaders.glsl` resource with the application. Set `LG_BUILD_DEMO=OFF` to build just the library.

Use [View and ViewHost](src/view_elements.inl) for optional shared layout, styling and focus. [Bindings and keyframes](src/timeline.hpp), [selection](src/selection.hpp) and [glass groups](src/glass_group.inl) work independently.

See the [customization guide](CUSTOMIZATION.md) for shared styling, input, animation, the control map and a searchable Swift and C++ API reference generator.

### Tabs

An [lg::Tab](src/tab.inl) starts empty. The host supplies the frame in points and owns selection, ordering, content and actions. For example, create this once and retain it between frames.

```cpp
lg::Tab tab;
tab.frame = {12, 8, 210, 36};
tab.addItem({0, [](const lg::ElementContext& c, lg::DrawList& out, lg::Rect slot) {
    lg::drawTabLabel(c, out, "Notes", slot.x, slot.center().y, slot.x, slot.right(), true);
}});
tab.onClose = [] { /* Remove this tab from the host model. */ };
tab.onReload = [] { /* Refresh the host content. */ };
tab.contextMenu.addItem("Duplicate", [] { /* Duplicate the host item. */ });
tab.showMoreOptions = true;
```

Forward events to `tab.input(event, context)`, advance `tab.tick(seconds)` and call `tab.draw(context, drawList, &renderer)`. Set `context.vpW`, `vpH` and `windowActive` from the window. Route events to the open menu first and deliver focus loss, cancellation, pointer leave and captured mouse releases. Right-click and More Options use the same menu. Middle-click invokes an assigned close action on release inside the tab.

- Each item has an optional click handler. Set `edge` to `lg::Tab::Edge::Trailing` for placement from the right. Positive widths reserve space and zero widths divide the remainder. `itemRect(index)` exposes the slot for custom input. Use `removeItem(index)` or `clearItems()` to update the contents.
- Set `shareCloseSlot` on the first leading icon to let Close replace it in narrow layouts. Hover leaves the other items in place. Set `showActionsOnHover = false` to keep optional actions visible.
- `tab.moveTo(rect)` starts at the current frame. The default duration is 174 ms. Set `tab.transition.duration = 0` for immediate placement. Supply a custom sampler for complete control over the intermediate rectangle.

```cpp
tab.transition.duration = .2f;
tab.transition.sample = [](lg::Rect a, lg::Rect b, float t) {
    return lg::Rect{lg::lerpf(a.x,b.x,t), lg::lerpf(a.y,b.y,t),
                    lg::lerpf(a.w,b.w,t), lg::lerpf(a.h,b.h,t)};
};
tab.moveTo({240, 8, 210, 36});
```

For custom strips, use [tabSlot, nextTabIndex, TabDrag and TabTransition](src/tab_elements.inl) separately. `TabDrag::update` tracks departure and reentry. Pass the visible slots and relative indices to `reflow`. The host decides what to do on drop. `AddressSlide` provides a reversible 120 ms linear transition for editable content.

### Context and popover menus

[ContextMenu and PopoverMenu](src/menu_elements.inl) share an item API. Configure the menu before opening it. Each opening takes a snapshot of its items. A callback runs after dismissal. A positive numeric ID is returned by `input` for hosts that dispatch commands themselves.

```cpp
lg::ContextMenu menu;
menu.addItem("Open", 1).symbol = "sf:doc";
menu.addSeparator();
menu.addSubmenu("Move").addItem("Archive", 2);
menu.open({120, 80}, 960, 640);

lg::PopoverMenu options;
auto& zoom = options.addPicker("Zoom", "100%");
zoom.addItem("75%", 75);
zoom.addItem("100%", 100);
options.open({480, 44}, 960, 640);
```

Call `input(event)`, `tick(seconds)` and `draw(context, drawList, &renderer)` for an open menu. Use `close()` to dismiss it or `clear()` to remove the model as well. Menus support disabled and checked items, keyboard navigation, submenus, custom artwork and separators. References returned by add functions follow vector invalidation rules.

### Drawing primitives

| Source | Individual elements |
| --- | --- |
| [Toolbar](src/toolbar_elements.inl) | Surface, press state, icon, badge, divider, floating panel and tooltip |
| [Tab](src/tab_elements.inl) | Track, divider, selection, focus ring, label, address text, close, reload, more options and lifted surface |
| [Popover](src/popover_elements.inl) | Frame, label, rectangle, glass close button, file icon, progress track and round action |
| [Window](src/elements.hpp) | `drawTrafficLights` and `hitTestTrafficLights` share the existing `TrafficLightsConfig` |

For patterned content draw the background into the backdrop layer. Use `context.adaptToBackdrop(color)` for a representative sRGB sample. Menus and popovers share the same shadow profile. Their translucent fills can be adjusted with `glassStyle.fillColor`. The macOS overflow panel samples the parent scene and clamps at its edges. The Windows and Linux hosts keep popups inside the client area.

## Images and interaction

See [images and live frames](CUSTOMIZATION.md#images-and-live-frames) for PNG decoding, raw RGBA/BGRA uploads, cropping and glass composition. [Forms, scrolling and windows](CUSTOMIZATION.md#forms-scrolling-and-windows) covers dropdowns, multiline text, scroll views, gesture events, grid layout, modal sheets and independent windows.

Use the matching shader file with the rebuilt library. Windows links `windowscodecs` and `ole32`. Linux requires libpng 1.6. CMake enables XInput gestures when Xi development headers and the XInput 2.4 API are available.

## Building

### iOS (Xcode 27.2 and CMake)

```sh
cmake -S . -B build-ios -G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_DEPLOYMENT_TARGET=27.0
cmake --build build-ios --config Release --target GlassPhone -- -sdk iphonesimulator
```

Open the generated project to choose a device and signing team. To run the same gallery on a desktop backend, build with `-DLG_BUILD_IOS_EXAMPLE=ON` and launch `GlassPhone`. See [the complete instructions](IOS.md#building).

### macOS (`build.sh` or CMake)

```bash
# Host architecture
./build.sh

# Specific architecture or Universal Binary + .app bundle
./build.sh --arch arm64 --bundle
./build.sh --arch x86_64 --bundle
./build.sh --arch universal --bundle

# Run interactive demo
./build/LiquidGlassDemo
```

### Windows (MSVC + CMake)

```powershell
# x64
cmake -B build-x64 -G "Visual Studio 17 2022" -A x64
cmake --build build-x64 --config Release

# ARM64
cmake -B build-arm64 -G "Visual Studio 17 2022" -A ARM64
cmake --build build-arm64 --config Release
```

### Linux (GCC/Clang + CMake)

```bash
sudo apt-get install -y build-essential cmake pkg-config libx11-dev libxi-dev libgl1-mesa-dev libfreetype-dev libfontconfig1-dev libpng-dev
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/LiquidGlassDemo
```

## Headless Self-Tests & Metrology Captures

```bash
./build/LiquidGlassDemo --self-test
./build/LiquidGlassDemo --capture ./captures
```

## Demo Shortcuts

- `1`–`4`: Switch between Gallery, Morph, Controls, and Optics views
- `Cmd+F` (macOS) / `Ctrl+F` (Windows & Linux): Focus toolbar Search Bar
- `D`: Toggle Light / Dark mode
- `Space`: Pause / resume motion
- `R`: Reset active scene
