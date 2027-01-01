# Which branch should I use?

> **Branch:** `web` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/branches) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Choose the branch that matches the place your controls will run. Each section in this manual uses its own branch’s source, examples and signatures.

## Where to start
| Target | Branch and first step | Build tools |
| --- | --- | --- |
| macOS, Windows or Linux desktop | [main · Open a window](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/start) | CMake and C++20 |
| iPhone, iPad or portable touch controls | [ios · Build a control](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/start) | Desktop CMake for a preview, Xcode for a device |
| HTML site or C++ canvas | [web · Add a script](./start.md) | WebGL 2 browser, Emscripten for rebuilding |

Use the branch selector above to keep your current topic when it exists in another edition. Search defaults to your current branch. Choose **All branches** to compare matching names across editions.

## Match the same task
| Task | Desktop C++ | Mobile C++ | HTML |
| --- | --- | --- | --- |
| Run a command | [GlassButton](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/buttons) | [Button](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/buttons) | [lg-button](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-button) |
| Respond to touch | [InteractiveGlass](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/api-interactiveglass) | [GlassEffectView](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/glass) | [lg-glass](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-glass) |
| Adjust a level | [Slider](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/values) | [Slider](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/values) | [lg-slider](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-slider) |
| Find a record | [SearchField](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/fields) | [SearchBar](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/search) | [lg-search](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-search) |
| Organize destinations | [Tabs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/tabs) | [TabBar](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/tabs) | [lg-tabs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-tabs) |
| Ask for confirmation | [Dialog](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/dialogs) | [Alert](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/dialogs) | [lg-alert](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-alert) |
| Present extra content | [ModalSheet](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/api-modalsheet) | [Sheet](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/sheets) | [lg-sheet](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-sheet) |

## Changes to check when porting
1. **Ownership**. The desktop `GlassApp::add` accepts five control types. Follow the [independent control guide](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/host) for the others. Mobile adds support for controls with different input and draw signatures. In HTML place tags inside a surface.
2. **Values**. For a slider on `main` use `setValue(0.5f)`. On `ios` and `web` the C++ value control also accepts `setValue(0.5f, false)` for an immediate update. HTML exposes `.value`.
3. **Coordinates**. Native controls use logical points. HTML controls use DOM rectangles from CSS. Recompute frames on layout changes and test at more than one scale.
4. **Rendering**. Keep shaders, headers and library from one revision. The web bundle handles the shaders. UIKit adapters require Objective-C++ and an iOS target.
5. **Events**. Test press, drag out, release, cancellation and keyboard focus. A rendered shape alone has no action handler. Check the event example in each branch.

## Read the reference
Search for a class, a header name, a method or a phrase. Use `Slider setValue` to find a method on a specific control. A reference page shows declarations from the selected branch and links back to related guides. Header line numbers refer to the snapshot listed on the page. Platform availability still depends on the backend you build.
