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
