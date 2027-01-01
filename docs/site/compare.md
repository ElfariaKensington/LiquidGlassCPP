@@Getting started|branches|Which branch should I use?|Compare branches|port migration compare choose platform main ios web supported differences
Choose the branch that matches the place your controls will run. Each section in this manual uses its own branch’s source, examples and signatures.

## Where to start
| Target | Branch and first step | Build tools |
| --- | --- | --- |
| macOS, Windows or Linux desktop | [main · Open a window](#main/start) | CMake and C++20 |
| iPhone, iPad or portable touch controls | [ios · Build a control](#ios/start) | Desktop CMake for a preview, Xcode for a device |
| HTML site or C++ canvas | [web · Add a script](#web/start) | WebGL 2 browser, Emscripten for rebuilding |

Use the branch selector above to keep your current topic when it exists in another edition. Search defaults to your current branch. Choose **All branches** to compare matching names across editions.

## Match the same task
| Task | Desktop C++ | Mobile C++ | HTML |
| --- | --- | --- | --- |
| Run a command | [GlassButton](#main/buttons) | [Button](#ios/buttons) | [lg-button](#web/lg-button) |
| Respond to touch | [InteractiveGlass](#main/api-interactiveglass) | [GlassEffectView](#ios/glass) | [lg-glass](#web/lg-glass) |
| Adjust a level | [Slider](#main/values) | [Slider](#ios/values) | [lg-slider](#web/lg-slider) |
| Find a record | [SearchField](#main/fields) | [SearchBar](#ios/search) | [lg-search](#web/lg-search) |
| Organize destinations | [Tabs](#main/tabs) | [TabBar](#ios/tabs) | [lg-tabs](#web/lg-tabs) |
| Ask for confirmation | [Dialog](#main/dialogs) | [Alert](#ios/dialogs) | [lg-alert](#web/lg-alert) |
| Present extra content | [ModalSheet](#main/api-modalsheet) | [Sheet](#ios/sheets) | [lg-sheet](#web/lg-sheet) |

## Changes to check when porting
1. **Ownership**. The desktop `GlassApp::add` accepts five control types. Follow the [independent control guide](#main/host) for the others. Mobile adds support for controls with different input and draw signatures. In HTML place tags inside a surface.
2. **Values**. For a slider on `main` use `setValue(0.5f)`. On `ios` and `web` the C++ value control also accepts `setValue(0.5f, false)` for an immediate update. HTML exposes `.value`.
3. **Coordinates**. Native controls use logical points. HTML controls use DOM rectangles from CSS. Recompute frames on layout changes and test at more than one scale.
4. **Rendering**. Keep shaders, headers and library from one revision. The web bundle handles the shaders. UIKit adapters require Objective-C++ and an iOS target.
5. **Events**. Test press, drag out, release, cancellation and keyboard focus. A rendered shape alone has no action handler. Check the event example in each branch.

## Read the reference
Search for a class, a header name, a method or a phrase. Use `Slider setValue` to find a method on a specific control. A reference page shows declarations from the selected branch and links back to related guides. Header line numbers refer to the snapshot listed on the page. Platform availability still depends on the backend you build.
