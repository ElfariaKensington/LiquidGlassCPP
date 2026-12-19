#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <list>
#include <windowsx.h>
#include <dwmapi.h>

#include "platform.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#endif
#ifndef DWMWCP_ROUND
#define DWMWCP_ROUND 2
#endif

namespace lg {

namespace {

std::string wideToUtf8(const wchar_t* ws, int len = -1) {
    if (!ws) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, ws, len, nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, ws, len, out.data(), n, nullptr, nullptr);
    if (!out.empty() && out.back() == '\0') out.pop_back();
    return out;
}

std::wstring utf8ToWideClip(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

struct Win32Host {
    PlatformApp* app = nullptr;
    MetalRenderer* renderer = nullptr;
    HWND hwnd = nullptr;
    float scale = 1.0f;
    bool resizable = true;
    DWORD lastClickTime = 0;
    POINT lastClickPt{0, 0};
    int clickCount = 1;
    wchar_t highSurrogate = 0;
    UINT trackedButton = 0;
    bool trackingLeave = false;
    bool textCursor = false;
    double zoomDistance = 0;
    POINT panPoint{};
    bool momentum = false;
};

void fillMods(InputEvent& ie) {
    ie.shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    ie.ctrl  = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    ie.alt   = (GetKeyState(VK_MENU) & 0x8000) != 0;
    ie.cmd   = ((GetKeyState(VK_LWIN) | GetKeyState(VK_RWIN)) & 0x8000) != 0;
}

void cancelCapture(Win32Host& host, HWND hwnd) {
    if (host.trackedButton == 0) return;
    host.trackedButton = 0;
    if (GetCapture() == hwnd) ReleaseCapture();
    host.app->onInput(InputEvent::signal(InputEvent::Cancel));
}

uint32_t mapVirtualKey(WPARAM vk) {
    switch (vk) {
        case VK_RETURN: return KeyCode::Return;
        case VK_BACK:   return KeyCode::Backspace;
        case VK_TAB: return KeyCode::Tab;
        case VK_ESCAPE: return KeyCode::Escape;
        case VK_HOME:   return KeyCode::Home;
        case VK_DELETE: return KeyCode::ForwardDelete;
        case VK_END:    return KeyCode::End;
        case VK_LEFT:   return KeyCode::LeftArrow;
        case VK_RIGHT:  return KeyCode::RightArrow;
        case VK_DOWN:   return KeyCode::DownArrow;
        case VK_UP:     return KeyCode::UpArrow;
        default:        return 0;
    }
}

LRESULT CALLBACK glassWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* host = reinterpret_cast<Win32Host*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        return TRUE;
    }
    if (!host || !host->app) return DefWindowProcW(hwnd, msg, wp, lp);

