@@Essentials|layout|Layout & state|Layout & state|resize invalidate retained layer counter
Keep controls alive and compute their frames from the current window size. Put the following snippets inside `main` after `lg::GlassApp app;`. Choose **Full program** to get a complete program.

## Resize a row
~~~app
auto& save = app.button("Save", {}, [] {});
auto& enabled = app.add<lg::Switch>();
app.layout = [&](float width, float height) {
    const float y = std::max(58.f, height - 68);
    save.frame = {std::max(16.f, width - 144), y, 112, 36};
    enabled.frame = {24, y + 6, 0, 0};
};
~~~

Zero dimensions use this switch’s configured track size. Register a child after its parent so the child wins hit testing.

## Update one label
~~~app
int saved = 0;
auto& label = app.layer([&](const auto& c, auto& out, lg::Renderer&) {
    lg::putTextCmd(c, out, std::to_string(saved) + " saved",
        32, 76, 17, lg::FontWeight::Medium, lg::themeFor(c).textPrimary);
});
app.button("Save one", {32, 104, 144, 38}, [&] {
    ++saved;
    app.invalidate(label);
});
~~~

The captured number must live as long as the callback. Mark the dependent layer dirty after changing it. To hide inactive content use `app.setVisible(control, false)` and reuse its slot when it returns.
@@Essentials|buttons|Buttons & responsive surfaces|Buttons & surfaces|onClick touch icon button custom label
A button runs an action. InteractiveGlass gives the padding of a card its own press and drag feedback.

## Change an action
~~~app
auto& pin = app.button("Pin", {32, 80, 132, 40}, [] {});
pin.config.icon = "sf:bookmark";
bool pinned = false;
pin.config.onClick = [&] {
    pinned = !pinned;
    pin.config.label = pinned ? "Unpin" : "Pin";
    app.invalidate(pin);
};
~~~

Release outside the button to cancel. To temporarily block interaction call `setEnabled(false)` and invalidate it.

## Put a switch on a card
~~~app
auto& card = app.add<lg::InteractiveGlass>({24, 78, 310, 72});
card.effect.radius = 22;
card.effect.content = [](const auto& c, auto& out, lg::Rect r, lg::ControlState) {
    lg::putTextCmd(c, out, "Notifications", r.x + 18, r.center().y,
        16, lg::FontWeight::Medium, lg::themeFor(c).textPrimary);
};
app.add<lg::Switch>({252, 102, 0, 0});
~~~

Drag in the padding and then on the switch. Each owns its gesture. Use `drawLabel` or `drawOverlay` to replace a button’s content. Setting `drawBackground` hands material painting to your code.
@@Essentials|values|Switches, sliders & segments|Value controls|onChange onCommit continuous toggle step
Preview a number while dragging and save the final value on release.

## Make a preferences panel
~~~app
auto& enabled = app.add<lg::Switch>({32, 72, 0, 0});
auto& size = app.add<lg::Slider>({32, 120, 266, 32});
auto& style = app.add<lg::SegmentedControl>({32, 174, 266, 36});
enabled.setValue(true);
size.setRange(10, 30, 1);
size.setValue(16);
style.labels = {"Small", "Medium", "Large"};
style.setValue(1);
enabled.onCommit = [&](bool on) {
    size.setEnabled(on);
    app.invalidate(size);
};
size.onChange = [&](float n) {
    app.setWindowTitle("Size " + std::to_string(int(n)));
};
style.onCommit = [&](int index) {
    size.setValue(12.f + index * 4);
    app.invalidate(size);
};
~~~

## Choose a callback
| Operation | Purpose |
| --- | --- |
| `setValue(value)` | Initialize silently |
| `onChange` | Reflect live edits when `continuous` is enabled |
| `onCommit` | Save a completed edit |
| `onEditingChanged` | Enter or leave temporary editing mode |

Cancellation can publish the original value again. Programmatic assignment is silent. Update dependent labels yourself.

