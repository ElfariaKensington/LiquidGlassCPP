# Build & dependencies

> **Branch:** `main` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/build) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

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
