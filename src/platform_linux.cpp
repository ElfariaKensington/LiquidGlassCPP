#if defined(__linux__)
#include "elements.hpp"
#include "behind_window_tint.hpp"
#include <gio/gio.h>
#include <png.h>
#include <unistd.h>
#include <dlfcn.h>
#include <pwd.h>
#include <sys/stat.h>
#include <cctype>

#include <X11/Xlib.h>
#ifdef LG_USE_XSHAPE
#include <X11/extensions/shape.h>
#endif
#ifdef LG_USE_XINPUT2
#include <X11/extensions/XInput2.h>
#endif
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <X11/cursorfont.h>
#include <X11/XKBlib.h>
#include <GL/gl.h>
#include <GL/glx.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <map>

namespace lg {

#include "linux_desktop_services.inl"

namespace {

using GlxCreateContextAttribsARBProc = GLXContext (*)(Display*, GLXFBConfig, GLXContext, Bool, const int*);

struct LinuxClipboardState {
    Display* dpy = nullptr;
    Window win = 0;
    Atom aClipboard = None;
    Atom aUtf8 = None;
    Atom aTargets = None;
    Atom aProp = None;
    std::string text;
};

LinuxClipboardState& clipState() {
    static LinuxClipboardState s;
    return s;
}

float detectLinuxScale() {
    if (const char* gdk = std::getenv("GDK_SCALE")) {
        float v = std::strtof(gdk, nullptr);
        if (v >= 1.0f && v <= 4.0f) return v;
    }
    if (const char* qt = std::getenv("QT_SCALE_FACTOR")) {
        float v = std::strtof(qt, nullptr);
        if (v >= 1.0f && v <= 4.0f) return v;
    }
    return 1.0f;
}

void setBorderlessHints(Display* dpy, Window win) {
    struct MotifWmHints {
        unsigned long flags;
        unsigned long functions;
        unsigned long decorations;
        long inputMode;
        unsigned long status;
    } hints{2, 0, 0, 0, 0};
    Atom aMotif = XInternAtom(dpy, "_MOTIF_WM_HINTS", False);
    if (aMotif != None) {
        XChangeProperty(dpy, win, aMotif, aMotif, 32, PropModeReplace,
                        reinterpret_cast<const unsigned char*>(&hints), 5);
    }
}

void sendNetWmMoveResize(Display* dpy, Window win, int rootX, int rootY, int direction) {
    Atom aMove = XInternAtom(dpy, "_NET_WM_MOVERESIZE", False);
    if (aMove == None) return;
    XUngrabPointer(dpy, CurrentTime);
    XEvent ev{};
    ev.xclient.type = ClientMessage;
    ev.xclient.window = win;
    ev.xclient.message_type = aMove;
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = rootX;
    ev.xclient.data.l[1] = rootY;
    ev.xclient.data.l[2] = direction;
    ev.xclient.data.l[3] = Button1;
    ev.xclient.data.l[4] = 1;
    XSendEvent(dpy, DefaultRootWindow(dpy), False, SubstructureRedirectMask | SubstructureNotifyMask, &ev);
    XFlush(dpy);
}

void toggleMaximize(Display* dpy, Window win) {
    Atom aState = XInternAtom(dpy, "_NET_WM_STATE", False);
    Atom aHorz  = XInternAtom(dpy, "_NET_WM_STATE_MAXIMIZED_HORZ", False);
    Atom aVert  = XInternAtom(dpy, "_NET_WM_STATE_MAXIMIZED_VERT", False);
    if (aState == None) return;
    XEvent ev{};
    ev.xclient.type = ClientMessage;
    ev.xclient.window = win;
    ev.xclient.message_type = aState;
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = 2; // _NET_WM_STATE_TOGGLE
    ev.xclient.data.l[1] = (long)aHorz;
    ev.xclient.data.l[2] = (long)aVert;
    ev.xclient.data.l[3] = 1;
    XSendEvent(dpy, DefaultRootWindow(dpy), False, SubstructureRedirectMask | SubstructureNotifyMask, &ev);
    XFlush(dpy);
}

uint32_t mapKeySym(KeySym ks) {
    switch (ks) {
        case XK_Return:    return KeyCode::Return;
        case XK_KP_Enter:  return KeyCode::KeypadEnter;
        case XK_BackSpace: return KeyCode::Backspace;
        case XK_Tab: case XK_ISO_Left_Tab: return KeyCode::Tab;
        case XK_Escape:    return KeyCode::Escape;
        case XK_Home:      return KeyCode::Home;
        case XK_Delete:    return KeyCode::ForwardDelete;
        case XK_End:       return KeyCode::End;
        case XK_Left:      return KeyCode::LeftArrow;
        case XK_Right:     return KeyCode::RightArrow;
        case XK_Down:      return KeyCode::DownArrow;
        case XK_Up:        return KeyCode::UpArrow;
        default:           return 0;
    }
}

GLXContext createCoreContext(Display* dpy, GLXFBConfig fbc) {
    auto fn = reinterpret_cast<GlxCreateContextAttribsARBProc>(
        glXGetProcAddressARB(reinterpret_cast<const GLubyte*>("glXCreateContextAttribsARB")));
    if (fn) {
        const int attrs[] = {
            GLX_CONTEXT_MAJOR_VERSION_ARB, 3,
            GLX_CONTEXT_MINOR_VERSION_ARB, 3,
            GLX_CONTEXT_PROFILE_MASK_ARB,  GLX_CONTEXT_CORE_PROFILE_BIT_ARB,
            None
        };
        GLXContext ctx = fn(dpy, fbc, nullptr, True, attrs);
        if (ctx) return ctx;
    }
    return glXCreateNewContext(dpy, fbc, GLX_RGBA_TYPE, nullptr, True);
}

struct XShapeProcs {
    using CombineRectsFn = void(*)(Display*, Window, int, int, int, XRectangle*, int, int, int);
    using CombineMaskFn  = void(*)(Display*, Window, int, int, int, Pixmap, int);
    CombineRectsFn combineRects = nullptr;
    CombineMaskFn  combineMask  = nullptr;
    bool loaded = false;

