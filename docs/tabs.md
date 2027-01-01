# Tabs & adaptive sidebars

> **Branch:** `ios` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/tabs) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Keep one tab model as the window changes width. Store selection by a persistent identifier.

## Select a destination
~~~cpp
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

<details>
<summary>Full compilable program</summary>

~~~cpp
#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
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
    return lg::runPlatformApp(app);
}
~~~

</details>

The 760-point breakpoint is a layout choice for this example. Reserve the sidebar’s width when placing the content. Move it to the trailing physical edge in a right-to-left layout.

## Keep navigation stable
- `setValue` makes a programmatic selection. `onChange` handles a user selection.
- `onReselect` is a convenient place to return the current list to its beginning.
- `onPreview` can update a temporary indicator while a selection is in flight.
- Use `setBottomAccessory` for secondary content such as a mini player. Inspect `layout()` before drawing custom content over the bar.

## Test the transition
Select Saved on a narrow view, resize to a sidebar, then switch back. Saved should remain selected. Stable IDs preserve the association even if the tab order changes.
