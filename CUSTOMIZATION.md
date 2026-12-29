# Customizing LiquidGlassCPP

## Event-driven windows

Include [glass_app.hpp](src/glass_app.hpp), link `LiquidGlass` and start with [examples/starter.cpp](examples/starter.cpp). Create controls once. Their references remain valid for the lifetime of the window object. Place controls in `app.layout(width, height)`, which runs when the viewport changes. Register a row before its children. Among overlapping controls, the last registered enabled hit target receives the press.

```cpp
auto& row = app.add<lg::InteractiveGlass>({24, 80, 320, 54});
row.effect.radius = 18;
row.effect.content = [](const lg::ElementContext& c, lg::DrawList& out,
                        lg::Rect r, lg::ControlState) {
    lg::putTextCmd(c, out, "Read later", r.x + 20, r.center().y, 15,
                   lg::FontWeight::Medium, lg::themeFor(c).textPrimary);
};
auto& toggle = app.add<lg::Switch>({270, 94, 46, 26});
```

The row tracks the pointer over its full frame. Pressing the switch gives it exclusive capture. Use an actionable `GlassButton` for a command, including icon-only commands. Its original bounds decide activation. Dragging out disarms a click while keeping the material captured. Returning inside rearms it. Escape, cancellation and focus loss end capture. Reduced motion retains contact lighting and stops the spring travel. Tab transfers keyboard focus between actionable controls.

### Drag stretch

`DragStretchStyle::Liquid` is the default. Pressing lifts the surface. Dragging stretches it along the pull and compresses it across the pull. A diagonal shares the travel limit across both axes. Small controls can travel up to 10 points at equilibrium. Growth is limited in points on long controls. Release springs back to the resting or hovered state.

The control passes its translated layout frame to custom painters. Draw at the usual size. The control scales the new text, symbols, images, UI rectangles and glass commands about its center. Keep any parent clip fixed. Independently registered children keep their own geometry and input.

Choose `Classic` to keep the previous press and drag response with its smaller, independent axis limits. Both modes preserve capture, hit testing and reduced motion.

```cpp
lg::GlassApp app;
app.defaultDragStretchStyle = lg::DragStretchStyle::Classic; // Set before adding controls.
auto& button = app.button("Save", {30, 40, 96, 32}, [] {});
auto& row = app.add<lg::InteractiveGlass>({30, 100, 280, 48});
row.dragStretchStyle = lg::DragStretchStyle::Liquid; // Override the app default.
```

Set `button.dragStretchStyle`, `row.dragStretchStyle` or `toolbar.dragStretchStyle` directly on a `GlassButton`, `InteractiveGlass` or `PreferenceToolbar`. In a running GlassApp, call `app.invalidate(button)` after changing the button. For an `AlertPresenter` or `ModalSheet`, use `panel.elasticMotion.dragStretchStyle`. Panels use their own travel limits and spring settings. Value controls and passive painters keep their existing behavior.

### Invalidation and scheduling

- A control updates its own commands on input and while its animation runs. A custom `app.layer(paint)` records local commands. Use the supplied list for rectangles, images, text and glass. The host owns the backdrop uniforms, cursor selection and window-level popup canvas. Keep a single cached layer per independently changing region.
- Call `app.invalidate(part)` after changing application data, frames, values or styles that affect that part. Use `app.invalidate()` for shared changes. Mutating a C++ field cannot notify the host on its own. Use `app.setVisible(part, false)` to release cached commands and cancel tracking. For large lists register a bounded number of slots, reuse them for visible rows and invalidate changed slots.
- Set `app.unhandled` for application events such as scrolling. Invalidate the affected content after updating the scroll position. Use `app.animate(step)` for a custom animation. Invalidate affected parts in the step and return true for another frame. A second animation replaces the first. The built-in controls schedule their springs automatically.
- `app.wakeAfter(seconds, callback)` arms one replaceable deadline on the UI thread. A callback may schedule its successor. Use a monotonic clock for elapsed wall time across pauses. For worker updates, copy `app.wakeCallback()` on the UI thread, publish data under synchronization, then invoke the copy. Calls coalesce until the next tick. Delivery invalidates the window's components. All control mutations belong on the UI thread.
- Use `app.stats()` for layout calls, component builds and reuses, animation steps, producer wakes, command counts and last list build time in milliseconds. That duration excludes GPU submission and display wait. `renderer.textMetricsStats()` reports hits, misses and retained entries. `renderer.fitText(text, width, sizePt, weight)` caches end truncation for short labels, preserving the toolbar's 256-byte probe limit and UTF-8 boundaries.

GlassApp supports GlassButton, InteractiveGlass, Switch, Slider and SegmentedControl directly. For specialized menu, editor, popup or streaming hosts use the lower-level interfaces below. A legacy PlatformApp defaults to continuous updates. Only implement `frameDelay()` if every producer can wake the host. Return zero to tick, a positive number of seconds to schedule a deadline or a negative number to wait for events. The macOS host supplies a thread-safe callback through `setFrameWake` and clears it on detach. Other desktop hosts check deadlines in their event pumps.