    static XShapeProcs& get() {
        static XShapeProcs p;
        if (!p.loaded) {
            p.loaded = true;
            void* lib = dlopen("libXext.so.6", RTLD_LAZY | RTLD_LOCAL);
            if (!lib) lib = dlopen("libXext.so", RTLD_LAZY | RTLD_LOCAL);
            if (lib) {
                p.combineRects = reinterpret_cast<CombineRectsFn>(dlsym(lib, "XShapeCombineRectangles"));
                p.combineMask  = reinterpret_cast<CombineMaskFn>(dlsym(lib, "XShapeCombineMask"));
            }
        }
        return p;
    }
};

void setX11PopupPointerTransparent(Display* dpy, Window w, bool transparent) {
    if (!dpy || !w) return;
    auto& shape = XShapeProcs::get();
    constexpr int kShapeInput = 2;
    constexpr int kShapeSet   = 0;
    constexpr int kYXBanded   = 3;
    if (transparent) {
        if (shape.combineRects) shape.combineRects(dpy, w, kShapeInput, 0, 0, nullptr, 0, kShapeSet, kYXBanded);
    } else {
        if (shape.combineMask) shape.combineMask(dpy, w, kShapeInput, 0, 0, None, kShapeSet);
    }
}

} // namespace

std::string getClipboardText() {
    auto& cs = clipState();
    if (!cs.dpy || !cs.win || cs.aClipboard == None) return cs.text;
    Window owner = XGetSelectionOwner(cs.dpy, cs.aClipboard);
    if (owner == None || owner == cs.win) return cs.text;

    XConvertSelection(cs.dpy, cs.aClipboard, cs.aUtf8, cs.aProp, cs.win, CurrentTime);
    XFlush(cs.dpy);
    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(150);
    while (std::chrono::steady_clock::now() < deadline) {
        XEvent ev;
        if (XCheckTypedWindowEvent(cs.dpy, cs.win, SelectionNotify, &ev)) {
            if (ev.xselection.property == None) return cs.text;
            Atom actualType = None;
            int actualFmt = 0;
            unsigned long nItems = 0, bytesAfter = 0;
            unsigned char* data = nullptr;
            if (XGetWindowProperty(cs.dpy, cs.win, cs.aProp, 0, 1024 * 64, True, AnyPropertyType,
                                   &actualType, &actualFmt, &nItems, &bytesAfter, &data) == Success && data) {
                std::string res(reinterpret_cast<const char*>(data), (size_t)nItems);
                XFree(data);
                return res;
            }
            return cs.text;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return cs.text;
}

void setClipboardText(const std::string& text) {
    auto& cs = clipState();
    cs.text = text;
    if (cs.dpy && cs.win && cs.aClipboard != None) {
        XSetSelectionOwner(cs.dpy, cs.aClipboard, cs.win, CurrentTime);
        XFlush(cs.dpy);
    }
}

namespace {
struct LinuxMenuBarState {
    AppMenuBar menuBar;
    uint64_t revision = 0;
    MenuBarVisibility visibility = MenuBarVisibility::AutoToggle;
    MenuBarToggleBinding toggleBinding = MenuBarToggleBinding::altKey();
    MenuBarStyleConfig style{};
    bool revealed = false;
    uint64_t revealRevision = 0;
    bool globalMenuActive = false;
};
static LinuxMenuBarState& linuxMenuBar() {
    static LinuxMenuBarState st;
    return st;
}

struct LinuxWindow {
    Display* dpy;
    int screen;
    Window win = 0, owner = 0, sheet = 0;
    Colormap colormap = 0;
    Atom aDel = None;
    GLXContext glCtx = nullptr;
    std::shared_ptr<PlatformApp> retained;
    PlatformApp& app;
    std::unique_ptr<MetalRenderer> renderer;
    DrawList drawList;
    float scale = detectLinuxScale();
    int winW = 0, winH = 0;
    Cursor iBeam = 0;
    bool textCursor = false, running = true, focused = false;
    Time lastClickTime = 0;
    int lastClickX = 0, lastClickY = 0, clickCount = 1;
    unsigned int trackedButton = 0;
    std::chrono::steady_clock::time_point lastFrame = std::chrono::steady_clock::now();
    AppMenuBarView menuBarView;
    uint64_t menuBarRevision = 0;
    uint64_t menuRevealRevision = 0;
    bool altDownSolo = false;
    std::unique_ptr<LinuxGlobalMenuExporter> globalMenu;
    struct ResizeAnim {
        bool active = false;
        std::chrono::steady_clock::time_point startTime{};
        float duration = 0.20f;
        float startW = 0.0f;
        float startH = 0.0f;
        float targetW = 0.0f;
        float targetH = 0.0f;
        bool preserveTopEdge = true;
        int anchorBottomY = 0;
        int anchorX = 0;
    } resizeAnim;
    GLXFBConfig fbc_ = nullptr;
    DrawList popupList;
    Window popupWin = 0;
    Colormap popupColormap = 0;
    bool popupMapped = false;
    bool needsRepaint = true;
    bool popupIgnoresMouse = false;
    int popupX = 0, popupY = 0, popupW = 0, popupH = 0;
    float windowAlpha = 1.0f;
    struct AlphaAnim {
        bool active = false;
        std::chrono::steady_clock::time_point startTime{};
        float duration = 0.0f;
        float startAlpha = 1.0f;
        float targetAlpha = 1.0f;
    } alphaAnim;
    bool fullscreen = false;
    Atom aNetWmState = None;
    Atom aNetWmStateFullscreen = None;
    Atom aXdndAware = None, aXdndEnter = None, aXdndPosition = None, aXdndStatus = None;
    Atom aXdndLeave = None, aXdndDrop = None, aXdndFinished = None, aXdndSelection = None;
    Atom aXdndActionCopy = None, aUriList = None, aUtf8String = None, aXdndProp = None;
    Window xdndSource = 0;
    Atom xdndTargetType = None;
    int xdndX = 0, xdndY = 0;
    bool xdndHasEntered = false;
    bool xdndPendingDrop = false;
    DragData xdndData;
    int lastRootX = INT32_MIN, lastRootY = INT32_MIN;
    int lastSampleW = 0, lastSampleH = 0;
    std::chrono::steady_clock::time_point lastTintRefresh{};

    void refreshBehindWindowTint(bool force = false);

    void updateWindowCorners() {
#ifdef LG_USE_XSHAPE
        int eventBase = 0, errorBase = 0;
        if (!XShapeQueryExtension(dpy, &eventBase, &errorBase)) return;
        const int radius = fullscreen ? 0 : std::clamp(
            int(std::lround(app.windowConfig().cornerRadius * scale)), 0, std::min(winW, winH) / 2);
        if (radius == 0) {
            XShapeCombineMask(dpy, win, ShapeBounding, 0, 0, None, ShapeSet);
            return;
        }
        std::vector<XRectangle> rows;
        rows.reserve(2 * radius + 1);
        auto append = [&](int y, int inset, int height) {
            if (height > 0) rows.push_back({short(inset), short(y), static_cast<unsigned short>(winW - 2 * inset),
                                            static_cast<unsigned short>(height)});
        };
        auto insetAt = [&](int y) {
            const float dy = radius - y - .5f;
            return int(std::ceil(radius - std::sqrt(radius * float(radius) - dy * dy) - .5f));
        };
        for (int y = 0; y < radius; ++y) append(y, insetAt(y), 1);
        append(radius, 0, winH - 2 * radius);
        for (int y = radius - 1; y >= 0; --y) append(winH - y - 1, insetAt(y), 1);
        XShapeCombineRectangles(dpy, win, ShapeBounding, 0, 0, rows.data(), int(rows.size()), ShapeSet, YXBanded);
#endif
    }

    bool setWindowFullscreen(bool enable) {
        if (!running || !dpy || !win || aNetWmState == None || aNetWmStateFullscreen == None) return false;
        XEvent ev{};
        ev.xclient.type = ClientMessage;
        ev.xclient.window = win;
        ev.xclient.message_type = aNetWmState;
        ev.xclient.format = 32;
        ev.xclient.data.l[0] = enable ? 1 : 0; // _NET_WM_STATE_ADD / _NET_WM_STATE_REMOVE
        ev.xclient.data.l[1] = static_cast<long>(aNetWmStateFullscreen);
        ev.xclient.data.l[2] = 0;
        ev.xclient.data.l[3] = 1;
        XSendEvent(dpy, RootWindow(dpy, screen), False,
                   SubstructureRedirectMask | SubstructureNotifyMask, &ev);
        XFlush(dpy);
        if (fullscreen != enable) {
            fullscreen = enable;
            updateWindowCorners();
            detail::WindowAccess::updateFullscreen(app, fullscreen);
        }
        return true;
    }

    void syncFullscreenFromProperty() {
        if (!dpy || !win || aNetWmState == None || aNetWmStateFullscreen == None) return;
        Atom actualType = None;
        int actualFormat = 0;
        unsigned long nitems = 0, bytesAfter = 0;
        unsigned char* prop = nullptr;
        bool isFs = false;
        if (XGetWindowProperty(dpy, win, aNetWmState, 0, 1024, False, XA_ATOM,
                               &actualType, &actualFormat, &nitems, &bytesAfter, &prop) == Success && prop) {
            auto* atoms = reinterpret_cast<Atom*>(prop);
            for (unsigned long i = 0; i < nitems; ++i) {
                if (atoms[i] == aNetWmStateFullscreen) { isFs = true; break; }
            }
            XFree(prop);
        }
        if (fullscreen != isFs) {
            fullscreen = isFs;
            updateWindowCorners();
            detail::WindowAccess::updateFullscreen(app, fullscreen);
        }
    }

    static std::string decodeUriPercent(const std::string& s) {
        std::string out;
        out.reserve(s.size());
        auto hex = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return -1;
        };
        for (size_t i = 0; i < s.size(); ++i) {
            if (s[i] == '%' && i + 2 < s.size()) {
                int hi = hex(s[i + 1]), lo = hex(s[i + 2]);
                if (hi >= 0 && lo >= 0) {
                    out.push_back(static_cast<char>((hi << 4) | lo));
                    i += 2;
                    continue;
                }
            }
            out.push_back(s[i]);
        }
        return out;
    }

    void sendXdndStatus(Window source, uint32_t ops) {
        if (!source) return;
        XEvent reply{};
        reply.xclient.type = ClientMessage;
        reply.xclient.window = source;
        reply.xclient.message_type = aXdndStatus;
        reply.xclient.format = 32;
        reply.xclient.data.l[0] = static_cast<long>(win);
        reply.xclient.data.l[1] = ops != 0 ? 1 : 0;
        reply.xclient.data.l[4] = ops != 0 ? static_cast<long>(aXdndActionCopy) : 0;
        XSendEvent(dpy, source, False, NoEventMask, &reply);
        XFlush(dpy);
    }

    void sendXdndFinished(Window source, bool accepted) {
        if (!source) return;
        XEvent reply{};
        reply.xclient.type = ClientMessage;
        reply.xclient.window = source;
        reply.xclient.message_type = aXdndFinished;
        reply.xclient.format = 32;
        reply.xclient.data.l[0] = static_cast<long>(win);
        reply.xclient.data.l[1] = accepted ? 1 : 0;
        reply.xclient.data.l[2] = accepted ? static_cast<long>(aXdndActionCopy) : 0;
        XSendEvent(dpy, source, False, NoEventMask, &reply);
        XFlush(dpy);
    }

    void applyAlphaNow(float alpha) {
        if (!dpy || !win) return;
        alpha = clampf(alpha, 0.0f, 1.0f);
        windowAlpha = alpha;
        Atom aOpacity = XInternAtom(dpy, "_NET_WM_WINDOW_OPACITY", False);
        if (aOpacity == None) return;
        if (alpha >= 0.999f) {
            XDeleteProperty(dpy, win, aOpacity);
        } else {
            uint32_t cardinal = static_cast<uint32_t>(std::round(alpha * 4294967295.0));
            unsigned long val = static_cast<unsigned long>(cardinal);
            XChangeProperty(dpy, win, aOpacity, XA_CARDINAL, 32, PropModeReplace,
                            reinterpret_cast<unsigned char*>(&val), 1);
        }
        XFlush(dpy);
    }

    bool setWindowAlpha(float alpha, float durationSeconds) {
        if (!running || !dpy || !win) return false;
        alpha = clampf(alpha, 0.0f, 1.0f);
        bool shouldAnimate = durationSeconds > 0.001f && !app.prefersReducedMotion();
        if (!shouldAnimate || std::abs(alpha - windowAlpha) < 0.002f) {
            alphaAnim.active = false;
            applyAlphaNow(alpha);
            return true;
        }
        alphaAnim.active = true;
        alphaAnim.startTime = std::chrono::steady_clock::now();
        alphaAnim.duration = durationSeconds;
        alphaAnim.startAlpha = windowAlpha;
        alphaAnim.targetAlpha = alpha;
        return true;
    }

    void stepAlphaAnimation(std::chrono::steady_clock::time_point now) {
        if (!alphaAnim.active || !running) return;
        float elapsed = std::chrono::duration<float>(now - alphaAnim.startTime).count();
        float t = alphaAnim.duration > 0.0001f ? std::clamp(elapsed / alphaAnim.duration, 0.0f, 1.0f) : 1.0f;
        float eased = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
        applyAlphaNow(alphaAnim.startAlpha + (alphaAnim.targetAlpha - alphaAnim.startAlpha) * eased);
        if (t >= 1.0f) alphaAnim.active = false;
    }

    float computePopupRoom() const {
        if (!dpy || !win || scale <= 0.0f) return 0.0f;
        int rx = 0, ry = 0;
        Window child = 0;
        XTranslateCoordinates(dpy, win, RootWindow(dpy, screen), 0, 0, &rx, &ry, &child);
        int dispW = DisplayWidth(dpy, screen);
        return std::max(0.0f, float(dispW - (rx + winW)) / scale);
    }

    void destroyPopupWindow() {
        if (popupWin) {
            if (popupMapped) { XUnmapWindow(dpy, popupWin); popupMapped = false; }
            XDestroyWindow(dpy, popupWin);
            popupWin = 0;
        }
        if (popupColormap) {
            XFreeColormap(dpy, popupColormap);
            popupColormap = 0;
        }
        popupW = popupH = 0;
        popupIgnoresMouse = false;
    }

    void syncPopupAfterRender() {
        const Rect b = popupList.popupFrame;
        const bool ownerActive = running && (focused || trackedButton != 0);
        if (b.w <= 0.0f || b.h <= 0.0f || !ownerActive || !fbc_ || !renderer || !glCtx) {
            if (popupWin && popupMapped) {
                XUnmapWindow(dpy, popupWin);
                popupMapped = false;
                XFlush(dpy);
            }
            return;
        }
        int rx = 0, ry = 0;
        Window child = 0;
        XTranslateCoordinates(dpy, win, RootWindow(dpy, screen), 0, 0, &rx, &ry, &child);
        int sx = rx + (int)std::round(b.x * scale);
        int sy = ry + (int)std::round(b.y * scale);
        int pw = std::max(2, (int)std::round(b.w * scale));
        int ph = std::max(2, (int)std::round(b.h * scale));
        if (!popupWin) {
            XVisualInfo* vi = glXGetVisualFromFBConfig(dpy, fbc_);
            if (!vi) return;
            XSetWindowAttributes swa{};
            swa.colormap = XCreateColormap(dpy, RootWindow(dpy, vi->screen), vi->visual, AllocNone);
            swa.border_pixel = 0;
            swa.background_pixel = 0;
            swa.override_redirect = True;
            swa.event_mask = ButtonPressMask | ButtonReleaseMask | PointerMotionMask | LeaveWindowMask;
            popupWin = XCreateWindow(dpy, RootWindow(dpy, vi->screen), sx, sy,
                                     (unsigned int)pw, (unsigned int)ph, 0, vi->depth,
                                     InputOutput, vi->visual,
                                     CWColormap | CWBorderPixel | CWBackPixel | CWOverrideRedirect | CWEventMask,
                                     &swa);
            XFree(vi);
            popupColormap = swa.colormap;
            if (!popupWin) return;
            if (XWMHints* hints = XAllocWMHints()) {
                hints->flags = InputHint;
                hints->input = False;
                XSetWMHints(dpy, popupWin, hints);
                XFree(hints);
            }
            Atom aType = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE", False);
            Atom aPopup = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_POPUP_MENU", False);
            if (aType != None && aPopup != None) {
                XChangeProperty(dpy, popupWin, aType, XA_ATOM, 32, PropModeReplace,
                                reinterpret_cast<unsigned char*>(&aPopup), 1);
            }
            popupIgnoresMouse = popupList.popupIgnoresMouse;
            setX11PopupPointerTransparent(dpy, popupWin, popupIgnoresMouse);
            popupX = sx; popupY = sy; popupW = pw; popupH = ph;
        } else {
            if (popupIgnoresMouse != popupList.popupIgnoresMouse) {
                popupIgnoresMouse = popupList.popupIgnoresMouse;
                setX11PopupPointerTransparent(dpy, popupWin, popupIgnoresMouse);
            }
            if (sx != popupX || sy != popupY || pw != popupW || ph != popupH) {
                XMoveResizeWindow(dpy, popupWin, sx, sy, (unsigned int)pw, (unsigned int)ph);
                popupX = sx; popupY = sy; popupW = pw; popupH = ph;
            }
        }
        if (!popupMapped) {
            XMapRaised(dpy, popupWin);
            popupMapped = true;
        } else {
            XRaiseWindow(dpy, popupWin);
        }
        if (glXMakeCurrent(dpy, popupWin, glCtx)) {
            renderer->renderPopup((void*)1, popupList);
            glXSwapBuffers(dpy, popupWin);
            glXMakeCurrent(dpy, win, glCtx);
        }
    }

    void handlePopupEvent(XEvent& ev) {
        if (!running || popupIgnoresMouse) return;
        int ox = 0, oy = 0;
        Window child = 0;
        auto toOwner = [&](int px, int py) -> Vec2 {
            XTranslateCoordinates(dpy, popupWin, win, px, py, &ox, &oy, &child);
            return {float(ox) / scale, float(oy) / scale};
        };
        auto fillMods = [](InputEvent& ie, unsigned int st) {
            ie.shift = (st & ShiftMask) != 0;
            ie.ctrl  = (st & ControlMask) != 0;
            ie.alt   = (st & Mod1Mask) != 0;
            ie.cmd   = (st & Mod4Mask) != 0;
        };
        if (ev.type == MotionNotify) {
            Vec2 p = toOwner(ev.xmotion.x, ev.xmotion.y);
            InputEvent ie{};
            ie.type = InputEvent::MouseMove;
            ie.x = p.x; ie.y = p.y;
            fillMods(ie, ev.xmotion.state);
            app.onInput(ie);
        } else if (ev.type == ButtonPress) {
            unsigned int btn = ev.xbutton.button;
            Vec2 p = toOwner(ev.xbutton.x, ev.xbutton.y);
            InputEvent ie{};
            ie.x = p.x; ie.y = p.y;
            fillMods(ie, ev.xbutton.state);
            if (btn == 4 || btn == 5 || btn == 6 || btn == 7) {
                ie.type = InputEvent::Scroll;
                if (btn == 4) ie.dy = 24.0f;
                else if (btn == 5) ie.dy = -24.0f;
                else if (btn == 6) ie.dx = 24.0f;
                else ie.dx = -24.0f;
                app.onInput(ie);
            } else if (btn == Button1 || btn == Button2 || btn == Button3) {
                ie.type = btn == Button1 ? InputEvent::MouseDown
                        : btn == Button2 ? InputEvent::MiddleMouseDown
                                         : InputEvent::ContextMenu;
                ie.clickCount = 1;
                app.onInput(ie);
            }
        } else if (ev.type == ButtonRelease) {
            unsigned int btn = ev.xbutton.button;
            if (btn == Button1 || btn == Button2 || btn == Button3) {
                Vec2 p = toOwner(ev.xbutton.x, ev.xbutton.y);
                InputEvent ie{};
                ie.type = btn == Button2 ? InputEvent::MiddleMouseUp : InputEvent::MouseUp;
                ie.x = p.x; ie.y = p.y;
                fillMods(ie, ev.xbutton.state);
                app.onInput(ie);
            }
        }
    }

    void applySizeHints(int minW, int minH, int maxW, int maxH) {
        if (XSizeHints* sh = XAllocSizeHints()) {
            const auto& wc = app.windowConfig();
            if (wc.resizable) {
                sh->flags = PMinSize;
                sh->min_width  = std::min(minW, (int)std::round(wc.minWidth * scale));
                sh->min_height = std::min(minH, (int)std::round(wc.minHeight * scale));
            } else {
                sh->flags = PMinSize | PMaxSize;
                sh->min_width  = std::max(1, minW);
                sh->min_height = std::max(1, minH);
                sh->max_width  = std::max(sh->min_width, maxW);
                sh->max_height = std::max(sh->min_height, maxH);
            }
            XSetWMNormalHints(dpy, win, sh);
            XFree(sh);
        }
    }

    void setWindowTitle(const std::string& title) {
        XStoreName(dpy, win, title.c_str());
        Atom netWmName = XInternAtom(dpy, "_NET_WM_NAME", False);
        Atom utf8 = XInternAtom(dpy, "UTF8_STRING", False);
        if (netWmName != None && utf8 != None) {
            XChangeProperty(dpy, win, netWmName, utf8, 8, PropModeReplace,
                            reinterpret_cast<const unsigned char*>(title.data()), (int)title.size());
        }
        XFlush(dpy);
    }

    void activate(bool bringAppToFront) {
        XMapRaised(dpy, win);
        if (bringAppToFront) {
            Atom netActive = XInternAtom(dpy, "_NET_ACTIVE_WINDOW", False);
            if (netActive != None) {
                XEvent ev{};
                ev.type = ClientMessage;
                ev.xclient.window = win;
                ev.xclient.message_type = netActive;
                ev.xclient.format = 32;
                ev.xclient.data.l[0] = 1; // source indication: application
                ev.xclient.data.l[1] = CurrentTime;
                ev.xclient.data.l[2] = 0;
                XSendEvent(dpy, RootWindow(dpy, screen), False,
                           SubstructureRedirectMask | SubstructureNotifyMask, &ev);
            }
        }
        XFlush(dpy);
    }

    bool applyGeometryNow(int w, int h, bool preserveTopEdge, int anchorX, int anchorBottomY,
                          int hintMinW, int hintMinH, int hintMaxW, int hintMaxH) {
        w = std::max(1, w);
        h = std::max(1, h);
        applySizeHints(hintMinW, hintMinH, hintMaxW, hintMaxH);
        if (preserveTopEdge) {
            XResizeWindow(dpy, win, (unsigned int)w, (unsigned int)h);
        } else {
            int newY = anchorBottomY - h;
            XMoveResizeWindow(dpy, win, anchorX, newY, (unsigned int)w, (unsigned int)h);
        }
        winW = w;
        winH = h;
        app.setViewport((float)winW / scale, (float)winH / scale);
        if (renderer) renderer->resize(winW, winH, scale);
        XFlush(dpy);
        return true;
    }

    bool setContentSize(float widthPt, float heightPt, WindowResizeOptions options) {
        if (!running || !win) return false;
        int targetW = std::max(1, (int)std::round(widthPt * scale));
        int targetH = std::max(1, (int)std::round(heightPt * scale));
        if (std::abs(winW - targetW) <= 1 && std::abs(winH - targetH) <= 1) {
            resizeAnim.active = false;
            return true;
        }
        int rx = 0, ry = 0;
        Window child = 0;
        XTranslateCoordinates(dpy, win, RootWindow(dpy, screen), 0, 0, &rx, &ry, &child);
        int bottomY = ry + winH;
        bool shouldAnimate = options.animated && !app.prefersReducedMotion();
        if (!shouldAnimate) {
            resizeAnim.active = false;
            return applyGeometryNow(targetW, targetH, options.preserveTopEdge, rx, bottomY,
                                    targetW, targetH, targetW, targetH);
        }
        resizeAnim.active = true;
        resizeAnim.startTime = std::chrono::steady_clock::now();
        resizeAnim.duration = options.durationSeconds > 0.0f ? options.durationSeconds : 0.20f;
        resizeAnim.startW = (float)winW;
        resizeAnim.startH = (float)winH;
        resizeAnim.targetW = (float)targetW;
        resizeAnim.targetH = (float)targetH;
        resizeAnim.preserveTopEdge = options.preserveTopEdge;
        resizeAnim.anchorX = rx;
        resizeAnim.anchorBottomY = bottomY;
        return true;
    }

    void stepResizeAnimation(std::chrono::steady_clock::time_point now) {
        if (!resizeAnim.active || !running) return;
        float elapsed = std::chrono::duration<float>(now - resizeAnim.startTime).count();
        float t = resizeAnim.duration > 0.0001f ? std::clamp(elapsed / resizeAnim.duration, 0.0f, 1.0f) : 1.0f;
        float eased = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
        int curW = std::max(1, (int)std::round(resizeAnim.startW + (resizeAnim.targetW - resizeAnim.startW) * eased));
        int curH = std::max(1, (int)std::round(resizeAnim.startH + (resizeAnim.targetH - resizeAnim.startH) * eased));
        if (t >= 1.0f) {
            resizeAnim.active = false;
            int tw = (int)std::round(resizeAnim.targetW);
            int th = (int)std::round(resizeAnim.targetH);
            applyGeometryNow(tw, th, resizeAnim.preserveTopEdge, resizeAnim.anchorX, resizeAnim.anchorBottomY,
                             tw, th, tw, th);
        } else {
            int minW = std::min((int)resizeAnim.startW, (int)resizeAnim.targetW);
            int minH = std::min((int)resizeAnim.startH, (int)resizeAnim.targetH);
            int maxW = std::max((int)resizeAnim.startW, (int)resizeAnim.targetW);
            int maxH = std::max((int)resizeAnim.startH, (int)resizeAnim.targetH);
            applyGeometryNow(curW, curH, resizeAnim.preserveTopEdge, resizeAnim.anchorX, resizeAnim.anchorBottomY,
                             minW, minH, maxW, maxH);
        }
    }

    LinuxWindow(Display* display, PlatformApp& target, std::shared_ptr<PlatformApp> child, Window parent)
        : dpy(display), screen(DefaultScreen(display)), owner(parent), retained(std::move(child)), app(target) {}

#ifdef XI_GesturePinchBegin
    double pinchScale = 1;
    template<class Gesture> void gesture(const Gesture& g) {
        if (sheet || !running) return;
        constexpr bool pinch = std::is_same_v<Gesture,XIGesturePinchEvent>;
        int begin = pinch ? XI_GesturePinchBegin : XI_GestureSwipeBegin;
        int end = pinch ? XI_GesturePinchEnd : XI_GestureSwipeEnd;
        auto e = InputEvent::signal(pinch ? InputEvent::Magnify : InputEvent::Swipe);
        e.phase = g.evtype == begin ? ScrollPhase::Began :
                  g.evtype != end ? ScrollPhase::Changed :
                  g.flags & (pinch ? XIGesturePinchEventCancelled : XIGestureSwipeEventCancelled)
                      ? ScrollPhase::Cancelled : ScrollPhase::Ended;
        e.precise = true;
        if (g.detail > 0) {
            e.contactCount = g.detail;
            e.contactSource = GestureContactSource::GestureParticipants;
        }
        e.x = g.event_x/scale;
        e.y = g.event_y/scale;
        e.dx = g.delta_x/scale;
        e.dy = g.delta_y/scale;
        if constexpr (pinch) {
            if (g.evtype == begin) pinchScale = 1;
            if (g.scale > 0 && e.phase != ScrollPhase::Cancelled) {
                e.magnification = float(g.scale/pinchScale-1);
                pinchScale = g.scale;
            }
        }
        app.onInput(e);
    }
#endif
    bool init(GLXFBConfig fbc) {
        fbc_ = fbc;
        XVisualInfo* vi = glXGetVisualFromFBConfig(dpy, fbc);
        if (!vi) return false;

        const auto& wc = app.windowConfig();
        winW = (int)std::round(wc.defaultWidth * scale);
        winH = (int)std::round(wc.defaultHeight * scale);

        XSetWindowAttributes swa{};
        swa.colormap = XCreateColormap(dpy, RootWindow(dpy, vi->screen), vi->visual, AllocNone);
        swa.border_pixel = 0;
        swa.background_pixel = 0;
        swa.event_mask = ExposureMask | StructureNotifyMask | PropertyChangeMask | KeyPressMask | KeyReleaseMask |
                         ButtonPressMask | ButtonReleaseMask | PointerMotionMask |
                         LeaveWindowMask | FocusChangeMask;

        int posX = 120, posY = 100;
        if (wc.openAtCursor && !owner) {
            Window rr = 0, rc = 0;
            int rx = 0, ry = 0, wx = 0, wy = 0;
            unsigned int mask = 0;
            if (XQueryPointer(dpy, RootWindow(dpy, vi->screen), &rr, &rc, &rx, &ry, &wx, &wy, &mask)) {
                int dispW = DisplayWidth(dpy, vi->screen);
                int dispH = DisplayHeight(dpy, vi->screen);
                int pad = (int)std::round(12.0f * scale);
                int barOff = (int)std::round(26.0f * scale);
                int maxX = std::max(pad, dispW - pad - winW);
                int maxY = std::max(pad, dispH - pad - winH);
                posX = std::clamp(rx - winW / 2, pad, maxX);
                posY = std::clamp(ry - barOff, pad, maxY);
            }
        }
        win = XCreateWindow(dpy, RootWindow(dpy, vi->screen), posX, posY, (unsigned int)winW, (unsigned int)winH,
                                   0, vi->depth, InputOutput, vi->visual,
                                   CWColormap | CWBorderPixel | CWBackPixel | CWEventMask, &swa);
        XFree(vi);
        colormap = swa.colormap;
        XStoreName(dpy, win, wc.title.c_str());
        setBorderlessHints(dpy, win);
        updateWindowCorners();
        if (XSizeHints* sh = XAllocSizeHints()) {
            sh->flags = PMinSize | (wc.resizable ? 0 : PMaxSize);
            sh->min_width  = wc.resizable ? (int)std::round(wc.minWidth * scale) : winW;
            sh->min_height = wc.resizable ? (int)std::round(wc.minHeight * scale) : winH;
            if (!wc.resizable) {
                sh->max_width  = winW;
                sh->max_height = winH;
            }
            XSetWMNormalHints(dpy, win, sh);
            XFree(sh);
        }

        aDel = XInternAtom(dpy, "WM_DELETE_WINDOW", False);
        XSetWMProtocols(dpy, win, &aDel, 1);
        aNetWmState = XInternAtom(dpy, "_NET_WM_STATE", False);
        aNetWmStateFullscreen = XInternAtom(dpy, "_NET_WM_STATE_FULLSCREEN", False);
        aXdndAware = XInternAtom(dpy, "XdndAware", False);
        aXdndEnter = XInternAtom(dpy, "XdndEnter", False);
        aXdndPosition = XInternAtom(dpy, "XdndPosition", False);
        aXdndStatus = XInternAtom(dpy, "XdndStatus", False);
        aXdndLeave = XInternAtom(dpy, "XdndLeave", False);
        aXdndDrop = XInternAtom(dpy, "XdndDrop", False);
        aXdndFinished = XInternAtom(dpy, "XdndFinished", False);
        aXdndSelection = XInternAtom(dpy, "XdndSelection", False);
        aXdndActionCopy = XInternAtom(dpy, "XdndActionCopy", False);
        aUriList = XInternAtom(dpy, "text/uri-list", False);
        aUtf8String = XInternAtom(dpy, "UTF8_STRING", False);
        aXdndProp = XInternAtom(dpy, "LG_XDND_DATA", False);
        Atom xdndVersion = 5;
        XChangeProperty(dpy, win, aXdndAware, XA_ATOM, 32, PropModeReplace,
                        reinterpret_cast<unsigned char*>(&xdndVersion), 1);

        if (owner) {
            XSetTransientForHint(dpy,win,owner);
            Atom state = XInternAtom(dpy,"_NET_WM_STATE",False);
            Atom modal = XInternAtom(dpy,"_NET_WM_STATE_MODAL",False);
            XChangeProperty(dpy,win,state,XA_ATOM,32,PropModeReplace,
                            reinterpret_cast<unsigned char*>(&modal),1);
        }
        glCtx = createCoreContext(dpy,fbc);
        if (!glCtx) return false;
        XMapWindow(dpy,win);
        if (!glXMakeCurrent(dpy,win,glCtx)) return false;
        renderer = std::make_unique<MetalRenderer>();
        if (!renderer->init((void*)1,scale)) return false;
        renderer->resize(winW,winH,scale);
        iBeam = XCreateFontCursor(dpy,XC_xterm);
        refreshBehindWindowTint(true);
        return true;
    }
    ~LinuxWindow() {
        destroyPopupWindow();
        if (renderer) {
            glXMakeCurrent(dpy,win,glCtx);
            renderer.reset();
            glXMakeCurrent(dpy,None,nullptr);
        }
        if (glCtx) glXDestroyContext(dpy,glCtx);
        if (iBeam) XFreeCursor(dpy,iBeam);
        if (win) XDestroyWindow(dpy,win);
        if (colormap) XFreeColormap(dpy,colormap);
    }
    void cancelCapture() {
        if (!trackedButton) return;
        trackedButton = 0;
        XUngrabPointer(dpy,CurrentTime);
        app.onInput(InputEvent::signal(InputEvent::Cancel));
    }
    void syncMenuBar() {
        if (!app.windowConfig().showsApplicationMenuBar || fullscreen) {
            if (menuBarView.hasMenus()) menuBarView.setMenuBar({});
            menuBarRevision = 0;
            detail::WindowAccess::updateApplicationMenuBarInset(app, 0);
            return;
        }
        auto& st = linuxMenuBar();
        if (menuBarRevision != st.revision) {
            menuBarView.setMenuBar(st.menuBar);
            if (globalMenu) globalMenu->setMenuBar(st.menuBar);
            menuBarRevision = st.revision;
        }
        menuBarView.visibility = st.visibility;
        menuBarView.toggleBinding = st.toggleBinding;
        menuBarView.style = st.style;
        menuBarView.deferredToGlobalMenu = st.style.preferGlobalMenuOnLinux && st.globalMenuActive;
        if (menuRevealRevision != st.revealRevision) {
            menuBarView.setRevealed(st.revealed);
            menuRevealRevision = st.revealRevision;
        }
    }

    void handle(XEvent& ev) {
        if (ev.type == Expose || ev.type == MapNotify || ev.type == ConfigureNotify)
            needsRepaint = true;
        const auto& wc = app.windowConfig();
        if (ev.type == ClientMessage && (Atom)ev.xclient.data.l[0] == aDel) {
            if (!sheet) running = false;
            return;
        }
        if (ev.type == PropertyNotify && ev.xproperty.atom == aNetWmState) {
            syncFullscreenFromProperty();
            return;
        }
        if (ev.type == ClientMessage && ev.xclient.message_type == aXdndEnter) {
            xdndSource = static_cast<Window>(ev.xclient.data.l[0]);
            xdndTargetType = aUriList;
            xdndHasEntered = false;
            xdndPendingDrop = false;
            xdndData = {};
            bool moreTypes = (ev.xclient.data.l[1] & 1) != 0;
            bool foundUri = false, foundText = false;
            if (!moreTypes) {
                for (int i = 2; i < 5; ++i) {
                    Atom t = static_cast<Atom>(ev.xclient.data.l[i]);
                    if (t == aUriList) foundUri = true;
                    if (t == aUtf8String) foundText = true;
                }
            } else {
                Atom typeListAtom = XInternAtom(dpy, "XdndTypeList", False);
                Atom actualType = None; int actualFormat = 0;
                unsigned long n = 0, after = 0; unsigned char* prop = nullptr;
                if (XGetWindowProperty(dpy, xdndSource, typeListAtom, 0, 128, False, XA_ATOM,
                                       &actualType, &actualFormat, &n, &after, &prop) == Success && prop) {
                    auto* atoms = reinterpret_cast<Atom*>(prop);
                    for (unsigned long i = 0; i < n; ++i) {
                        if (atoms[i] == aUriList) foundUri = true;
                        if (atoms[i] == aUtf8String) foundText = true;
                    }
                    XFree(prop);
                }
            }
            xdndTargetType = foundUri ? aUriList : (foundText ? aUtf8String : aUriList);
            return;
        }
        if (ev.type == ClientMessage && ev.xclient.message_type == aXdndPosition) {
            xdndSource = static_cast<Window>(ev.xclient.data.l[0]);
            int rootX = static_cast<int>((ev.xclient.data.l[2] >> 16) & 0xFFFF);
            int rootY = static_cast<int>(ev.xclient.data.l[2] & 0xFFFF);
            Window child = 0;
            XTranslateCoordinates(dpy, RootWindow(dpy, screen), win, rootX, rootY, &xdndX, &xdndY, &child);
            DragEvent de{};
            de.x = (float)xdndX / scale;
            de.y = (float)xdndY / scale;
            de.allowedOps = DragOperation::Copy;
            uint32_t ops = DragOperation::Copy;
            if (xdndHasEntered) ops = app.onDragUpdated(de, xdndData);
            sendXdndStatus(xdndSource, ops);
            return;
        }
        if (ev.type == ClientMessage && ev.xclient.message_type == aXdndLeave) {
            if (xdndHasEntered) app.onDragExited();
            xdndSource = 0; xdndHasEntered = false; xdndPendingDrop = false; xdndData = {};
            return;
        }
        if (ev.type == ClientMessage && ev.xclient.message_type == aXdndDrop) {
            xdndSource = static_cast<Window>(ev.xclient.data.l[0]);
            Time ts = static_cast<Time>(ev.xclient.data.l[2]);
            xdndPendingDrop = true;
            XConvertSelection(dpy, aXdndSelection, xdndTargetType, aXdndProp, win, ts ? ts : CurrentTime);
            XFlush(dpy);
            return;
        }
        if (ev.type == SelectionNotify && ev.xselection.selection == aXdndSelection && xdndPendingDrop) {
            xdndPendingDrop = false;
            bool accepted = false;
            if (ev.xselection.property != None) {
                Atom actualType = None; int actualFormat = 0;
                unsigned long n = 0, after = 0; unsigned char* prop = nullptr;
                if (XGetWindowProperty(dpy, win, ev.xselection.property, 0, 1024 * 64, True, AnyPropertyType,
                                       &actualType, &actualFormat, &n, &after, &prop) == Success && prop) {
                    std::string raw(reinterpret_cast<const char*>(prop), n);
                    XFree(prop);
                    DragData data;
                    if (ev.xselection.target == aUriList) {
                        size_t pos = 0;
                        while (pos < raw.size()) {
                            size_t nl = raw.find('\n', pos);
                            std::string line = raw.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
                            if (!line.empty() && line.back() == '\r') line.pop_back();
                            if (!line.empty() && line[0] != '#') {
                                if (line.rfind("file://", 0) == 0) {
                                    std::string path = decodeUriPercent(line.substr(7));
                                    if (!path.empty()) {
                                        data.filePaths.push_back(std::move(path));
                                        data.isFile = true;
                                        if (data.url.empty()) data.url = line;
                                    }
                                } else {
                                    if (data.url.empty()) { data.url = line; data.isLink = true; }
                                }
                            }
                            if (nl == std::string::npos) break;
                            pos = nl + 1;
                        }
                    } else {
                        data.text = std::move(raw);
                        data.isFragment = !data.text.empty();
                    }
                    DragEvent de{};
                    de.x = (float)xdndX / scale;
                    de.y = (float)xdndY / scale;
                    de.allowedOps = DragOperation::Copy;
                    app.onDragEntered(de, data);
                    accepted = app.onDragPerformed(de, data);
                }
            }
            sendXdndFinished(xdndSource, accepted);
            xdndSource = 0; xdndHasEntered = false; xdndData = {};
            return;
        }
        if (sheet && ev.type != ConfigureNotify && ev.type != FocusOut) {
            if (ev.type == ButtonPress) XRaiseWindow(dpy,sheet);
            return;
        }
        if (ev.type == ConfigureNotify) {
            if (ev.xconfigure.width != winW || ev.xconfigure.height != winH) {
                winW = std::max(2, ev.xconfigure.width);
                winH = std::max(2, ev.xconfigure.height);
                app.setViewport((float)winW / scale, (float)winH / scale);
                renderer->resize(winW, winH, scale);
                updateWindowCorners();
            }
            refreshBehindWindowTint(false);
        } else if (ev.type == FocusIn || ev.type == FocusOut) {
            if (ev.xfocus.mode == NotifyGrab || ev.xfocus.mode == NotifyUngrab ||
                ev.xfocus.detail == NotifyInferior) return;
            bool gained = ev.type == FocusIn;
            if (gained != focused) {
                focused = gained;
                if (!focused) {
                    altDownSolo = false;
                    menuBarView.input(InputEvent::signal(InputEvent::FocusLost), renderer.get());
                    cancelCapture();
                }
                app.onInput(InputEvent::signal(focused ? InputEvent::FocusGained : InputEvent::FocusLost));
            }
        } else if (ev.type == UnmapNotify) {
            cancelCapture();
            if (focused) {
                focused = false;
                app.onInput(InputEvent::signal(InputEvent::FocusLost));
            }
        } else if (ev.type == LeaveNotify && ev.xcrossing.mode == NotifyNormal) {
            InputEvent ie{};
            ie.type = InputEvent::PointerLeave;
            ie.x = (float)ev.xcrossing.x / scale;
            ie.y = (float)ev.xcrossing.y / scale;
            app.onInput(ie);
        } else if (ev.type == MotionNotify) {
            InputEvent ie{};
            ie.type = InputEvent::MouseMove;
            ie.x = (float)ev.xmotion.x / scale;
            ie.y = (float)ev.xmotion.y / scale;
            ie.shift = (ev.xmotion.state & ShiftMask) != 0;
            ie.ctrl  = (ev.xmotion.state & ControlMask) != 0;
            ie.alt   = (ev.xmotion.state & Mod1Mask) != 0;
            ie.cmd   = (ev.xmotion.state & Mod4Mask) != 0;
            syncMenuBar();
            if (menuBarView.input(ie, renderer.get())) return;
            app.onInput(ie);
        } else if (ev.type == ButtonPress) {
            // Some window managers forward a click before FocusIn. Keep
            // tab presses and context menus behind the same focus check.
            if (!focused && ev.xbutton.button >= Button1 && ev.xbutton.button <= Button3) {
                XWindowAttributes attrs{};
                if (!XGetWindowAttributes(dpy, win, &attrs) || attrs.map_state != IsViewable) return;
                XRaiseWindow(dpy, win);
                XSetInputFocus(dpy, win, RevertToParent, ev.xbutton.time);
                Window target{};
                int revert{};
                XGetInputFocus(dpy, &target, &revert);
                if (target != win) return;
                focused = true;
                app.onInput(InputEvent::signal(InputEvent::FocusGained));
            }
            if (ev.xbutton.button >= Button4 && ev.xbutton.button <= 7) {
                InputEvent ie{};
                ie.type = InputEvent::Scroll;
                ie.x = (float)ev.xbutton.x / scale;
                ie.y = (float)ev.xbutton.y / scale;
                ie.ctrl = (ev.xbutton.state & ControlMask) != 0;
                ie.shift = (ev.xbutton.state & ShiftMask) != 0;
                ie.alt = (ev.xbutton.state & Mod1Mask) != 0;
                if (ev.xbutton.button >= 6) ie.dx = ev.xbutton.button == 6 ? 42.f : -42.f;
                else ie.dy = ev.xbutton.button == Button4 ? 42.f : -42.f;
                app.onInput(ie);
            } else if (ev.xbutton.button == Button3 && trackedButton == 0) {
                trackedButton = Button3;
                InputEvent ie{};
                ie.type = InputEvent::ContextMenu;
                ie.x = (float)ev.xbutton.x / scale;
                ie.y = (float)ev.xbutton.y / scale;
                ie.shift = (ev.xbutton.state & ShiftMask) != 0;
                ie.ctrl  = (ev.xbutton.state & ControlMask) != 0;
                ie.alt   = (ev.xbutton.state & Mod1Mask) != 0;
                ie.cmd   = (ev.xbutton.state & Mod4Mask) != 0;
                app.onInput(ie);
            } else if (ev.xbutton.button == Button2 && trackedButton == 0) {
                trackedButton = Button2;
                InputEvent ie = InputEvent::signal(InputEvent::MiddleMouseDown);
                ie.x = (float)ev.xbutton.x / scale;
                ie.y = (float)ev.xbutton.y / scale;
                app.onInput(ie);
            } else if (ev.xbutton.button == Button1 && trackedButton == 0) {
                float lx = (float)ev.xbutton.x / scale;
                float ly = (float)ev.xbutton.y / scale;
                int bw = std::max(5, (int)std::round(6.0f * scale));
                bool L = ev.xbutton.x < bw, R = ev.xbutton.x >= winW - bw;
                bool T = ev.xbutton.y < bw, B = ev.xbutton.y >= winH - bw;
                if (wc.resizable && (L || R || T || B)) {
                    int dir = 8;
                    if (T && L) dir = 0; else if (T && R) dir = 2;
                    else if (B && R) dir = 4; else if (B && L) dir = 6;
                    else if (T) dir = 1; else if (R) dir = 3;
                    else if (B) dir = 5; else if (L) dir = 7;
                    sendNetWmMoveResize(dpy, win, ev.xbutton.x_root, ev.xbutton.y_root, dir);
                    return;
                }
                if (wc.movableByTitlebar && app.isEmptyTitlebar(lx, ly)) {
                    sendNetWmMoveResize(dpy, win, ev.xbutton.x_root, ev.xbutton.y_root, 8);
                    return;
                }
                if (ev.xbutton.time - lastClickTime <= 400 &&
                    std::abs(ev.xbutton.x - lastClickX) <= 6 && std::abs(ev.xbutton.y - lastClickY) <= 6) {
                    clickCount = std::min(3, clickCount + 1);
                } else {
                    clickCount = 1;
                }
                lastClickTime = ev.xbutton.time;
                lastClickX = ev.xbutton.x;
                lastClickY = ev.xbutton.y;

                InputEvent ie{};
                trackedButton = Button1;
                ie.type = InputEvent::MouseDown;
                ie.x = lx; ie.y = ly;
                ie.clickCount = clickCount;
                ie.shift = (ev.xbutton.state & ShiftMask) != 0;
                ie.ctrl  = (ev.xbutton.state & ControlMask) != 0;
                ie.alt   = (ev.xbutton.state & Mod1Mask) != 0;
                ie.cmd   = (ev.xbutton.state & Mod4Mask) != 0;
                altDownSolo = false;
                syncMenuBar();
                if (menuBarView.input(ie, renderer.get())) {
                    linuxMenuBar().revealed = menuBarView.isRevealed();
                    return;
                }
                app.onInput(ie);
            }
        } else if (ev.type == ButtonRelease && trackedButton != 0 && ev.xbutton.button == trackedButton) {
            trackedButton = 0;
            InputEvent ie{};
            ie.type = ev.xbutton.button == Button2 ? InputEvent::MiddleMouseUp : InputEvent::MouseUp;
            ie.x = (float)ev.xbutton.x / scale;
            ie.y = (float)ev.xbutton.y / scale;
            app.onInput(ie);
        } else if (ev.type == KeyRelease) {
            KeySym ks = XkbKeycodeToKeysym(dpy, (::KeyCode)ev.xkey.keycode, 0, 0);
            if ((ks == XK_Alt_L || ks == XK_Alt_R) && altDownSolo) {
                altDownSolo = false;
                syncMenuBar();
                if (menuBarView.hasMenus()) {
                    menuBarView.handleStandaloneAltToggle();
                    linuxMenuBar().revealed = menuBarView.isRevealed();
                }
            }
        } else if (ev.type == KeyPress) {
            char buf[32]{};
            KeySym ks = NoSymbol;
            int len = XLookupString(&ev.xkey, buf, sizeof(buf) - 1, &ks, nullptr);
            KeySym baseKs = XkbKeycodeToKeysym(dpy, (::KeyCode)ev.xkey.keycode, 0, 0);
            if (baseKs == XK_Alt_L || baseKs == XK_Alt_R) {
                altDownSolo = true;
                return;
            }
            altDownSolo = false;
            InputEvent ie{};
            ie.type = InputEvent::KeyDown;
            ie.shift = (ev.xkey.state & ShiftMask) != 0;
            ie.ctrl  = (ev.xkey.state & ControlMask) != 0;
            ie.alt   = (ev.xkey.state & Mod1Mask) != 0;
            ie.cmd   = (ev.xkey.state & Mod4Mask) != 0;
            ie.keyCode = mapKeySym(ks);
            if (baseKs >= 0x20 && baseKs <= 0x7E) ie.ch = (char)baseKs;
            if (len > 0 && !ie.ctrl && !ie.cmd) {
                ie.text.assign(buf, (size_t)len);
                if (len == 1 && ie.ch == 0) ie.ch = buf[0];
            }
            syncMenuBar();
            if (menuBarView.input(ie, renderer.get())) {
                linuxMenuBar().revealed = menuBarView.isRevealed();
                return;
            }
            if ((ie.ctrl || ie.cmd) && (ie.ch == 'q' || ie.ch == 'Q')) {
                running = false;
            } else {
                app.onInput(ie);
            }
        }
    }
    void draw() {
        detail::WindowAccess::FrameScope frameScope(&app);
        glXMakeCurrent(dpy,win,glCtx);
        auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - lastFrame).count();
        lastFrame = now;
        stepResizeAnimation(now);
        stepAlphaAnimation(now);
        syncMenuBar();
        menuBarView.tick(dt, app.prefersReducedMotion());
        detail::WindowAccess::updateApplicationMenuBarInset(app, menuBarView.visibleHeight());
        if (!needsRepaint && !popupMapped && !menuBarView.hasMenus() &&
            app.frameDelay() != 0 && !renderer->hasPendingCapture()) return;
        needsRepaint = false;
        app.tick(dt);
        popupList.clear();
        drawList.popupTarget = &popupList;
        drawList.popupRoom = computePopupRoom();
        app.buildDrawList(drawList, *renderer);
        if (menuBarView.hasMenus()) {
            ElementContext mctx;
            mctx.vpW = std::max(1.0f, (float)winW / scale);
            mctx.vpH = std::max(1.0f, (float)winH / scale);
            mctx.darkMode = drawList.backdrop.darkMode > 0.5f;
            mctx.windowActive = focused;
            menuBarView.draw(mctx, drawList, *renderer, app.applicationMenuBarTop());
        }
        if (textCursor != drawList.textCursor) {
            textCursor = drawList.textCursor;
            if (textCursor) XDefineCursor(dpy,win,iBeam);
            else XUndefineCursor(dpy,win);
        }
        renderer->render(drawList);
        glXSwapBuffers(dpy, win);
        syncPopupAfterRender();
    }
    FrameSubmissionResult drawImmediate(FrameSubmissionOptions options, FrameSubmissionCompletion completion) {
        if (!running || !dpy || !win || !renderer || !glCtx) {
            FrameSubmissionResult res{FrameSubmissionStatus::WindowUnavailable,
                                      FrameSubmissionGuarantee::Unconfirmed,
                                      "X11 window or GL context is unavailable"};
            if (completion) completion(res);
            return res;
        }
        XWindowAttributes attr{};
        bool viewable = XGetWindowAttributes(dpy, win, &attr) != 0 && attr.map_state == IsViewable;
        bool hidden = !viewable || winW < 2 || winH < 2;
        if (hidden && !options.allowWhileHidden) {
            FrameSubmissionResult res{FrameSubmissionStatus::WindowHidden,
                                      FrameSubmissionGuarantee::Unconfirmed,
                                      "X11 window is unmapped, hidden, or zero-sized"};
            if (completion) completion(res);
            return res;
        }
        if (!glXMakeCurrent(dpy, win, glCtx)) {
            FrameSubmissionResult res{FrameSubmissionStatus::Failed,
                                      FrameSubmissionGuarantee::Unconfirmed,
                                      "glXMakeCurrent failed for immediate frame"};
            if (completion) completion(res);
            return res;
        }
        syncMenuBar();
        popupList.clear();
        drawList.popupTarget = &popupList;
        drawList.popupRoom = computePopupRoom();
        app.buildDrawList(drawList, *renderer);
        if (!running) {
            FrameSubmissionResult res{FrameSubmissionStatus::WindowUnavailable,
                                      FrameSubmissionGuarantee::Unconfirmed,
                                      "X11 window closed during immediate frame build"};
            if (completion) completion(res);
            return res;
        }
        if (menuBarView.hasMenus()) {
            ElementContext mctx;
            mctx.vpW = std::max(1.0f, (float)winW / scale);
            mctx.vpH = std::max(1.0f, (float)winH / scale);
            mctx.darkMode = drawList.backdrop.darkMode > 0.5f;
            mctx.windowActive = focused;
            menuBarView.draw(mctx, drawList, *renderer, app.applicationMenuBarTop());
        }
        if (textCursor != drawList.textCursor) {
            textCursor = drawList.textCursor;
            if (textCursor) XDefineCursor(dpy,win,iBeam);
            else XUndefineCursor(dpy,win);
        }
        bool rendered = renderer->renderImmediate(drawList, false, {});
        if (!rendered) {
            FrameSubmissionResult res{hidden ? FrameSubmissionStatus::WindowHidden : FrameSubmissionStatus::Failed,
                                      FrameSubmissionGuarantee::Unconfirmed,
                                      "OpenGL renderer could not encode immediate frame"};
            if (completion) completion(res);
            return res;
        }
        glXSwapBuffers(dpy, win);
        syncPopupAfterRender();
        if (options.waitForCompletion) {
            glFinish();
            XSync(dpy, False);
            FrameSubmissionResult res{FrameSubmissionStatus::Presented,
                                      FrameSubmissionGuarantee::GpuCompleted,
                                      {}};
            if (completion) completion(res);
            return res;
        }
        glFlush();
        XFlush(dpy);
        FrameSubmissionResult res{FrameSubmissionStatus::Submitted,
                                  FrameSubmissionGuarantee::QueueSubmitted,
                                  {}};
        if (completion) completion(res);
        return res;
    }
};

struct LinuxWallpaperCache {
    std::string path;
    int64_t mtimeSec = 0;
    int width = 0;
    int height = 0;
    std::vector<uint8_t> rgba;
};

LinuxWallpaperCache& linuxWallpaperCache() {
    static LinuxWallpaperCache cache;
    return cache;
}

bool decodeLinuxPngThumb(const std::string& path, int64_t mtimeSec, LinuxWallpaperCache& out) {
    FILE* fp = std::fopen(path.c_str(), "rb");
    if (!fp) return false;
    unsigned char sig[8]{};
    if (std::fread(sig, 1, 8, fp) != 8 || png_sig_cmp(sig, 0, 8) != 0) {
        std::fclose(fp);
        return false;
    }
    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
    if (!png) { std::fclose(fp); return false; }
    png_infop info = png_create_info_struct(png);
    if (!info) { png_destroy_read_struct(&png, nullptr, nullptr); std::fclose(fp); return false; }
    if (setjmp(png_jmpbuf(png))) {
        png_destroy_read_struct(&png, &info, nullptr);
        std::fclose(fp);
        return false;
    }
    png_init_io(png, fp);
    png_set_sig_bytes(png, 8);
    png_read_info(png, info);
    const png_uint_32 srcW = png_get_image_width(png, info);
    const png_uint_32 srcH = png_get_image_height(png, info);
    const int colorType = png_get_color_type(png, info);
    const int bitDepth = png_get_bit_depth(png, info);
    if (srcW == 0 || srcH == 0 || srcW > 16384 || srcH > 16384) {
        png_destroy_read_struct(&png, &info, nullptr);
        std::fclose(fp);
        return false;
    }
    if (bitDepth == 16) png_set_strip_16(png);
    if (colorType == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png);
    if (colorType == PNG_COLOR_TYPE_GRAY && bitDepth < 8) png_set_expand_gray_1_2_4_to_8(png);
    if (png_get_valid(png, info, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(png);
    if (colorType == PNG_COLOR_TYPE_GRAY || colorType == PNG_COLOR_TYPE_GRAY_ALPHA) png_set_gray_to_rgb(png);
    if (colorType == PNG_COLOR_TYPE_RGB || colorType == PNG_COLOR_TYPE_GRAY || colorType == PNG_COLOR_TYPE_PALETTE)
        png_set_filler(png, 0xFF, PNG_FILLER_AFTER);
    png_read_update_info(png, info);

    std::vector<uint8_t> full(size_t(srcW) * size_t(srcH) * 4u);
    std::vector<png_bytep> rows(srcH);
    for (png_uint_32 y = 0; y < srcH; ++y) rows[y] = full.data() + size_t(y) * size_t(srcW) * 4u;
    png_read_image(png, rows.data());
    png_destroy_read_struct(&png, &info, nullptr);
    std::fclose(fp);

    const int dstW = 64;
    const int dstH = std::max(1, int(std::round(64.0 * double(srcH) / double(srcW))));
    std::vector<uint8_t> thumb(size_t(dstW) * size_t(dstH) * 4u, 255);
    for (int y = 0; y < dstH; ++y) {
        const size_t sy = std::min<size_t>(srcH - 1, size_t(double(y + 0.5) * double(srcH) / double(dstH)));
        for (int x = 0; x < dstW; ++x) {
            const size_t sx = std::min<size_t>(srcW - 1, size_t(double(x + 0.5) * double(srcW) / double(dstW)));
            const size_t sIdx = (sy * size_t(srcW) + sx) * 4u;
            const size_t dIdx = (size_t(y) * size_t(dstW) + size_t(x)) * 4u;
            thumb[dIdx + 0] = full[sIdx + 0];
            thumb[dIdx + 1] = full[sIdx + 1];
            thumb[dIdx + 2] = full[sIdx + 2];
            thumb[dIdx + 3] = full[sIdx + 3];
        }
    }
    out.path = path;
    out.mtimeSec = mtimeSec;
    out.width = dstW;
    out.height = dstH;
    out.rgba = std::move(thumb);
    return true;
}

bool parseLinuxHexColor(const char* str, Vec4& out) {
    if (!str) return false;
    while (*str && std::isspace(static_cast<unsigned char>(*str))) ++str;
    if (*str == '#') ++str;
    const size_t len = std::strlen(str);
    auto hexVal = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
        if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
        return -1;
    };
    if (len == 6) {
        int vals[6];
        for (int i = 0; i < 6; ++i) {
            vals[i] = hexVal(str[i]);
            if (vals[i] < 0) return false;
        }
        out = {
            float(vals[0] * 16 + vals[1]) / 255.0f,
            float(vals[2] * 16 + vals[3]) / 255.0f,
            float(vals[4] * 16 + vals[5]) / 255.0f,
            1.0f,
        };
        return true;
    }
    return false;
}

std::atomic<bool> gLinuxPixmapError{false};
int linuxPixmapErrorHandler(Display*, XErrorEvent*) {
    gLinuxPixmapError.store(true, std::memory_order_relaxed);
    return 0;
}

uint8_t extractMaskChannel(unsigned long pixel, unsigned long mask) {
    if (mask == 0) return 0;
    unsigned long v = pixel & mask;
    int shift = 0;
    while (((mask >> shift) & 1ul) == 0ul) ++shift;
    unsigned long maxVal = mask >> shift;
    if (maxVal == 0) return 0;
    unsigned long comp = (v >> shift) * 255ul / maxVal;
    return static_cast<uint8_t>(std::min<unsigned long>(255ul, comp));
}

Vec4 sampleLinuxRootPixmapTint(Display* dpy, int screen, int rootX, int rootY, int winW, int winH) {
    if (!dpy || winW <= 0 || winH <= 0) return {0.0f, 0.0f, 0.0f, 0.0f};
    Window root = RootWindow(dpy, screen);
    const char* atomNames[2] = {"_XROOTPMAP_ID", "ESETROOT_PMAP_ID"};
    Pixmap pmap = None;
    for (const char* name : atomNames) {
        Atom atom = XInternAtom(dpy, name, True);
        if (atom == None) continue;
        Atom actualType = None;
        int actualFormat = 0;
        unsigned long nItems = 0, bytesAfter = 0;
        unsigned char* prop = nullptr;
        if (XGetWindowProperty(dpy, root, atom, 0, 1, False, XA_PIXMAP,
                               &actualType, &actualFormat, &nItems, &bytesAfter, &prop) == Success && prop) {
            if (actualType == XA_PIXMAP && actualFormat == 32 && nItems == 1) {
                pmap = *reinterpret_cast<Pixmap*>(prop);
            }
            XFree(prop);
        }
        if (pmap != None) break;
    }
    if (pmap == None) return {0.0f, 0.0f, 0.0f, 0.0f};

    gLinuxPixmapError.store(false, std::memory_order_relaxed);
    auto prevHandler = XSetErrorHandler(linuxPixmapErrorHandler);
    Window dummyRoot = None;
    int px = 0, py = 0;
    unsigned int pw = 0, ph = 0, bw = 0, depth = 0;
    Status okGeom = XGetGeometry(dpy, pmap, &dummyRoot, &px, &py, &pw, &ph, &bw, &depth);
    XSync(dpy, False);
    Vec4 result{0.0f, 0.0f, 0.0f, 0.0f};
    if (okGeom && !gLinuxPixmapError.load(std::memory_order_relaxed) && pw > 0 && ph > 0) {
        const int sx = std::clamp(rootX, 0, int(pw) - 1);
        const int sy = std::clamp(rootY, 0, int(ph) - 1);
        const int sw = std::clamp(std::min(winW, int(pw) - sx), 1, int(pw));
        const int sh = std::clamp(std::min(winH, int(ph) - sy), 1, int(ph));
        XImage* img = XGetImage(dpy, pmap, sx, sy, static_cast<unsigned int>(sw),
                                static_cast<unsigned int>(sh), AllPlanes, ZPixmap);
        XSync(dpy, False);
        if (img && !gLinuxPixmapError.load(std::memory_order_relaxed)) {
            const int gridW = std::min(32, sw);
            const int gridH = std::min(18, sh);
            std::vector<uint8_t> rgba(size_t(gridW) * size_t(gridH) * 4u, 255);
            for (int gy = 0; gy < gridH; ++gy) {
                const int iy = std::min(sh - 1, int(double(gy + 0.5) * double(sh) / double(gridH)));
                for (int gx = 0; gx < gridW; ++gx) {
                    const int ix = std::min(sw - 1, int(double(gx + 0.5) * double(sw) / double(gridW)));
                    const unsigned long p = XGetPixel(img, ix, iy);
                    const size_t idx = (size_t(gy) * size_t(gridW) + size_t(gx)) * 4u;
                    rgba[idx + 0] = extractMaskChannel(p, img->red_mask);
                    rgba[idx + 1] = extractMaskChannel(p, img->green_mask);
                    rgba[idx + 2] = extractMaskChannel(p, img->blue_mask);
                    rgba[idx + 3] = 255;
                }
            }
            result = detail::sampleBehindWindowRGBA(rgba.data(), gridW, gridH, {0.0f, 0.0f, 1.0f, 1.0f}, true);
        }
        if (img) XDestroyImage(img);
    }
    XSetErrorHandler(prevHandler);
    return result;
}

Vec4 sampleLinuxGSettingsBehindWindowTint(Display* dpy, int screen, int rootX, int rootY, int winW, int winH) {
    GSettingsSchemaSource* src = g_settings_schema_source_get_default();
    if (!src) return {0.0f, 0.0f, 0.0f, 0.0f};
    GSettingsSchema* schema = g_settings_schema_source_lookup(src, "org.gnome.desktop.background", TRUE);
    if (!schema) return {0.0f, 0.0f, 0.0f, 0.0f};
    GSettings* settings = g_settings_new("org.gnome.desktop.background");
    Vec4 result{0.0f, 0.0f, 0.0f, 0.0f};
    if (settings) {
        const char* uriKeys[2] = {"picture-uri-dark", "picture-uri"};
        for (const char* key : uriKeys) {
            if (!g_settings_schema_has_key(schema, key)) continue;
            gchar* uri = g_settings_get_string(settings, key);
            if (uri && uri[0] != '\0') {
                gchar* path = g_filename_from_uri(uri, nullptr, nullptr);
                if (path && path[0] != '\0') {
                    struct stat st{};
                    if (stat(path, &st) == 0 && S_ISREG(st.st_mode)) {
                        auto& cache = linuxWallpaperCache();
                        std::string pathStr(path);
                        const int64_t mtimeSec = int64_t(st.st_mtime);
                        bool valid = (cache.path == pathStr && cache.mtimeSec == mtimeSec && !cache.rgba.empty());
                        if (!valid) valid = decodeLinuxPngThumb(pathStr, mtimeSec, cache);
                        if (valid && !cache.rgba.empty()) {
                            const int sw = std::max(1, DisplayWidth(dpy, screen));
                            const int sh = std::max(1, DisplayHeight(dpy, screen));
                            const auto region = detail::behindWindowRegionOnScreen(
                                {float(rootX), float(rootY), float(winW), float(winH)},
                                {0.0f, 0.0f, float(sw), float(sh)}, true);
                            result = detail::sampleBehindWindowRGBA(cache.rgba.data(), cache.width, cache.height, region, true);
                        }
                    }
                }
                g_free(path);
            }
            g_free(uri);
            if (result.w > 0.001f) break;
        }
        if (result.w <= 0.001f && g_settings_schema_has_key(schema, "primary-color")) {
            gchar* colStr = g_settings_get_string(settings, "primary-color");
            Vec4 rgb{};
            if (parseLinuxHexColor(colStr, rgb)) {
                result = {rgb.x, rgb.y, rgb.z, detail::computeAmbientRimStrength(rgb.x, rgb.y, rgb.z)};
            }
            g_free(colStr);
        }
        g_object_unref(settings);
    }
    g_settings_schema_unref(schema);
    return result;
}

void LinuxWindow::refreshBehindWindowTint(bool force) {
    if (!dpy || !win || !renderer) return;
    int rootX = 0, rootY = 0;
    Window child = None;
    XTranslateCoordinates(dpy, win, RootWindow(dpy, screen), 0, 0, &rootX, &rootY, &child);
    const auto now = std::chrono::steady_clock::now();
    if (!force) {
        const bool movedEnough = std::abs(rootX - lastRootX) >= 16 || std::abs(rootY - lastRootY) >= 16 ||
                                 std::abs(winW - lastSampleW) >= 16 || std::abs(winH - lastSampleH) >= 16;
        if (!movedEnough) return;
        if (lastTintRefresh.time_since_epoch().count() != 0 &&
            std::chrono::duration<double>(now - lastTintRefresh).count() < 0.08) return;
    }
    lastRootX = rootX;
    lastRootY = rootY;
    lastSampleW = winW;
    lastSampleH = winH;
    lastTintRefresh = now;

    Vec4 tint = sampleLinuxRootPixmapTint(dpy, screen, rootX, rootY, winW, winH);
    if (tint.w <= 0.001f) {
        tint = sampleLinuxGSettingsBehindWindowTint(dpy, screen, rootX, rootY, winW, winH);
    }
    const Vec4 prev = renderer->behindWindowTint();
    renderer->setBehindWindowTint(tint);
    detail::WindowAccess::updateBehindWindowTint(app, tint);
    if (std::fabs(prev.x - tint.x) >= 0.004f || std::fabs(prev.y - tint.y) >= 0.004f ||
        std::fabs(prev.z - tint.z) >= 0.004f || std::fabs(prev.w - tint.w) >= 0.004f) {
        needsRepaint = true;
    }
}
}

FileDialogCapabilities queryFileDialogCapabilities() {
    GError* err = nullptr;
    GDBusConnection* bus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, &err);
    if (err) g_error_free(err);
    bool hasPortal = bus && linuxBusHasOwner(bus, "org.freedesktop.portal.Desktop");
    if (bus) g_object_unref(bus);
    return {hasPortal, hasPortal, false, hasPortal};
}

SystemPreferences querySystemPreferences() {
    LinuxDesktopSettings desktop;
    return desktop.preferences();
}

MenuBarCapabilities queryMenuBarCapabilities() {
    GError* err = nullptr;
    GDBusConnection* bus = g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, &err);
    if (err) g_error_free(err);
    bool hasBus = bus != nullptr;
    bool globalActive = hasBus && LinuxGlobalMenuExporter::queryRegistrarActive(bus);
    if (bus) g_object_unref(bus);
    linuxMenuBar().globalMenuActive = globalActive;
    return {true, false, true, false, true, hasBus, globalActive};
}

