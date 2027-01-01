#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    app.backdrop = lg::BackdropStyle::TahoeMesh;
    auto& play = app.button("Play", {44, 92, 144, 44}, [] {});
    auto& glass = play.config.glass;
    glass.variant = lg::GlassVariant::Clear;
    glass.dispersion = 2.2f;
    glass.refractionAmount = 18.f;
    glass.fillColor = lg::Vec4::hex(0x146c93, .12f);
    return lg::runPlatformApp(app);
}