## Custom hosts

Include `elements.hpp` and link `LiquidGlass`. The library uses explicit layout and draw calls. Retain interactive controls between frames. Create controls with your own content and assign callbacks once. Send events to them, advance time in seconds, and draw into the host's `DrawList`.

## Images and live frames

For file-backed content use `app.images.request(path)` before first display and again from the relevant layer. It returns an empty handle while the single worker decodes the full-resolution file. GlassApp wakes when results arrive. A standalone [AsyncImages](src/async_images.hpp) needs a worker-safe `setWake` callback. Keep an existing image until its replacement is ready when that matters to presentation.

The default 32 MiB budget covers retained decoded RGBA pixels. Pass a byte count to the GlassApp or AsyncImages constructor to change it. In-flight decoding, GPU textures and handles retained by your app or draw lists are additional. Treat returned pixels as immutable. Size the budget for the visible working set and the largest individual asset. The cache tracks request order, coalesces duplicates, caps queued and active loads at 64 and holds at most 512 ready entries. Under pressure a request can be dropped and retried on the next lookup. Missing, corrupt or oversized files return empty and stay in a bounded failure history. Use `retry(path)` after correcting a failure, or `clear()` to discard all entries and pending results. Inspect `stats()` for bytes, pending jobs, hits, misses, evictions, drops and failures. Destruction waits for any active file read.

For synchronous setup outside the draw loop, [Image](src/image.hpp) stores a shared, top-down raster. Load files once and keep the handle. `loadImageFile` takes a filesystem path and `loadImage` accepts encoded bytes. PNG works with ImageIO on macOS, Windows Imaging Component on Windows and libpng 1.6 on Linux. Other formats depend on the system decoder. Empty handles signal failure. Limits are 128 MiB of encoded input, 16,384 pixels on either axis and 67,108,864 pixels per image.

```cpp
lg::Image icon = lg::loadImageFile("icon.png");
lg::Image wallpaper = lg::loadImageFile("background.png");
lg::DrawList out;
if (wallpaper)
    out.drawImage(wallpaper, {0,0,960,640},
                  {.layer=lg::ImageLayer::Backdrop, .scale=lg::ImageScale::Fill});
lg::ToolbarIcon button;
if (icon) {
    button.artwork = lg::imageArtwork(icon);
    out.drawImage(icon, {12,12,24,24}, {.layer=lg::ImageLayer::Overlay, .radius=5});
}
```

Use `ImageLayer::Backdrop` for content behind glass, `Main` for ordinary artwork and `Overlay` for floating controls. Images interleave with rectangles in submission order. Labels follow both. Supply `ImageStyle::source` in pixels and the destination, radius and clipping rectangle in logical points. Fit centers the whole image, Fill crops the center and Stretch fills both axes independently. Tint multiplies channels. View opacity and clipping also apply to images.

For live content, copy the producer's complete buffer to the UI thread before the producer releases it. Use one handle per surface. Calling `update` copies bytes immediately. All handles and queued commands sharing it see the latest revision. Update before building the frame. Avoid concurrent access. Each renderer uploads a changed revision on its next draw and prunes expired resources on subsequent frames.

```cpp
lg::Image frame;
auto submit = [&](int w, int h, std::span<const uint8_t> bytes, size_t pitch) {
    constexpr auto format = lg::PixelFormat::PremultipliedBGRA8;
    if (frame.width() == w && frame.height() == h)
        return frame.update(bytes, format, pitch);
    auto next = lg::Image::fromPixels(w, h, bytes, format, pitch);
    if (!next) return false;
    frame = std::move(next);
    return true;
};
uint8_t pixels[] = {0,0,255,255, 255,0,0,255};
lg::DrawList list;
if (submit(2,1,pixels,8))
    list.drawImage(frame, {0,52,960,480}, {.layer=lg::ImageLayer::Backdrop,
                                         .scale=lg::ImageScale::Stretch});
```

Select RGBA8 or BGRA8 for straight alpha and PremultipliedRGBA8 or PremultipliedBGRA8 for associated alpha. A zero pitch means four bytes per pixel with no row padding. Invalid dimensions, stride or insufficient bytes fail without changing the current frame. The API accepts CPU pixels. Importing an external GPU surface or a native shared texture handle is outside this path.

## Forms, scrolling and windows

```cpp
lg::PopUpButton choice;
choice.addItem("Ask",1);
choice.addItem("Deny",2);
choice.addItem("Allow",3);
choice.setValue(1);
choice.onChange = [](int id) { /* store a changed choice */ };
choice.overlay = true;
lg::TextArea notes;
notes.overlay = true;
notes.config.wrap = true;
notes.setValue("One\nTwo");
lg::ModalSheet sheet;
sheet.content = [&](const lg::ElementContext& ctx, lg::DrawList& list, lg::Rect r, lg::ControlState) {
    lg::drawCheckbox(ctx,list,lg::themeFor(ctx),r.x+16,r.y+16,true,"Enabled",{},nullptr,{},false,true);
    lg::drawRadioButton(ctx,list,lg::themeFor(ctx),r.x+16,r.y+48,true,"Selected",{},nullptr,{},true);
};
sheet.open();
```

