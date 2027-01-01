#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    app.backdrop = lg::BackdropStyle::TahoeMesh;
    auto& card = app.add<lg::ios::GlassEffectView>({24, 92, 272, 116});
    card.material = lg::ios::Glass::regular()
        .tint(lg::Vec4::hex(0x45aadd, .12f)).interactive();
    card.shape = lg::ios::GlassShape::rect(24);
    app.add<lg::ios::Switch>({198, 136, 64, 28});
    return lg::runPlatformApp(app);
}