bool setApplicationMenuBar(AppMenuBar menuBar) {
    auto& st = linuxMenuBar();
    st.menuBar = std::move(menuBar);
    ++st.revision;
    return true;
}

void clearApplicationMenuBar() {
    auto& st = linuxMenuBar();
    st.menuBar.menus.clear();
    st.revealed = false;
    ++st.revision;
}

void refreshApplicationMenuBar() {
    ++linuxMenuBar().revision;
}

void setMenuBarVisibility(MenuBarVisibility visibility) {
    linuxMenuBar().visibility = visibility;
    if (visibility == MenuBarVisibility::AlwaysVisible) linuxMenuBar().revealed = true;
    else if (visibility == MenuBarVisibility::AlwaysHidden) linuxMenuBar().revealed = false;
    ++linuxMenuBar().revealRevision;
}

MenuBarVisibility menuBarVisibility() { return linuxMenuBar().visibility; }

void setMenuBarToggleBinding(MenuBarToggleBinding binding) {
    linuxMenuBar().toggleBinding = binding;
}

MenuBarToggleBinding menuBarToggleBinding() { return linuxMenuBar().toggleBinding; }

void setMenuBarStyle(MenuBarStyleConfig style) {
    linuxMenuBar().style = std::move(style);
}

const MenuBarStyleConfig& menuBarStyle() { return linuxMenuBar().style; }

