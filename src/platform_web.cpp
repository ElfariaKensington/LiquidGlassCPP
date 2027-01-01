// Single-canvas host for Emscripten. See web/host.js for browser events.
#include "platform.hpp"
#include "web_lighting.hpp"
#include <emscripten.h>
#include <emscripten/html5.h>

namespace lg {
namespace {
struct Browser {
    PlatformApp* app = nullptr;
    AppLifecycleConfig lifecycle;
    MetalRenderer renderer;
    DrawList list;
    double previous = 0;
    web::PointerLight light;
    std::string clipboard;
    MenuBarStyleConfig style;
    MenuBarToggleBinding binding;
    MenuBarVisibility visibility = MenuBarVisibility::AlwaysHidden;
} host;

bool createContext() {
    EmscriptenWebGLContextAttributes attributes;
    emscripten_webgl_init_context_attributes(&attributes);
    attributes.majorVersion = 2;
    attributes.alpha = attributes.depth = attributes.stencil = attributes.antialias = false;
    attributes.powerPreference = EM_WEBGL_POWER_PREFERENCE_LOW_POWER;
    // Bind the supplied element, including canvases inside a shadow root.
    EM_ASM({ specialHTMLTargets["!lg"] = Module.canvas || document.getElementById("canvas"); });
    auto context = emscripten_webgl_create_context("!lg", &attributes);
    if (context <= 0 || emscripten_webgl_make_context_current(context) != EMSCRIPTEN_RESULT_SUCCESS)
        return false;
    EM_ASM({
        Module.lgFloat = !!(Module.lgEmbedded && navigator.gpu && matchMedia("(dynamic-range: high)").matches &&
            (GLctx.getExtension("EXT_color_buffer_float") || GLctx.getExtension("EXT_color_buffer_half_float")));
    });
    return true;
}

void wake() { EM_ASM({ Module.lgWake?.(); }); }

void send(InputEvent event, unsigned mods = 0) {
    if (!host.app) return;
    event.cmd = mods & 1;
    event.shift = mods & 2;
    event.alt = mods & 4;
    event.ctrl = mods & 8;
    host.app->onInput(event);
    wake();
}
} // namespace

extern "C" {
EMSCRIPTEN_KEEPALIVE void lg_extended(bool enabled) {
    if (!host.app) return;
    host.renderer.setExtendedOutput(enabled); // Present to the newly selected canvas.
    detail::WindowAccess::updateDisplayHeadroom(*host.app, enabled ? 1.7f : 1.f);
    wake();
}

EMSCRIPTEN_KEEPALIVE void lg_keyboard_focus(bool enabled) {
    if (!host.app) return;
    host.renderer.setKeyboardFocus(enabled);
}

EMSCRIPTEN_KEEPALIVE void lg_suspend(bool hidden) {
    if (!host.app) return;
    if (hidden) {
        host.light.leave();
        host.renderer.releaseTransientResources();
    }
}

EMSCRIPTEN_KEEPALIVE void lg_light(float x, float y, bool present) {
    if (!present) {
        if (!host.light.visible && host.light.remaining <= 0) return;
        host.light.leave();
        wake();
        return;
    }
    host.light.position = {x, y};
    host.light.visible = true;
    if (host.light.affectsAny || host.light.remaining > 0 || host.light.nearLitGlass({x, y}))
        wake();
}

EMSCRIPTEN_KEEPALIVE void lg_resize(int w, int h, float scale, bool rtl) {
    if (!host.app || w < 1 || h < 1 || scale <= 0) return;
    host.renderer.resize(w, h, scale);
    // The host places the canvas inside the CSS safe area.
    host.app->onSafeAreaChanged({}, rtl);
    host.app->setViewport(w / scale, h / scale);
    wake();
}

EMSCRIPTEN_KEEPALIVE void lg_preferences(bool dark, bool reduced, bool fullscreen) {
    if (!host.app) return;
    detail::WindowAccess::updatePreferences(*host.app, {reduced});
    detail::WindowAccess::updateFullscreen(*host.app, fullscreen);
    host.app->onInterfaceStyleChanged(dark);
    wake();
}

EMSCRIPTEN_KEEPALIVE void lg_pointer(int type, float x, float y, float dx, float dy,
                                    int clicks, unsigned mods) {
    auto e = InputEvent::signal(static_cast<InputEvent::Type>(type));
    e.x = x; e.y = y;
    e.dx = dx; e.dy = dy;
    e.clickCount = clicks;
    e.precise = e.type == InputEvent::Scroll;
    host.light.input(e);
    if (e.type != InputEvent::MouseMove) {
        send(std::move(e), mods);
        return;
    }
    if (!host.app) return;
    e.cmd = mods & 1;
    e.shift = mods & 2;
    e.alt = mods & 4;
    e.ctrl = mods & 8;
    host.app->onInput(e);
    if (host.app->frameDelay() == 0 || host.light.affectsAny ||
        host.light.remaining > 0 || host.light.nearLitGlass({x, y}))
        wake();
}

EMSCRIPTEN_KEEPALIVE int lg_editing() {
    if (!host.app || !host.app->wantsTextInput()) return 0;
    return host.app->secureTextInput() ? 2 : 1;
}

EMSCRIPTEN_KEEPALIVE void lg_key(unsigned code, unsigned mods, const char* text) {
    auto e = InputEvent::signal(InputEvent::KeyDown);
    e.keyCode = code;
    e.text = text;
    if (e.text.size() == 1) e.ch = e.text[0];
    send(std::move(e), mods);
}

EMSCRIPTEN_KEEPALIVE const char* lg_clipboard(const char* operation, const char* value) {
    if (!lg_editing()) return "";
    host.clipboard = value;
    lg_key(0, 1, operation);
    return host.clipboard.c_str();
}

EMSCRIPTEN_KEEPALIVE double lg_frame(double now) {
    if (!host.app) return -1;
    auto& app = *host.app;
    const float dt = host.previous ? std::clamp(float((now - host.previous) / 1000), .0001f, .1f) : 1.f / 60;
    host.previous = now;
    const bool fading = host.light.advance(dt, app.prefersReducedMotion());
    bool painted;
    {
        detail::WindowAccess::FrameScope scope(&app);
        app.tick(dt);
        app.buildDrawList(host.list, host.renderer);
        host.light.apply(host.list);
        painted = host.renderer.renderIfChanged(host.list);
    }
    EM_ASM({ Module.lgPainted($0, $1); }, int(host.list.cursorShape), painted);
    const double delay = fading ? 0 : app.frameDelay();
    // An idle tab has no animation clock. The first tap after a pause
    // should advance the press spring by one frame, not the whole pause.
    if (delay != 0) host.previous = 0;
    return delay;
}
} // extern "C"

int runPlatformApp(PlatformApp& app) { return runPlatformApp(app, {}); }

int runPlatformApp(PlatformApp& app, AppLifecycleConfig lifecycle) {
    if (host.app || !createContext() || !host.renderer.init(&app, 1)) {
        EM_ASM({ Module.lgError?.("Unable to initialize the WebGL 2 renderer."); });
        return 1;
    }
    host.app = &app;
    host.lifecycle = std::move(lifecycle);
    app.setFrameWake(wake);
    app.setWindowActionCallback([](int action) {
        EM_ASM({ Module.lgWindowAction?.($0); }, action);
    });
    detail::WindowAccess::updateDisplayHeadroom(app, 1);
    const auto& config = app.windowConfig();
    EM_ASM({ Module.lgStart($0, $1); }, config.minWidth, config.minHeight);
    // Existing main() functions keep the app and its callback state on the stack.
    emscripten_exit_with_live_runtime();
}

int runHeadlessSession(PlatformApp& app, float scale, const std::function<int(MetalRenderer&)>& fn) {
    if (host.app || !fn || scale <= 0 || !createContext()) return 1;
    MetalRenderer renderer;
    if (!renderer.init(nullptr, scale)) return 1;
    const auto& config = app.windowConfig();
    renderer.resize(int(config.defaultWidth * scale), int(config.defaultHeight * scale), scale);
    app.setViewport(config.defaultWidth, config.defaultHeight);
    return fn(renderer);
}

SystemPreferences querySystemPreferences() {
    return {bool(EM_ASM_INT({ return matchMedia("(prefers-reduced-motion: reduce)").matches; }))};
}
std::string getClipboardText() { return host.clipboard; }
void setClipboardText(const std::string& text) { host.clipboard = text; }
void triggerApplicationReopen() {
    if (host.lifecycle.onReopen) host.lifecycle.onReopen(host.app != nullptr);
    wake();
}
void requestApplicationQuit() {
    if (!host.app || (host.lifecycle.onQuitRequested && !host.lifecycle.onQuitRequested())) return;
    auto* app = std::exchange(host.app, nullptr);
    app->setFrameWake({});
    app->onWindowClosed();
    if (host.lifecycle.onWillTerminate) host.lifecycle.onWillTerminate();
}
size_t liveWindowCount() { return host.app ? 1 : 0; }

// A web canvas has no native application menu, child windows or OS services.
bool openApplicationWindow(std::shared_ptr<PlatformApp>) { return false; }
FileDialogCapabilities queryFileDialogCapabilities() { return {}; }
ShareCapabilities queryShareCapabilities() { return {}; }
AccessibilityCapabilities queryAccessibilityCapabilities() { return {}; }
PopupCanvasCapabilities queryPopupCanvasCapabilities() { return {}; }
DeviceAuthCapabilities queryDeviceAuthCapabilities() { return {}; }
DeviceAuthResult detail::verifyCurrentUserPasswordDirect(std::string password) {
    secureZeroString(password);
    return {};
}
SystemSessionCapabilities querySystemSessionCapabilities() { return {}; }
uint64_t addSystemSessionListener(SystemSessionHandler) { return 0; }
void removeSystemSessionListener(uint64_t) {}
MenuBarCapabilities queryMenuBarCapabilities() { return {}; }
bool setApplicationMenuBar(AppMenuBar) { return false; }
void clearApplicationMenuBar() {}
void refreshApplicationMenuBar() {}
void setMenuBarVisibility(MenuBarVisibility v) { host.visibility = v; }
MenuBarVisibility menuBarVisibility() { return host.visibility; }
void setMenuBarToggleBinding(MenuBarToggleBinding b) { host.binding = b; }
MenuBarToggleBinding menuBarToggleBinding() { return host.binding; }
void setMenuBarStyle(MenuBarStyleConfig s) { host.style = std::move(s); }
const MenuBarStyleConfig& menuBarStyle() { return host.style; }
void setMenuBarRevealed(bool) {}
bool isMenuBarRevealed() { return false; }
void toggleMenuBar() {}
NotificationCapabilities queryNotificationCapabilities() { return {}; }
void queryNotificationPermission(std::function<void(NotificationPermission, std::string)> done) {
    if (done) done(NotificationPermission::Unavailable, {});
}
void requestNotificationPermission(std::function<void(NotificationPermission, std::string)> done) {
    queryNotificationPermission(std::move(done));
}
void setForegroundNotificationPolicy(ForegroundNotificationPolicy) {}
void setNotificationActivationCallback(std::function<void(DesktopNotificationActivation)>) {}
void postDesktopNotification(DesktopNotificationRequest r, std::function<void(DesktopNotificationResult)> done) {
    if (done) done({NotificationPostStatus::Unavailable, r.id, {}});
}
void removeDesktopNotification(const std::string&) {}
} // namespace lg
