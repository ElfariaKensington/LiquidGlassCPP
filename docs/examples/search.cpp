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