void setMenuBarRevealed(bool revealed) {
    linuxMenuBar().revealed = revealed;
    ++linuxMenuBar().revealRevision;
}

bool isMenuBarRevealed() {
    const auto& st = linuxMenuBar();
    if (st.visibility == MenuBarVisibility::AlwaysHidden) return false;
    if (st.visibility == MenuBarVisibility::AlwaysVisible) return !st.menuBar.menus.empty();
    return st.revealed && !st.menuBar.menus.empty();
}

void toggleMenuBar() {
    auto& st = linuxMenuBar();
    if (st.visibility == MenuBarVisibility::AutoToggle) {
        st.revealed = !st.revealed;
        ++st.revealRevision;
    }
}

static LinuxNotificationService& linuxNotifications() {
    static LinuxNotificationService svc;
    return svc;
}

NotificationCapabilities queryNotificationCapabilities() {
    return linuxNotifications().capabilities();
}

void queryNotificationPermission(std::function<void(NotificationPermission, std::string)> completion) {
    linuxNotifications().queryPermission(std::move(completion));
}

void requestNotificationPermission(std::function<void(NotificationPermission, std::string)> completion) {
    linuxNotifications().queryPermission(std::move(completion));
}

void setForegroundNotificationPolicy(ForegroundNotificationPolicy policy) {
    linuxNotifications().setPolicy(policy);
}

