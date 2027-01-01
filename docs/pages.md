# Page indicators

> **Branch:** `ios` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/pages) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Use a page control to select a position within a set of related views. Let the library animate the capsule.

## Connect four pages
~~~cpp
auto& dots = app.add<lg::ios::PageControl>({28, 92, 94, 32});
dots.numberOfPages = 4;
dots.setCurrentPage(0);
dots.onChange = [&](int page) {
    app.setWindowTitle("Page " + std::to_string(page + 1));
};
~~~

<details>
<summary>Full compilable program</summary>

~~~cpp
#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    auto& dots = app.add<lg::ios::PageControl>({28, 92, 94, 32});
    dots.numberOfPages = 4;
    dots.setCurrentPage(0);
    dots.onChange = [&](int page) {
        app.setWindowTitle("Page " + std::to_string(page + 1));
    };
    return lg::runPlatformApp(app);
}
~~~

</details>

## Synchronize with a swipe
When the content changes through another gesture, call `setCurrentPage(index)`, then `app.invalidate(dots)`. Indices start at zero. Use `sizeForNumberOfPages` to compute a fitting frame. Set `hidesForSinglePage` when a single dot adds no value.

## Avoid double animation
Keep one instance. The automatic background scales and fades during the press. Let the gesture finish before recycling a slot. Use `currentPageIndicatorTintColor` and `pageIndicatorTintColor` for the two dot colors.
