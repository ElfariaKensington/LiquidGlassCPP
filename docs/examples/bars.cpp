#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    auto& bar = app.add<lg::ios::Toolbar>({16, 92, 350, 52});
    bar.setItems({
        {.id="back", .title="Back", .image="sf:chevron.left",
         .action=[&] { app.setWindowTitle("Previous"); }},
        {.id="next", .title="Next", .image="sf:chevron.right",
         .action=[&] { app.setWindowTitle("Next"); }}
    });
    return lg::runPlatformApp(app);
}
