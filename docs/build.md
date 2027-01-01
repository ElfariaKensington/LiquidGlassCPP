# Build for iPhone and iPad

> **Branch:** `ios` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/build) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

The repository targets iOS 27.0. Its UIKit inventory uses the 27.2 SDK. Check the toolchain selected for this project before creating a new build directory.

## Generate an Xcode project
~~~sh
git clone --branch ios https://github.com/ElfariaKensington/LiquidGlassCPP.git glass-ios
cd glass-ios
cmake -S . -B build-ios -G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_DEPLOYMENT_TARGET=27.0 -DLG_BUILD_TESTS=ON
open build-ios/LiquidGlassCPP.xcodeproj
~~~

Choose the **GlassPhone** scheme, select an installed simulator and run. A physical device needs a unique bundle identifier and a signing team configured in your own project.

## Build from the command line
~~~sh
cmake --build build-ios --config Release --target GlassPhone GlassControls ios_native -- -sdk iphonesimulator
~~~

| Target | Inspect |
| --- | --- |
| `GlassPhone` | Adaptive phone and tablet gallery |
| `GlassControls` | Compact controls, glass transitions and keyboard search |
| `MusicDemo` | Offline sample with artwork, a tab bar and a mini player |
| `ios_native` | Objective-C++ compile checks, enabled with tests |

## Package a new app
Follow the `lg_ios_application` helper in the root `CMakeLists.txt`. Link `LiquidGlass`, configure an application bundle, adapt `examples/ios/Info.plist` and copy `src/shaders.metal` into Resources as data. Keep a distinct bundle ID. The library reads its shader at startup.