void setNotificationActivationCallback(std::function<void(DesktopNotificationActivation)> callback) {
    linuxNotifications().setActivationCallback(std::move(callback));
}

void postDesktopNotification(DesktopNotificationRequest request,
                             std::function<void(DesktopNotificationResult)> completion) {
    linuxNotifications().post(std::move(request), std::move(completion));
}

void removeDesktopNotification(const std::string& id) {
    linuxNotifications().remove(id);
}

DeviceAuthCapabilities queryDeviceAuthCapabilities() {
    DeviceAuthCapabilities caps;
    caps.biometricsOrCompanion = false;
    caps.deviceOwnerAuth = false;
    caps.embeddedViewSupported = false;
    caps.inlinePasswordVerification = linuxCanVerifyCurrentUserPassword();
    caps.currentUserDisplayName = linuxCurrentUserDisplayName();
    return caps;
}

SystemSessionCapabilities querySystemSessionCapabilities() {
    bool hasLogin1 = linuxBusHasOwner(linuxSystemBus(), "org.freedesktop.login1");
    GDBusConnection* sess = linuxSessionBus();
    bool hasScreenSaver = linuxBusHasOwner(sess, "org.freedesktop.ScreenSaver") ||
                          linuxBusHasOwner(sess, "org.gnome.ScreenSaver") ||
                          linuxBusHasOwner(sess, "org.mate.ScreenSaver") ||
                          linuxBusHasOwner(sess, "org.cinnamon.ScreenSaver");
    return {hasLogin1 || hasScreenSaver, hasLogin1, hasLogin1};
}

