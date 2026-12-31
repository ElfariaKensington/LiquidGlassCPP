# iOS and iPadOS 27

[GlassPhone](examples/ios/main.cpp) is an interactive C++20 gallery with a phone tab bar, an iPad sidebar, a search tab, navigation menus, live adjustments, a details sheet, a color palette popover and a reset alert. The landscape artwork is generated locally. It works offline.

There are two ways to use the controls.

* Include [glass_app.hpp](src/glass_app.hpp) for `lg::ios` controls on any supported backend. They use the library’s existing draw lists, event routing, materials and animation system. No Swift runtime is required.
* Include [ios_native.hpp](src/ios_native.hpp) in Objective-C++ for real UIKit objects. UIKit controls rendering, platform accessibility and system behavior. Use this path for exact system behavior, a custom UIKit hierarchy or properties that have no portable counterpart.

The API inventory uses the public **27.2 SDK**. The CMake app targets **iOS 27.0**. Newer UIKit calls are guarded for compile-time and runtime availability. The portable models expose their options on every backend. Apple introduced the [custom Liquid Glass materials](https://developer.apple.com/documentation/swiftui/applying-liquid-glass-to-custom-views) in the previous generation. iOS 27 builds on them with [placement, minimization, overflow and menu changes](https://developer.apple.com/videos/play/wwdc2026/278/). The desktop and iOS controls share the optical renderer and several input models. They differ in layout, touch handling, system integration and available attributes.

## Music demo

[MusicDemo](examples/ios/music/README.md) is an offline Apple Music interface study. Build the `MusicDemo` target for the phone UI with a glass tab bar and mini player.

## Building

Use Xcode 27.2 or newer for the full SDK surface. Select the development tools and install a matching iOS Simulator runtime in Xcode. From the repository root, generate a project with an iOS deployment target.

```sh
cmake -S . -B build-ios -G Xcode -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_DEPLOYMENT_TARGET=27.0 -DLG_BUILD_TESTS=ON
cmake --build build-ios --config Release --target MusicDemo GlassPhone ios_native -- -sdk iphonesimulator
open build-ios/LiquidGlassCPP.xcodeproj
```

Choose the `GlassPhone` scheme and an iPhone or iPad simulator, then run. Select an appropriate signing team and bundle identifier before deploying to a physical device. `ios_native` compiles the [Objective-C++ usage checks](tests/ios_native.mm). When tests are enabled, add `--native-check` to the GlassPhone scheme’s launch arguments to run these checks as the first scene becomes active. Look for `LiquidGlassCPP native checks passed` in the Xcode console. Failure stops the test launch. This exercises the bundled Metal source, UIKit constructors and callbacks, menu metadata, tab and toolbar placement, sheet ordering and both kinds of alerts. For the library alone, build the `LiquidGlass` target. `LG_BUILD_DEMO=OFF` skips the standard iOS example.

To inspect the same controls on a desktop, use the normal host toolchain. The following example assumes a single-configuration CMake generator.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DLG_BUILD_TESTS=ON -DLG_BUILD_STARTER=ON -DLG_BUILD_IOS_EXAMPLE=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
./build/GlassPhone --capture ./captures
./build/GlassPhone
```

The capture command exercises taps, drag feedback, keyboard search, menus, alerts, anchored popovers, safe areas, compact layouts and tablet sidebars. It renders to PNG with the desktop backend. Use an actual iOS device or simulator to check UIKit event delivery, the software keyboard, system materials and VoiceOver. For multi-configuration generators the executable is usually under `Release`.

### Glass Controls demo

Build the `GlassControls` target with the same project and SDK as `GlassPhone`. Run `./build/GlassControls` on macOS, or use `./build/GlassControls --capture ./captures` for the portable interaction checks. Press and drag **Bold Text** through its midpoint and back. The thumb follows the drag while the track keeps its previous colour until the thumb nears an end. Drag from **Keypad** toward **Places** to inspect the moving ink and refraction. Releasing commits the selection. Escape cancels the gesture.

`GlassStyleOverride::lensContentScale` sets the apparent size of content seen through a raised crystal lens. Tab and sidebar selections, switch and slider thumbs and segmented selections use a default scale of 0.89. Buttons, search fields and toolbar backgrounds keep a single glass surface when pressed or dragged. The keypad clear button measures 44 × 44 points. Long bars keep the spacing of labels along their length. An explicit value of 1 keeps the interior at actual size while the bevel still bends the edges. During a drag, the HDR highlight follows the pointer along the moving glass edge, even outside the hit area. Releasing outside the button cancels the action. On **Tint**, the endpoint symbol grows at each limit. Pulling past the limit stretches and thins the painted track without changing the value range or hit area. Rebuild the library and bundle the matching shaders together, since the GPU command layout includes the scale.

In the compact demo, hold the magnifier, drag past its edge and release to cancel. Tap to collapse the tab strip and open the editable field. Slide along the field to move the highlight, or drag the close button away and let go to keep the query. The brightness pulse uses extended sRGB and respects the display’s available headroom. The PNG captures are SDR.

The macOS demo uses the physical keyboard by default. Launch with `--preview-keyboard` to show clickable keys and three local place suggestions in the compact layout. The microphone, globe and list icons are illustrative. No audio is recorded. The iOS build uses the system keyboard. Reduce Motion skips the opening sequence.

## First control

Register controls once, lay them out in logical points and invalidate any other parts affected by an action. This standalone application changes the button’s title and glass tint on each tap.

```cpp
#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    auto& save = app.add<lg::ios::Button>();
    save.configuration = lg::ios::ButtonConfiguration::prominentGlass();
    save.configuration.title = "Save";
    save.configuration.image = "sf:bookmark";
    bool saved = false;
    save.config.onClick = [&] {
        saved = !saved;
        save.configuration.title = saved ? "Saved" : "Save";
        save.configuration.image = saved ? "sf:bookmark.fill" : "sf:bookmark";
        save.configuration.baseBackgroundColor = lg::Vec4::hex(saved ? 0x168460 : 0x007aff);
        app.invalidate(save);
    };
    app.layout = [&](float width, float height) {
        float w = std::min(220.f, std::max(0.f, width - 32));
        save.frame = {(width - w) / 2, height - app.safeArea.bottom - 72, w, 52};
    };
    return lg::runPlatformApp(app);
}
```

For a standalone iOS app, link `LiquidGlass`, include [the scene manifest](examples/ios/Info.plist) and copy the matching `src/shaders.metal` as **source data** in the application bundle. The CMake function `lg_ios_application` demonstrates this setup. The supplied host creates one scene, a root view controller and a `CAMetalLayer`. Desktop title bars, traffic lights, desktop dialogs and independent desktop windows do not apply on iOS.

## Swift and UIKit reference

Generate an offline, searchable index in a local directory.

```sh
python3 tools/swift_reference.py ../iOS-API.html --platform ios
```

The default path uses active-platform Swift symbol graphs, including Swift-imported UIKit declarations. `--graphs directory --version 27.2` reads graphs you already exported. Pass `--sdk-path` as well to include native Objective-C++ adapters in the C++ index when working from saved graphs.

If the active Swift compiler is older than the installed SDK, point the generator at its public device SDK. The fallback uses printed Swift interfaces and Clang’s UIKit header inventory.

```sh
python3 tools/swift_reference.py ../iOS-API.html --platform ios --interfaces --sdk-path "$(xcrun --sdk iphoneos --show-sdk-path)"
```

Search by declaration, parameter name, module, control family or owner. For example, enter `ios::Button` with **Inherited** on to see the shared `GlassButton` operations. Try `UIGlassEffect`, `GlassEffectTransition`, `UISlider.TrackConfiguration` or `toolbarMinimization`. The [iOS mappings](tools/ios_links.json) augment the desktop mappings. They identify related C++ entry points, sometimes for only part of a capability. **Unmapped SDK only** includes unrelated framework declarations too.

The fallback preserves Objective-C spellings separately and can list conditional alternatives. Only the matching Swift toolchain resolves conditional compilation, imported names, protocol synthesis and active availability. The generator does not distribute Apple SDK files. Regenerate the index for the SDK you ship against.

## Portable glass and controls

The names below use `lg::ios` unless explicitly qualified. [The SDK index](#swift-and-uikit-reference) includes the public members, nested enums, overloads, inheritance and source header for the C++ side.

| SwiftUI or UIKit concept | C++ entry point and behavior |
| --- | --- |
| `Glass` and `glassEffect(_:in:)` | `Glass::regular()`, `clear()` and `identity()` return values. `tint(optionalColor)` and `interactive(bool)` return modified copies. `glassEffect(context, list, frame, material, shape, content)` paints once. `GlassEffectView` retains a gesture and drives press, drag and return physics. |
| `DefaultGlassEffectShape` | `GlassShape::capsule()` is the default. `circle()` uses the inscribed square. `rect(radius)` and `concentric(outerRadius, inset, minimum)` use rounded rectangles. `path`, `radius` and `sizeThatFits` expose geometry. |
| `GlassEffectContainer` | Each instance scopes item IDs. `spacing` controls the gap over which nearby surfaces merge. `unionId` combines equal-material, equal-shape members into one enclosing surface. `transition` accepts `MatchedGeometry`, `Materialize` or `Identity`. Use stable IDs across reordering. Unnamed items follow their index. |
| Button styles and configurations | `GlassButtonStyle` and `GlassProminentButtonStyle` offer `apply` and `makeBody`. `ButtonConfiguration` has `glass`, `clearGlass`, `prominentGlass` and `prominentClearGlass` factories. `Button` retains the base `lg::GlassButton` behavior and `config.onClick`. |
| Toggles and value controls | Set `showsFocusRing = true` to opt into a keyboard outline on these controls. `Switch` has `setOn`, `isOn`, sliding style, images and on/off labels. `Slider` supports enabled ranges, a neutral point, irregular ticks with titles and images, snapping, endpoint artwork, RTL, vertical and thumbless layouts. `SegmentedControl` supports per-item images, actions, widths, offsets, tags, disabling, insertion, removal and empty selection (`-1`). `TabsPickerStyle` exposes [tab semantics with segmented visuals](https://developer.apple.com/documentation/swiftui/tabspickerstyle). |
| Page indicators | The automatic capsule fades and scales with the press spring. The keyboard focus ring is off by default. Set `showsFocusRing = true` to opt in. `PageControl` supports discrete steps, continuous scrubbing, direction, per-page indicator overrides, single-page hiding and background styles. `PageControlProgress` supports manual progress or a timer with per-page durations, pause, resume, veto and restart. |
| Menus | `Menu` is a touch-sized `lg::ContextMenu`. Use `present(context)`, `present(context, true)` for an anchored popover, or attach `button.menu` and set `button.configuration.showsMenuAsPrimaryAction`. Rows support submenus, selection, destructive actions, image visibility, selected images, highlight callbacks and keeping the menu open. |
| Search | `SearchBar` extends `lg::SearchField`. Its cancel button stays visible when keyboard focus moves. Use `searchActive()` to check the session and `cancelSearch()` to end it. It supports integrated, centered, stacked and minimized layouts, a prompt, scope buttons, bookmark, results and cancel actions. Use `app.requestFocus(search)` from the tab bar’s `onSearch` callback. |
| Navigation and toolbars | `Toolbar` and `NavigationBar` accept `BarButtonItem` values with identifiers, groups, custom content, fixed or flexible spaces, badges, shared glass, selection, validation, menus and priorities. `layout()` returns the visible slots, group frames, title frames and overflow. |
| Tabs and sidebar | A regular bottom bar uses medium blur and preserves the local backdrop saturation. Explicit optical overrides still apply. `TabBar` owns a set of `Tab` values. Configure preferred placement, compact identifiers, a prominent or search role, sidebar header, footer and bottom bar, and an expanded or inline `TabAccessory`. `layout().find(id)` returns a pointer into that layout value. Keep the layout alive while reading the pointer. |
| Scrolling | `BarMinimization` tracks absolute scroll offsets and exposes safe-area and restoration policies. `ScrollEdgeEffect` supports all four edges with automatic, hard or soft styles. `BackgroundExtensionEffect` mirrors and blurs the GPU backdrop beyond its content rectangle. Draw backdrop artwork first. |
| Presentations | `Sheet` supports custom, fraction, height, medium and large detents, per-detent glass, drag and scroll interaction, dismissal policies, safe areas, preferred placement and sizing. `Popover` uses an anchor and a directional arrow. `FullScreenCover` fills the presentation area. `Alert` and `ConfirmationDialog` use `lg::AlertOptions` and return `lg::AlertResult`, with optional secure text entry and accessible touch-sized actions. For an anchored confirmation, set `anchored = true` and keep `frame` aligned with the source control. The popover omits the Cancel row when another action is present. Tapping outside or pressing Escape returns the cancellation result. Centered alerts align the title and message to the leading edge and mirror the text and actions in right-to-left layouts. Dragging an action stretches its glass and label and pulls the parent alert. Sheet and popover content also moves its panel while retaining input. The press highlight follows the pointer along the edge until release. Releasing outside its original frame cancels the action. |

### Grouped material

A container paints surfaces before content. Duplicate explicit IDs reject the update. A removed item can finish its visual transition without calling into removed content. A GPU command holds up to eight shapes. Additional shapes are drawn in further batches. Shapes in separate batches or with different materials cannot form a shared optical bridge.

```cpp
#include "glass_app.hpp"