## Change the range
Pass zero for the step to allow continuous values. Segment indices start at zero. Disable one option with `setSegmentEnabled(index, false)`.
@@Essentials|material|Tune the glass|Glass & motion|Prism chromatic aberration dispersion HDR tint clear drag stretch
Start with default glass over a detailed backdrop. Change one setting at a time.

## Adjust a button
~~~app
app.backdrop = lg::BackdropStyle::TahoeMesh;
auto& play = app.button("Play", {44, 92, 144, 44}, [] {});
auto& glass = play.config.glass;
glass.variant = lg::GlassVariant::Clear;
glass.dispersion = 2.2f;
glass.refractionAmount = 18.f;
glass.fillColor = lg::Vec4::hex(0x146c93, .12f);
~~~

| Property | What changes |
| --- | --- |
| `refractionAmount` | Distance the background bends |
| `refractionHeight` | Width of the bevel |
| `dispersion` | Separation of red, green and blue edges |
| `blurMix` | Softness of the image behind the surface |
| `fillColor` | Face color and opacity |
| `rimHighlightAmount` | Edge brightness |
| `shadowAlpha` | Shadow strength |

Leave optional fields unset for material defaults. The second argument of `Vec4::hex` is opacity from 0 to 1. A plain background can hide refraction.

## Set drag behavior
~~~app
app.defaultDragStretchStyle = lg::DragStretchStyle::Classic;
auto& action = app.button("Try it", {32, 84, 148, 44}, [] {});
action.dragStretchStyle = lg::DragStretchStyle::Liquid;
~~~

Set the app default before creating controls. The original frame remains the hit target. Check a quick tap, a hold, both drag axes and release outside.

## Measure HDR
`displayHeadroom()` reports SDR-relative headroom. Use `Renderer::measureNextFrameHDR` and check the validity flag. An SDR PNG cannot establish peak display brightness.
@@Essentials|images|Images & live pixels|Images & backdrops|PNG texture asynchronous image cache
Request static artwork once. The cache wakes the window when the image is available.

## Add a PNG
~~~app
const std::filesystem::path file = "cover.png";
app.images.request(file);
app.layer([&](const auto& c, auto& out, lg::Renderer&) {
    if (auto photo = app.images.request(file))
        out.drawImage(photo, {0, 0, c.vpW, c.vpH},
            {.layer = lg::ImageLayer::Backdrop, .scale = lg::ImageScale::Fill});
});
app.button("Listen", {24, 80, 148, 40}, [] {});
~~~

The sample reads `cover.png` from the working directory. Use a resolved resource path in a bundle. The built-in surface remains visible until the request completes.

## Supply pixels
~~~cpp
std::vector<uint8_t> pixels = {255, 80, 40, 255, 50, 120, 255, 255};
auto image = lg::Image::fromPixels(2, 1, pixels);
if (image) {
    pixels[1] = 140;
    image.update(pixels);
}
~~~

Reuse the handle when dimensions match. Create a new image on resize. Select the matching `PixelFormat` for BGRA or premultiplied alpha. Invalidate the layer displaying the image.
@@Independent controls|host|Route input in a custom host|Input routing|event loop capture MouseMove PointerLeave Cancel FocusLost tick
Fields, pop-ups and tables expose event methods. Create them as persistent members of the host.

## Three steps
1. **Deliver input.** Give an open modal first refusal. Route captured drags and releases to the original owner.
2. **Advance time.** Tick in seconds. Continue through the rebound and honor reduced motion.
3. **Record a frame.** Supply a context with the viewport in points, active window state and a fresh draw list.

## One pass with a slider
This fragment illustrates a single press. Keep the slider between calls and replace the example event with the real stream.

~~~cpp
lg::Slider slider;
slider.animated = true;
slider.frame = {24, 76, 240, 32};
slider.setRange(0, 100, 1);
lg::ElementContext ctx;
ctx.vpW = 360;
ctx.vpH = 240;
ctx.windowActive = true;
auto event = lg::InputEvent::signal(lg::InputEvent::MouseDown);
event.x = 120;
event.y = 90;
slider.input(event);
slider.tick(1.f / 60, ctx.reducedMotion);
lg::DrawList list;
slider.draw(ctx, list);
~~~