- [PopUpButton](src/popup_button.inl) uses positive stable item IDs. Zero displays the placeholder. Set `onCommit` to receive every choice. Send `input(event,ctx)` and call `draw(ctx,list,&renderer)`. Draw the picker after siblings so the open menu remains visible. Use the last `overlay` argument on the stateless checkbox, radio, popup and popover button painters to put both marks and text above floating glass.
- [TextArea](src/text_area.inl) also has the name `MultilineTextField`. Assign a frame, draw with `draw(ctx,list,renderer)` and send `input(event,ctx.time)`. Return inserts a newline. Use `View::bound` with a string binding and renderer for shared state. Selection uses UTF-8 byte offsets. Cursor geometry uses character advances, so complex ligatures and grapheme clusters can differ from a native editor.
- [ScrollView](src/scroll_view.inl) takes `frame`, `contentSize` and a `content` painter. Draw relative to the translated rectangle passed to the painter. Route events through `input`, call `tick(dt)`, then `draw(ctx,list)`. Scrollbars are GPU-drawn with draggable thumbs, track paging and auto-hide. Enable `elastic` for edge stretch, `dragContent` to pan by pointer or `onPull` with elasticity for a pull action. Forward zero-delta releases, cancellation and momentum. Use `GridLayout{.columns=2}` as a view's layout for two columns or leave columns at zero for adaptive widths.
- [ModalSheet](src/presentation.inl) draws an in-window glass panel. Set `content` and `onInput`, call `open()`, route events to `sheet.input(event)` before the underlying view and call `sheet.draw(ctx,list)` last. Send cancellation to the old focus owner when presenting. A `shouldDismiss` callback can veto dismissal. Close open menus before presenting. Set `interactiveMotion` to toggle elastic background drag and tune resistance, stretch, and spring return through `elasticMotion` (`ElasticPanelMotion`).
- For another native window, call `openWindow(child)` from a running [PlatformApp](src/platform.hpp) on the UI thread. Pass a new `std::shared_ptr` to a distinct app instance for each window. Use `openWindow(child, lg::WindowKind::Sheet)` for a modal child. The macOS host attaches a sheet, Windows disables the owner while the child is open and X11 sets modal and transient hints and blocks parent input. Check the returned bool before removing content from the original window. The host retains the child. Call `closeWindow()` on it to request closure and use `onWindowClosed()` for cleanup. Call `runPlatformApp` once per application.
- macOS sends `Magnify`, `Swipe` and precise scroll phases. Windows sends pinch and pan from WM_GESTURE plus wheel events. Linux supports horizontal and vertical wheel events and optional XInput 2.4 pinch and swipe when available. `magnification` is a relative delta. A scroll phase of `Unspecified` means the backend supplied no phase. Two-finger navigation may arrive as horizontal scrolling. Interpretation belongs to the host.

## Sharing layout, input and styles

[View](src/view_elements.inl) describes one control, custom painter or group. A retained `ViewHost` lays out the hierarchy, routes input and tracks geometry by ID. Use it for groups that share styling or focus. You can continue to use each control directly. The following example binds a slider and switch to two fields on the same model.

```cpp
struct Settings { float amount = .4f; bool enabled = true; };
Settings settings;
lg::Binding<Settings> model(settings);
lg::Slider amount;
lg::Switch enabled;
lg::ViewHost host;
lg::View row("settings");
row.style.axis = lg::ViewStyle::Axis::Horizontal;
row.style.padding = lg::Insets::all(10);
row.style.spacing = 16;
row.style.tint = lg::Vec4::hex(0x2864dc);
row.style.animation = lg::Playback{.duration=.18f, .curve=lg::Animation::easeOut()};
row.add(lg::View::bound("amount", amount, model.member(&Settings::amount)));
auto& toggle = row.add(lg::View::bound("enabled", enabled, model.member(&Settings::enabled)));
toggle.style.width(54);
toggle.style.height(24);
toggle.semantics.label = "Enable adjustment";

lg::ElementContext context;
lg::DrawList list;
host.draw(row, {0, 0, 320, 56}, context, list);
```

Keep the controls, binding sources, renderer and callbacks alive. `View::bound` installs the control's `onChange` setter and refreshes from the model when there is no active drag. To preserve an existing observer, use a getter/setter binding and call the observer inside its setter. `Binding<T>::constant` creates a read-only source. Use `View::control(id, item)` to mount an unbound control. For a text or search field, pass a renderer pointer as the third argument of `View::control` or the fourth argument of `View::bound`. For example, use `View::bound("query", search, Binding<std::string>(query), &renderer)`. External text replacements clear undo history and cancel any pending search. Unchanged text preserves selection and undo history.

