#include "elements.hpp"
#include <cassert>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif
using namespace lg;

struct Host : PlatformApp {
    WindowConfig config;
    int changes = 0, closes = 0, headroomChanges = 0;
    std::vector<SystemSessionEvent> sessionEvents;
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
    void onSystemSessionEvent(SystemSessionEvent ev) override { sessionEvents.push_back(ev); }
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
    // Toolbar glass surfaces automatically enable calibrated resting HDR bottom/top specular shine
    // on active HDR displays, while staying untouched on SDR displays or explicit host overrides.
    {
        DrawList dl;
        ElementContext hdrCtx;
        hdrCtx.windowActive = true;
        hdrCtx.displayHeadroom = 2.5f;
        drawToolbarSurface(hdrCtx, dl, {10, 10, 140, 36});
        assert(dl.glassMain.size() == 1);
        assert(dl.glassMain[0].hdrRestingExposure == GlassShine::restingExposure &&
               dl.glassMain[0].hdrRestingRimStrength == GlassShine::defaults(false).rim);

        dl.clear();
        hdrCtx.darkMode = true;
        drawToolbarSurface(hdrCtx, dl, {10, 10, 140, 36});
        assert(dl.glassMain.size() == 1 &&
               dl.glassMain[0].hdrRestingExposure == GlassShine::restingExposure &&
               dl.glassMain[0].hdrRestingRimStrength == GlassShine::defaults(true).rim);
        hdrCtx.darkMode = false;

        dl.clear();
        ElementContext sdrCtx;
        sdrCtx.windowActive = true;
        sdrCtx.displayHeadroom = 1.0f;
        drawToolbarSurface(sdrCtx, dl, {10, 10, 140, 36});
        assert(dl.glassMain.size() == 1 && dl.glassMain[0].hdrRestingExposure == 1.0f);

        dl.clear();
        GlassStyleOverride disableOv;
        disableOv.hdrRestingExposure = 1.0f;
        disableOv.hdrRestingRimStrength = 0.0f;
        drawToolbarSurface(hdrCtx, dl, {10, 10, 140, 36}, false, 0.f, disableOv);
        assert(dl.glassMain.size() == 1 && dl.glassMain[0].hdrRestingExposure == 1.0f &&
               dl.glassMain[0].hdrRestingRimStrength == 0.0f);

        // Active tab pills also enable calibrated resting HDR rim/sheen on active HDR displays
        // while staying pure SDR when editing, on SDR displays, or when overridden.
        dl.clear();
        drawTabSurface(hdrCtx, dl, {10, 10, 260, 30}, false, false);
        assert(dl.glassMain.size() == 1);
        assert(dl.glassMain[0].hdrRestingExposure == GlassShine::restingExposure &&
               dl.glassMain[0].hdrRestingRimStrength == GlassShine::defaults(false).rim &&
               dl.glassMain[0].hdrRestingSheenOpacity > 0.01f &&
               dl.glassMain[0].hdrRestingSheenOpacity < 0.05f && dl.glassMain[0].rimHighlightAmount >= 0.2f &&
               dl.glassMain[0].refractionAmount >= 9.0f);

        dl.clear();
        drawTabSurface(hdrCtx, dl, {10, 10, 260, 30}, false, true);
        assert(dl.glassMain.size() == 1 && dl.glassMain[0].hdrRestingExposure == 1.0f &&
               dl.glassMain[0].hdrRestingRimStrength == 0.0f && dl.glassMain[0].hdrRestingSheenOpacity == 0.0f);

        dl.clear();
        drawTabSurface(sdrCtx, dl, {10, 10, 260, 30}, false, false);
        assert(dl.glassMain.size() == 1 && dl.glassMain[0].hdrRestingExposure == 1.0f);

        dl.clear();
        drawTabSurface(hdrCtx, dl, {10, 10, 260, 30}, false, false, false, false, disableOv);
        assert(dl.glassMain.size() == 1 && dl.glassMain[0].hdrRestingExposure == 1.0f &&
               dl.glassMain[0].hdrRestingRimStrength == 0.0f);
    }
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

