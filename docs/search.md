# Search & text input

> **Branch:** `ios` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/search) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Use a search field for a query and maintain a separate collection of results.

## Filter as the user types
~~~cpp
auto& search = app.add<lg::ios::SearchBar>({20, 88, 302, 46});
search.placeholder = "Search albums";
std::string query;
search.onChange = [&](std::string text) {
    query = text;
    app.setWindowTitle(query.empty() ? "Library" : query);
};
search.onSubmit = [&](std::string text) { app.setWindowTitle("Find " + text); };
~~~

<details>
<summary>Full compilable program</summary>

~~~cpp
#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    auto& search = app.add<lg::ios::SearchBar>({20, 88, 302, 46});
    search.placeholder = "Search albums";
    std::string query;
    search.onChange = [&](std::string text) {
        query = text;
        app.setWindowTitle(query.empty() ? "Library" : query);
    };
    search.onSubmit = [&](std::string text) { app.setWindowTitle("Find " + text); };
    return lg::runPlatformApp(app);
}
~~~

</details>

When a results layer depends on the query, invalidate that layer from `onChange`. Update the filtered array there so the painter only visits matching records.

## Clear or dismiss
`searchActive()` tells you whether the search session is active. Use `cancelSearch()` to end it and `clearsOnCancel` to choose the query policy. Clearing text and leaving the entire search screen are separate operations.

## Keyboard checks
Try a hardware keyboard, the system keyboard and a query containing composed characters. Check that Return submits once and cancellation restores the correct view. The desktop gallery supports a simulated keyboard for layout checks.