1. Draw once to resolve frames and text metrics. Route events to `host.input(event)`. Forward focus loss, cancellation, keyboard and captured pointer events. The host supports Tab, Shift-Tab, keyboard equivalents, tap counts, long press and drag. Route application shortcuts separately.
2. Call `host.tick(seconds)` once per frame. It advances mounted controls, active layout transitions and gesture timers. Rebuild the draw list with `host.draw`. Give each interactive view a stable, unique ID. Unnamed nodes use their path. Avoid keeping references returned by `add` across vector mutations.
3. When removing a control, keep it alive through the draw that removes it. Call `host.clear()` before destroying mounted objects. Defer structural edits from callbacks until the current traversal returns.
4. Set `host.reduceMotion` to skip layout transitions. Control-specific animations have their own settings. A view's `environment` callback receives a scoped copy of the current `AppCustomization`. State retained in a control's own config stays local.

Stacks reserve minimum sizes and share the remainder by weight up to each maximum. Enable `clipped` to constrain overflowing children and their hit areas. A custom `layout` callback can return a different arrangement with one rectangle per child. `zIndex` orders siblings within the renderer's fixed tiers. Opacity multiplies each emitted command, including glass coverage. Overlapping commands can therefore differ from a single offscreen group fade.

Use `onGeometryChange` for initial and updated frames. `onAppear` and `onDisappear` follow registered IDs. `host.elements` exposes the semantic labels, roles, bounds and action callbacks supplied by the host. Native screen reader registration requires a platform adapter.

## Glass identity and motion

Use [GlassGroup](src/glass_group.inl) when a material needs to move between layouts. Give each shape a unique ID. Matching nonempty union IDs let shapes with the same opacity share a material. The group is the namespace. The shader supports eight rounded shapes per batch. Matching uses the current presentation frame, including when an animation reverses.

```cpp
lg::GlassGroup group;
group.spacing = 20;
lg::GlassGroup::Shape left{"left", {0,0,40,40}, "controls"};
lg::GlassGroup::Shape right{"right", {48,0,40,40}, "controls"};
group.update({left,right});
right.frame.x = 100;
group.update({left,right}, {.duration=.2f, .curve=lg::Animation::easeInOut()});
group.tick(.1f);
lg::DrawList surfaces;
group.draw({}, surfaces);
```

Use `Transition::Identity` for immediate changes, `MatchedGeometry` for rectangle interpolation or `Materialize` for opacity. Removing an item releases its content painter and can animate out the material. The `update` call returns false for duplicate or empty IDs. [KeyframeTimeline](src/timeline.hpp) supports relative segments with `to`, instantaneous `move`, `hold`, and sampling by elapsed seconds or normalized progress.

## Component behaviors