    // Device-owner authentication contract, lifecycle, and cancellation
    auto authCaps = queryDeviceAuthCapabilities();
#ifdef __linux__
    // PolicyKit must never be advertised as fresh device-owner authentication.
    assert(!authCaps.biometricsOrCompanion && !authCaps.deviceOwnerAuth && !authCaps.embeddedViewSupported);
#elif defined(__APPLE__) || defined(_WIN32)
    assert(!authCaps.currentUserDisplayName.empty());
#endif
    // Real OS-backed current-user password verification must never match empty or bogus passwords.
    auto emptyPwRes = detail::verifyCurrentUserPasswordDirect("");
    assert(emptyPwRes.status == DeviceAuthStatus::Failed);
    auto bogusPwRes = detail::verifyCurrentUserPasswordDirect("lg-invalid-password-9f7e3c21-never-match");
    assert(bogusPwRes.status == DeviceAuthStatus::Failed || bogusPwRes.status == DeviceAuthStatus::Unavailable);
#ifdef _WIN32
    // Verify Windows wrong-user SID gate rejects non-current SIDs and accepts only the current process user SID.
    {
        BYTE worldSid[SECURITY_MAX_SID_SIZE]{};
        DWORD sidSize = sizeof(worldSid);
        assert(CreateWellKnownSid(WinWorldSid, nullptr, worldSid, &sidSize));
        assert(!detail::verifyWindowsSidMatchesCurrentUser(worldSid));
        assert(!detail::verifyWindowsSidMatchesCurrentUser(nullptr));
        HANDLE tok = nullptr;
        assert(OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok));
        DWORD needed = 0;
        GetTokenInformation(tok, TokenUser, nullptr, 0, &needed);
        std::vector<BYTE> tokBuf(needed);
        assert(GetTokenInformation(tok, TokenUser, tokBuf.data(), needed, &needed));
        auto* tu = reinterpret_cast<TOKEN_USER*>(tokBuf.data());
        assert(detail::verifyWindowsSidMatchesCurrentUser(tu->User.Sid));
        CloseHandle(tok);
    }
#endif
    {
        std::string secret = "temporary-secret";
        detail::secureZeroString(secret);
        assert(secret.empty());
    }

    assert(!app.requestDeviceAuth({"Unlock"}, [](DeviceAuthResult) {}));
    assert(!app.verifyCurrentUserPassword("unattached", [](DeviceAuthResult) {}));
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
    DeviceAuthCompletion pwNative;
    int pwCancels = 0, pwCompleted = 0;
    DeviceAuthStatus lastPwStatus = DeviceAuthStatus::Unavailable;
    detail::WindowAccess::attachPasswordVerification(app,
        [&](std::string pw, DeviceAuthCompletion cb) {
            detail::secureZeroString(pw);
            pwNative = std::move(cb);
            return true;
        },
        [&] { ++pwCancels; if (pwNative) pwNative({DeviceAuthStatus::Cancelled, {}}); });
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

    // Inline current-user password verification lifecycle, overlap, and cancellation
    assert(app.verifyCurrentUserPassword("wrong-attempt", [&](DeviceAuthResult r) { ++pwCompleted; lastPwStatus = r.status; }));
    assert(app.passwordVerificationPending());
    assert(!app.verifyCurrentUserPassword("overlap", [](DeviceAuthResult) {}));
    pwNative({DeviceAuthStatus::Failed, "Incorrect password"});
    pwNative({DeviceAuthStatus::Matched, {}}); // duplicate ignored
    assert(pwCompleted == 1 && lastPwStatus == DeviceAuthStatus::Failed && !app.passwordVerificationPending());
    assert(app.verifyCurrentUserPassword("cancel-me", [&](DeviceAuthResult r) { ++pwCompleted; lastPwStatus = r.status; }));
    assert(app.cancelPasswordVerification() && pwCancels == 1 && pwCompleted == 2 && lastPwStatus == DeviceAuthStatus::Cancelled);
    assert(app.verifyCurrentUserPassword("detach-me", [&](DeviceAuthResult) { ++pwCompleted; }));

    // Platform session lock, sleep, and resume notifications
    auto sessionCaps = querySystemSessionCapabilities();
#ifdef __APPLE__
    assert(sessionCaps.screenLockEvents && sessionCaps.sleepWakeEvents && sessionCaps.sessionSwitchEvents);
#elif defined(_WIN32)
    assert(sessionCaps.sleepWakeEvents);
#else
    (void)sessionCaps;