## Finish the gesture
Send `MouseUp` on normal release, `PointerLeave` when the pointer leaves, `Cancel` on lost capture and `FocusLost` on deactivation. Check [PlatformApp](#main/api-platformapp) for callbacks and [InputEvent](#main/api-inputevent) for fields.
@@Independent controls|fields|Edit text and search|Text fields|TextField SearchField SecureTextField TextArea
Let the field own the caret and selection. Store the string that should survive navigation in your model.

## Configure editors
~~~cpp
lg::TextField title;
title.frame = {24, 48, 270, 34};
title.placeholder = "Document title";
title.setValue("Draft");
lg::SearchField query;
query.frame = {24, 94, 270, 36};
query.placeholder = "Find a document";
std::string filter;
query.onChange = [&](std::string value) { filter = value; };
lg::TextArea notes;
notes.frame = {24, 148, 270, 152};
notes.config.wrap = true;
notes.setValue("Ideas\nQuestions");
~~~

## Keep the caret stable
Use `onChange` for filtering, `onSubmit` for a deliberate action and `onCancel` for dismissal. Replacing a field’s text after every keystroke can disturb the selection.

## Mask a password
Use `lg::SecureTextField`. See `clearSecret()` and `clearsOnDismiss` in [BasicTextField](#main/api-basictextfield). Keep secret values out of previews and logs. Check each editor’s `input` and `draw` overload in [the API](#main/api).
@@Independent controls|menus|Menus & pop-up buttons|Menus & pop-ups|right click dropdown PopUpButton picker
Use a pop-up to display the current value and a context menu for commands.

## Store a choice by ID
~~~cpp
lg::PopUpButton quality;
quality.frame = {32, 74, 192, 36};
quality.addItem("Draft", 10);
quality.addItem("Standard", 20);
quality.addItem("High quality", 30);
quality.setValue(20);
int selected = quality.value();
quality.onChange = [&](int id) { selected = id; };
~~~

Positive IDs stay meaningful after reordering. Zero represents the placeholder. `onCommit` can report a repeated selection. The HTML [lg-popup](#web/lg-popup) uses a zero-based index.

## Open a menu
~~~cpp
lg::ContextMenu menu;
menu.addItem("Open", 10).symbol = "sf:doc";
menu.addSeparator();
menu.addSubmenu("Move").addItem("Archive", 20);
menu.open({120, 80}, 960, 640);
~~~

Configure items before opening. Pass the anchor and viewport in points. Route input to the open menu first, advance its animation and draw above the content. `close()` dismisses it. `clear()` removes items.
@@Independent controls|tabs|Tabs & toolbars|Tabs & toolbars|TabDrag ToolbarModel PreferenceToolbar
A document tab handles its own close and reload actions. A toolbar groups commands that operate on the current document.

## One tab
~~~cpp
lg::Tab document;
document.frame = {12, 8, 210, 36};
document.addItem({0, [](const lg::ElementContext& c, lg::DrawList& out, lg::Rect slot) {
    lg::drawTabLabel(c, out, "Notes", slot.x, slot.center().y, slot.x, slot.right(), true);
}});
bool closeRequested = false;
document.onClose = [&] { closeRequested = true; };
document.showMoreOptions = true;
document.contextMenu.addItem("Duplicate", 42);
~~~

A zero-width item shares remaining space. Positive widths reserve slots. Finish routing a close event before removing the tab.

## Choose a toolbar
- [ToolbarModel](#main/api-toolbarmodel) manages identity and ordering. Keep stable item IDs.
- [PreferenceToolbar](#main/api-preferencetoolbar) provides a preferences strip. Supply accessible names alongside icons.
- [TabDrag](#main/api-tabdrag) and [TabTransition](#main/api-tabtransition) help with custom document strips.

Resize the window until items overflow. Verify their actions and enabled state in the smaller layout.
@@Independent controls|lists|Scroll, filter and select rows|Lists & tables|ScrollView TableView OutlineView
Keep row identity independent of visible order. Sorting a list should leave the same record selected.

## Show rows
~~~cpp
lg::TableView table;
table.frame = {20, 68, 440, 280};
table.setColumns({{"name", "Title", 260}, {"kind", "Type", 150}});
table.setRows({{"r1", {"Field notes", "Text"}},
               {"r2", {"Map", "Image"}}});
~~~

`TableView` reuses [OutlineView](#main/api-outlineview) selection behavior. For trees supply `OutlineNode` roots and expand selected groups. Call `scrollRowIntoView` after programmatic selection.

## Scroll content
~~~cpp
lg::ScrollView scroll;
scroll.frame = {20, 70, 400, 250};
scroll.contentSize = {400, 1500};
scroll.vertical = true;
scroll.showsIndicators = true;
~~~

Draw relative to the translated content rectangle. Clip drawing and hit testing to the viewport. Reuse visible row slots and hide extras. Run sorting and filtering when data or the query changes.
@@Independent controls|dialogs|Alerts & sheets|Alerts & sheets|AlertPresenter modal confirmation destructive cancel
Use an alert for a short decision and a sheet to edit a set of values.

## Ask before removing a bookmark
~~~cpp
lg::AlertPresenter alert;
lg::AlertOptions options;
options.headline = "Remove this bookmark?";
options.informativeText = "The original document stays on disk.";
options.actions = {{1, "Cancel", lg::AlertActionRole::Cancel},
                   {2, "Remove", lg::AlertActionRole::Destructive}};
options.cancelActionID = 1;
bool remove = false;
alert.present(options, [&](const lg::AlertResult& answer) {
    remove = answer.actionID == 2;
});
~~~

Keep the presenter and callback state alive. Only the explicit Remove ID should trigger removal. Escape can finish without a destructive action.

## Route dismissal
Pass input to the presenter first. Tick and draw while `isRendered()` remains true, including the closing animation. Avoid a second click handler over the action.

## Longer tasks
Give [ModalSheet](#main/api-modalsheet) a `content` painter and `onInput` handler. Set dismissal policy and call `open()`. Keep edits pending until the user accepts them.
@@Operations|testing|Test and profile a build|Testing & performance|ctest redraw idle wake memory perf fps
Verify the starter first, then measure the effect of your own controls.

## Run the tests
~~~sh
cmake -S . -B check-main -DCMAKE_BUILD_TYPE=Release -DLG_BUILD_TESTS=ON -DLG_BUILD_STARTER=ON
cmake --build check-main --config Release --parallel 4
ctest --test-dir check-main -C Release --output-on-failure
~~~

## Measure work
Inspect `app.stats()` after a frame. Compare `lastRebuilt`, `componentReuses` and `lastBuildMs`. A static label should remain cached while an unrelated slider moves. Check `app.images.stats()` for cache pressure.

## Let the window sleep
~~~app
auto& status = app.button("Starting", {32, 72, 146, 38}, [] {});
app.wakeAfter(1.0, [&] {
    status.config.label = "Ready";
    app.invalidate(status);
});
~~~

`wakeAfter` is a replaceable deadline. Return `false` from an `app.animate` callback when finished. For an external producer use `wakeCallback()` and deliver model changes on the UI thread.
@@Operations|troubleshooting|Troubleshooting|Troubleshooting|blank missing invisible stuck error
Use the starter in the same configuration as your app for comparison.

## The window is empty
Check the [shader location](#main/link) and revision. Verify the viewport and control frame both have a positive size.

## A button ignores input
Check for a one-shot drawing command. Use `app.button` for actions. Check whether a modal or later registered control covers the target.

## A label stays stale
Update the model before `app.invalidate(label)`. A worker must wake the UI thread. Check the lifetime of captured references.

## A drag gets stuck
Send the matching release to the owner even outside its frame. Deliver cancellation and focus loss. Let the spring tick after release.

## A type fails in app.add
Review the [five managed types](#main/controls). Standalone fields, menus and tables require explicit routing on this branch.