    switch (msg) {
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT && host->textCursor) {
                SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(32513)));
                return TRUE;
            }
            return DefWindowProcW(hwnd, msg, wp, lp);
        case WM_NCCALCSIZE: {
            if (wp == TRUE) {
                auto* ncp = reinterpret_cast<NCCALCSIZE_PARAMS*>(lp);
                if (IsZoomed(hwnd)) {
                    HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
                    MONITORINFO mi{};
                    mi.cbSize = sizeof(mi);
                    if (GetMonitorInfoW(mon, &mi)) {
                        ncp->rgrc[0] = mi.rcWork;
                    }
                }
                return 0;
            }
            return 0;
        }
        case WM_NCHITTEST: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            RECT wr{};
            GetWindowRect(hwnd, &wr);
            if (host->resizable && !IsZoomed(hwnd)) {
                int bw = std::max(5, (int)std::round(6.0f * host->scale));
                bool L = pt.x < wr.left + bw;
                bool R = pt.x >= wr.right - bw;
                bool T = pt.y < wr.top + bw;
                bool B = pt.y >= wr.bottom - bw;
                if (T && L) return HTTOPLEFT;
                if (T && R) return HTTOPRIGHT;
                if (B && L) return HTBOTTOMLEFT;
                if (B && R) return HTBOTTOMRIGHT;
                if (L) return HTLEFT;
                if (R) return HTRIGHT;
                if (T) return HTTOP;
                if (B) return HTBOTTOM;
            }
            POINT cl = pt;
            ScreenToClient(hwnd, &cl);
            float lx = (float)cl.x / host->scale;
            float ly = (float)cl.y / host->scale;
            if (host->app->windowConfig().movableByTitlebar && host->app->isEmptyTitlebar(lx, ly)) {
                return HTCAPTION;
            }
            return HTCLIENT;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lp);
            const auto& wc = host->app->windowConfig();
            mmi->ptMinTrackSize.x = (LONG)std::round(wc.minWidth * host->scale);
            mmi->ptMinTrackSize.y = (LONG)std::round(wc.minHeight * host->scale);
            return 0;
        }
        case WM_DPICHANGED: {
            UINT dpi = HIWORD(wp);
            host->scale = std::max(1.0f, (float)dpi / 96.0f);
            auto* prc = reinterpret_cast<const RECT*>(lp);
            SetWindowPos(hwnd, nullptr, prc->left, prc->top,
                         prc->right - prc->left, prc->bottom - prc->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        case WM_SIZE: {
            int pw = LOWORD(lp);
            int ph = HIWORD(lp);
            if (pw > 1 && ph > 1 && host->renderer) {
                host->app->setViewport((float)pw / host->scale, (float)ph / host->scale);
                host->renderer->resize(pw, ph, host->scale);
            }
            return 0;
        }
        case WM_SETFOCUS:
            host->app->onInput(InputEvent::signal(InputEvent::FocusGained));
            return 0;
        case WM_KILLFOCUS:
            cancelCapture(*host, hwnd);
            host->app->onInput(InputEvent::signal(InputEvent::FocusLost));
            return 0;
        case WM_CAPTURECHANGED:
        case WM_CANCELMODE:
            cancelCapture(*host, hwnd);
            return 0;
        case WM_MOUSELEAVE: {
            host->trackingLeave = false;
            POINT pt{};
            GetCursorPos(&pt);
            ScreenToClient(hwnd, &pt);
            InputEvent ie{};
            ie.type = InputEvent::PointerLeave;
            ie.x = (float)pt.x / host->scale;
            ie.y = (float)pt.y / host->scale;
            host->app->onInput(ie);
            return 0;
        }
        case WM_MOUSEMOVE: {
            if (!host->trackingLeave) {
                RECT client{};
                GetClientRect(hwnd, &client);
                POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
                if (PtInRect(&client, pt)) {
                    TRACKMOUSEEVENT tracking{sizeof(TRACKMOUSEEVENT), TME_LEAVE, hwnd, 0};
                    host->trackingLeave = TrackMouseEvent(&tracking) != FALSE;
                }
            }
            InputEvent ie{};
            ie.type = InputEvent::MouseMove;
            ie.x = (float)GET_X_LPARAM(lp) / host->scale;
            ie.y = (float)GET_Y_LPARAM(lp) / host->scale;
            fillMods(ie);
            host->app->onInput(ie);
            return 0;
        }
        case WM_LBUTTONDOWN:
        case WM_MBUTTONDOWN:
        case WM_RBUTTONDOWN: {
            if (host->trackedButton != 0) return 0;
            // Complete activation before a control takes mouse capture.
            if (GetForegroundWindow() != hwnd) SetForegroundWindow(hwnd);
            if (GetForegroundWindow() != hwnd) return 0;
            if (GetFocus() != hwnd) SetFocus(hwnd);
            if (GetFocus() != hwnd) return 0;
            if (msg == WM_LBUTTONDOWN) {
                host->trackedButton = WM_LBUTTONUP;
            } else {
                host->trackedButton = msg == WM_MBUTTONDOWN ? WM_MBUTTONUP : WM_RBUTTONUP;
            }
            SetCapture(hwnd);
            if (msg != WM_LBUTTONDOWN) {
                InputEvent ie{};
                ie.type = msg == WM_MBUTTONDOWN ? InputEvent::MiddleMouseDown : InputEvent::ContextMenu;
                ie.x = (float)GET_X_LPARAM(lp) / host->scale;
                ie.y = (float)GET_Y_LPARAM(lp) / host->scale;
                fillMods(ie);
                host->app->onInput(ie);
                return 0;
            }
            DWORD now = GetMessageTime();
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            int dx = std::abs(pt.x - host->lastClickPt.x);
            int dy = std::abs(pt.y - host->lastClickPt.y);
            if (now - host->lastClickTime <= GetDoubleClickTime() &&
                dx <= GetSystemMetrics(SM_CXDOUBLECLK) && dy <= GetSystemMetrics(SM_CYDOUBLECLK)) {
                host->clickCount = std::min(3, host->clickCount + 1);
            } else {
                host->clickCount = 1;
            }
            host->lastClickTime = now;
            host->lastClickPt = pt;

            InputEvent ie{};
            ie.type = InputEvent::MouseDown;
            ie.x = (float)pt.x / host->scale;
            ie.y = (float)pt.y / host->scale;
            ie.clickCount = host->clickCount;
            fillMods(ie);
            host->app->onInput(ie);
            return 0;
        }
        case WM_MBUTTONUP:
        case WM_RBUTTONUP:
        case WM_LBUTTONUP: {
            if (host->trackedButton != msg) return 0;
            host->trackedButton = 0;
            if (GetCapture() == hwnd) ReleaseCapture();
            InputEvent ie{};
            ie.type = msg == WM_MBUTTONUP ? InputEvent::MiddleMouseUp : InputEvent::MouseUp;
            ie.x = (float)GET_X_LPARAM(lp) / host->scale;
            ie.y = (float)GET_Y_LPARAM(lp) / host->scale;
            fillMods(ie);
            host->app->onInput(ie);
            return 0;
        }
        case WM_GESTURE: {
            GESTUREINFO info{};
            info.cbSize = sizeof(info);
            auto handle = reinterpret_cast<HGESTUREINFO>(lp);
            if (!GetGestureInfo(handle,&info) || (info.dwID != GID_ZOOM && info.dwID != GID_PAN))
                return DefWindowProcW(hwnd,msg,wp,lp);
            POINT pt{info.ptsLocation.x,info.ptsLocation.y};
            ScreenToClient(hwnd,&pt);
            auto ie = InputEvent::signal(info.dwID == GID_ZOOM ? InputEvent::Magnify : InputEvent::Scroll);
            ie.x = pt.x/host->scale;
            ie.y = pt.y/host->scale;
            ie.precise = true;
            fillMods(ie);
            ie.phase = info.dwFlags & GF_END ? ScrollPhase::Ended :
                       info.dwFlags & GF_BEGIN ? ScrollPhase::Began : ScrollPhase::Changed;
            if (info.dwID == GID_ZOOM) {
                double distance = double(info.ullArguments & 0xffffffffu);
                if (!(info.dwFlags & GF_BEGIN) && host->zoomDistance > 0 && distance > 0)
                    ie.magnification = float(distance/host->zoomDistance-1);
                host->zoomDistance = distance;
            } else {
                if (!(info.dwFlags & GF_BEGIN)) {
                    ie.dx = (pt.x-host->panPoint.x)/host->scale;
                    ie.dy = (pt.y-host->panPoint.y)/host->scale;
                }
                host->panPoint = pt;
                if (info.dwFlags & GF_BEGIN) host->momentum = false;
                if ((info.dwFlags & GF_INERTIA) && !host->momentum) {
                    auto release = ie;
                    release.phase = ScrollPhase::Ended;
                    release.dx = release.dy = 0;
                    host->app->onInput(release);
                    host->momentum = true;
                    ie.phase = ScrollPhase::MomentumBegan;
                } else if (host->momentum) ie.phase = ScrollPhase::MomentumChanged;
                if (info.dwFlags & GF_END) {
                    ie.phase = host->momentum ? ScrollPhase::MomentumEnded : ScrollPhase::Ended;
                    host->momentum = false;
                }
            }
            CloseGestureInfoHandle(handle);
            host->app->onInput(ie);
            return 0;
        }
        case WM_MOUSEHWHEEL:
        case WM_MOUSEWHEEL: {
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            InputEvent ie{};
            ie.type = InputEvent::Scroll;
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ScreenToClient(hwnd, &pt);
            ie.x = (float)pt.x / host->scale;
            ie.y = (float)pt.y / host->scale;
            fillMods(ie);
            ie.precise = delta % WHEEL_DELTA != 0;
            float distance = float(delta) / WHEEL_DELTA * 48.0f;
            if (msg == WM_MOUSEHWHEEL) ie.dx = -distance;
            else ie.dy = distance;
            host->app->onInput(ie);
            return 0;
        }
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN: {
            if (msg == WM_SYSKEYDOWN && wp == VK_F4) {
                return DefWindowProcW(hwnd, msg, wp, lp);
            }
            InputEvent ie{};
            ie.type = InputEvent::KeyDown;
            fillMods(ie);
            uint32_t mapped = mapVirtualKey(wp);
            if (mapped != 0) {
                ie.keyCode = mapped;
                host->app->onInput(ie);
                return 0;
            }
            if (wp >= 'A' && wp <= 'Z') {
                ie.ch = (char)('a' + (wp - 'A'));
            } else if (wp >= '0' && wp <= '9') {
                ie.ch = (char)wp;
            } else if (wp == VK_SPACE) {
                ie.ch = ' ';
            }
            if ((ie.ctrl || ie.cmd || ie.alt) && ie.ch != 0) {
                host->app->onInput(ie);
                return 0;
            }
            return 0;
        }
        case WM_CHAR: {
            wchar_t wc = (wchar_t)wp;
            if (wc < 0x20 || wc == 0x7F) return 0; // handled in WM_KEYDOWN
            if (wc >= 0xD800 && wc <= 0xDBFF) {
                host->highSurrogate = wc;
                return 0;
            }
            std::wstring ws;
            if (wc >= 0xDC00 && wc <= 0xDFFF && host->highSurrogate != 0) {
                ws.push_back(host->highSurrogate);
                ws.push_back(wc);
                host->highSurrogate = 0;
            } else {
                host->highSurrogate = 0;
                ws.push_back(wc);
            }
            InputEvent ie{};
            ie.type = InputEvent::KeyDown;
            fillMods(ie);
            if (ie.ctrl || ie.cmd) return 0;
            ie.text = wideToUtf8(ws.c_str(), (int)ws.size());
            if (ie.text.size() == 1) ie.ch = ie.text[0];
            host->app->onInput(ie);
            return 0;
        }
        case WM_DESTROY:
            host->hwnd = nullptr;
            if (auto owner = GetWindow(hwnd,GW_OWNER)) {
                EnableWindow(owner,TRUE);
                SetActiveWindow(owner);
            }
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

} // namespace

std::string getClipboardText() {
    if (!OpenClipboard(nullptr)) return {};
    std::string out;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) {
        const wchar_t* ws = static_cast<const wchar_t*>(GlobalLock(h));
        if (ws) {
            out = wideToUtf8(ws);
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    return out;
}

void setClipboardText(const std::string& text) {
    if (!OpenClipboard(nullptr)) return;
    EmptyClipboard();
    std::wstring ws = utf8ToWideClip(text);
    size_t bytes = (ws.size() + 1) * sizeof(wchar_t);
    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (hMem) {
        void* dst = GlobalLock(hMem);
        if (dst) {
            std::memcpy(dst, ws.c_str(), bytes);
            GlobalUnlock(hMem);
        }
        SetClipboardData(CF_UNICODETEXT, hMem);
    }
    CloseClipboard();
}

int runPlatformApp(PlatformApp& app) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    HINSTANCE hInst = GetModuleHandleW(nullptr);
    WNDCLASSEXW wcex{};
    wcex.cbSize = sizeof(wcex);
    wcex.style = CS_HREDRAW | CS_VREDRAW;
    wcex.lpfnWndProc = glassWndProc;
    wcex.hInstance = hInst;
    wcex.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wcex.lpszClassName = L"LiquidGlassCPPWindowClass";
    RegisterClassExW(&wcex);

    struct Window {
        std::shared_ptr<PlatformApp> retained;
        Win32Host host{};
        MetalRenderer renderer;
        DrawList list;
        std::chrono::steady_clock::time_point last = std::chrono::steady_clock::now();
    };
    std::list<std::unique_ptr<Window>> windows;
    std::function<bool(PlatformApp&,std::shared_ptr<PlatformApp>,HWND)> create;
    create = [&](PlatformApp& app, std::shared_ptr<PlatformApp> retained, HWND owner) {
        if (owner && !IsWindowEnabled(owner)) return false;
        auto window = std::make_unique<Window>();
        window->retained = std::move(retained);
        const auto& wc = app.windowConfig();
        auto& host = window->host;
        host.app = &app;
        host.resizable = wc.resizable;

        UINT sysDpi = GetDpiForSystem();
        host.scale = std::max(1.0f, (float)sysDpi / 96.0f);
        int winW = (int)std::round(wc.defaultWidth * host.scale);
        int winH = (int)std::round(wc.defaultHeight * host.scale);
        int scrW = GetSystemMetrics(SM_CXSCREEN);
        int scrH = GetSystemMetrics(SM_CYSCREEN);
        int posX = std::max(0, (scrW - winW) / 2);
        int posY = std::max(0, (scrH - winH) / 2);

        std::wstring title = utf8ToWideClip(wc.title);
        DWORD style = WS_CAPTION | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU |
                      (wc.resizable ? WS_THICKFRAME : 0);
        HWND hwnd = CreateWindowExW(WS_EX_APPWINDOW, wcex.lpszClassName, title.c_str(), style,
                                    posX, posY, winW, winH, owner, nullptr, hInst, &host);
        if (!hwnd) return false;
        host.hwnd = hwnd;
        GESTURECONFIG gestures[] = {{GID_ZOOM,GC_ZOOM,0},{GID_PAN,GC_PAN | GC_PAN_WITH_INERTIA,0}};
        SetGestureConfig(hwnd,0,2,gestures,sizeof(GESTURECONFIG));

        UINT winDpi = GetDpiForWindow(hwnd);
        if (winDpi > 0) host.scale = std::max(1.0f, (float)winDpi / 96.0f);

        // Native Windows 11 rounded corners + soft system drop shadow on borderless client window
        int cornerPref = (wc.cornerRadius > 0.5f) ? DWMWCP_ROUND : DWMWCP_DONOTROUND;
        DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &cornerPref, sizeof(cornerPref));
        if (wc.hasShadow) {
            MARGINS shadowMargins{0, 0, 0, 1};
            DwmExtendFrameIntoClientArea(hwnd, &shadowMargins);
        }
        SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                     SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);

        auto& renderer = window->renderer;
        if (!renderer.init(hwnd, host.scale)) {
            DestroyWindow(hwnd);
            return false;
        }
        host.renderer = &renderer;

        RECT crc{};
        GetClientRect(hwnd, &crc);
        int pw = std::max(2, (int)(crc.right - crc.left));
        int ph = std::max(2, (int)(crc.bottom - crc.top));
        app.setViewport((float)pw / host.scale, (float)ph / host.scale);
        renderer.resize(pw, ph, host.scale);

        app.setWindowActionCallback([hwnd](int action) {
            if (action == 0) PostMessageW(hwnd, WM_CLOSE, 0, 0);
            else if (action == 1) ShowWindow(hwnd, SW_MINIMIZE);
            else if (action == 2) ShowWindow(hwnd, IsZoomed(hwnd) ? SW_RESTORE : SW_MAXIMIZE);
        });

        detail::WindowAccess::attach(app,
            [&,hwnd](std::shared_ptr<PlatformApp> child, WindowKind kind) {
                auto* target = child.get();
                return create(*target,std::move(child),kind == WindowKind::Sheet ? hwnd : nullptr);
            }, [hwnd] { PostMessageW(hwnd,WM_CLOSE,0,0); });
        windows.push_back(std::move(window));
        if (owner) EnableWindow(owner,FALSE);
        app.onInput(InputEvent::signal(InputEvent::FocusLost));
        ShowWindow(hwnd, SW_SHOW);
        UpdateWindow(hwnd);

        return true;
    };
    if (!create(app,{},nullptr)) return 1;
    MSG msg{};
    bool running = true;
    while (running && !windows.empty()) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                running = false;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!running) break;
        for (auto it=windows.begin();it!=windows.end();) {
            auto& window = **it;
            auto& host = window.host;
            auto& app = *host.app;
            if (!host.hwnd) {
                detail::WindowAccess::detach(app);
                it = windows.erase(it);
                continue;
            }
            ++it;
            auto hwnd = host.hwnd;
            auto& renderer = window.renderer;
            auto& drawList = window.list;
            auto& lastTime = window.last;
            auto now = std::chrono::steady_clock::now();
            float dt = std::chrono::duration<float>(now - lastTime).count();
            lastTime = now;
            app.tick(dt);
            app.buildDrawList(drawList, renderer);
            if (host.textCursor != drawList.textCursor) {
                host.textCursor = drawList.textCursor;
                POINT pt;
                if (GetCursorPos(&pt) && WindowFromPoint(pt) == hwnd)
                    SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(host.textCursor ? 32513 : 32512)));
            }
            renderer.render(drawList);
        }
    }
    for (auto& w : windows) {
        if (w->host.hwnd) DestroyWindow(w->host.hwnd);
        detail::WindowAccess::detach(*w->host.app);
    }
    return 0;
}

int runHeadlessSession(PlatformApp& app, float scaleFactor,
                       const std::function<int(MetalRenderer&)>& fn) {
    const auto& wc = app.windowConfig();
    float scale = (scaleFactor > 0.0f) ? scaleFactor : 2.0f;
    MetalRenderer renderer;
    if (!renderer.init(nullptr, scale)) {
        fprintf(stderr, "Windows headless D3D11 init failed\n");
        return 1;
    }
    renderer.resize((int)std::round(wc.defaultWidth * scale), (int)std::round(wc.defaultHeight * scale), scale);
    app.setViewport(wc.defaultWidth, wc.defaultHeight);
    return fn(renderer);
}

} // namespace lg
#endif
