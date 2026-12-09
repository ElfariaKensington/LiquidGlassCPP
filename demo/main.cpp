#include "demo_app.hpp"
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>

static bool runTextEditSelfTest() {
    auto key = [](uint32_t kc, char ch, bool cmd = false, bool shift = false, bool alt = false,
                  bool ctrl = false, const std::string& txt = "") {
        lg::InputEvent e{};
        e.type = lg::InputEvent::KeyDown;
        e.keyCode = kc; e.ch = ch; e.cmd = cmd; e.shift = shift; e.alt = alt; e.ctrl = ctrl; e.text = txt;
        return e;
    };
    std::string savedClip = lg::getClipboardText();
    lg::TextEditState ed("Liquid Glass 27");
    bool ok = true;
    auto check = [&](bool cond, const char* name) {
        if (!cond) {
            fprintf(stderr, "[TEXT_TEST FAIL] %s (text='%s' caret=%zu anchor=%zu)\n",
                    name, ed.text.c_str(), ed.caret, ed.selAnchor);
            ok = false;
        }
    };

    // Word navigation (Alt+Left works across macOS/Windows/Linux)
    ed.handleKey(key(lg::KeyCode::LeftArrow, 0, false, false, true), 1.0f);
    check(ed.caret == 13 && !ed.hasSelection(), "WordLeft to '27'");
    ed.handleKey(key(lg::KeyCode::LeftArrow, 0, false, false, true), 1.1f);
    check(ed.caret == 7, "WordLeft to 'Glass'");

    // Word selection + Copy (Cmd+C on macOS, also accepted on Windows/Linux)
    ed.handleKey(key(lg::KeyCode::RightArrow, 0, false, true, true), 1.2f);
    check(ed.selectedText() == "Glass", "Shift+WordRight selects 'Glass'");
    ed.handleKey(key(8, 'c', true), 1.3f);
    check(lg::getClipboardText() == "Glass", "Copy puts 'Glass' on clipboard");

    // End of line + space + Paste
    ed.handleKey(key(lg::KeyCode::End, 0), 1.4f);
    check(ed.caret == 15 && !ed.hasSelection(), "End jumps to end of line");
    ed.handleKey(key(49, ' ', false, false, false, false, " "), 1.5f);
    ed.handleKey(key(9, 'v', true), 1.6f);
    check(ed.text == "Liquid Glass 27 Glass", "Paste inserts 'Glass'");

    // Select to start of line + Cut + Undo + Redo
    ed.handleKey(key(lg::KeyCode::Home, 0, false, true), 1.7f);
    check(ed.selectedText() == "Liquid Glass 27 Glass", "Shift+Home selects full line");
    ed.handleKey(key(7, 'x', true), 1.8f);
    check(ed.text.empty() && lg::getClipboardText() == "Liquid Glass 27 Glass", "Cut removes selection");
    ed.handleKey(key(6, 'z', true), 1.9f);
    check(ed.text == "Liquid Glass 27 Glass", "Undo restores cut text");
    ed.handleKey(key(6, 'z', true, true), 2.0f);
    check(ed.text.empty(), "Redo re-applies cut");
    ed.handleKey(key(6, 'z', true), 2.1f);

    // Word backspace + Start of line + Word forward delete
    ed.handleKey(key(lg::KeyCode::End, 0), 2.2f);
    ed.handleKey(key(lg::KeyCode::Backspace, 0, false, false, true), 2.3f);
    check(ed.text == "Liquid Glass 27 ", "Word Backspace deletes trailing word");
    ed.handleKey(key(lg::KeyCode::Home, 0), 2.4f);
    check(ed.caret == 0, "Home jumps to start of line");
    ed.handleKey(key(lg::KeyCode::ForwardDelete, 0, false, false, true), 2.5f);
    check(ed.text == " Glass 27 ", "Word ForwardDelete deletes leading word");

    // Select All + Type replacement + Double-click word select
    ed.handleKey(key(0, 'a', true), 2.8f);
    check(ed.selMin() == 0 && ed.selMax() == ed.text.size(), "SelectAll selects entire text");
    ed.handleKey(key(0, 'A', false, true, false, false, "Apple Glass"), 2.9f);
    check(ed.text == "Apple Glass", "Typing replaces selection");
    ed.selectWordAt(7);
    check(ed.selectedText() == "Glass", "Double-click word select selects 'Glass'");

#if defined(__APPLE__)
    // macOS Cocoa/Emacs Ctrl+E, Ctrl+A, Ctrl+K
    ed.handleKey(key(14, 'e', false, false, false, true), 3.0f);
    check(ed.caret == ed.text.size(), "Ctrl+E jumps to end");
    ed.handleKey(key(0, 'a', false, false, false, true), 3.1f);
    check(ed.caret == 0, "Ctrl+A jumps to start");
    ed.caret = ed.selAnchor = 5;
    ed.handleKey(key(40, 'k', false, false, false, true), 3.2f);
    check(ed.text == "Apple", "Ctrl+K kills to end of line");
#else
    // Windows/Linux Ctrl+A / Ctrl+Left / Ctrl+Y Redo
    ed.handleKey(key(0, 'a', false, false, false, true), 3.0f);
    check(ed.selectedText() == "Apple Glass", "Ctrl+A selects all on Windows/Linux");
    ed.handleKey(key(lg::KeyCode::Backspace, 0), 3.1f);
    check(ed.text.empty(), "Backspace deletes Ctrl+A selection");
    ed.handleKey(key(6, 'z', false, false, false, true), 3.2f);
    check(ed.text == "Apple Glass", "Ctrl+Z undoes deletion");
    ed.handleKey(key(16, 'y', false, false, false, true), 3.3f);
    check(ed.text.empty(), "Ctrl+Y redoes deletion");
#endif

    lg::setClipboardText(savedClip);
    if (ok) fprintf(stdout, "[TEXT_TEST PASS] All keyboard/clipboard/selection assertions passed!\n");
    return ok;
}