struct Cluster {
    lg::ios::GlassEffectContainer group{14};
    bool update(bool expanded, bool reducedMotion) {
        using namespace lg::ios;
        auto material = Glass::regular().tint(lg::Vec4::hex(0x66ccff, .18f));
        return group.update({
            {.id="main", .frame={20, 20, 48, 48}, .glass=material},
            {.id="part", .frame={expanded ? 92.f : 74.f, 20, 48, 48}, .glass=material}
        }, {.duration=.28f}, reducedMotion);
    }
    void paint(const lg::ElementContext& context, lg::DrawList& list) const {
        group.draw(context, list);
    }
};
```

Keep the cluster alive, call `update` when the model changes and call `group.tick(seconds, reducedMotion)` while `group.needsAnimation()` is true. In `GlassApp` use a retained layer, invalidate it on each change and schedule the changing frames with `app.animate`. Container entries accept `ControlState` supplied by the caller. For an independently interactive surface use `app.add<lg::ios::GlassEffectView>()` and set `material = Glass::regular().interactive()`. A passive or identity material passes pointer input through.

### Configuration, events and layout

* `Button.configuration` holds the title and subtitle, alignment, symbol, image placement and reservation, text transforms, foreground and background colors, content insets, line breaking, indicator, activity indicator, size and corner style. `setDefaultContentInsets()` removes a custom inset. `configurationUpdateHandler` resolves state-dependent attributes. Keep it free of side effects because it can run when deciding whether to animate. A custom `drawLabel` takes over label drawing. `Button.role` supports normal, primary, cancel, destructive, confirm and close actions. The last two have default symbols for an empty label. Set `configuration.symbolContentTransition` to replace an SF Symbol. Portable replacement uses a whole-symbol transition and honors Reduce Motion. UIKit can match shared symbol layers with `SymbolContentTransition::MagicReplace`.
* Use the inherited `config` for metrics, control colors and shared action hooks. `setValue` is a silent assignment. The optional animation argument affects a single assignment. `onChange` reports changes, `onCommit` accepts edits and `onEditingChanged` brackets touch edits. Validate a segment index before changing it. The selected segment can move when a preceding item is removed.
* Set `frame` and `safeArea` in points. `app.safeArea` uses top, leading, bottom and trailing. Set the direction on bars and configurations that should mirror. On iPad set `tabs.setSidebarAvailable(true)` when the app has room for a sidebar, then set `preferredPlacement`. The sample uses the available width rather than a device name.
* `setTabs` and `performBatchUpdates` preserve selection by ID. IDs must be unique and nonempty. `setValue` changes selection silently. `select` checks `shouldSelect` and dispatches the action. An explicit `prominentTabIdentifier` takes precedence over a prominent role, followed by the search tab. A hidden or ineligible tab cannot receive a tap. Call `setBottomAccessory` with an empty optional to remove the accessory. Its callbacks are released immediately.
* `ToolbarItemVisibilityPriority::low()`, `standard()`, `high()`, `higher()` and `lower()` determine what fits. A named group overflows together. Use `TopBarPinnedTrailing` for the retained action and `Overflow` for a menu-only item. Vertical side bars support `axisBehavior` and `verticalCompressionBehavior`. UIKit gained the vertical settings in 27.1 and `titleAlignment` in 27.2. Use `overrideUserInterfaceStyle` to override a bar’s theme. The standalone host accepts `app.window.statusBarColorScheme` and `statusBarHidden`. [Apple describes the status-bar option in the iOS 27 release notes](https://developer.apple.com/documentation/ios-ipados-release-notes/ios-ipados-27-release-notes).
* Feed the current scroll view to `bar.observeScroll(view)` when its offset changes and invalidate the affected bars. Use `bar.minimization.safeAreaInset(expanded, minimized)` when computing the content inset. `BottomAccessoryPlacement` tells the accessory painter whether to use its inline layout. The [SwiftUI design guide](https://developer.apple.com/wwdc26/guides/swiftui/) covers related system behaviors.
* Add a standalone `Menu`, attach one to a `Button` or supply items for toolbar overflow. `MenuOrder::Priority` puts the first command near the trigger when a menu opens above it. `Fixed` preserves model order. The UIKit bridge also carries identifiers, preview badge count, secondary items, palette and inline options, preferred element size and title-line limits. `style.allowsTypeSelect` controls keyboard matching.
* An open menu, alert or modal sheet receives input before controls beneath it. The presenting control owns menu routing. Keep a sheet’s content and its hit testing in the same coordinates. Route content input through `onContentInput`. `presentationStyle`, `horizontalAdaptation` and `verticalAdaptation` determine how a popover adapts. Use `sourceView` as the anchor rectangle. `arrowEdge` denotes the edge of the presented surface. It flips when space is insufficient. `sizing` accepts `Automatic`, `Fitted`, `Form` and `Page`. Fitted sizing takes `preferredContentSize` from the host. See [PresentationSizing](https://developer.apple.com/documentation/SwiftUI/PresentationSizing).
* On direct model edits, call `app.invalidate(control)`. Hide inactive slots with `app.setVisible`. `app.accessibility` can supply semantic nodes with stable IDs, labels, frames and actions. Populate just the active modal’s nodes while it is open. The example maps accessibility actions to the same selection, press and editing code as touch. The host redacts secure values.

## UIKit integration

`lg::ios::makeView` is the entry point for an existing UIKit app. Compile the host as Objective-C++ with ARC. Set the returned view’s frame or use Auto Layout. It owns the C++ app, so keep any controllers captured by long-lived callbacks weak. Use one app object per view.

```objective-c++
#import <UIKit/UIKit.h>
#include "glass_app.hpp"
#include "platform_ios.hpp"
#include "ios_native.hpp"