#endif
    detail::WindowAccess::registerSessionApp(&app);
    std::vector<SystemSessionEvent> globalEvents;
    uint64_t selfRemovingId = 0;
    uint64_t listenerId = addSystemSessionListener([&](SystemSessionEvent ev) {
        globalEvents.push_back(ev);
    });
    selfRemovingId = addSystemSessionListener([&](SystemSessionEvent) {
        removeSystemSessionListener(selfRemovingId);
    });
    assert(listenerId != 0 && selfRemovingId != 0 && listenerId != selfRemovingId);
    detail::WindowAccess::dispatchSystemSessionEvent(SystemSessionEvent::ScreenLocked);
    detail::WindowAccess::dispatchSystemSessionEvent(SystemSessionEvent::WillSleep);
    detail::WindowAccess::dispatchSystemSessionEvent(SystemSessionEvent::DidWake);
    detail::WindowAccess::dispatchSystemSessionEvent(SystemSessionEvent::ScreenUnlocked);
    assert(globalEvents.size() == 4 && globalEvents[0] == SystemSessionEvent::ScreenLocked &&
           globalEvents[1] == SystemSessionEvent::WillSleep &&
           globalEvents[2] == SystemSessionEvent::DidWake &&
           globalEvents[3] == SystemSessionEvent::ScreenUnlocked);
    assert(app.sessionEvents == globalEvents);
    removeSystemSessionListener(listenerId);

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

    // Detach cancels pending auth & password verification and unregisters session callbacks
    detail::WindowAccess::detach(app);
    assert(authCancels == 2 && !app.deviceAuthPending() && !lastEmbeddedRect.has_value());
    assert(pwCancels == 2 && !app.passwordVerificationPending());
    assert(!app.showSharePicker({{{ShareItemKind::Text, "hi", ""}}, {0, 0, 10, 10}, SharePreferredEdge::MaxY}));
    size_t prevSessionCount = app.sessionEvents.size();
    detail::WindowAccess::dispatchSystemSessionEvent(SystemSessionEvent::SessionResigned);
    assert(app.sessionEvents.size() == prevSessionCount);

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

    // Immediate UI-thread frame submission: unavailable, hidden, reentrancy coalescing, cap, and detach
    {
        int unavailCbs = 0;
        auto r0 = app.requestImmediateFrame({}, [&](FrameSubmissionResult r) {
            ++unavailCbs;
            assert(r.status == FrameSubmissionStatus::WindowUnavailable && r.guarantee == FrameSubmissionGuarantee::Unconfirmed && !r.ok());
        });
        assert(r0.status == FrameSubmissionStatus::WindowUnavailable && unavailCbs == 1);

        int submitCount = 0;
        bool simulateHidden = false;
        bool triggerReentry = false;
        bool infiniteReentry = false;
        FrameSubmissionOptions lastOpts{};
        int deferredCb1 = 0, deferredCb2 = 0, overflowCb = 0;
        FrameSubmissionStatus deferredStatus1 = FrameSubmissionStatus::WindowUnavailable;
        FrameSubmissionStatus overflowStatus = FrameSubmissionStatus::WindowUnavailable;
        detail::WindowAccess::attachImmediateFrame(app,
            [&](FrameSubmissionOptions opts, FrameSubmissionCompletion cb) -> FrameSubmissionResult {
                ++submitCount;
                lastOpts = opts;
                if (simulateHidden && !opts.allowWhileHidden) {
                    FrameSubmissionResult res{FrameSubmissionStatus::WindowHidden, FrameSubmissionGuarantee::Unconfirmed, "Hidden"};
                    if (cb) cb(res);
                    return res;
                }
                if (triggerReentry) {
                    triggerReentry = false;
                    assert(app.immediateFrameInProgress());
                    auto re1 = app.requestImmediateFrame({false, false}, [&](FrameSubmissionResult r) {
                        ++deferredCb1;
                        deferredStatus1 = r.status;
                    });
                    auto re2 = app.requestImmediateFrame({true, true}, [&](FrameSubmissionResult r) {
                        ++deferredCb2;
                        assert(r.status == FrameSubmissionStatus::Presented);
                    });
                    assert(re1.status == FrameSubmissionStatus::DeferredReentrancy && re1.ok());
                    assert(re2.status == FrameSubmissionStatus::DeferredReentrancy && re2.ok());
                } else if (infiniteReentry) {
                    auto re = app.requestImmediateFrame({true, false}, [&](FrameSubmissionResult r) {
                        ++overflowCb;
                        overflowStatus = r.status;
                    });
                    assert(re.status == FrameSubmissionStatus::DeferredReentrancy);
                }
                FrameSubmissionResult res{opts.waitForCompletion ? FrameSubmissionStatus::Presented : FrameSubmissionStatus::Submitted,
                                          opts.waitForCompletion ? FrameSubmissionGuarantee::GpuCompleted : FrameSubmissionGuarantee::QueueSubmitted,
                                          {}};
                if (cb) cb(res);
                return res;
            });

        // Hidden window check
        simulateHidden = true;
        auto rh = app.requestImmediateFrame({true, false});
        assert(rh.status == FrameSubmissionStatus::WindowHidden && !rh.ok() && submitCount == 1);
        auto rhAllow = app.requestImmediateFrame({true, true});
        assert(rhAllow.status == FrameSubmissionStatus::Presented && rhAllow.ok() && submitCount == 2);
        simulateHidden = false;

        // Reentrant coalescing from inside an active immediate frame
        triggerReentry = true;
        int outerDone = 0;
        auto rOuter = app.requestImmediateFrame({false, false}, [&](FrameSubmissionResult r) {
            ++outerDone;
            assert(r.status == FrameSubmissionStatus::Submitted);
        });
        assert(rOuter.status == FrameSubmissionStatus::Submitted && outerDone == 1);
        assert(submitCount == 4); // 1 outer + 1 coalesced follow-up (two reentrant calls merged into one)
        assert(lastOpts.waitForCompletion && lastOpts.allowWhileHidden);
        assert(deferredCb1 == 1 && deferredCb2 == 1 && deferredStatus1 == FrameSubmissionStatus::Presented);
        assert(!app.immediateFrameInProgress());

        // Reentrant coalescing from inside periodic FrameScope
        int periodicDeferred = 0;
        {
            detail::WindowAccess::FrameScope scope(&app);
            assert(app.immediateFrameInProgress());
            auto re = app.requestImmediateFrame({true, false}, [&](FrameSubmissionResult r) {
                ++periodicDeferred;
                assert(r.status == FrameSubmissionStatus::Presented);
            });
            assert(re.status == FrameSubmissionStatus::DeferredReentrancy);
            assert(submitCount == 4); // has not run yet until FrameScope exits
        }
        assert(submitCount == 5 && periodicDeferred == 1 && !app.immediateFrameInProgress());

        // Bounded reentrancy cap prevents infinite recursion
        infiniteReentry = true;
        auto rCap = app.requestImmediateFrame({false, false});
        infiniteReentry = false;
        assert(rCap.status == FrameSubmissionStatus::Submitted);
        assert(submitCount == 8); // 1 outer + 2 coalesced passes (3rd capped with Failed)
        assert(overflowCb == 3 && overflowStatus == FrameSubmissionStatus::Failed);

        // Detach clears queued deferred completions with WindowUnavailable
        int detachDeferred = 0;
        FrameSubmissionStatus detachStatus = FrameSubmissionStatus::Presented;
        {
            detail::WindowAccess::FrameScope scope(&app);
            auto re = app.requestImmediateFrame({true, false}, [&](FrameSubmissionResult r) {
                ++detachDeferred;
                detachStatus = r.status;
            });
            assert(re.status == FrameSubmissionStatus::DeferredReentrancy);
            detail::WindowAccess::detach(app);
        }
        assert(detachDeferred == 1 && detachStatus == FrameSubmissionStatus::WindowUnavailable);
        assert(app.requestImmediateFrame().status == FrameSubmissionStatus::WindowUnavailable);
    }

    // Cross-platform independent popup canvas & source-window presentation alpha contract
    {
        auto caps = queryPopupCanvasCapabilities();
        assert(caps.supported && caps.pointerTransparent && caps.preservesCaptureOnZeroAlpha);

        Host alphaApp;
        assert(alphaApp.windowAlpha() == 1.0f);
        assert(!alphaApp.setWindowAlpha(0.0f)); // detached

        float appliedAlpha = 1.0f;
        float appliedDuration = -1.0f;
        detail::WindowAccess::attachWindowAlpha(alphaApp, [&](float a, float d) {
            appliedAlpha = a;
            appliedDuration = d;
            return true;
        });
        assert(!alphaApp.setWindowAlpha(std::numeric_limits<float>::quiet_NaN()));
        assert(alphaApp.setWindowAlpha(-0.5f, 0.16f) && appliedAlpha == 0.0f &&
               std::abs(appliedDuration - 0.16f) < 0.001f && alphaApp.windowAlpha() == 0.0f);
        assert(alphaApp.setWindowAlpha(1.5f, -1.0f) && appliedAlpha == 1.0f &&
               appliedDuration == 0.0f && alphaApp.windowAlpha() == 1.0f);
        detail::WindowAccess::detach(alphaApp);
        assert(!alphaApp.setWindowAlpha(0.0f) && alphaApp.windowAlpha() == 1.0f);

        DrawList mainList, popupList;
        mainList.popupTarget = &popupList;
        mainList.popupRoom = 240.0f;
        popupList.popupFrame = {-40.0f, 12.0f, 140.0f, 110.0f};
        popupList.popupIgnoresMouse = true;
        assert(mainList.popupTarget->popupFrame.w == 140.0f && mainList.popupTarget->popupIgnoresMouse);
        popupList.clear();
        assert(popupList.popupFrame.w == 0.0f && !popupList.popupIgnoresMouse);
    }

    // Native fullscreen & drag-and-drop contract
    {
        struct DragFsHost : Host {
            int fsChanges = 0;
            bool lastFs = false;
            int dragEnters = 0, dragUpdates = 0, dragExits = 0, dragDrops = 0;
            DragData lastDrop{};
            void onWindowFullscreenChanged(bool fs) override { ++fsChanges; lastFs = fs; }
            uint32_t onDragEntered(const DragEvent&, const DragData&) override { ++dragEnters; return DragOperation::Copy; }
            uint32_t onDragUpdated(const DragEvent&, const DragData&) override { ++dragUpdates; return DragOperation::Copy; }
            void onDragExited() override { ++dragExits; }
            bool onDragPerformed(const DragEvent&, const DragData& d) override { ++dragDrops; lastDrop = d; return true; }
        } dfHost;

        assert(!dfHost.isWindowFullscreen());
        assert(!dfHost.setWindowFullscreen(true)); // detached
        bool backendFs = false;
        detail::WindowAccess::attachFullscreen(dfHost, [&](bool fs) {
            backendFs = fs;
            detail::WindowAccess::updateFullscreen(dfHost, fs);
            return true;
        });
        assert(dfHost.setWindowFullscreen(true) && backendFs && dfHost.isWindowFullscreen() && dfHost.fsChanges == 1 && dfHost.lastFs);
        detail::WindowAccess::updateFullscreen(dfHost, true); // duplicate ignored
        assert(dfHost.fsChanges == 1);
        assert(dfHost.setWindowFullscreen(false) && !backendFs && !dfHost.isWindowFullscreen() && dfHost.fsChanges == 2 && !dfHost.lastFs);

        DragData payload;
        payload.filePaths.push_back("/tmp/example.png");
        payload.isFile = true;
        DragEvent de{};
        de.x = 120; de.y = 240; de.allowedOps = DragOperation::Copy;
        assert(dfHost.onDragEntered(de, payload) == DragOperation::Copy && dfHost.dragEnters == 1);
        assert(dfHost.onDragUpdated(de, payload) == DragOperation::Copy && dfHost.dragUpdates == 1);
        assert(dfHost.onDragPerformed(de, payload) && dfHost.dragDrops == 1 && dfHost.lastDrop.filePaths.size() == 1);
        dfHost.onDragExited();
        assert(dfHost.dragExits == 1);

        assert(!dfHost.startDragSession(payload, DragOperation::Copy)); // detached
        uint32_t endedOp = DragOperation::None;
        detail::WindowAccess::attachDragSource(dfHost, [&](const DragData& d, uint32_t ops, const Image*, Vec2, DragSourceCompletion done) {
            assert(d.isFile && ops == DragOperation::Copy);
            if (done) done(DragOperation::Copy);
            return true;
        });
        assert(dfHost.startDragSession(payload, DragOperation::Copy, nullptr, {}, [&](uint32_t op) { endedOp = op; }));
        assert(endedOp == DragOperation::Copy);

        detail::WindowAccess::detach(dfHost);
        assert(!dfHost.setWindowFullscreen(true) && !dfHost.isWindowFullscreen());
        assert(!dfHost.startDragSession(payload, DragOperation::Copy));
    }
}
