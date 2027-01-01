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
