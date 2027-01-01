# Buttons & responsive surfaces

> **Branch:** `main` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/buttons) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

A button runs an action. InteractiveGlass gives the padding of a card its own press and drag feedback.

## Change an action
~~~cpp
auto& pin = app.button("Pin", {32, 80, 132, 40}, [] {});
pin.config.icon = "sf:bookmark";
bool pinned = false;
pin.config.onClick = [&] {
    pinned = !pinned;
    pin.config.label = pinned ? "Unpin" : "Pin";
    app.invalidate(pin);
};
~~~

<details>
<summary>Full compilable program</summary>

~~~cpp
#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    auto& pin = app.button("Pin", {32, 80, 132, 40}, [] {});
    pin.config.icon = "sf:bookmark";
    bool pinned = false;
    pin.config.onClick = [&] {
        pinned = !pinned;
        pin.config.label = pinned ? "Unpin" : "Pin";
        app.invalidate(pin);
    };
    return lg::runPlatformApp(app);
}
~~~

</details>

Release outside the button to cancel. To temporarily block interaction call `setEnabled(false)` and invalidate it.

## Put a switch on a card
~~~cpp
auto& card = app.add<lg::InteractiveGlass>({24, 78, 310, 72});
card.effect.radius = 22;
card.effect.content = [](const auto& c, auto& out, lg::Rect r, lg::ControlState) {
    lg::putTextCmd(c, out, "Notifications", r.x + 18, r.center().y,
        16, lg::FontWeight::Medium, lg::themeFor(c).textPrimary);
};
app.add<lg::Switch>({252, 102, 0, 0});
~~~

<details>
<summary>Full compilable program</summary>

~~~cpp
#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    auto& card = app.add<lg::InteractiveGlass>({24, 78, 310, 72});
    card.effect.radius = 22;
    card.effect.content = [](const auto& c, auto& out, lg::Rect r, lg::ControlState) {
        lg::putTextCmd(c, out, "Notifications", r.x + 18, r.center().y,
            16, lg::FontWeight::Medium, lg::themeFor(c).textPrimary);
    };
    app.add<lg::Switch>({252, 102, 0, 0});
    return lg::runPlatformApp(app);
}
~~~

</details>

Drag in the padding and then on the switch. Each owns its gesture. Use `drawLabel` or `drawOverlay` to replace a button’s content. Setting `drawBackground` hands material painting to your code.
