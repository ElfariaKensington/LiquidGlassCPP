# Sheets, popovers & covers

> **Branch:** `ios` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/sheets) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Use a sheet for temporary content, a popover for a decision attached to a visible control and a cover for a full-screen flow.

## Present a sheet
Register the presenter after the content it should cover. Set its frame to the whole viewport so it can position the dim layer and handle outside input.

~~~cpp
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

<details>
<summary>Full compilable program</summary>

~~~cpp
#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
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
    return lg::runPlatformApp(app);
}
~~~

</details>

## Change height
A detent is a resting height. Give custom heights unique identifiers, then call `setSelectedDetentIdentifier("summary", true)`. For dynamic heights call `invalidateDetents` after the size source changes. Use `onDetentChange` to update dependent layout.

## Anchor a popover
~~~cpp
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

<details>
<summary>Full compilable program</summary>

~~~cpp
#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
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
    return lg::runPlatformApp(app);
}
~~~

</details>

Add a `content` painter as in the sheet example. Recompute the anchor when layout changes. Use [FullScreenCover](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/api-ios-fullscreencover) when the content should occupy the viewport.
