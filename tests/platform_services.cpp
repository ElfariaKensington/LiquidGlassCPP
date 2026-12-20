#include "elements.hpp"
#include <cassert>
using namespace lg;

struct Host : PlatformApp {
    WindowConfig config;
    int changes = 0, closes = 0, headroomChanges = 0;
    const WindowConfig& windowConfig() const override { return config; }
    void setViewport(float,float) override {}
    void setWindowActionCallback(std::function<void(int)>) override {}
    bool isEmptyTitlebar(float,float) const override { return false; }
    void onInput(const InputEvent&) override {}
    void tick(float) override {}
    void buildDrawList(DrawList&,Renderer&) override {}
    void onSystemPreferencesChanged(const SystemPreferences& value) override {
        assert(value == systemPreferences());
        ++changes;
    }
    void onDisplayHeadroomChanged(float value) override { assert(value == displayHeadroom()); ++headroomChanges; }
    void onWindowClosed() override { ++closes; }
};

int main() {
    Host app;
    FileDialogCompletion native;
    FileDialogOptions requested;
    int cancels = 0, completed = 0;
    auto response = [&](FileDialogResult result) {
        ++completed;
        assert(!app.fileDialogPending());
        if (result.status == FileDialogStatus::Accepted) assert(result.paths == std::vector<std::string>{"/example/bookmarks.html"});
        else assert(result.paths.empty());
    };
    FileDialogOptions options;
    options.title = "Import";
    options.filters = {{"HTML", {"html", "htm"}}};
    options.multiple = true;
    assert(!app.showFileDialog(options,response));
    detail::WindowAccess::attachDialogs(app,
        [&](FileDialogOptions value, FileDialogCompletion callback) {
            requested = std::move(value);
            native = std::move(callback);
            return true;
        }, [&] { ++cancels; native({FileDialogStatus::Cancelled,{}, {}}); });
    assert(app.showFileDialog(options,response));
    assert(completed==0 && app.fileDialogPending() && requested.title=="Import" && requested.multiple);
    assert(!app.showFileDialog(options,response));
    native({FileDialogStatus::Accepted,{"/example/bookmarks.html"},{}});
    native({FileDialogStatus::Accepted,{"/example/bookmarks.html"},{}});
    assert(completed==1 && !app.fileDialogPending());
    assert(app.showFileDialog(options,response) && app.cancelFileDialog());
    assert(cancels==1 && completed==2 && !app.cancelFileDialog());
    options.mode=FileDialogMode::SaveFile;
    assert(!app.showFileDialog(options,response));
    options.multiple=false;
    assert(app.showFileDialog(options,response));
    native({FileDialogStatus::Accepted,{}, {}});
    assert(completed==3);
    // Combined file + folder selection mode and capability reporting
    auto dialogCaps = queryFileDialogCapabilities();
#ifdef __APPLE__
    assert(dialogCaps.openFiles && dialogCaps.openFolders && dialogCaps.openFilesAndFolders && dialogCaps.saveFile);
#elif defined(_WIN32)
    assert(dialogCaps.openFiles && dialogCaps.openFolders && !dialogCaps.openFilesAndFolders && dialogCaps.saveFile);
#else
    assert(!dialogCaps.openFilesAndFolders);
#endif
    options.mode = FileDialogMode::OpenFilesAndFolders;
    options.multiple = true;
    assert(app.showFileDialog(options, response));
    assert(requested.mode == FileDialogMode::OpenFilesAndFolders && requested.multiple);
    native({FileDialogStatus::Accepted, {"/example/bookmarks.html"}, {}});
    assert(completed == 4 && !app.fileDialogPending());
    assert(app.showFileDialog(options,response));
    auto late = native;
    detail::WindowAccess::detach(app);
    late({FileDialogStatus::Accepted,{"/example/bookmarks.html"},{}});
    assert(cancels==2 && completed==4 && app.closes==1 && !app.fileDialogPending());
    assert(!app.showFileDialog(options,response));
    detail::WindowAccess::updatePreferences(app,{false});
    detail::WindowAccess::updatePreferences(app,{false});
    assert(app.changes==1 && !app.prefersReducedMotion());
    detail::WindowAccess::updatePreferences(app,{true});
    assert(app.changes==2 && app.prefersReducedMotion());
    detail::WindowAccess::updatePreferences(app,{});
    assert(app.changes==3 && !app.prefersReducedMotion() && !app.systemPreferences().reduceMotion);
    detail::WindowAccess::updateDisplayHeadroom(app, 2.5f);
    detail::WindowAccess::updateDisplayHeadroom(app, 2.5f);
    assert(app.displayHeadroom()==2.5f && app.headroomChanges==1);
    ElementContext ctx; ctx.displayHeadroom=app.displayHeadroom();
    ctx.hdrRestingExposure=1.07f;
    ctx.hdrRestingSheenOpacity=.005f;
    auto glass=makeGlassCmd(ctx,{10,10,80,32},16,GlassVariant::ControlPill);
    assert(glass.hdrDisplayHeadroom==2.5f && glass.hdrRestingExposure==1.07f && glass.hdrRestingSheenOpacity==.005f);
    ctx.windowActive=false;
    glass=makeGlassCmd(ctx,{10,10,80,32},16,GlassVariant::ControlPill);
    assert(glass.hdrDisplayHeadroom==1);
    detail::WindowAccess::updateDisplayHeadroom(app,0);
    assert(app.displayHeadroom()==1 && app.headroomChanges==2);
    auto magnify = InputEvent::signal(InputEvent::Magnify);
    assert(magnify.contactCount == -1 && magnify.contactSource == GestureContactSource::Unknown);
    auto contact = InputEvent::signal(InputEvent::GestureContacts);
    contact.phase = ScrollPhase::Changed; contact.contactCount = 2;
    contact.contactSource = GestureContactSource::PhysicalIndirect;
    assert(contact.magnification == 0 && contact.contactCount == 2);
    assert(InputEvent::signal(InputEvent::SmartMagnify).type == InputEvent::SmartMagnify);

    // Native window management attachment, validation, and detach lifecycle
    assert(!app.setWindowContentSize(820, 542));
    assert(!app.resizeWindowContent(820, 206, true));
    assert(!app.setWindowTitle("General"));
    assert(!app.activateWindow());
    float resizedW = 0, resizedH = 0;
    WindowResizeOptions resizedOpts{};
    std::string lastTitle;
    int activations = 0;
    bool lastBringApp = false;
    detail::WindowAccess::attachWindowManagement(app,
        [&](float w, float h, WindowResizeOptions opts) {
            resizedW = w; resizedH = h; resizedOpts = opts; return true;
        },
        [&](const std::string& title) { lastTitle = title; },
        [&](bool bringApp) { ++activations; lastBringApp = bringApp; });
    assert(!app.setWindowContentSize(0, 206));
    assert(!app.setWindowContentSize(820, -10));
    assert(!app.setWindowContentSize(std::numeric_limits<float>::quiet_NaN(), 206));
    assert(app.resizeWindowContent(820, 206, true));
    assert(resizedW == 820 && resizedH == 206 && resizedOpts.animated && resizedOpts.preserveTopEdge);
    assert(app.setWindowContentSize(820, 520, {true, false, 0.14f}));
    assert(resizedW == 820 && resizedH == 520 && resizedOpts.animated && !resizedOpts.preserveTopEdge && resizedOpts.durationSeconds == 0.14f);
    assert(app.setWindowTitle("Extensions") && lastTitle == "Extensions");
    assert(app.activateWindow(false) && activations == 1 && !lastBringApp);
    assert(app.activateWindow(true) && activations == 2 && lastBringApp);
    detail::WindowAccess::detach(app);
    assert(!app.setWindowContentSize(820, 300));
    assert(!app.setWindowTitle("AfterDetach"));
    assert(!app.activateWindow());

    // Native application menu bar
    auto menuCaps = queryMenuBarCapabilities();
#ifdef __APPLE__
    assert(menuCaps.supported && menuCaps.nativeAppMenu && menuCaps.dynamicValidation && menuCaps.systemSymbols);
    int settingsCalls = 0, validateCalls = 0, dynamicOpens = 0;
    bool canSave = false;
    AppMenuBar bar;
    AppMenu appMenu;
    appMenu.title = "TestApp";
    appMenu.role = MenuBarRole::AppMenu;
    AppMenuItem settingsItem;
    settingsItem.id = "settings";
    settingsItem.title = "Settings…";
    settingsItem.symbol = "gearshape";
    settingsItem.shortcut = MenuBarShortcut::primaryKey(",");
    settingsItem.onAction = [&] { ++settingsCalls; };
    appMenu.items.push_back(settingsItem);
    appMenu.items.push_back(AppMenuItem::makeSeparator());
    AppMenuItem servicesItem;
    servicesItem.title = "Services";
    servicesItem.role = MenuBarRole::ServicesSubmenu;
    appMenu.items.push_back(servicesItem);
    AppMenuItem quitItem;
    quitItem.title = "Quit TestApp";
    quitItem.role = MenuBarRole::QuitApp;
    appMenu.items.push_back(quitItem);
    bar.menus.push_back(std::move(appMenu));

    AppMenu fileMenu;
    fileMenu.title = "File";
    AppMenuItem saveItem;
    saveItem.id = "save";
    saveItem.title = "Save As…";
    saveItem.shortcut = MenuBarShortcut::primaryKey("s");
    saveItem.onValidate = [&](AppMenuItemState& st) {
        ++validateCalls;
        st.enabled = canSave;
        st.checked = canSave;
    };
    fileMenu.items.push_back(saveItem);
    AppMenuItem dynamicSub;
    dynamicSub.title = "Recent";
    dynamicSub.onWillOpen = [&](std::vector<AppMenuItem>& items) {
        ++dynamicOpens;
        items.clear();
        AppMenuItem entry;
        entry.title = "Dynamic Entry";
        items.push_back(entry);
    };
    fileMenu.items.push_back(dynamicSub);
    bar.menus.push_back(std::move(fileMenu));

    AppMenu winMenu;
    winMenu.title = "Window";
    winMenu.role = MenuBarRole::WindowsMenu;
    AppMenuItem minItem;
    minItem.title = "Minimize";
    minItem.role = MenuBarRole::MinimizeWindow;
    winMenu.items.push_back(minItem);
    bar.menus.push_back(std::move(winMenu));

    AppMenu helpMenu;
    helpMenu.title = "Help";
    helpMenu.role = MenuBarRole::HelpMenu;
    bar.menus.push_back(std::move(helpMenu));

    assert(setApplicationMenuBar(std::move(bar)));
    refreshApplicationMenuBar();
    assert(validateCalls >= 1);
    canSave = true;
    refreshApplicationMenuBar();
    assert(validateCalls >= 2);
    clearApplicationMenuBar();
#else
    assert(!menuCaps.supported);
    assert(!setApplicationMenuBar({}));
#endif

    // Desktop notifications capability & unbundled guard
    auto notifCaps = queryNotificationCapabilities();
    setForegroundNotificationPolicy({true, true, false});
    setNotificationActivationCallback({});
    removeDesktopNotification("nonexistent-id");
#ifdef __APPLE__
    // CLI test executable is not an .app bundle, so UNUserNotificationCenter must guard cleanly
    assert(!notifCaps.supported);
#endif

    // Device-owner authentication lifecycle & cancellation
    auto authCaps = queryDeviceAuthCapabilities();
    (void)authCaps;
    assert(!app.requestDeviceAuth({"Unlock"}, [](DeviceAuthResult) {}));
    DeviceAuthCompletion authNative;
    int authCancels = 0, authCompleted = 0, embeddedCalls = 0;
    DeviceAuthStatus lastAuthStatus = DeviceAuthStatus::Unavailable;
    std::optional<Rect> lastEmbeddedRect;
    detail::WindowAccess::attachDeviceAuth(app,
        [&](DeviceAuthRequest req, DeviceAuthCompletion cb) {
            assert(req.reason == "Unlock Private Browsing");
            authNative = std::move(cb);
            return true;
        },
        [&] { ++authCancels; if (authNative) authNative({DeviceAuthStatus::Cancelled, {}}); },
        [&](std::optional<Rect> r) { ++embeddedCalls; lastEmbeddedRect = r; return true; });
    assert(app.setEmbeddedAuthView(Rect{20, 30, 48, 48}) && embeddedCalls == 1 && lastEmbeddedRect && lastEmbeddedRect->w == 48);
    assert(app.requestDeviceAuth({"Unlock Private Browsing", false, "Use Password…", "Cancel"},
        [&](DeviceAuthResult r) { ++authCompleted; lastAuthStatus = r.status; }));
    assert(app.deviceAuthPending());
    assert(!app.requestDeviceAuth({"Overlap"}, [](DeviceAuthResult) {}));
    authNative({DeviceAuthStatus::FallbackRequested, {}});
    authNative({DeviceAuthStatus::Matched, {}}); // duplicate ignored
    assert(authCompleted == 1 && lastAuthStatus == DeviceAuthStatus::FallbackRequested && !app.deviceAuthPending());
    assert(app.requestDeviceAuth({"Unlock Private Browsing", true, "", "Cancel"},
        [&](DeviceAuthResult r) { ++authCompleted; lastAuthStatus = r.status; }));
    assert(app.cancelDeviceAuth() && authCancels == 1 && authCompleted == 2 && lastAuthStatus == DeviceAuthStatus::Cancelled);
    assert(app.requestDeviceAuth({"Unlock Private Browsing"}, [&](DeviceAuthResult) { ++authCompleted; }));

    // Native share presenter
    auto shareCaps = queryShareCapabilities();
#ifdef __APPLE__
    assert(shareCaps.supported && shareCaps.supportsAnchorRect && shareCaps.supportsCompletion);
#else
    assert(!shareCaps.supported);
#endif
    assert(!app.showSharePicker({}));
    int shareCalls = 0;
    ShareRequest capturedShare;
    detail::WindowAccess::attachSharing(app, [&](ShareRequest req, ShareCompletion cb) {
        ++shareCalls;
        capturedShare = req;
        if (cb) cb({ShareStatus::Shared, "AirDrop", {}});
        return true;
    });
    assert(!app.showSharePicker({})); // empty items rejected
    ShareResult shareRes;
    assert(app.showSharePicker({{{ShareItemKind::URL, "https://example.com", "Example"}}, {100, 12, 32, 32}, SharePreferredEdge::MinY},
        [&](ShareResult r) { shareRes = r; }));
    assert(shareCalls == 1 && capturedShare.items.size() == 1 && capturedShare.preferredEdge == SharePreferredEdge::MinY);
    assert(shareRes.status == ShareStatus::Shared && shareRes.serviceName == "AirDrop");

    // Detach cancels pending auth and clears embedded view & sharing
    detail::WindowAccess::detach(app);
    assert(authCancels == 2 && !app.deviceAuthPending() && !lastEmbeddedRect.has_value());
    assert(!app.showSharePicker({{{ShareItemKind::Text, "hi", ""}}, {0, 0, 10, 10}, SharePreferredEdge::MaxY}));

    // Native accessibility integration & secure-entry value redaction invariant
    auto a11yCaps = queryAccessibilityCapabilities();
#ifdef __APPLE__
    assert(a11yCaps.supported && a11yCaps.supportsTreeExport && a11yCaps.supportsAnnouncements &&
           a11yCaps.supportsActions && a11yCaps.supportsSecureRedaction);
#else
    assert(a11yCaps.supportsSecureRedaction);
#endif
    int a11ySyncs = 0, a11yAnnouncements = 0;
    std::string lastAnnouncement;
    detail::WindowAccess::attachAccessibility(app,
        [&](const std::vector<AccessibilityNode>& nodes) {
            ++a11ySyncs;
            assert(nodes.size() == 2);
            assert(nodes[0].role == "button" && nodes[0].value == "Ready");
            assert(nodes[1].role == "secureTextField" && nodes[1].secureEntry && nodes[1].value.empty());
            return true;
        },
        [&](const std::string& msg) { ++a11yAnnouncements; lastAnnouncement = msg; return true; });
    AccessibilityNode btnNode;
    btnNode.identifier = "ok"; btnNode.role = "button"; btnNode.label = "OK"; btnNode.value = "Ready";
    AccessibilityNode secNode;
    secNode.identifier = "pw"; secNode.role = "textField"; secNode.label = "Password";
    secNode.value = "super-secret-value"; secNode.secureEntry = true;
    assert(app.setAccessibilityNodes({btnNode, secNode}));
    assert(a11ySyncs == 1 && app.accessibilityNodes().size() == 2 && app.accessibilityNodes()[1].value.empty());
    assert(app.announceAccessibility("Settings updated") && a11yAnnouncements == 1 && lastAnnouncement == "Settings updated");
    assert(!app.announceAccessibility(""));
    detail::WindowAccess::detach(app);
    assert(app.accessibilityNodes().empty());
}
