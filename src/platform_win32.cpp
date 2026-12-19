#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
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
        case WM_MOUSEWHEEL: {
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            InputEvent ie{};
            ie.type = InputEvent::Scroll;
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ScreenToClient(hwnd, &pt);
            ie.x = (float)pt.x / host->scale;
            ie.y = (float)pt.y / host->scale;
            ie.dy = ((float)delta / (float)WHEEL_DELTA) * 48.0f;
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
            PostQuitMessage(0);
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

    const auto& wc = app.windowConfig();
    Win32Host host{};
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
                                posX, posY, winW, winH, nullptr, nullptr, hInst, &host);
    if (!hwnd) return 1;
    host.hwnd = hwnd;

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

    MetalRenderer renderer;
    if (!renderer.init(hwnd, host.scale)) {
        DestroyWindow(hwnd);
        return 1;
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

    app.onInput(InputEvent::signal(InputEvent::FocusLost));
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    DrawList drawList;
    auto lastTime = std::chrono::steady_clock::now();
    MSG msg{};
    bool running = true;
    while (running) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                running = false;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!running) break;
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
