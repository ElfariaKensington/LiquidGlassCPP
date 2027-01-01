#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    auto& bar = app.add<lg::ios::NavigationBar>({16, 72, 332, 52});
    bar.title = "Library";
    bar.setItems({
        {.id="options", .image="sf:ellipsis",
         .menu={{.label="Light", .action=[&] { app.setDarkMode(false); }},
                {.label="Dark", .action=[&] { app.setDarkMode(true); }}}}
    });
    return lg::runPlatformApp(app);
}
