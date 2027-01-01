# Layout & state

> **Branch:** `main` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/layout) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Keep controls alive and compute their frames from the current window size. Put the following snippets inside `main` after `lg::GlassApp app;`. Choose **Full program** to get a complete program.

## Resize a row
~~~cpp
auto& save = app.button("Save", {}, [] {});
auto& enabled = app.add<lg::Switch>();
app.layout = [&](float width, float height) {
    const float y = std::max(58.f, height - 68);
    save.frame = {std::max(16.f, width - 144), y, 112, 36};
    enabled.frame = {24, y + 6, 0, 0};
};
~~~

<details>
<summary>Full compilable program</summary>

~~~cpp
#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    auto& save = app.button("Save", {}, [] {});
    auto& enabled = app.add<lg::Switch>();
    app.layout = [&](float width, float height) {
        const float y = std::max(58.f, height - 68);
        save.frame = {std::max(16.f, width - 144), y, 112, 36};
        enabled.frame = {24, y + 6, 0, 0};
    };
    return lg::runPlatformApp(app);
}
~~~

</details>

Zero dimensions use this switch’s configured track size. Register a child after its parent so the child wins hit testing.

## Update one label
~~~cpp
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

<details>
<summary>Full compilable program</summary>

~~~cpp
#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    int saved = 0;
    auto& label = app.layer([&](const auto& c, auto& out, lg::Renderer&) {
        lg::putTextCmd(c, out, std::to_string(saved) + " saved",
            32, 76, 17, lg::FontWeight::Medium, lg::themeFor(c).textPrimary);
    });
    app.button("Save one", {32, 104, 144, 38}, [&] {
        ++saved;
        app.invalidate(label);
    });
    return lg::runPlatformApp(app);
}
~~~

</details>

The captured number must live as long as the callback. Mark the dependent layer dirty after changing it. To hide inactive content use `app.setVisible(control, false)` and reuse its slot when it returns.
