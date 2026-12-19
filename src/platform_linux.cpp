#if defined(__linux__)
#include "platform.hpp"

#include <X11/Xlib.h>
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

namespace lg {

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

int runPlatformApp(PlatformApp& app) {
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
    XVisualInfo* vi = glXGetVisualFromFBConfig(dpy, fbc);
    XFree(fbcs);

    float scale = detectLinuxScale();
    const auto& wc = app.windowConfig();
    int winW = (int)std::round(wc.defaultWidth * scale);
    int winH = (int)std::round(wc.defaultHeight * scale);

    XSetWindowAttributes swa{};
    swa.colormap = XCreateColormap(dpy, RootWindow(dpy, vi->screen), vi->visual, AllocNone);
    swa.event_mask = ExposureMask | StructureNotifyMask | KeyPressMask | ButtonPressMask |
                     ButtonReleaseMask | PointerMotionMask | LeaveWindowMask | FocusChangeMask;

    Window win = XCreateWindow(dpy, RootWindow(dpy, vi->screen), 120, 100, (unsigned int)winW, (unsigned int)winH,
                               0, vi->depth, InputOutput, vi->visual, CWColormap | CWEventMask, &swa);
    XFree(vi);
    XStoreName(dpy, win, wc.title.c_str());
    setBorderlessHints(dpy, win);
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

    Atom aDel = XInternAtom(dpy, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(dpy, win, &aDel, 1);

    auto& cs = clipState();
    cs.dpy = dpy;
    cs.win = win;
    cs.aClipboard = XInternAtom(dpy, "CLIPBOARD", False);
    cs.aUtf8      = XInternAtom(dpy, "UTF8_STRING", False);
    cs.aTargets   = XInternAtom(dpy, "TARGETS", False);
    cs.aProp      = XInternAtom(dpy, "LG_CLIP_DATA", False);

    GLXContext glCtx = createCoreContext(dpy, fbc);
    if (!glCtx) {
        fprintf(stderr, "Failed to create OpenGL 3.3 Core GLX context\n");
        XDestroyWindow(dpy, win);
        XCloseDisplay(dpy);
        return 1;
    }
    XMapWindow(dpy, win);
    glXMakeCurrent(dpy, win, glCtx);

    MetalRenderer renderer;
    if (!renderer.init((void*)1, scale)) {
        glXMakeCurrent(dpy, None, nullptr);
        glXDestroyContext(dpy, glCtx);
        XDestroyWindow(dpy, win);
        XCloseDisplay(dpy);
        return 1;
    }
    app.setViewport((float)winW / scale, (float)winH / scale);
    renderer.resize(winW, winH, scale);

    Cursor iBeam = XCreateFontCursor(dpy, XC_xterm);
    bool textCursor = false;
    bool running = true;
    app.setWindowActionCallback([&](int action) {
        if (action == 0) running = false;
        else if (action == 1) XIconifyWindow(dpy, win, screen);
        else if (action == 2) toggleMaximize(dpy, win);
    });

    Time lastClickTime = 0;
    int lastClickX = 0, lastClickY = 0;
    int clickCount = 1;
    unsigned int trackedButton = 0;
    bool focused = false;
    auto cancelCapture = [&] {
        if (!trackedButton) return;
        trackedButton = 0;
        XUngrabPointer(dpy, CurrentTime);
        app.onInput(InputEvent::signal(InputEvent::Cancel));
    };
    app.onInput(InputEvent::signal(InputEvent::FocusLost));
    DrawList drawList;
    auto lastFrame = std::chrono::steady_clock::now();

    while (running) {
        while (XPending(dpy) > 0) {
            XEvent ev;
            XNextEvent(dpy, &ev);
            if (ev.type == ClientMessage && (Atom)ev.xclient.data.l[0] == aDel) {
                running = false;
            } else if (ev.type == SelectionRequest) {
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
            } else if (ev.type == ConfigureNotify) {
                if (ev.xconfigure.width != winW || ev.xconfigure.height != winH) {
                    winW = std::max(2, ev.xconfigure.width);
                    winH = std::max(2, ev.xconfigure.height);
                    app.setViewport((float)winW / scale, (float)winH / scale);
                    renderer.resize(winW, winH, scale);
                }
            } else if (ev.type == FocusIn || ev.type == FocusOut) {
                if (ev.xfocus.mode == NotifyGrab || ev.xfocus.mode == NotifyUngrab ||
                    ev.xfocus.detail == NotifyInferior) continue;
                bool gained = ev.type == FocusIn;
                if (gained != focused) {
                    focused = gained;
                    if (!focused) cancelCapture();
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
                app.onInput(ie);
            } else if (ev.type == ButtonPress) {
                // Some window managers forward a click before FocusIn. Keep
                // tab presses and context menus behind the same focus check.
                if (!focused && ev.xbutton.button >= Button1 && ev.xbutton.button <= Button3) {
                    XWindowAttributes attrs{};
                    if (!XGetWindowAttributes(dpy, win, &attrs) || attrs.map_state != IsViewable) continue;
                    XRaiseWindow(dpy, win);
                    XSetInputFocus(dpy, win, RevertToParent, ev.xbutton.time);
                    Window target{};
                    int revert{};
                    XGetInputFocus(dpy, &target, &revert);
                    if (target != win) continue;
                    focused = true;
                    app.onInput(InputEvent::signal(InputEvent::FocusGained));
                }
                if (ev.xbutton.button == Button4 || ev.xbutton.button == Button5) {
                    InputEvent ie{};
                    ie.type = InputEvent::Scroll;
                    ie.x = (float)ev.xbutton.x / scale;
                    ie.y = (float)ev.xbutton.y / scale;
                    ie.dy = (ev.xbutton.button == Button4) ? 42.0f : -42.0f;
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
                        continue;
                    }
                    if (wc.movableByTitlebar && app.isEmptyTitlebar(lx, ly)) {
                        sendNetWmMoveResize(dpy, win, ev.xbutton.x_root, ev.xbutton.y_root, 8);
                        continue;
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
                    app.onInput(ie);
                }
            } else if (ev.type == ButtonRelease && trackedButton != 0 && ev.xbutton.button == trackedButton) {
                trackedButton = 0;
                InputEvent ie{};
                ie.type = ev.xbutton.button == Button2 ? InputEvent::MiddleMouseUp : InputEvent::MouseUp;
                ie.x = (float)ev.xbutton.x / scale;
                ie.y = (float)ev.xbutton.y / scale;
                app.onInput(ie);
            } else if (ev.type == KeyPress) {
                char buf[32]{};
                KeySym ks = NoSymbol;
                int len = XLookupString(&ev.xkey, buf, sizeof(buf) - 1, &ks, nullptr);
                KeySym baseKs = XkbKeycodeToKeysym(dpy, (::KeyCode)ev.xkey.keycode, 0, 0);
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
                if ((ie.ctrl || ie.cmd) && (ie.ch == 'q' || ie.ch == 'Q')) {
                    running = false;
                } else {
                    app.onInput(ie);
                }
            }
        }
        auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - lastFrame).count();
        lastFrame = now;
        app.tick(dt);
        app.buildDrawList(drawList, renderer);
        if (textCursor != drawList.textCursor) {
            textCursor = drawList.textCursor;
            if (textCursor) XDefineCursor(dpy,win,iBeam);
            else XUndefineCursor(dpy,win);
        }
        renderer.render(drawList);
        glXSwapBuffers(dpy, win);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }

    XFreeCursor(dpy,iBeam);
    glXMakeCurrent(dpy, None, nullptr);
    glXDestroyContext(dpy, glCtx);
    XDestroyWindow(dpy, win);
    XCloseDisplay(dpy);
    return 0;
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
    MetalRenderer renderer;
    if (!renderer.init(nullptr, scale)) {
        glXMakeCurrent(dpy, None, nullptr);
        glXDestroyContext(dpy, glCtx);
        glXDestroyPbuffer(dpy, pbuf);
        XCloseDisplay(dpy);
        return 1;
    }
    renderer.resize((int)std::round(wc.defaultWidth * scale), (int)std::round(wc.defaultHeight * scale), scale);
    app.setViewport(wc.defaultWidth, wc.defaultHeight);

    int rc = fn(renderer);

    glXMakeCurrent(dpy, None, nullptr);
    glXDestroyContext(dpy, glCtx);
    glXDestroyPbuffer(dpy, pbuf);
    XCloseDisplay(dpy);
    return rc;
}

} // namespace lg
#endif
