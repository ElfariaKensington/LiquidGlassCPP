@@Getting started|start|Your first iOS control|Quickstart|phone iPad simulator mobile setup
Build a button that changes its label when tapped. The portable controls run on a desktop for quick iteration and on iOS through the platform host.

## Pick a path
| You want… | Use |
| --- | --- |
| One C++ screen on a phone and desktop | `lg::GlassApp` with `lg::ios` controls |
| A C++ surface inside a UIKit hierarchy | [makeView](#ios/uikit) from Objective-C++ |
| Actual system controls managed by UIKit | [Native adapters](#ios/native) |
| Touch-style controls on an HTML page | [Web quickstart](#web/start) |

## Run the gallery
From an `ios` checkout, use a desktop toolchain for the fastest first run. Use the [iOS build guide](#ios/build) for Simulator or device builds.

~~~sh
cmake -S . -B ios-preview -DCMAKE_BUILD_TYPE=Release -DLG_BUILD_IOS_EXAMPLE=ON
cmake --build ios-preview --config Release --target GlassPhone
./ios-preview/GlassPhone
~~~

The last command assumes a single-configuration Unix build. The gallery contains tabs, a search bar, menus, a popover, a sheet and an alert.

## Create a working button
Use this as your application entry point. The button stays above the bottom safe area as the viewport changes.

~~~entry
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
Edit `configuration` for presentation and `config.onClick` for the action. Register once, then change frames in `layout`. Read [safe areas](#ios/layout) for landscape, [buttons](#ios/buttons) for menus or [the API index](#ios/api) for all types.
@@Getting started|build|Build for iPhone and iPad|Xcode & Simulator|SDK iOS deployment target GlassPhone GlassControls MusicDemo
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
@@Getting started|controls|Find a mobile component|Control finder|elements widgets types
Use `lg::ios::` for the portable mobile family. Shared primitives such as `Rect`, `Vec4`, `AlertOptions` and `GlassApp` live in `lg::`.

## Pick by intent
| Task | Guide |
| --- | --- |
| A tappable symbol, title or menu | [Button](#ios/buttons) |
| Touch feedback across a card | [GlassEffectView](#ios/glass) |
| Merge neighboring shapes | [GlassEffectContainer](#ios/groups) |
| A toggle, range or segmented choice | [Value controls](#ios/values) |
| Move through a carousel | [PageControl](#ios/pages) |
| Change sections on phone and tablet | [TabBar](#ios/tabs) |
| Place commands at the top or bottom | [Navigation & toolbar](#ios/bars) |
| Search and clear a query | [SearchBar](#ios/search) |
| Present details without leaving a page | [Sheet & popover](#ios/sheets) |
| Ask for a decision | [Alert & confirmation](#ios/dialogs) |

## Follow inherited members
A mobile button inherits its action from `lg::GlassButton`. A switch inherits value callbacks. Open the type in the [API browser](#ios/api) to find its declared and inherited members.

## Choose a host
Use the portable family for a shared C++ draw list. Use [UIKit](#ios/uikit) for a real native view hierarchy and system-managed interactions. Available bridge functions are indexed separately.
@@Building screens|layout|Safe areas & layout direction|Safe areas & layout|RTL inset rotation tablet keyboard
A control frame uses logical points. Recalculate it on each layout pass with the current safe area.

## Keep content inside the edges
~~~app
auto& top = app.add<lg::ios::NavigationBar>();
top.title = "Library";
auto& field = app.add<lg::ios::SearchBar>();
field.placeholder = "Search titles";
app.layout = [&](float w, float h) {
    const auto s = app.safeArea;
    const float x = (app.rightToLeft ? s.trailing : s.leading) + 16;
    const float width = std::max(0.f, w - s.leading - s.trailing - 32);
    top.frame = {x, s.top + 4, width, 52};
    field.frame = {x, top.frame.bottom() + 8, width, 44};
    app.setVisible(field, field.frame.bottom() < h - s.bottom);
};
~~~

## Mirror once
For leading and trailing content, derive the direction from `app.rightToLeft`. A physical left inset stays on the physical left. Let the control handle its own ordering.

~~~app
auto& bar = app.add<lg::ios::Toolbar>();
app.layout = [&](float w, float h) {
    bar.direction = app.rightToLeft
        ? lg::ios::LayoutDirection::RightToLeft
        : lg::ios::LayoutDirection::LeftToRight;
    bar.frame = {16, h - app.safeArea.bottom - 64, w - 32, 48};
};
~~~

## Test the extremes
Rotate the device, open the keyboard, test a narrow split view and try a right-to-left language. Check hit targets as well as visible shapes. Keep the full viewport for presentations that manage their own safe area.
@@Building screens|buttons|Buttons & action menus|Buttons & menus|ButtonConfiguration icon symbol prominent MorphingMenu
Start with a configuration preset. Keep actions on the button and appearance in its configuration.

## Add a symbol
~~~app
auto& share = app.add<lg::ios::Button>({24, 88, 190, 52});
share.configuration = lg::ios::ButtonConfiguration::glass();
share.configuration.title = "Share";
share.configuration.image = "sf:square.and.arrow.up";
share.configuration.imagePadding = 8;
share.config.onClick = [&] { app.setWindowTitle("Share requested"); };
~~~

For a primary action try `prominentGlass()`. Check a long title and a missing icon. Provide an accessible name for icon-only actions.

## Attach a menu to a bar item
~~~app
auto& bar = app.add<lg::ios::NavigationBar>({16, 72, 332, 52});
bar.title = "Library";
bar.setItems({
    {.id="options", .image="sf:ellipsis",
     .menu={{.label="Light", .action=[&] { app.setDarkMode(false); }},
            {.label="Dark", .action=[&] { app.setDarkMode(true); }}}}
});
~~~

The presenter owns menu input. Keep item IDs stable when updating the bar. For an independent menu see [Menu](#ios/api-ios-menu) and [MorphingMenu](#ios/api-ios-morphingmenu).
@@Building screens|glass|Glass materials & shapes|Materials & shapes|GlassEffectView tint capsule rectangle interactive feedback
Glass is a value. Keep a base material and make variants for specific surfaces.

## Add contact feedback
~~~app
app.backdrop = lg::BackdropStyle::TahoeMesh;
auto& card = app.add<lg::ios::GlassEffectView>({24, 92, 272, 116});
card.material = lg::ios::Glass::regular()
    .tint(lg::Vec4::hex(0x45aadd, .12f)).interactive();
card.shape = lg::ios::GlassShape::rect(24);
app.add<lg::ios::Switch>({198, 136, 64, 28});
~~~

Register the switch last so it receives the gesture inside its own hit area. Drag the remaining padding to test the surface.

## Choose a shape
| Factory | Result |
| --- | --- |
| `capsule()` | Fully rounded ends |
| `circle()` | Circle inscribed in the frame |
| `rect(radius)` | Rounded rectangle |

Use `Glass::regular()` for a softened backdrop, `clear()` for a more transparent view or `identity()` to remove the material. A passive or identity surface lets input pass through.
@@Building screens|groups|Group and animate glass|Grouped glass|GlassEffectContainer unionId spacing animation identity
A group owns a set of material shapes. Give each a persistent ID so that movements can animate between layouts.

## Define two items
~~~cpp
using namespace lg::ios;
GlassEffectContainer group{14};
auto material = Glass::regular().tint(lg::Vec4::hex(0x66ccff, .18f));
group.update({
    {.id="left", .frame={20, 20, 48, 48}, .glass=material},
    {.id="right", .frame={74, 20, 48, 48}, .glass=material}
});
~~~

## Change the distance
Call `update` with the same IDs and new frames. Supply a playback duration such as `{.duration=.28f}` and the current reduced-motion preference. Duplicate explicit IDs reject an update. Use `spacing` to control proximity and `unionId` for a deliberate union of compatible material.

## Drive the animation
Keep the group alive. In a retained layer call `group.draw(context, list)`. Invalidate the layer on changes and use `app.animate` to tick while `group.needsAnimation()` is true. Group items consume supplied control state. Use [GlassEffectView](#ios/glass) if the surface needs independent hit testing.
@@Controls|values|Switches, sliders & segments|Value controls|Switch Slider SegmentedControl crystalTracking change commit
The iOS wrappers provide touch metrics, press lift and animated return. Initialize once to avoid resetting an active drag.

## Wire a preference
~~~app
auto& enabled = app.add<lg::ios::Switch>({24, 92, 64, 28});
auto& gain = app.add<lg::ios::Slider>({24, 152, 266, 44});
enabled.setOn(true, false);
gain.setRange(0, 100, 5);
gain.setValue(50, false);
enabled.onCommit = [&](bool on) {
    gain.setEnabled(on);
    app.invalidate(gain);
};
~~~

`setOn(value, animated)` is the mobile convenience method. Read `isOn()` for its current state. Use `onChange` for previews and `onCommit` for the value you intend to save.

## Pick a segment
~~~app
auto& group = app.add<lg::ios::SegmentedControl>({20, 94, 304, 38});
group.labels = {"Day", "Week", "Month"};
group.setValue(1, false);
group.onCommit = [&](int i) { app.setWindowTitle(group.labels.at(i)); };
~~~

## Touch and keyboard
Dragging can preview a different selection before commit. Test cancellation and reduced motion. These mobile controls opt out of the focus ring by default. Enable `showsFocusRing` where a keyboard outline is useful.
@@Controls|pages|Page indicators|Page control|PageControl dots pill capsule carousel
Use a page control to select a position within a set of related views. Let the library animate the capsule.

## Connect four pages
~~~app
auto& dots = app.add<lg::ios::PageControl>({28, 92, 94, 32});
dots.numberOfPages = 4;
dots.setCurrentPage(0);
dots.onChange = [&](int page) {
    app.setWindowTitle("Page " + std::to_string(page + 1));
};
~~~

## Synchronize with a swipe
When the content changes through another gesture, call `setCurrentPage(index)`, then `app.invalidate(dots)`. Indices start at zero. Use `sizeForNumberOfPages` to compute a fitting frame. Set `hidesForSinglePage` when a single dot adds no value.

## Avoid double animation
Keep one instance. The automatic background scales and fades during the press. Let the gesture finish before recycling a slot. Use `currentPageIndicatorTintColor` and `pageIndicatorTintColor` for the two dot colors.