UIView* makePanel() {
    auto app = std::make_shared<lg::GlassApp>();
    auto root = lg::ios::makeView(app);
    if (!root) return nil;
    auto config = lg::ios::ButtonConfiguration::prominentClearGlass();
    config.title = "Continue";
    auto button = lg::ios::native::button(config, [] { NSLog(@"Continue"); });
    button.frame = CGRectMake(16, 64, 164, 52);
    [root addSubview:button];
    return root;
}
```

The `LiquidGlassMetal` Swift package includes the Metal renderer, shader resource, UIKit host and Objective-C++ adapters on iOS. Link this product to an Objective-C++ target and ship its resource bundle. In Swift code expose the Objective-C++ host through a small Objective-C interface. The portable API is written in C++20. It does not import arbitrary SwiftUI view builders.

### Native conversions

The functions in `lg::ios::native` produce native snapshots. Keep the returned objects, update them using UIKit or apply another configuration. Mutating a C++ model later does not live-update an already created native object. C++ callbacks are copied and may outlive the source model. A native option that has no portable equivalent can be set directly on the UIKit result.

Pass a full `Button` to `native::button` to copy its frame, selection behavior, role, menu, action and configuration update handler. The configuration-only overload accepts an optional click action. Native value controls call `onChange` for UIKit value changes and `onCommit` on release after a change. Cancellation ends an edit without committing. A keyboard or accessibility change outside touch tracking commits immediately.

For native sheets with custom detents, provide the viewport with `Sheet::setViewport` or `frame` before conversion when the presentation container has no bounds yet. `orderedDetents()` arranges heights for UIKit while retaining temporarily inactive detents. With no geometry it preserves custom order and puts `large` last. Set the selected identifier before or after giving the model its frame.

| Function | Native result or destination |
| --- | --- |
| `glassEffect`, `glassView`, `glassContainer`, `backgroundExtensionView` | `UIGlassEffect`, `UIVisualEffectView` with a material or container effect, and `UIBackgroundExtensionView`. Add child views to `contentView`. Identity maps to a nil effect. |
| `buttonConfiguration`, `button`, `slider`, `toggle`, `segmentedControl`, `pageControl`, `pageProgress` | UIKit button configurations and controls, including per-page progress. Use the returned objects for UIKit attributed strings, custom images, delegates and UIKit-specific actions. |
| `menu`, `contextMenu`, `badge` and `barButtonItem` | Native menus, context menu configurations, badges and bar button items. The menu converter retains action and highlight handlers. |
| `tab`, `setBottomAccessory` and `configure` | Build native tabs with controller providers. Assign `controller.tabs` before applying a tab bar model. Supply real UIKit views and content configurations for native accessories and sidebar slots. |
| `configure` and `trackEdge` | Apply models to `UIToolbar`, `UINavigationItem`, `UISearchBar`, `UISearchController`, `UIScrollView` and presentation controllers. Pass a container, scroll view and physical edge to `trackEdge`. |
| `alertController`, `detent` and `configurePresentation` | Create an alert, map detents, or prepare a view controller before presenting. Provide a source view for an iPad action sheet or popover. `alertController` returns nil for invalid action IDs, multiple cancel actions, unsupported accessories, suppression rows or an action-sheet prompt. |

## Boundaries and verification

* Swift declarations describe public behavior. The portable shaders approximate Apple’s appearance. The renderer supports capsules, circles, rounded rectangles, grouped surfaces and directional popover tips. Use UIKit for custom masks, system transitions, dynamic typography and other system-managed rendering. Symbol availability on Windows and Linux depends on the library’s vector icon set.
* The standalone host routes one active touch, pointer hover, committed UTF-8 input through `UIKeyInput`, editing keys, safe-area changes and reduced motion. For marked text composition, dictation UI, custom input methods or native selection handles, embed a UIKit field. Custom draw-list content needs semantic labels and actions. Native UIKit subviews supply their own accessibility.
* The visibility, minimization, fitted sizing and adaptive layout algorithms are explicit C++ policies. The host supplies screen size, layout direction, scroll state, safe areas and content sizes. SwiftUI environment propagation, arbitrary shape paths, automatic view identity and native delegate lifecycles have no direct representation in a draw list.
* Run [ios_controls](tests/ios_controls.cpp), [ios_bars](tests/ios_bars.cpp) and [ios_presentation](tests/ios_presentation.cpp) alongside the desktop tests. Check a device at rest and during presses, rotation and scrolling. A settled `GlassApp` returns a negative `frameDelay()`. A caret or timer may request a positive deadline and an active spring requests the next frame.