uint64_t addSystemSessionListener(SystemSessionHandler handler) {
    linuxSessionMonitor().ensureStarted();
    return detail::WindowAccess::addSystemSessionListenerInternal(std::move(handler));
}

void removeSystemSessionListener(uint64_t listenerId) {
    detail::WindowAccess::removeSystemSessionListenerInternal(listenerId);
}

namespace detail {
DeviceAuthResult verifyCurrentUserPasswordDirect(std::string password) {
    return linuxVerifyCurrentUserPasswordSync(password);
}
}

PopupCanvasCapabilities queryPopupCanvasCapabilities() {
    return {true, true, true};
}

ShareCapabilities queryShareCapabilities() {
    return {false, false, false};
}

AccessibilityCapabilities queryAccessibilityCapabilities() {
    return {false, false, false, false, true};
}

struct LinuxAppHost {
    AppLifecycleConfig lifecycle;
    bool running = false;
    bool quitRequested = false;
    bool terminated = false;
    std::function<bool(std::shared_ptr<PlatformApp>)> openWindow;
    std::function<size_t()> countWindows;
    std::function<void()> shutdown;
};
static LinuxAppHost& linuxAppHost() {
    static LinuxAppHost host;
    return host;
}

int runPlatformApp(PlatformApp& app) {
    return runPlatformApp(app, AppLifecycleConfig{});
}

