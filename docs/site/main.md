@@Getting started|start|Your first desktop app|Quickstart|setup install hello world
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

You should see a reading list. Drag the button, release it and resize the window. If the build fails, check [platform dependencies](#main/build).

## Make a button
Use this complete `main.cpp` in [your own CMake target](#main/link). You can also try it in a disposable copy of `examples/starter.cpp` and rebuild the starter.

~~~entry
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
- [Add preferences](#main/values) with a switch and a slider.
- [Lay out a row](#main/layout) and refresh one label.
- [Choose a control](#main/controls) or browse the [API index](#main/api).
@@Getting started|build|Build & dependencies|Build & dependencies|Windows macOS Linux ARM64 X11 packages
CMake chooses a renderer from the target platform. Start in the checkout you want to build.

## Get the branch
~~~sh
git clone --branch main https://github.com/ElfariaKensington/LiquidGlassCPP.git glass-main
cd glass-main
~~~

## macOS
Use Apple C++ and Objective-C++ tools. The desktop target uses Metal and sets macOS 14 as the minimum. The demo script also accepts `--arch arm64` and `--arch x86_64`.

~~~sh
./build.sh --arch universal --bundle
~~~

## Windows
Use the Visual Studio desktop C++ tools. Select `-A ARM64` for an ARM64 build. The renderer uses Direct3D 11.

~~~powershell
cmake -S . -B build-win -G "Visual Studio 17 2022" -A x64 -DLG_BUILD_STARTER=ON
cmake --build build-win --config Release --target GlassStarter
.\build-win\Release\GlassStarter.exe
~~~

## Linux
These Debian package names cover the X11 and GLX build, text rendering, PNG decoding and GIO. Run the app in an X11 session.

~~~sh
sudo apt-get install build-essential cmake pkg-config libx11-dev libxext-dev libxi-dev libgl1-mesa-dev libglx-dev libfreetype-dev libfontconfig1-dev libpng-dev libglib2.0-dev
cmake -S . -B build-linux -DCMAKE_BUILD_TYPE=Release -DLG_BUILD_STARTER=ON
cmake --build build-linux --parallel 4 --target GlassStarter
./build-linux/GlassStarter
~~~

## Choose targets
| Option | Default | What you get |
| --- | --- | --- |
| `LG_BUILD_DEMO` | ON | `LiquidGlassDemo` showcase |
| `LG_BUILD_STARTER` | OFF | `GlassStarter` reading list |
| `LG_BUILD_TESTS` | OFF | CTest checks |

For the library alone disable the demo and build `--target LiquidGlass`.
@@Getting started|link|Link your own application|CMake integration|shaders target_link_libraries add_subdirectory vendor
Use one revision for the headers, library and shader. The renderer still needs its shader when the executable launches.

## Organize the project
Put the `main` checkout at `vendor/LiquidGlassCPP`. Place your `CMakeLists.txt` and the [quickstart](#main/start) `main.cpp` beside the `vendor` folder.

~~~cmake
cmake_minimum_required(VERSION 3.20)
project(Reader LANGUAGES CXX)
set(LG_BUILD_DEMO OFF CACHE BOOL "")
set(GLASS "${CMAKE_CURRENT_SOURCE_DIR}/vendor/LiquidGlassCPP")
add_subdirectory("${GLASS}" glass)
add_executable(Reader main.cpp)
target_link_libraries(Reader PRIVATE LiquidGlass)
target_compile_features(Reader PRIVATE cxx_std_20)

if(APPLE)
  set_target_properties(Reader PROPERTIES MACOSX_BUNDLE TRUE)
  set(shader "${GLASS}/src/shaders.metal")
  set_source_files_properties("${shader}" PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  target_sources(Reader PRIVATE "${shader}")
else()
  if(WIN32)
    set(shader "${GLASS}/src/shaders.hlsl")
  else()
    set(shader "${GLASS}/src/shaders.glsl")
  endif()
  add_custom_command(TARGET Reader POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
      "${shader}" "$<TARGET_FILE_DIR:Reader>/" VERBATIM)
endif()
~~~

## Build the executable
~~~sh
cmake -S . -B out -DCMAKE_BUILD_TYPE=Release
cmake --build out --config Release --target Reader
~~~

Launch `out/Reader.app` on macOS. With a multi-configuration generator look under `out/Release`. The library exports the include directory.

## Ship the shader
Package `shaders.metal` in Resources on macOS. On Windows place `shaders.hlsl` alongside the executable. Linux uses `shaders.glsl`. Test the copy you intend to distribute.
@@Getting started|controls|Choose a control|Control finder|component index elements widgets
Match the behavior to the right object. The desktop branch has five controls that GlassApp manages automatically and a larger set of independent components.

## Managed controls
| Goal | Create once |
| --- | --- |
| Run an action | `app.button(...)` or [GlassButton](#main/api-glassbutton) |
| Respond to contact without an action | [InteractiveGlass](#main/api-interactiveglass) |
| Toggle a preference | [Switch](#main/api-switch) |
| Adjust a number | [Slider](#main/api-slider) |
| Choose a label | [SegmentedControl](#main/api-segmentedcontrol) |
| Paint cached artwork or text | `app.layer(...)` |

## Independent components
Keep these in your host and [route events](#main/host) yourself. Passing them to `GlassApp::add` on `main` causes a compile-time error.

| Goal | Start here |
| --- | --- |
| Edit text or filter results | [Text fields](#main/fields) |
| Show commands or a current choice | [Menus](#main/menus) |
| Navigate documents | [Tabs & toolbars](#main/tabs) |
| Browse a table or tree | [Lists](#main/lists) |
| Confirm an action | [Alerts & sheets](#main/dialogs) |
| Select a calendar value | [DatePicker](#main/api-datepicker) |
| Draw a checkbox or radio | [Drawing functions](#main/functions) |

Press **/** to find a member like `onCommit`. Types ending in `Config` contain appearance and behavior settings.