static int runCaptureSuite(const std::string& outDir) {
    if (!runTextEditSelfTest()) return 2;
    std::filesystem::create_directories(outDir);

    lgdemo::LiquidGlassDemoApp app;
    return lg::runHeadlessSession(app, 2.0f, [&](lg::MetalRenderer& renderer) -> int {
        lg::DrawList dl;
        auto snap = [&](const std::string& filename, bool settle = true) {
            std::string path = outDir + "/" + filename;
            app.buildDrawList(dl, renderer);
            if (settle) app.settleSprings();
            app.buildDrawList(dl, renderer);
            renderer.captureNextFrameToPNG(path);
            renderer.render(dl);
            fprintf(stdout, "Captured %s\n", path.c_str());
        };

        // 1. Gallery Light
        app.setMouseForCapture(12.0f, 12.0f);
        app.setTime(1.4f);
        app.setDarkMode(false);
        app.selectTab(lgdemo::DemoTab::Gallery, true);
        app.setScrollY(0.0f, true);
        app.settleSprings();
        snap("01_gallery_light.png");

        // 1b. Toolbar bubble drag glides without switching tab until MouseUp
        {
            lg::InputEvent down{}; down.type = lg::InputEvent::MouseDown; down.x = 520.0f; down.y = 28.0f;
            lg::InputEvent drag{}; drag.type = lg::InputEvent::MouseMove; drag.x = 760.0f; drag.y = 28.0f;
            lg::InputEvent up{};   up.type   = lg::InputEvent::MouseUp;   up.x   = 760.0f; up.y   = 28.0f;
            app.onInput(down);
            app.onInput(drag);
            if (app.activeTab() != lgdemo::DemoTab::Gallery) {
                fprintf(stderr, "[SEG_TEST FAIL] Switched tab during drag!\n");
                return 3;
            }
            app.settleSprings();
            snap("01b_bubble_hold_white.png");
            app.onInput(up);
            if (app.activeTab() != lgdemo::DemoTab::Optics) {
                fprintf(stderr, "[SEG_TEST FAIL] Did not commit Optics tab on MouseUp!\n");
                return 3;
            }
            fprintf(stdout, "[SEG_TEST PASS] Toolbar bubble drag stays on current tab until MouseUp!\n");
            app.selectTab(lgdemo::DemoTab::Gallery, true);
            app.setMouseForCapture(12.0f, 12.0f);
            app.settleSprings();
        }

        // 2. Gallery Dark
        app.setDarkMode(true);
        app.settleSprings();
        snap("02_gallery_dark.png");

        // 3. Gallery Scrolled + held toolbar lens
        app.setDarkMode(false);
        app.setScrollY(330.0f, true);
        app.holdToolbarLens(true, 0.42f);
        app.settleSprings();
        snap("03_gallery_scrolled.png");
        app.holdToolbarLens(false);
        app.setScrollY(0.0f, true);

        // 4. Morph Lab Light
        app.setDarkMode(false);
        app.selectTab(lgdemo::DemoTab::Morph, true);
        app.setMorphPreset(lgdemo::MorphPreset::Orbit, true);
        app.setMorphMaterial(0, true);
        app.setTime(2.2f);
        app.settleSprings();
        snap("04_morph_light.png");

        // 5. Controls Floating Light + popover + smooth toggle hide/show animation check
        app.setDarkMode(false);
        app.selectTab(lgdemo::DemoTab::Controls, true);
        app.setControlsSidebarFloating(true, true);
        app.setControlsSidebarOpen(true, true);
        app.holdControlsSwitch(0, true);
        app.holdControlsSlider(0, true);
        app.setPopoverOpen(true, true);
        app.settleSprings();
        snap("05_controls_floating_light.png");
        app.holdControlsSwitch(0, false);
        app.holdControlsSlider(0, false);
        app.setPopoverOpen(false, true);

        {
            float xShown = app.sidebarToggleRectForTest().x;
            app.setControlsSidebarOpen(false, false);
            app.settleSprings(6, 1.0f / 60.0f);
            float xMid = app.sidebarToggleRectForTest().x;
            snap("05b_sidebar_hiding_mid.png", false);
            app.settleSprings(120, 1.0f / 60.0f);
            float xHidden = app.sidebarToggleRectForTest().x;
            snap("05c_sidebar_hidden_light.png");
            if (!(xShown > xMid + 5.0f && xMid > xHidden + 5.0f)) {
                fprintf(stderr, "[SIDEBAR_TEST FAIL] Toggle button did not animate smoothly: shown=%.1f mid=%.1f hidden=%.1f\n",
                        xShown, xMid, xHidden);
                return 4;
            }
            fprintf(stdout, "[SIDEBAR_TEST PASS] Sidebar toggle animated smoothly: shown=%.1f -> mid=%.1f -> hidden=%.1f\n",
                    xShown, xMid, xHidden);
            app.setControlsSidebarOpen(true, true);
        }

        // 6. Controls Floating Dark + over-button menu
        app.setDarkMode(true);
        app.setControlsSidebarFloating(true, true);
        app.setControlsMenuOpen(true);
        app.settleSprings();
        snap("06_controls_floating_dark.png");
        app.setControlsMenuOpen(false);

        // 7. Controls Docked Light + Glass Text Field word selection + subtle Search Bar HDR touch
        app.setDarkMode(false);
        app.setControlsSidebarFloating(false, true);
        app.setControlsTextFocused(true, true);
        app.selectControlsTextWord(8);
        app.setSearchState("Mat", true, true);
        app.holdSearchBar(true, 0.32f);
        app.settleSprings();
        snap("07_controls_docked_light.png");
        app.holdSearchBar(false);
        app.setControlsTextFocused(false, true);
        app.setSearchState("", false, true);
        app.setMouseForCapture(12.0f, 12.0f);

        // 8. Controls Dark + Search Bar subtle touch + independent OFF checks
        app.setDarkMode(true);
        app.setControlsSidebarFloating(true, true);
        app.setControlsTextFocused(true, true);
        app.setSearchState("Glass", true, true);
        app.setHdrShineMode(true, true, 0.24f);
        app.holdSearchBar(true, 0.70f);
        app.settleSprings();
        snap("08_search_touch_dark.png");
        app.setHdrShineMode(true, false, 0.24f);
        app.settleSprings();
        snap("08b_search_press_off_dark.png");
        app.setHdrShineMode(false, false, 0.24f);
        app.settleSprings();
        snap("08c_search_both_off_dark.png");

        app.setHdrShineMode(true, true, 0.24f);
        app.holdSearchBar(false);
        app.setControlsTextFocused(false, true);
        app.setSearchState("", false, true);
        app.setMouseForCapture(12.0f, 12.0f);

        // 9. Optics Lab Light
        app.setDarkMode(false);
        app.selectTab(lgdemo::DemoTab::Optics, true);
        app.setOpticsStage(lgdemo::OpticsStage::Stripes, true);
        app.applyOpticsPreset(2);
        app.settleSprings();
        snap("09_optics_light.png");
        return 0;
    });
}

int main(int argc, const char* argv[]) {
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--self-test") == 0) {
            return runTextEditSelfTest() ? 0 : 2;
        }
        if (std::strcmp(argv[i], "--capture") == 0 && i + 1 < argc) {
            return runCaptureSuite(argv[i + 1]);
        }
    }
    lgdemo::LiquidGlassDemoApp app;
    return lg::runPlatformApp(app);
}