| Area | Entry points and limits |
| --- | --- |
| Buttons | `GlassButton::Behavior` supports momentary, toggle and radio interactions. Use `allowsMixedState`, alternate labels and icons, image positions, key equivalents and opt-in repeat. Radio group exclusivity belongs to the host. |
| Sidebar bubble | Use [`SidebarSelectionDrag`](#dragging-a-selection) for input. With `LiquidGlassBubble`, set `selection.tintFollowsBubble` and supply the moving `SidebarState::selectionFrame`. Metal colors the covered parts of glyphs and icons. Other renderers blend the label color by vertical overlap. |
| Tab strips | Single-selection drags stay attached to the row and clamp to the end segments by default. Use `onCommit` to switch pages on release. Set `tracksOutside = false` to require an inside release. |
| Sliders and switches | Switches preview thumb travel continuously and send changes on release by default. Set `continuous = true` for live switch changes or `false` for release-only sliders. Sliders support vertical orientation, tick snapping, alternate increments and tick hit testing. |
| Segments | Choose single, multiple or momentary tracking. Set widths, tags, alignment and distribution. Supply `measureSegment` for measured label widths. The fallback estimates width. |
| Fields | Configure `editor.isEditable`, `isSelectable`, alignment, undo, `inputFilter` and `shouldChangeText`. Range APIs use UTF-8 byte offsets. `maximumCharacters` counts Unicode scalars. Use `shouldBeginEditing`, `shouldEndEditing`, `validateSubmit` and `onRequestCompletion` for host policy. |
| Search | `SearchPolicy` controls immediate, deferred or submission-only delivery through `onSearch`. Deferred delivery requires ticks. `maximumRecents` defaults to zero. The optional history stays in memory. |
| Menus | Use `prepare` and `validate` before presentation. Items support subtitles, badges, image visibility, mixed state, indentation and custom input. Grouped selection uses a nonempty `selectionGroup` and unique positive IDs. `requestClose` checks `shouldClose`. Explicit `close` forces dismissal. `openRelativeTo` anchors a popover below a rectangle. |
| [Selection](src/selection.hpp) | Call `setItems` with stable IDs and an optional enabled predicate. Selection and focus survive reorder. `select` supports toggle and range extension. Keyboard handlers can call `first`, `last`, `previous` and `next`. |
| [Toolbar](src/toolbar_model.inl) | `ToolbarModel` starts empty. Add, reorder, remove and validate items by ID. `layout` returns visible frames and overflow IDs in display order. The host draws and presents the overflow menu and calls `perform`. |
| [Preference toolbar](src/preference_toolbar.inl) | `PreferenceToolbar` draws selectable icon-and-label items with glass selection, tooltips, keyboard shortcuts and pointer capture. Its `model` supplies IDs, labels, artwork, actions, validation, visibility and programmatic insertion/removal. Set `frame` before drawing and routing input. |
| Sidebar | `SidebarSplit.layout` returns sidebar, divider and content frames. Configure minimum and maximum width, preferred fraction, side and collapse policy. `input` rolls a resize back on cancellation. |
| Cards, progress and dock | `layoutCard` and `cardFrameForContent` support independent title placement and measurement. `ProgressTrack` supports indeterminate bands or a spinner with explicit start, stop and tick. `drawDockItem` paints a host-supplied in-window icon and badge. |

## Where to start

| Component | Configuration and behavior | Custom content |
| --- | --- | --- |
| [Glass](src/control_elements.inl) | `GlassEffect`, `GlassStyleOverride`, `drawGroup`, identity, clipping and layer | `content` receives each rectangle and its state |
| [Glass button](src/control_elements.inl) | `GlassButton.config`, `resolveStyle`, `hitTest`, `onClick` on config, `performClick` | Replace background, label and overlay separately |
| [Push, pop-up and popover buttons](src/elements.hpp) | `PushButtonConfig`, `ControlState`, optional indicator or alternate title | Supply text and draw additional content in the same bounds |
| [Checkbox and radio](src/elements.hpp) | `CheckboxRadioConfig`, mixed checkbox, host selection | Set label gap, glyph, label and state colors |
| [Slider, switch and segments](src/value_elements.inl) | `Slider`, `Switch`, `SegmentedControl`, per-control config, `onChange`, `onEditingChanged`, custom hit testing | Replace track, thumb, label or each segment |
| [Fields](src/field_elements.inl) | `TextField`, `SearchField`, `TextEditState`, selection and caret colors, `onChange`, `onSubmit`, `onCancel` | Leading and trailing accessory slots each have a width, painter and click handler |
| [Tabs](src/tab.inl) | `Tab::Style`, `Tab::Item`, `TabTransition`, `TabDrag` | Empty by default. Add items with `drawWithState`, `hitTest` and `onInput`. Item input replaces the click handler |
| [Menus](src/menu_elements.inl) | `ContextMenu`, `PopoverMenu`, `style`, `glassStyle`, `applyStyle(OverlayConfig)` | Add actions, nested menus, pickers, headers, separators, shortcuts and custom rows |
| [Floating panels](src/popover_elements.inl) | `drawFloatingPopover`, `PopoverTransform`, `drawGlassCloseButton`, `drawRoundAction` | Supply the entire panel body and its actions. Apply the same transform to text and rectangles |
| [Toolbar](src/toolbar_elements.inl) | `ToolbarConfig`, `layoutToolbarItems`, `drawToolbarSlot`, `ToolbarIcon`, `BadgeStyle`, `ToolTipStyle` | Supply artwork, tint, optical offsets and custom items. Zero widths share free space |
| [Sidebar](src/sidebar_elements.inl) | `layoutSidebar`, `SidebarMetrics`, `SidebarItemStyle`, `SidebarState`, `sidebarWidthForDrag` | Use `drawSidebarRow` independently or `drawSidebarContent` with header, footer, item and widget callbacks |
| [Cards and progress](src/layout_elements.inl) | `CardConfig`, `drawCardSurface`, `drawCardLabel`, `ProgressTrack` | Draw in the card's returned content rectangle. Replace progress track, fill or label |
| [Dock](src/layout_elements.inl) | `layoutDock`, `DockConfig`, `drawDockSurface`, `DockLayout::hit` | Supply item content and per-item lift fractions. The dock is an in-window surface |
| [Window and traffic lights](src/layout_elements.inl) | `WindowConfig`, `TrafficLightsConfig`, shared offsets for drawing and hit testing | Draw the background, title, titlebar, buttons and overlay separately. Override each light and hit region |

## Shared styles and custom content

Keep the object referenced by `ElementContext::custom` alive during drawing. Use `themeFor(ctx)` to resolve the palette for primitives that take explicit theme colors. Stateful controls own their configurations. Copy shared defaults into the control before changing individual values. The host decides which toolbar items to show and how to arrange them.

```cpp
lg::AppCustomization defaults;
defaults.theme.accentColor = lg::Vec4::hex(0x2856b6);
lg::ElementContext ctx;
ctx.custom = &defaults;
lg::DrawList out;

lg::Slider level;
level.config = defaults.controls.slider;
level.frame = {20, 30, 240, 28};
level.setRange(-12, 12, .5f);
level.neutralValue = 0;
level.ticks = 9;
level.setValue(2);
level.drawThumb = [](const lg::ElementContext& c, lg::DrawList& list,
                     lg::Rect r, lg::ControlState state) {
    lg::GlassEffect lens;
    lens.style.variant = lg::GlassVariant::Clear;
    lens.style.tintColor = lg::themeFor(c).accentBlue;
    lens.style.effectIsInteractive = state.enabled;
    lens.draw(c, list, r, state);
};
level.draw(ctx, out);
```

`ControlState` carries selection, hover, press, keyboard focus and enabled state. The window's activation is independent in `ctx.windowActive`. A painter can issue multiple draw commands or draw nothing. Layer order matters. Draw backgrounds in `backdropRects`, ordinary content on the main tier and floating content on the overlay tier. A material samples earlier layers. A group can merge up to eight rounded rectangles, circles or capsules per GPU command. Larger groups split into independent batches.

## Input and animation

- The host routes focus, shortcuts and capture. Give the open menu the first chance at input. Forward cancellation, lost focus, pointer leave and captured releases even outside the control. Call `focus()` and `blur()` when keyboard focus changes.
- `setValue` and `editor.setText` are silent. User changes invoke callbacks. A cancelled drag restores the original value and reports the rollback. Draw fields with a renderer before relying on text hit positions or clear-button bounds. `TextFieldConfig` defaults to a solid background. Enable `useGlassSurface` for a glass field.
- Menu openings snapshot the visible rows and style. Set `style.selectionColor`, `style.rowHeight` and per-item `height` before opening. A shortcut matches the character and exact modifiers delivered to the active panel. `customContent` replaces row drawing and retains menu selection. Use the row's transform and clip. Context menus and submenus open immediately. Anchored popovers accept `style.revealCurve` and `style.revealDuration`, or `style.animates = false`.
- The host owns sidebar scrolling and the selected row. Use `layout.hitTest(point, items)` for hover and ordinary presses. Keep row indices synchronized when rebuilding the model.

```cpp
lg::Tab tab;
tab.frame = {0, 0, 160, 36};
tab.transition.duration = .18f;
tab.transition.curve = lg::Animation::easeInOut();
tab.moveTo({172, 0, 220, 36});

lg::Animated<float> opacity(0);
opacity.animateTo(1, {.duration=.2f, .curve=lg::Animation::linear(), .delay=.05f});
```

Advance both objects with `tick(seconds)` each frame. Use `opacity.value()` when drawing. Retargeting starts from the current sample. Curves take normalized time. The duration, delay and clock speed live in `Playback`. Zero repeats loops indefinitely. An autoreversing pass includes the return journey. `stop()` holds the current value. Pass `true` as the third argument to `animateTo` to skip motion. Use `Animated<T, Mix>` for a custom interpolator or `TabTransition::sample` for a custom path. Value controls accept an optional `transition` when `animated` is enabled.

### Dragging a selection

By default, a captured drag follows the control's axis even when the pointer leaves the control. Sidebar bubbles follow the vertical position of the bubble center, including the initial grab offset. Switches and single-selection segments follow horizontal movement. Sliders follow their configured axis. Escape, cancellation and focus loss abandon a drag. Buttons, momentary segments and multiple-selection segments still require an inside release.

Set `tracksOutside = false` on a value control or `config.selection.tracksOutside = false` on a sidebar to cancel outside releases. Set `config.selection.enableDragGlide = false` for click-only sidebar selection.

Keep one tracker per sidebar. Forward moves, pointer leave, release and cancellation to the tracker that accepted the press. The host decides what to do with the released row.

```cpp
lg::SidebarSelectionDrag drag;
drag.onCommit = [&](int row) {
    selected = row;
    lg::activateSidebarItem(items[row]);
};

// In the input handler, using the same layout and items as the draw pass.
if (drag.input(event, layout, items, config.selection)) return true;
```

Use `drag.preview()` for the tentative row and `drag.centerY()` for the moving bubble while `drag.dragging()` is true. A preview of `-1` means there is no eligible target. Cancel the tracker before reordering items. Hosts with their own capture logic can call `layout.dragTarget(bubble.center().y, items)` for both preview and release. It bridges row spacing and clamps to visible rows. Disabled rows, headings and separators cannot activate.

## iOS 27 controls

See [iOS and iPadOS](IOS.md) for portable glass, touch controls, tab bars, navigation, scroll edges, menus and presentations. `lg::ios` builds on the same renderer, input events and retained controls. Opt into the [UIKit adapters](src/ios_native.hpp) when you need actual system views.

## Inspecting the APIs

On a Mac with Xcode and Python 3, run this from the repository root. The output is a local, self-contained HTML file. The C++ library has no Swift or Python runtime dependency.

```sh
python3 tools/swift_reference.py ../Swift-API.html
python3 tools/swift_reference.py ../iOS-API.html --platform ios
```

The generator reads public SwiftUI and SwiftUICore symbol graphs, plus AppKit for macOS or UIKit for iOS, including extensions. See [the interface fallback](IOS.md#swift-and-uikit-reference) for SDKs newer than the active Swift compiler. It also reads Clang's declarations for the C++ headers. Use **Reset** for the complete inventory, a control family for browsing, or the type field for superclass lookup. For example, select `NSButton` with inherited members enabled and search for `isEnabled`. Select `LiquidGlassCPP` and `Slider` to see its own and inherited fields. **Mapped SDK only** shows manually selected analogues. **Unmapped SDK only** lists declarations with no recorded link. An unlinked declaration may still be achievable by combining controls or supplying a painter. The member index omits synthesized members, private implementation and inherited protocol expansion. A related entry can cover just part of a Swift capability.

For shared behavior see [Binding](https://developer.apple.com/documentation/swiftui/binding), [EnvironmentValues](https://developer.apple.com/documentation/swiftui/environmentvalues) and [GlassEffectContainer](https://developer.apple.com/documentation/swiftui/glasseffectcontainer). Other Apple references include [custom glass](https://developer.apple.com/documentation/swiftui/applying-liquid-glass-to-custom-views), [button styles](https://developer.apple.com/documentation/swiftui/buttonstyle), [toggle styles](https://developer.apple.com/documentation/swiftui/togglestyle), [animation](https://developer.apple.com/documentation/swiftui/animation), [menu items](https://developer.apple.com/documentation/appkit/nsmenuitem) and [sliders](https://developer.apple.com/documentation/appkit/nsslider).

These APIs provide explicit C++ building blocks. Automatic SwiftUI identity inference, native accessibility registration, native responder chains, arbitrary path materials and platform services require additional host or backend work. The curves and shaders are portable implementations. Apple's public declarations do not specify private renderer behavior.

## Verification

```sh
cmake -S . -B build -DLG_BUILD_TESTS=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The [tests](tests) exercise control behavior and drawing commands. A passing run does not verify native window integration or GPU output on another platform.

### Preference toolbar

Use a persistent `PreferenceToolbar` with a `ToolbarModel` identifier and `ToolbarItem` entries. Set `id`, `label`, `paletteLabel`, `toolTip`, `accessibilityLabel`, `icon.symbol` or `icon.artwork`, `icon.size`, `icon.weight`, `selectable`, and an `action`. The selected item identifier is the same ID used by `model.select`, `model.perform`, and `model.onSelectionChange`. The toolbar exposes allowed, visible, and selectable IDs; `setItemVisible` updates the layout when an item is hidden or shown. The host supplies any persistence or configuration UI, if desired.

Set `displayMode` to `IconAndLabel`, `IconOnly`, or `LabelOnly`. The style exposes label size and weight, spacing, corner radius, active/inactive/selected colors, tooltip delay and style, and a full `GlassStyleOverride` for selection. `model.config` controls height, inset, spacing, and visibility. The toolbar scales items proportionally to fit its frame. A `ToolbarItem::draw` callback can replace its default symbol and label painter.

Call `input(event)` before other controls for captured pointer releases and shortcuts, `tick(dt)` each frame, `draw(ctx, out, &renderer)` when building the view, and `drawToolTip(ctx, out, renderer)` after drawing the pane. Ctrl-Tab and Ctrl-Shift-Tab cycle enabled selectable items. Command-1 to Command-9 select numbered items on macOS; Ctrl-1 to Ctrl-9 provide the equivalent on Windows and Linux. Pointer selections commit on release inside the captured item and cancel on release outside, focus loss, or Escape during capture. Host panes can use selection actions to update their content and window title or size.

### Native desktop services

A live `PlatformApp` window can request a native chooser with `showFileDialog(FileDialogOptions, completion)`. Choose `OpenFiles`, `OpenFolders`, or `SaveFile`; configure `title`, `acceptLabel`, `initialDirectory`, `suggestedName`, `multiple` for open requests, and extension filters (`FileTypeFilter`). The callback receives a `FileDialogResult` with status `Accepted`, `Cancelled`, `Unavailable`, or `Failed`, UTF-8 local paths, and an optional failure message. Requests are submitted on the UI thread, one at a time per window, then complete on the UI thread. `fileDialogPending()` reports an outstanding request and `cancelFileDialog()` requests cancellation. A false submission schedules no callback. Closing the owner cancels its outstanding request and suppresses its callback. On Linux, a desktop session implementing the XDG FileChooser portal is necessary; Linux builds link GIO. macOS displays the native open/save sheet, and Windows uses the common item dialog in a single-threaded COM apartment.

`querySystemPreferences()` queries the current desktop preferences. Override `PlatformApp::onSystemPreferencesChanged` to receive changes and use `systemPreferences().reduceMotion` or `prefersReducedMotion()` to feed the existing view and animation APIs. The optional preference is unset on desktops that cannot report it.

### Extended-range resting glass

`PlatformApp::displayHeadroom()` reports linear SDR-relative headroom of the window's current display. Override `onDisplayHeadroomChanged(float)` to receive changes. Set `ElementContext::displayHeadroom` to that value when building glass commands. Set `hdrRestingExposure` to a linear exposure above 1, `hdrRestingRimStrength` to the desired narrow rim intensity, and optionally `hdrRestingSheenOpacity` to a small interior sheen opacity. These last three parameters can also be configured per surface via `GlassStyleOverride`. Resting emission is gated by actual headroom, active-window state, focus and `hdrMaxHeadroom`. Default exposure 1 retains the existing SDR renderer. The current X11 backend reports SDR headroom.

`Renderer::measureNextFrameHDR` accepts a callback for `HDRFrameStats` (width, height, maximum extended-sRGB component, pixel count above SDR, validity), sampled before PNG conversion or swapchain output. It can be requested alongside `captureNextFrameToPNG` and executes on the render caller's thread. This measures the GPU's composited floating-point buffer; physical display output requires separate hardware verification.

### Alerts and confirmations

Retain an `AlertPresenter` in the host. Call `present(AlertOptions, completion)` to display a modal alert, pass events to `input(event, seconds)` before underlying controls, and call `draw(ctx, out, renderer)` after the host content. The alert returns exactly once for a button action or cancellation, including an optional action ID, prompt text and suppression state. The host owns any interpretation or persistence of those values. A second presentation is rejected while the first is open. `dismiss()` closes it and produces a cancelled result.

Options include headline and informative text, severity, a symbol name or `Image` (`iconImage`) supplied by the host, action IDs and titles with normal/default/cancel/destructive roles and key equivalents, explicit default/cancel IDs, optional editable prompt and suppression checkbox, and a custom accessory painter/input hook. Return invokes the default action, Escape cancels when permitted, Tab cycles focus and Space activates the focused button or checkbox. Actions commit on release inside the pressed button. Appearance exposes spacing, typography, dimming, color overrides and the glass surface. Set `interactiveMotion` to toggle elastic background drag and customize drag resistance, stretch limits, and rebound damping through `elasticMotion` (`ElasticPanelMotion`).

### Indirect gesture input

The existing `InputEvent::Magnify` and `Swipe` deltas and phases are unchanged. `InputEvent::SmartMagnify` is a discrete smart-zoom gesture where the OS exposes it. `InputEvent::GestureContacts` carries a physical indirect contact count/lifecycle on macOS independently of magnification phases. `contactCount` is -1 when unknown. `contactSource` distinguishes `PhysicalIndirect` from `GestureParticipants` (XInput2 gesture finger count) and `Unknown`. A gesture ending does not imply physical contacts were released; only physical-contact updates establish that. Windows gesture events continue to report an unknown contact count when the underlying API does not expose it.


### Secure text entry

Use `SecureTextField` in place of `TextField` for passwords or other
confidential values. The field retains the normal editing, focus, selection,
paste, validation and submit APIs. Rendering and measurement receive one
bullet per UTF-8 Unicode scalar. Copy, cut, undo, redo and automatic completion
are disabled. The owning application can still read `value()` and receive
the usual edit/submit callbacks. The portable `ViewHost` accessibility
metadata sets `secureEntry`, uses the `secureTextField` role and omits the
value. A native accessibility adapter must respect this marker.

Set `clearsOnDismiss = true` to discard the local value when `dismiss()` is
called (including Escape). `clearSecret()` discards it explicitly. Ordinary
focus transfers preserve the value. An existing text field or editor can
enable protection with `enableSecureEntry()` before receiving sensitive
text. `AlertPrompt::secure` enables the same behavior in an alert prompt.
The application remains responsible for its credential store; discarding the
field value does not guarantee memory zeroization.

## Application appearance

The default material and system fonts work without startup configuration. To select
more translucent menus, popovers and capsule controls, call
`lg::setDefaultMaterialStyle(lg::MaterialStyle::Vibrant)` before creating the first
window or renderer. New element contexts inherit that style. The standard style
keeps the existing menu blur behavior.

For embedded fonts, include `appearance.hpp` and call `lg::setEmbeddedFonts` once
during startup. The host owns the bytes. Keep them alive for the entire process.
Pass four font byte spans in regular, medium, semibold and bold order, a symbol
font span and both family names. These names must match the font metadata for
DirectWrite. An incomplete or duplicate registration returns false.

```cpp
lg::EmbeddedFonts fonts{{regular, medium, semibold, bold}, symbols,
                        L"Example Sans", L"Example Symbols"};
if (!lg::setEmbeddedFonts(fonts)) return 1;
```

Use `lg::ToolbarReflection::Top` for a horizontal scroll edge or
`lg::ToolbarReflection::Side` for a side rail. The optional final argument
selects a Metal reflection pass. The other backends keep the standard
refractive backdrop. Frost ranges from 0 to 24 points.

```cpp
lg::drawToolbarBackdrop(ctx, list, bounds, true, 8.f, tint, 1.f,
                        lg::ToolbarReflection::Top);
```

On macOS, set `WindowConfig::macOSDropURLScheme` to a lowercase scheme without
a colon to recognize additional plain-text URL drops. The empty default leaves
custom schemes as plain text.

## Embedded Metal overlays

The Swift Package Manager product `LiquidGlassMetal` provides the C++ headers, Metal renderer and matching shader bundle for macOS hosts with their own window and event loop. On iOS it includes the UIKit host and native adapters. Include the generated resource bundle when packaging a command-line build inside an app.

Call `resize` with pixel dimensions and scale, then `setPopupBackdrop(color, image, frame)` with a background color and optional image in point coordinates. Refresh the snapshot when the background changes or the layer resizes. Draw the transparent foreground with `renderPopup`. The backdrop is sampled without being presented. For inactive windows, `ElementContext::retainInactiveGlass` keeps the original glass material. Use `MetalRenderer::setDarkBevel(radius, strength, verticalGain)` to adjust dark appearance highlights.
