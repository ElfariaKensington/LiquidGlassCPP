#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    auto& remove = app.add<lg::ios::Button>({22, 88, 165, 48});
    remove.configuration.title = "Remove";
    auto& prompt = app.add<lg::ios::Alert>();
    app.layout = [&](float w, float h) { prompt.frame = {0, 0, w, h}; };
    remove.config.onClick = [&] {
        lg::AlertOptions options;
        options.headline = "Remove this album?";
        options.informativeText = "Its tracks will stay in your library.";
        options.actions = {{1, "Cancel", lg::AlertActionRole::Cancel},
                           {2, "Remove", lg::AlertActionRole::Destructive}};
        options.cancelActionID = 1;
        prompt.present(options, [&](lg::AlertResult answer) {
            if (answer.kind == lg::AlertResultKind::Action && answer.actionID == 2)
                app.setVisible(remove, false);
        });
        app.invalidate(prompt);
    };
    return lg::runPlatformApp(app);
}
