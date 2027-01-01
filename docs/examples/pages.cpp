#include "glass_app.hpp"

int main() {
    lg::GlassApp app;
    auto& dots = app.add<lg::ios::PageControl>({28, 92, 94, 32});
    dots.numberOfPages = 4;
    dots.setCurrentPage(0);
    dots.onChange = [&](int page) {
        app.setWindowTitle("Page " + std::to_string(page + 1));
    };
    return lg::runPlatformApp(app);
}