bool openApplicationWindow(std::shared_ptr<PlatformApp> window) {
    auto& host = linuxAppHost();
    if (!window || !host.running || host.terminated || !host.openWindow) return false;
    return host.openWindow(std::move(window));
}

void requestApplicationQuit() {
    auto& host = linuxAppHost();
    if (host.terminated) return;
    if (host.lifecycle.onQuitRequested) {
        auto cb = host.lifecycle.onQuitRequested;
        if (!cb()) return;
    }
    host.quitRequested = true;
}

void triggerApplicationReopen() {
    auto& host = linuxAppHost();
    if (!host.running || host.terminated || !host.lifecycle.onReopen) return;
    auto cb = host.lifecycle.onReopen;
    cb(liveWindowCount() > 0);
}

size_t liveWindowCount() {
    auto& host = linuxAppHost();
    return host.countWindows ? host.countWindows() : 0;
}

int runPlatformApp(PlatformApp& app, AppLifecycleConfig lifecycle) {
    Display* dpy = XOpenDisplay(nullptr);
    if (!dpy) {
        fprintf(stderr, "XOpenDisplay failed\n");
        return 1;
    }
    int screen = DefaultScreen(dpy);
    const int fbAttrs[] = {
        GLX_X_RENDERABLE, True,
        GLX_DRAWABLE_TYPE, GLX_WINDOW_BIT,
        GLX_RENDER_TYPE, GLX_RGBA_BIT,
        GLX_X_VISUAL_TYPE, GLX_TRUE_COLOR,
        GLX_RED_SIZE, 8, GLX_GREEN_SIZE, 8, GLX_BLUE_SIZE, 8, GLX_ALPHA_SIZE, 8,
        GLX_DOUBLEBUFFER, True,
        None
    };
    int fbCount = 0;
    GLXFBConfig* fbcs = glXChooseFBConfig(dpy, screen, fbAttrs, &fbCount);
    if (!fbcs || fbCount == 0) {
        fprintf(stderr, "glXChooseFBConfig failed\n");
        XCloseDisplay(dpy);
        return 1;
    }
    GLXFBConfig fbc = fbcs[0];
    for (int i = 0; i < fbCount; ++i) {
        if (XVisualInfo* vi = glXGetVisualFromFBConfig(dpy, fbcs[i])) {
            bool isArgb32 = (vi->depth == 32);
            XFree(vi);
            if (isArgb32) { fbc = fbcs[i]; break; }
        }
    }
    XFree(fbcs);
#ifdef XI_GesturePinchBegin
    int xi = 0, baseEvent = 0, baseError = 0, major = 2, minor = 4;
    bool gestures = XQueryExtension(dpy,"XInputExtension",&xi,&baseEvent,&baseError) &&
                    XIQueryVersion(dpy,&major,&minor) == Success && (major>2 || (major==2 && minor>=4));
#endif
    auto& cs = clipState();
    cs.dpy = dpy;
    cs.win = XCreateSimpleWindow(dpy,RootWindow(dpy,screen),0,0,1,1,0,0,0);
    cs.aClipboard = XInternAtom(dpy, "CLIPBOARD", False);
    cs.aUtf8      = XInternAtom(dpy, "UTF8_STRING", False);
    cs.aTargets   = XInternAtom(dpy, "TARGETS", False);
    cs.aProp      = XInternAtom(dpy, "LG_CLIP_DATA", False);

    LinuxDesktopSettings desktop;
    std::map<Window,std::shared_ptr<PortalFileDialog>> dialogs;
    std::map<Window,std::shared_ptr<LinuxDeviceAuthRequest>> authRequests;
    std::map<Window,std::shared_ptr<LinuxPasswordVerifyRequest>> passwordRequests;
    std::map<Window,std::unique_ptr<LinuxWindow>> windows;
    std::function<bool(PlatformApp&,std::shared_ptr<PlatformApp>,Window)> create;
    create = [&](PlatformApp& target,std::shared_ptr<PlatformApp> child,Window owner) {
        if (owner && (!windows.count(owner) || windows.at(owner)->sheet)) return false;
        auto previous = glXGetCurrentContext();
        auto drawable = glXGetCurrentDrawable();
        auto window = std::make_unique<LinuxWindow>(dpy,target,std::move(child),owner);
        if (!window->init(fbc)) {
            window.reset();
            glXMakeCurrent(dpy,drawable,previous);
            return false;
        }
        auto* w = window.get();
        if (desktop.bus && target.windowConfig().showsApplicationMenuBar) {
            linuxMenuBar().globalMenuActive = LinuxGlobalMenuExporter::queryRegistrarActive(desktop.bus);
            w->globalMenu = std::make_unique<LinuxGlobalMenuExporter>(desktop.bus, dpy, w->win);
            w->syncMenuBar();
        }
#ifdef XI_GesturePinchBegin
        if (gestures) {
            unsigned char mask[XIMaskLen(XI_GestureSwipeEnd)]{};
            for (int i : {XI_GestureSwipeBegin,XI_GestureSwipeUpdate,XI_GestureSwipeEnd,
                          XI_GesturePinchBegin,XI_GesturePinchUpdate,XI_GesturePinchEnd}) XISetMask(mask,i);
            XIEventMask events{XIAllMasterDevices,int(sizeof mask),mask};
            XISelectEvents(dpy,w->win,&events,1);
        }
#endif
        windows.emplace(w->win,std::move(window));
        if (owner) windows.at(owner)->sheet = w->win;
        detail::WindowAccess::attach(target,
            [&,w](std::shared_ptr<PlatformApp> child, WindowKind kind) {
                auto* next = child.get();
                return create(*next,std::move(child),kind == WindowKind::Sheet ? w->win : 0);
            }, [w] { w->running = false; });
        detail::WindowAccess::attachWindowManagement(target,
            [w](float widthPt, float heightPt, WindowResizeOptions options) {
                return w->setContentSize(widthPt, heightPt, options);
            },
            [w](const std::string& title) {
                if (w->running) w->setWindowTitle(title);
            },
            [w](bool bringAppToFront) {
                if (w->running) w->activate(bringAppToFront);
            });
        detail::WindowAccess::attachWindowAlpha(target,
            [w](float alpha, float durationSeconds) -> bool {
                return w->setWindowAlpha(alpha, durationSeconds);
            });
        detail::WindowAccess::attachFullscreen(target,
            [w](bool enable) -> bool {
                return w->setWindowFullscreen(enable);
            });
        detail::WindowAccess::attachDialogs(target,
            [&,w](FileDialogOptions options, FileDialogCompletion completion) {
                auto& request = dialogs[w->win];
                if (!w->running || (request && !request->finished())) return false;
                request = std::make_shared<PortalFileDialog>(desktop.bus,std::move(completion));
                request->start(w->win,options);
                return true;
            }, [&,w] {
                auto it = dialogs.find(w->win);
                if (it != dialogs.end()) { auto request = it->second; request->cancel(); }
            });
        detail::WindowAccess::attachDeviceAuth(target,
            [&,w](DeviceAuthRequest req, DeviceAuthCompletion completion) -> bool {
                auto& request = authRequests[w->win];
                if (!w->running || (request && !request->finished())) return false;
                request = std::make_shared<LinuxDeviceAuthRequest>(std::move(completion));
                request->start(req);
                return true;
            },
            [&,w] {
                auto it = authRequests.find(w->win);
                if (it != authRequests.end()) { auto request = it->second; request->cancel(); }
            },
            [](std::optional<Rect>) -> bool { return false; });
        detail::WindowAccess::attachPasswordVerification(target,
            [&,w](std::string password, DeviceAuthCompletion completion) -> bool {
                auto& request = passwordRequests[w->win];
                if (!w->running || (request && !request->finished())) {
                    detail::secureZeroString(password);
                    return false;
                }
                request = std::make_shared<LinuxPasswordVerifyRequest>(std::move(completion));
                request->start(std::move(password));
                return true;
            },
            [&,w] {
                auto it = passwordRequests.find(w->win);
                if (it != passwordRequests.end()) { auto request = it->second; request->cancel(); }
            });
        linuxSessionMonitor().ensureStarted();
        detail::WindowAccess::registerSessionApp(&target);
        detail::WindowAccess::attachSharing(target,
            [](ShareRequest, ShareCompletion completion) -> bool {
                if (completion) completion({ShareStatus::Unavailable, {}, "Native share picker is unavailable on X11"});
                return false;
            });
        detail::WindowAccess::attachAccessibility(target,
            [](const std::vector<AccessibilityNode>&) -> bool { return false; },
            [](const std::string&) -> bool { return false; });
        detail::WindowAccess::attachImmediateFrame(target,
            [w](FrameSubmissionOptions options, FrameSubmissionCompletion completion) -> FrameSubmissionResult {
                return w->drawImmediate(options, std::move(completion));
            });
        target.setWindowActionCallback([w](int action) {
            if (action == 0) w->running = false;
            else if (action == 1) XIconifyWindow(w->dpy,w->win,w->screen);
            else if (action == 2) toggleMaximize(w->dpy,w->win);
        });
        target.setViewport(w->winW/w->scale,w->winH/w->scale);
        target.onInput(InputEvent::signal(InputEvent::FocusLost));
        detail::WindowAccess::updatePreferences(target, desktop.preferences());
        glXMakeCurrent(dpy,drawable,previous);
        return true;
    };
    bool started = create(app,{},0);
    auto& appHost = linuxAppHost();
    appHost.lifecycle = std::move(lifecycle);
    appHost.running = started;
    appHost.quitRequested = false;
    appHost.terminated = false;
    appHost.openWindow = [&](std::shared_ptr<PlatformApp> child) -> bool {
        if (!child) return false;
        auto* raw = child.get();
        return create(*raw, std::move(child), 0);
    };
    appHost.countWindows = [&]() -> size_t {
        size_t n = 0;
        for (const auto& [id, w] : windows) if (w && w->running) ++n;
        return n;
    };
    auto lastBgTick = std::chrono::steady_clock::now();
    float bgInterval = appHost.lifecycle.backgroundTickIntervalSeconds;
    if (!std::isfinite(bgInterval) || bgInterval < 0.01f) bgInterval = 0.01f;
    while (!appHost.quitRequested && (!windows.empty() || appHost.lifecycle.keepAliveWithoutWindows)) {
        while (g_main_context_pending(nullptr)) g_main_context_iteration(nullptr,FALSE);
        auto preferences = desktop.preferences();
        while (XPending(dpy) > 0) {
            XEvent ev;
            XNextEvent(dpy,&ev);
#ifdef XI_GesturePinchBegin
            if (gestures && ev.type == GenericEvent && ev.xcookie.extension == xi &&
                XGetEventData(dpy,&ev.xcookie)) {
                auto dispatch = [&](const auto* gesture) {
                    auto it = windows.find(gesture->event);
                    if (it != windows.end()) it->second->gesture(*gesture);
                };
                int type = ev.xcookie.evtype;
                if (type >= XI_GesturePinchBegin && type <= XI_GesturePinchEnd)
                    dispatch(static_cast<XIGesturePinchEvent*>(ev.xcookie.data));
                if (type >= XI_GestureSwipeBegin && type <= XI_GestureSwipeEnd)
                    dispatch(static_cast<XIGestureSwipeEvent*>(ev.xcookie.data));
                XFreeEventData(dpy,&ev.xcookie);
                continue;
            }
#endif
            if (ev.type == SelectionRequest) {
                XSelectionEvent sev{};
                sev.type = SelectionNotify;
                sev.requestor = ev.xselectionrequest.requestor;
                sev.selection = ev.xselectionrequest.selection;
                sev.target = ev.xselectionrequest.target;
                sev.property = ev.xselectionrequest.property;
                sev.time = ev.xselectionrequest.time;
                if (sev.target == cs.aTargets) {
                    Atom supported[2] = {cs.aTargets, cs.aUtf8};
                    XChangeProperty(dpy, sev.requestor, sev.property, XA_ATOM, 32, PropModeReplace,
                                    reinterpret_cast<const unsigned char*>(supported), 2);
                } else if (sev.target == cs.aUtf8 || sev.target == XA_STRING) {
                    XChangeProperty(dpy, sev.requestor, sev.property, sev.target, 8, PropModeReplace,
                                    reinterpret_cast<const unsigned char*>(cs.text.data()), (int)cs.text.size());
                } else {
                    sev.property = None;
                }
                XSendEvent(dpy, sev.requestor, False, 0, reinterpret_cast<XEvent*>(&sev));
            } else if (auto it = windows.find(ev.xany.window); it != windows.end() && it->second->running) {
                auto& w = *it->second;
                glXMakeCurrent(dpy,w.win,w.glCtx);
                w.handle(ev);
            } else {
                for (auto& [wid, wp] : windows) {
                    if (wp && wp->running && wp->popupWin && wp->popupWin == ev.xany.window) {
                        glXMakeCurrent(dpy, wp->win, wp->glCtx);
                        wp->handlePopupEvent(ev);
                        break;
                    }
                }
            }
        }
        for (auto it = windows.begin(); it != windows.end();) {
            auto& w = *it->second;
            if (w.running) {
                detail::WindowAccess::updatePreferences(w.app,preferences);
                if (w.running) { w.draw(); ++it; continue; }
            }
            if (w.sheet && windows.count(w.sheet)) windows.at(w.sheet)->running = false;
            if (w.owner && windows.count(w.owner)) {
                auto& parent = *windows.at(w.owner);
                parent.sheet = 0;
                if (parent.running) XRaiseWindow(dpy,parent.win);
            }
            detail::WindowAccess::detach(w.app);
            dialogs.erase(w.win);
            authRequests.erase(w.win);
            passwordRequests.erase(w.win);
            it = windows.erase(it);
        }
        if (appHost.lifecycle.onBackgroundTick && !appHost.quitRequested) {
            auto nowBg = std::chrono::steady_clock::now();
            float dtBg = std::chrono::duration<float>(nowBg - lastBgTick).count();
            if (dtBg >= bgInterval) {
                lastBgTick = nowBg;
                auto cb = appHost.lifecycle.onBackgroundTick;
                cb(dtBg);
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(windows.empty() ? 16 : 4));
    }
    if (!appHost.terminated) {
        appHost.terminated = true;
        appHost.running = false;
        for (auto& [id, w] : windows) {
            detail::WindowAccess::detach(w->app);
        }
        dialogs.clear();
        windows.clear();
        auto onTerm = std::exchange(appHost.lifecycle.onWillTerminate, {});
        if (onTerm) onTerm();
    }
    appHost.openWindow = {};
    appHost.countWindows = {};
    appHost.lifecycle = {};
    XDestroyWindow(dpy,cs.win);
    cs.dpy = nullptr;
    cs.win = 0;
    XCloseDisplay(dpy);
    return started ? 0 : 1;
}

int runHeadlessSession(PlatformApp& app, float scaleFactor,
                       const std::function<int(MetalRenderer&)>& fn) {
    Display* dpy = XOpenDisplay(nullptr);
    if (!dpy) {
        fprintf(stderr, "Linux headless XOpenDisplay failed (run under xvfb-run if no DISPLAY)\n");
        return 1;
    }
    int screen = DefaultScreen(dpy);
    const int fbAttrs[] = {
        GLX_DRAWABLE_TYPE, GLX_PBUFFER_BIT | GLX_WINDOW_BIT,
        GLX_RENDER_TYPE, GLX_RGBA_BIT,
        GLX_RED_SIZE, 8, GLX_GREEN_SIZE, 8, GLX_BLUE_SIZE, 8, GLX_ALPHA_SIZE, 8,
        None
    };
    int fbCount = 0;
    GLXFBConfig* fbcs = glXChooseFBConfig(dpy, screen, fbAttrs, &fbCount);
    if (!fbcs || fbCount == 0) {
        fprintf(stderr, "Linux headless glXChooseFBConfig failed\n");
        XCloseDisplay(dpy);
        return 1;
    }
    GLXFBConfig fbc = fbcs[0];
    for (int i = 0; i < fbCount; ++i) {
        if (XVisualInfo* vi = glXGetVisualFromFBConfig(dpy, fbcs[i])) {
            bool isArgb32 = (vi->depth == 32);
            XFree(vi);
            if (isArgb32) { fbc = fbcs[i]; break; }
        }
    }
    XFree(fbcs);

    const int pbAttrs[] = {GLX_PBUFFER_WIDTH, 16, GLX_PBUFFER_HEIGHT, 16, None};
    GLXPbuffer pbuf = glXCreatePbuffer(dpy, fbc, pbAttrs);
    GLXContext glCtx = createCoreContext(dpy, fbc);
    if (!pbuf || !glCtx) {
        fprintf(stderr, "Linux headless GLX Pbuffer/Context creation failed\n");
        if (pbuf) glXDestroyPbuffer(dpy, pbuf);
        if (glCtx) glXDestroyContext(dpy, glCtx);
        XCloseDisplay(dpy);
        return 1;
    }
    glXMakeCurrent(dpy, pbuf, glCtx);

    const auto& wc = app.windowConfig();
    float scale = (scaleFactor > 0.0f) ? scaleFactor : 2.0f;
    auto renderer = std::make_unique<MetalRenderer>();
    if (!renderer->init(nullptr, scale)) {
        renderer.reset();
        glXMakeCurrent(dpy, None, nullptr);
        glXDestroyContext(dpy, glCtx);
        glXDestroyPbuffer(dpy, pbuf);
        XCloseDisplay(dpy);
        return 1;
    }
    renderer->resize((int)std::round(wc.defaultWidth * scale), (int)std::round(wc.defaultHeight * scale), scale);
    app.setViewport(wc.defaultWidth, wc.defaultHeight);

    int rc = fn(*renderer);
    renderer.reset();

    glXMakeCurrent(dpy, None, nullptr);
    glXDestroyContext(dpy, glCtx);
    glXDestroyPbuffer(dpy, pbuf);
    XCloseDisplay(dpy);
    return rc;
}

} // namespace lg
#endif
