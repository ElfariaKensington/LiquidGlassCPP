# Safe areas & layout direction

> **Branch:** `ios` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/layout) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

A control frame uses logical points. Recalculate it on each layout pass with the current safe area.

## Keep content inside the edges
~~~cpp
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

<details>
<summary>Full compilable program</summary>

~~~cpp
#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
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
    return lg::runPlatformApp(app);
}
~~~

</details>

## Mirror once
For leading and trailing content, derive the direction from `app.rightToLeft`. A physical left inset stays on the physical left. Let the control handle its own ordering.

~~~cpp
auto& bar = app.add<lg::ios::Toolbar>();
app.layout = [&](float w, float h) {
    bar.direction = app.rightToLeft
        ? lg::ios::LayoutDirection::RightToLeft
        : lg::ios::LayoutDirection::LeftToRight;
    bar.frame = {16, h - app.safeArea.bottom - 64, w - 32, 48};
};
~~~

<details>
<summary>Full compilable program</summary>

~~~cpp
#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    auto& bar = app.add<lg::ios::Toolbar>();
    app.layout = [&](float w, float h) {
        bar.direction = app.rightToLeft
            ? lg::ios::LayoutDirection::RightToLeft
            : lg::ios::LayoutDirection::LeftToRight;
        bar.frame = {16, h - app.safeArea.bottom - 64, w - 32, 48};
    };
    return lg::runPlatformApp(app);
}
~~~

</details>

## Test the extremes
Rotate the device, open the keyboard, test a narrow split view and try a right-to-left language. Check hit targets as well as visible shapes. Keep the full viewport for presentations that manage their own safe area.
