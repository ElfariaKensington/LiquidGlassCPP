@@Controls|tabs|Tabs & adaptive sidebars|Tabs & sidebars|TabBar tab item reselect sidebar accessory
Keep one tab model as the window changes width. Store selection by a persistent identifier.

## Select a destination
~~~app
auto& tabs = app.add<lg::ios::TabBar>();
tabs.setTabs({{"home", "Home", "sf:house"},
              {"saved", "Saved", "sf:bookmark"},
              {"search", "Search", "sf:magnifyingglass"}});
tabs.setValue("home", false);
tabs.onChange = [&](std::string id) { app.setWindowTitle(id); };
tabs.onReselect = [&](std::string) { app.setWindowTitle("Back to top"); };
app.layout = [&](float w, float h) {
    const auto insets = app.safeArea;
    const bool wide = w >= 760;
    tabs.setSidebarAvailable(wide);
    tabs.preferredPlacement = wide ? lg::ios::TabBarPlacement::Sidebar
                                   : lg::ios::TabBarPlacement::BottomBar;
    const float top = insets.top + 16;
    const float bottom = h - insets.bottom - 12;
    tabs.frame = wide ? lg::Rect{16, top, 238, bottom - top}
                      : lg::Rect{16, bottom - 64, w - 32, 64};
};
~~~

The 760-point breakpoint is a layout choice for this example. Reserve the sidebar’s width when placing the content. Move it to the trailing physical edge in a right-to-left layout.

## Keep navigation stable
- `setValue` makes a programmatic selection. `onChange` handles a user selection.
- `onReselect` is a convenient place to return the current list to its beginning.
- `onPreview` can update a temporary indicator while a selection is in flight.
- Use `setBottomAccessory` for secondary content such as a mini player. Inspect `layout()` before drawing custom content over the bar.

## Test the transition
Select Saved on a narrow view, resize to a sidebar, then switch back. Saved should remain selected. Stable IDs preserve the association even if the tab order changes.
@@Controls|bars|Navigation bars & toolbars|Navigation & toolbars|Toolbar BarButtonItem overflow minimize scrolling
A navigation bar gives a screen its title and leading actions. Use a toolbar for a row of commands.

## Build a command row
~~~app
auto& bar = app.add<lg::ios::Toolbar>({16, 92, 350, 52});
bar.setItems({
    {.id="back", .title="Back", .image="sf:chevron.left",
     .action=[&] { app.setWindowTitle("Previous"); }},
    {.id="next", .title="Next", .image="sf:chevron.right",
     .action=[&] { app.setWindowTitle("Next"); }}
});
~~~

## Handle a narrow layout
Use `visibilityPriority` to determine which items survive when space is tight. A named group moves together. Supply an accessible label and a stable ID for every command. Get the current item with `find` and update it with `replace`.

