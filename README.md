# LiquidGlassCPP

A native C++20 GPU-accelerated Liquid Glass UI library and interactive showcase featuring multi-layer SDF refraction, Dual-Kawase blur pyramids, chromatic LensKnob dispersion, configurable HDR/EDR pointer-following shine, smooth spring physics, and native frameless window chrome across **macOS**, **Windows**, and **Linux**.

## Backends

| Platform | Architectures | GPU Backend | Typography & Icons | Window Chrome |
| --- | --- | --- | --- | --- |
| **macOS 14+** | `arm64`, `x86_64`, `universal` | Metal (`RGBA16Float` Extended sRGB / EDR) | CoreText + SF Symbols | Frameless full-size content view + traffic lights |
| **Windows 10/11** | `x64`, `arm64` | Direct3D 11 (`R16G16B16A16_FLOAT` + scRGB HDR) | DirectWrite + analytic vector SF icons | Frameless rounded DWM window + traffic lights |
| **Linux** | `x86_64`, `arm64` | OpenGL 3.3 Core (`GL_RGBA16F`) | FreeType + Fontconfig + analytic vector SF icons | Frameless X11 window + traffic lights |

## Library Highlights

- **Multi-layer Liquid Glass Optics:** Automatic depth-layer splitting so overlapping glass surfaces refract strictly one layer underneath (`Regular`, `Clear`, `Tinted`, `Menu`, `Dock`, `ControlPill`, `LensKnob`).
- **8-Shape SDF Liquid Morphing:** Smooth-min (`smin`) meniscus bridging via `lg::drawMorphContainer`.
- **Configurable HDR / EDR Touch Shine:** Independently enable/disable or tune hover shine, mouse-down touch shine, and maximum EDR headroom globally (`lg::ElementContext`, `lg::AppCustomization`) or per surface (`lg::GlassStyleOverride`).
- **Full Native Controls:** Switches and sliders with default liquid-gel drag wobble, calibrated LiftLayer toolbar segmented control, toolbar Liquid Glass Search Bar, frosted Liquid Glass Text Field with `lg::TextEditState` (word/line navigation, selection, clipboard Cut/Copy/Paste, Undo/Redo, click/drag/double/triple-click), over-button Glass Menus, bouncy SDF-beak Popovers, and a deeply customizable Docked/Floating Sidebar (`lg::SidebarConfig`) with an animated sidebar-owned hide/show toggle button.

## Building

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
sudo apt-get install -y build-essential cmake pkg-config libx11-dev libgl1-mesa-dev libfreetype-dev libfontconfig1-dev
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