## Respond to scrolling
Feed changes from the active scroll view into `observeScroll` and invalidate the affected bar. Consult [BarMinimization](#ios/api-ios-barminimization) for restoration and safe area policy. See [ScrollEdgeEffect](#ios/api-ios-scrolledgeeffect) for treatment of the content edge.
@@Controls|search|Search & text input|Search & text input|SearchBar field keyboard cancel clear magnifier
Use a search field for a query and maintain a separate collection of results.

## Filter as the user types
~~~app
auto& search = app.add<lg::ios::SearchBar>({20, 88, 302, 46});
search.placeholder = "Search albums";
std::string query;
search.onChange = [&](std::string text) {
    query = text;
    app.setWindowTitle(query.empty() ? "Library" : query);
};
search.onSubmit = [&](std::string text) { app.setWindowTitle("Find " + text); };
~~~

When a results layer depends on the query, invalidate that layer from `onChange`. Update the filtered array there so the painter only visits matching records.

## Clear or dismiss
`searchActive()` tells you whether the search session is active. Use `cancelSearch()` to end it and `clearsOnCancel` to choose the query policy. Clearing text and leaving the entire search screen are separate operations.

## Keyboard checks
Try a hardware keyboard, the system keyboard and a query containing composed characters. Check that Return submits once and cancellation restores the correct view. The desktop gallery supports a simulated keyboard for layout checks.
@@Presentations|sheets|Sheets, popovers & covers|Sheets & popovers|Sheet PresentationDetent sourceView FullScreenCover
Use a sheet for temporary content, a popover for a decision attached to a visible control and a cover for a full-screen flow.

## Present a sheet
Register the presenter after the content it should cover. Set its frame to the whole viewport so it can position the dim layer and handle outside input.

~~~app
auto& show = app.add<lg::ios::Button>({24, 90, 154, 48});
show.configuration.title = "Details";
auto& sheet = app.add<lg::ios::Sheet>();
sheet.setDetents({lg::ios::PresentationDetent::height(220, "summary"),
                  lg::ios::PresentationDetent::large()});
sheet.content = [](const auto& c, auto& out, lg::Rect r, auto) {
    lg::putTextCmd(c, out, "Details", r.x + 22, r.y + 32, 20,
        lg::FontWeight::Semibold, lg::themeFor(c).textPrimary, 0, 2);
};
show.config.onClick = [&] {
    sheet.present();
    app.invalidate(sheet);
};
app.layout = [&](float w, float h) {
    sheet.frame = {0, 0, w, h};
    sheet.safeArea = app.safeArea;
};
~~~

## Change height
A detent is a resting height. Give custom heights unique identifiers, then call `setSelectedDetentIdentifier("summary", true)`. For dynamic heights call `invalidateDetents` after the size source changes. Use `onDetentChange` to update dependent layout.

## Anchor a popover
~~~app
auto& info = app.add<lg::ios::Button>({20, 92, 124, 46});
info.configuration.title = "Info";
auto& pop = app.add<lg::ios::Popover>();
pop.preferredContentSize = {260, 170};
app.layout = [&](float w, float h) {
    pop.frame = {0, 0, w, h};
    pop.sourceView = info.bounds();
    pop.safeArea = app.safeArea;
};
info.config.onClick = [&] { pop.present(); app.invalidate(pop); };
~~~

Add a `content` painter as in the sheet example. Recompute the anchor when layout changes. Use [FullScreenCover](#ios/api-ios-fullscreencover) when the content should occupy the viewport.
@@Presentations|dialogs|Alerts & confirmation dialogs|Alerts & confirmation|Alert ConfirmationDialog destructive dismissal cancel
Choose a short alert for a single question. Use ConfirmationDialog when the user must choose among actions.

## Confirm removal
~~~app
auto& remove = app.add<lg::ios::Button>({22, 88, 165, 48});
remove.configuration.title = "Remove";
auto& prompt = app.add<lg::ios::Alert>();
app.layout = [&](float w, float h) { prompt.frame = {0, 0, w, h}; };
remove.config.onClick = [&] {
    lg::AlertOptions options;
    options.headline = "Remove this album?";
    options.informativeText = "Its tracks will stay in your library.";
    options.actions = {{1, "Cancel", lg::AlertActionRole::Cancel},
                       {2, "Remove", lg::AlertActionRole::Destructive}};
    options.cancelActionID = 1;
    prompt.present(options, [&](lg::AlertResult answer) {
        if (answer.kind == lg::AlertResultKind::Action && answer.actionID == 2)
            app.setVisible(remove, false);
    });
    app.invalidate(prompt);
};
~~~

## Treat dismissal separately
Test Cancel, the destructive action and a dismissal without choosing. Keep the handler tied to a positive action ID. Use [ConfirmationDialog](#ios/api-ios-confirmationdialog) with the same options and completion. Verify long localized titles and button labels in a compact view.
@@UIKit|uikit|Embed a C++ screen in UIKit|Embed a view|Objective-C++ makeView ARC Swift package UIView
Use this path when the surrounding screen already belongs to UIKit. Compile the bridge in a `.mm` file with ARC.

## Mount the view
~~~objective-c++
#import <UIKit/UIKit.h>
#include "glass_app.hpp"
#include "platform_ios.hpp"

UIView *MakeReaderView() {
    auto app = std::make_shared<lg::GlassApp>();
    auto& action = app->add<lg::ios::Button>({24, 88, 164, 52});
    action.configuration.title = "Continue";
    return lg::ios::makeView(app);
}
~~~

Create and mount the view on the main thread. Check for `nil`. Add it to the parent hierarchy and constrain its size. Each view owns its own application instance. Avoid capturing the shared pointer inside one of its own long-lived callbacks.

## Add a native action
~~~objective-c++
#include "ios_native.hpp"

UIButton *MakeAction() {
    auto c = lg::ios::ButtonConfiguration::prominentClearGlass();
    c.title = "Continue";
    return lg::ios::native::button(c, [] { NSLog(@"Continue"); });
}
~~~

Use the `LiquidGlassMetal` package product for the iOS host and Metal resources where appropriate. The optional adapters in `ios_native.hpp` target iOS UIKit and exclude Mac Catalyst.

## Ownership
A conversion creates a native snapshot. Hold the result and update it through UIKit or reapply configuration. The host owns delegates, navigation, constraints and lifecycle. See the [adapter list](#ios/native) to choose an overload.
@@Operations|testing|Test touch, layout and appearance|Testing & gestures|safe area capture simulator test CTest
Test portable interactions on desktop and platform behavior on the target device.

## Run portable tests
~~~sh
cmake -S . -B check-ios -DCMAKE_BUILD_TYPE=Release -DLG_BUILD_TESTS=ON -DLG_BUILD_STARTER=ON -DLG_BUILD_IOS_EXAMPLE=ON
cmake --build check-ios --config Release --parallel 4
ctest --test-dir check-ios -C Release --output-on-failure
./check-ios/GlassPhone --capture ./phone-captures
./check-ios/GlassControls --capture ./control-captures
~~~

## Gesture checklist
| Test | Expected result |
| --- | --- |
| Tap a button | One activation |
| Drag off a button and release | No accidental activation |
| Cancel a slider drag | The original value returns |
| Move a page indicator | One selection, followed by a smooth capsule exit |
| Present a modal | Covered actions remain inactive |
| Enable reduced motion | Final state stays correct without a long transition |

## Verify on the device
Check safe areas, text entry, accessibility and rotation. Desktop PNG captures represent the portable renderer in SDR. They cannot verify UIKit layout or physical HDR brightness.
@@Operations|troubleshooting|Troubleshooting|Troubleshooting|compile iOS missing namespace blank simulator keyboard
Start with the failure you can reproduce in the smallest app.

## No member named ios
Check the selected branch and include path. The desktop `main` checkout has a different public surface. Generate a fresh CMake build folder for `ios`.

## The screen opens but stays blank
Check the Metal resource in the app bundle, a positive host view size and the correct scene manifest. Give each presented sheet a viewport.

## Input reaches a view behind a modal
Register the presenter with the same host as the covered controls. Route input to a manually managed modal first. Keep the presenter alive through dismissal.

## Native and portable values disagree
UIKit conversions create independent objects. Bind callbacks to the same model or reapply the current configuration after a model change.

## A feature works in the gallery only
Open the gallery’s input and layout code. Check which changes it forwards to the bar, search field or safe area. A standalone host has to supply those events.

