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
#include <wincodec.h>
#include <shobjidl.h>
#include <shlobj.h>
#include <shellapi.h>
#include <wincred.h>
#include <ole2.h>
#ifdef small
#undef small
#endif
#ifdef near
#undef near
#endif
#ifdef far
#undef far
#endif
#include <thread>
#include <atomic>

#include "elements.hpp"
#include "behind_window_tint.hpp"
#include "frame_pacing_win32.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#endif
#ifndef DWMWCP_DONOTROUND
#define DWMWCP_DONOTROUND 1
#endif
#ifndef WM_WTSSESSION_CHANGE
#define WM_WTSSESSION_CHANGE 0x02B1
#endif
#ifndef WTS_CONSOLE_CONNECT
#define WTS_CONSOLE_CONNECT 0x1
#define WTS_CONSOLE_DISCONNECT 0x2
#define WTS_REMOTE_CONNECT 0x3
#define WTS_REMOTE_DISCONNECT 0x4
#define WTS_SESSION_LOCK 0x7
#define WTS_SESSION_UNLOCK 0x8
#endif
#ifndef NOTIFY_FOR_THIS_SESSION
#define NOTIFY_FOR_THIS_SESSION 0
#endif
#ifndef PBT_APMSUSPEND
#define PBT_APMSUSPEND 0x0004
#endif
#ifndef PBT_APMRESUMESUSPEND
#define PBT_APMRESUMESUSPEND 0x0007
#endif
#ifndef PBT_APMRESUMEAUTOMATIC
#define PBT_APMRESUMEAUTOMATIC 0x0012
#endif
#ifndef CREDUIWIN_ENUMERATE_CURRENT_USER
#define CREDUIWIN_ENUMERATE_CURRENT_USER 0x00000200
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

constexpr UINT kFileDialogMessage = WM_APP + 0x251;
constexpr UINT kAuthCompleteMessage = WM_APP + 0x252;

struct Win32AuthDelivery {
    DeviceAuthCompletion completion;
    DeviceAuthResult result;
};

struct QueuedFileDialog {
    FileDialogOptions options;
    FileDialogCompletion completion;
};

template<class T> struct COMRelease {
    void operator()(T* object) const { if (object) object->Release(); }
};
template<class T> using COMPtr = std::unique_ptr<T, COMRelease<T>>;

static FileDialogResult fileDialogError(HRESULT hr) {
    if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED)) return {FileDialogStatus::Cancelled, {}, {}};
    return {FileDialogStatus::Failed, {}, "Native file dialog failed (HRESULT " + std::to_string(uint32_t(hr)) + ")"};
}

static bool shellItemPath(IShellItem* item, std::vector<std::string>& paths) {
    PWSTR path = nullptr;
    if (!item || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) return false;
    auto utf8 = wideToUtf8(path);
    CoTaskMemFree(path);
    if (utf8.empty()) return false;
    paths.push_back(std::move(utf8));
    return true;
}

struct Win32Host {
    PlatformApp* app = nullptr;
    MetalRenderer* renderer = nullptr;
    HWND hwnd = nullptr;
    float scale = 1.0f;
    bool resizable = true;
    bool oleDropRegistered = false;
    bool oleDragActive = false;
    bool oleDragTicking = false;
    struct QueuedDrag {
        DragData data;
        uint32_t allowedOps;
        Image image;
        Vec2 hotspot;
        DragSourceCompletion completion;
    };
    std::optional<QueuedDrag> queuedDrag;
    int cornerRegionWidth = 0;
    int cornerRegionHeight = 0;
    int cornerRegionRadius = 0;
    DWORD lastClickTime = 0;
    POINT lastClickPt{0, 0};
    int clickCount = 1;
    wchar_t highSurrogate = 0;
    UINT trackedButton = 0;
    bool trackingLeave = false;
    bool trackingNcLeave = false;
    bool ncMaxButtonPressed = false;
    bool textCursor = false;
    double zoomDistance = 0;
    POINT panPoint{};
    bool momentum = false;
    bool nativeGestureActive = false;
    InputEvent lastNativeGestureEvent = InputEvent::signal(InputEvent::Scroll);
    std::chrono::steady_clock::time_point nativeGestureDeadline{};
    bool wheelGesture = false;
    InputEvent lastWheelEvent = InputEvent::signal(InputEvent::Scroll);
    std::chrono::steady_clock::time_point wheelDeadline{};
    std::optional<DWORD> lastWheelMessageTime;
    std::optional<QueuedFileDialog> queuedDialog;
    IFileDialog* activeDialog = nullptr;
    struct Win32AuthJob {
        std::atomic<bool> cancelled{false};
        std::mutex mu;
        IUnknown* asyncInfo = nullptr; // IAsyncInfo* when a WinRT UserConsentVerifier call is active
        DeviceAuthCompletion completion;
    };
    std::shared_ptr<Win32AuthJob> activeAuthJob;
    std::shared_ptr<Win32AuthJob> activePasswordJob;
    bool wtsRegistered = false;
    AppMenuBarView menuBarView;
    uint64_t menuBarRevision = 0;
    uint64_t menuRevealRevision = 0;
    bool altDownSolo = false;
    struct ResizeAnim {
        bool active = false;
        std::chrono::steady_clock::time_point startTime{};
        float duration = 0.20f;
        float startW = 0.0f;
        float startH = 0.0f;
        float targetW = 0.0f;
        float targetH = 0.0f;
        bool preserveTopEdge = true;
        LONG anchorY = 0;
    } resizeAnim;
    HWND popupHwnd = nullptr;
    bool popupIgnoresMouse = false;
    float windowAlpha = 1.0f;
    struct AlphaAnim {
        bool active = false;
        std::chrono::steady_clock::time_point startTime{};
        float duration = 0.0f;
        float startAlpha = 1.0f;
        float targetAlpha = 1.0f;
    } alphaAnim;
    bool fullscreen = false;
    DWORD savedStyle = 0;
    DWORD savedExStyle = 0;
    WINDOWPLACEMENT savedPlacement{sizeof(WINDOWPLACEMENT)};
};

namespace {
struct Win32WallpaperCache {
    std::wstring path;
    FILETIME mtime{};
    int width = 0;
    int height = 0;
    std::vector<uint8_t> rgba;
};

Win32WallpaperCache& win32WallpaperCache() {
    static Win32WallpaperCache cache;
    return cache;
}

bool decodeWin32WallpaperThumb(const std::wstring& path, FILETIME mtime, Win32WallpaperCache& out) {
    if (path.empty()) return false;
    IWICImagingFactory* factory = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
    if (FAILED(hr) || !factory) return false;

    bool ok = false;
    IWICBitmapDecoder* decoder = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICBitmapScaler* scaler = nullptr;
    IWICFormatConverter* converter = nullptr;
    if (SUCCEEDED(factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                     WICDecodeMetadataCacheOnLoad, &decoder)) && decoder &&
        SUCCEEDED(decoder->GetFrame(0, &frame)) && frame) {
        UINT srcW = 0, srcH = 0;
        if (SUCCEEDED(frame->GetSize(&srcW, &srcH)) && srcW > 0 && srcH > 0) {
            UINT dstW = 64u, dstH = 36u;
            if (srcW >= srcH) {
                dstW = 64u;
                dstH = std::max(1u, UINT(std::round(64.0 * double(srcH) / double(srcW))));
            } else {
                dstH = 64u;
                dstW = std::max(1u, UINT(std::round(64.0 * double(srcW) / double(srcH))));
            }
            if (SUCCEEDED(factory->CreateBitmapScaler(&scaler)) && scaler &&
                SUCCEEDED(scaler->Initialize(frame, dstW, dstH, WICBitmapInterpolationModeLinear)) &&
                SUCCEEDED(factory->CreateFormatConverter(&converter)) && converter &&
                SUCCEEDED(converter->Initialize(scaler, GUID_WICPixelFormat32bppRGBA,
                                                WICBitmapDitherTypeNone, nullptr, 0.0,
                                                WICBitmapPaletteTypeCustom))) {
                std::vector<uint8_t> rgba(size_t(dstW) * size_t(dstH) * 4u, 0);
                if (SUCCEEDED(converter->CopyPixels(nullptr, dstW * 4u, UINT(rgba.size()), rgba.data()))) {
                    out.path = path;
                    out.mtime = mtime;
                    out.width = int(dstW);
                    out.height = int(dstH);
                    out.rgba = std::move(rgba);
                    ok = true;
                }
            }
        }
    }
    if (converter) converter->Release();
    if (scaler) scaler->Release();
    if (frame) frame->Release();
    if (decoder) decoder->Release();
    factory->Release();
    return ok;
}

Vec4 sampleWin32BehindWindowTint(HWND hwnd) {
    if (!hwnd) return {0.0f, 0.0f, 0.0f, 0.0f};
    RECT wr{};
    if (!GetWindowRect(hwnd, &wr)) return {0.0f, 0.0f, 0.0f, 0.0f};
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    RECT mr = wr;
    if (mon && GetMonitorInfoW(mon, &mi)) mr = mi.rcMonitor;

    wchar_t wallBuf[MAX_PATH * 2]{};
    if (SystemParametersInfoW(SPI_GETDESKWALLPAPER, DWORD(std::size(wallBuf)), wallBuf, 0) && wallBuf[0] != L'\0') {
        std::wstring wallPath(wallBuf);
        WIN32_FILE_ATTRIBUTE_DATA fad{};
        if (GetFileAttributesExW(wallPath.c_str(), GetFileExInfoStandard, &fad) &&
            (fad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
            auto& cache = win32WallpaperCache();
            bool valid = (cache.path == wallPath &&
                          cache.mtime.dwLowDateTime == fad.ftLastWriteTime.dwLowDateTime &&
                          cache.mtime.dwHighDateTime == fad.ftLastWriteTime.dwHighDateTime &&
                          !cache.rgba.empty());
            if (!valid) valid = decodeWin32WallpaperThumb(wallPath, fad.ftLastWriteTime, cache);
            if (valid && !cache.rgba.empty()) {
                const Rect winR{float(wr.left), float(wr.top),
                                float(std::max<LONG>(1, wr.right - wr.left)),
                                float(std::max<LONG>(1, wr.bottom - wr.top))};
                const Rect scrR{float(mr.left), float(mr.top),
                                float(std::max<LONG>(1, mr.right - mr.left)),
                                float(std::max<LONG>(1, mr.bottom - mr.top))};
                const auto region = detail::behindWindowRegionOnScreen(winR, scrR, true);
                const Vec4 sampled = detail::sampleBehindWindowRGBA(cache.rgba.data(), cache.width, cache.height, region, true);
                if (sampled.w > 0.001f) return sampled;
            }
        }
    }

    // Fallback for solid-color desktops or unreadable wallpaper assets: DWM colorization or desktop color.
    DWORD argb = 0;
    BOOL opaque = FALSE;
    if (SUCCEEDED(DwmGetColorizationColor(&argb, &opaque))) {
        const float r = float((argb >> 16) & 0xFFu) / 255.0f;
        const float g = float((argb >> 8) & 0xFFu) / 255.0f;
        const float b = float(argb & 0xFFu) / 255.0f;
        const float strength = detail::computeAmbientRimStrength(r, g, b) * 0.65f;
        if (strength > 0.01f) return {r, g, b, strength};
    }
    const COLORREF desk = GetSysColor(COLOR_DESKTOP);
    const float r = float(GetRValue(desk)) / 255.0f;
    const float g = float(GetGValue(desk)) / 255.0f;
    const float b = float(GetBValue(desk)) / 255.0f;
    return {r, g, b, detail::computeAmbientRimStrength(r, g, b)};
}

void refreshWin32BehindWindowTint(Win32Host& host) {
    if (!host.hwnd || !host.renderer) return;
    const Vec4 tint = sampleWin32BehindWindowTint(host.hwnd);
    host.renderer->setBehindWindowTint(tint);
    if (host.app) detail::WindowAccess::updateBehindWindowTint(*host.app, tint);
}
} // namespace

// DWM only exposes a fixed system corner radius. Use the configured logical
// radius for restored client windows, with a rectangular region when maximized.
#include "platform_win32_drag.inl"

static bool isWin32WindowSnapped(HWND hwnd, const RECT& bounds) {
    HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!mon || !GetMonitorInfoW(mon, &mi)) return false;
    const auto& w = mi.rcWork;
    const bool touchL = std::abs(bounds.left - w.left) <= 2;
    const bool touchR = std::abs(bounds.right - w.right) <= 2;
    const bool touchT = std::abs(bounds.top - w.top) <= 2;
    const bool touchB = std::abs(bounds.bottom - w.bottom) <= 2;
    return (touchT && touchB) || (int(touchL) + int(touchR) + int(touchT) + int(touchB) >= 2 && (touchT || touchB));
}

static void updateWindowCornerRegion(Win32Host& host, HWND hwnd) {
    if (!host.app || !hwnd || IsIconic(hwnd)) return;
    RECT bounds{};
    if (!GetWindowRect(hwnd, &bounds)) return;
    const int width = bounds.right - bounds.left;
    const int height = bounds.bottom - bounds.top;
    if (width <= 0 || height <= 0) return;
    const bool rectangular = host.fullscreen || IsZoomed(hwnd) || isWin32WindowSnapped(hwnd, bounds);
    const int radius = rectangular ? 0 : std::clamp(
        static_cast<int>(std::lround(host.app->windowConfig().cornerRadius * host.scale)),
        0, std::min(width, height) / 2);
    if (radius == host.cornerRegionRadius &&
        (radius == 0 || (width == host.cornerRegionWidth && height == host.cornerRegionHeight))) return;
    const int previousRadius = host.cornerRegionRadius;
    const int previousWidth = host.cornerRegionWidth;
    const int previousHeight = host.cornerRegionHeight;
    HRGN region = radius > 0 ? CreateRoundRectRgn(0, 0, width, height, radius * 2, radius * 2) : nullptr;
    if (radius > 0 && !region) return;
    // SetWindowRgn sends synchronous window-position messages. Cache first to
    // avoid repeating the operation from a nested size notification.
    host.cornerRegionWidth = width;
    host.cornerRegionHeight = height;
    host.cornerRegionRadius = radius;
    if (!SetWindowRgn(hwnd, region, TRUE)) {
        if (region) DeleteObject(region);
        host.cornerRegionWidth = previousWidth;
        host.cornerRegionHeight = previousHeight;
        host.cornerRegionRadius = previousRadius;
    }
}

// Wheel messages have no release phase. End scroll promptly after input goes
// quiet. Keep the longer grace period for Ctrl+wheel pinch.
static DWORD wheelIdleMilliseconds(InputEvent::Type type) {
    return type == InputEvent::Scroll ? 64 : 160;
}

static void finishWheelGesture(Win32Host& host, ScrollPhase phase = ScrollPhase::Ended) {
    if (!host.wheelGesture) return;
    host.wheelGesture = false;
    auto end = host.lastWheelEvent;
    end.phase = phase;
    end.dx = end.dy = end.magnification = 0;
    if (host.app) host.app->onInput(end);
}

static void cancelNativeGesture(Win32Host& host) {
    if (!host.nativeGestureActive) return;
    host.nativeGestureActive = false;
    auto end = host.lastNativeGestureEvent;
    end.phase = host.momentum ? ScrollPhase::MomentumEnded : ScrollPhase::Cancelled;
    end.dx = end.dy = end.magnification = 0;
    host.momentum = false;
    host.zoomDistance = 0;
    if (host.app) host.app->onInput(end);
}

static bool setWin32WindowFullscreen(Win32Host& host, bool enable) {
    if (!host.hwnd || !IsWindow(host.hwnd)) return false;
    if (host.fullscreen == enable) return true;
    if (enable) {
        host.savedStyle = static_cast<DWORD>(GetWindowLongPtrW(host.hwnd, GWL_STYLE));
        host.savedExStyle = static_cast<DWORD>(GetWindowLongPtrW(host.hwnd, GWL_EXSTYLE));
        host.savedPlacement.length = sizeof(WINDOWPLACEMENT);
        GetWindowPlacement(host.hwnd, &host.savedPlacement);
        HMONITOR mon = MonitorFromWindow(host.hwnd, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi{};
        mi.cbSize = sizeof(mi);
        if (!GetMonitorInfoW(mon, &mi)) return false;
        host.fullscreen = true;
        SetWindowLongPtrW(host.hwnd, GWL_STYLE, (host.savedStyle & ~(WS_CAPTION | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU)) | WS_POPUP | WS_VISIBLE);
        SetWindowLongPtrW(host.hwnd, GWL_EXSTYLE, host.savedExStyle & ~(WS_EX_DLGMODALFRAME | WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE | WS_EX_STATICEDGE));
        SetWindowPos(host.hwnd, HWND_TOP,
                     mi.rcMonitor.left, mi.rcMonitor.top,
                     mi.rcMonitor.right - mi.rcMonitor.left,
                     mi.rcMonitor.bottom - mi.rcMonitor.top,
                     SWP_NOOWNERZORDER | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    } else {
        host.fullscreen = false;
        SetWindowLongPtrW(host.hwnd, GWL_STYLE, host.savedStyle);
        SetWindowLongPtrW(host.hwnd, GWL_EXSTYLE, host.savedExStyle);
        SetWindowPlacement(host.hwnd, &host.savedPlacement);
        SetWindowPos(host.hwnd, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
    updateWindowCornerRegion(host, host.hwnd);
    if (host.app) detail::WindowAccess::updateFullscreen(*host.app, host.fullscreen);
    return true;
}

static void destroyWin32Popup(Win32Host& host) {
    if (host.popupHwnd) {
        HWND ph = std::exchange(host.popupHwnd, nullptr);
        if (IsWindow(ph)) DestroyWindow(ph);
    }
    host.popupIgnoresMouse = false;
}

static void applyWin32WindowAlphaNow(Win32Host& host, float alpha) {
    if (!host.hwnd || !IsWindow(host.hwnd)) return;
    alpha = clampf(alpha, 0.0f, 1.0f);
    host.windowAlpha = alpha;
    LONG_PTR ex = GetWindowLongPtrW(host.hwnd, GWL_EXSTYLE);
    if (!(ex & WS_EX_LAYERED)) {
        SetWindowLongPtrW(host.hwnd, GWL_EXSTYLE, ex | WS_EX_LAYERED);
    }
    BYTE bAlpha = (BYTE)std::clamp((int)std::round(alpha * 255.0f), 0, 255);
    SetLayeredWindowAttributes(host.hwnd, 0, bAlpha, LWA_ALPHA);
}

static bool setWin32WindowAlpha(Win32Host& host, float alpha, float durationSeconds) {
    if (!host.hwnd || !host.app || !IsWindow(host.hwnd)) return false;
    alpha = clampf(alpha, 0.0f, 1.0f);
    bool shouldAnimate = durationSeconds > 0.001f && IsWindowVisible(host.hwnd) && !host.app->prefersReducedMotion();
    if (!shouldAnimate || std::abs(alpha - host.windowAlpha) < 0.002f) {
        host.alphaAnim.active = false;
        applyWin32WindowAlphaNow(host, alpha);
        return true;
    }
    host.alphaAnim.active = true;
    host.alphaAnim.startTime = std::chrono::steady_clock::now();
    host.alphaAnim.duration = durationSeconds;
    host.alphaAnim.startAlpha = host.windowAlpha;
    host.alphaAnim.targetAlpha = alpha;
    return true;
}

static void stepAlphaAnimation(Win32Host& host, std::chrono::steady_clock::time_point now) {
    auto& anim = host.alphaAnim;
    if (!anim.active || !host.hwnd) return;
    float elapsed = std::chrono::duration<float>(now - anim.startTime).count();
    float t = anim.duration > 0.0001f ? std::clamp(elapsed / anim.duration, 0.0f, 1.0f) : 1.0f;
    float eased = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
    applyWin32WindowAlphaNow(host, anim.startAlpha + (anim.targetAlpha - anim.startAlpha) * eased);
    if (t >= 1.0f) anim.active = false;
}

static float computeWin32PopupRoom(const Win32Host& host) {
    if (!host.hwnd || host.scale <= 0.0f) return 0.0f;
    RECT wr{};
    if (!GetWindowRect(host.hwnd, &wr)) return 0.0f;
    HMONITOR mon = MonitorFromWindow(host.hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (!mon || !GetMonitorInfoW(mon, &mi)) return 0.0f;
    return std::max(0.0f, float(mi.rcWork.right - wr.right) / host.scale);
}

void fillMods(InputEvent& ie);

static LRESULT CALLBACK glassPopupWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    Win32Host* host = reinterpret_cast<Win32Host*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        host = static_cast<Win32Host*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(host));
        return TRUE;
    }
    if (msg == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (msg == WM_NCHITTEST) {
        return (!host || host->popupIgnoresMouse) ? HTTRANSPARENT : HTCLIENT;
    }
    if (!host || !host->app || !host->hwnd || host->popupIgnoresMouse) {
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    auto toOwnerLogical = [&](POINT ptClient, bool alreadyScreen = false) -> Vec2 {
        POINT pt = ptClient;
        if (!alreadyScreen) ClientToScreen(hwnd, &pt);
        ScreenToClient(host->hwnd, &pt);
        return {float(pt.x) / host->scale, float(pt.y) / host->scale};
    };
    switch (msg) {
        case WM_MOUSEMOVE: {
            Vec2 p = toOwnerLogical({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
            InputEvent ie{};
            ie.type = InputEvent::MouseMove;
            ie.x = p.x; ie.y = p.y;
            fillMods(ie);
            host->app->onInput(ie);
            return 0;
        }
        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
        case WM_MBUTTONDOWN: {
            Vec2 p = toOwnerLogical({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
            InputEvent ie{};
            ie.type = msg == WM_LBUTTONDOWN ? InputEvent::MouseDown
                    : msg == WM_MBUTTONDOWN ? InputEvent::MiddleMouseDown
                                            : InputEvent::ContextMenu;
            ie.x = p.x; ie.y = p.y;
            ie.clickCount = 1;
            fillMods(ie);
            host->app->onInput(ie);
            return 0;
        }
        case WM_LBUTTONUP:
        case WM_RBUTTONUP:
        case WM_MBUTTONUP: {
            Vec2 p = toOwnerLogical({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
            InputEvent ie{};
            ie.type = msg == WM_MBUTTONUP ? InputEvent::MiddleMouseUp : InputEvent::MouseUp;
            ie.x = p.x; ie.y = p.y;
            fillMods(ie);
            host->app->onInput(ie);
            return 0;
        }
        case WM_MOUSEWHEEL:
        case WM_MOUSEHWHEEL: {
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            Vec2 p = toOwnerLogical({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}, true);
            InputEvent ie{};
            ie.type = InputEvent::Scroll;
            ie.x = p.x; ie.y = p.y;
            if (msg == WM_MOUSEHWHEEL) ie.dx = -float(delta) / 120.0f * 24.0f;
            else ie.dy = float(delta) / 120.0f * 24.0f;
            fillMods(ie);
            host->app->onInput(ie);
            return 0;
        }
        default:
            return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

static void syncWin32PopupAfterRender(Win32Host& host, MetalRenderer& renderer, const DrawList& popupList) {
    const Rect b = popupList.popupFrame;
    const bool ownerActive = host.hwnd && IsWindow(host.hwnd) &&
                             (GetForegroundWindow() == host.hwnd || GetCapture() == host.hwnd);
    if (b.w <= 0.0f || b.h <= 0.0f || !ownerActive) {
        if (host.popupHwnd && IsWindowVisible(host.popupHwnd)) {
            ShowWindow(host.popupHwnd, SW_HIDE);
        }
        return;
    }
    POINT origin{(LONG)std::round(b.x * host.scale), (LONG)std::round(b.y * host.scale)};
    ClientToScreen(host.hwnd, &origin);
    int pw = std::max(2, (int)std::round(b.w * host.scale));
    int ph = std::max(2, (int)std::round(b.h * host.scale));
    if (!host.popupHwnd || !IsWindow(host.popupHwnd)) {
        DWORD ex = WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_TOOLWINDOW;
        if (popupList.popupIgnoresMouse) ex |= WS_EX_TRANSPARENT;
        host.popupHwnd = CreateWindowExW(ex, L"LiquidGlassCPPPopupClass", L"", WS_POPUP,
                                         origin.x, origin.y, pw, ph, host.hwnd, nullptr,
                                         GetModuleHandleW(nullptr), &host);
        host.popupIgnoresMouse = popupList.popupIgnoresMouse;
        if (!host.popupHwnd) return;
        if (!host.app->windowConfig().animateWindowVisibility) {
            const BOOL disableTransitions = TRUE;
            DwmSetWindowAttribute(host.popupHwnd, DWMWA_TRANSITIONS_FORCEDISABLED,
                                  &disableTransitions, sizeof(disableTransitions));
        }
    } else if (host.popupIgnoresMouse != popupList.popupIgnoresMouse) {
        host.popupIgnoresMouse = popupList.popupIgnoresMouse;
        LONG_PTR ex = GetWindowLongPtrW(host.popupHwnd, GWL_EXSTYLE);
        if (host.popupIgnoresMouse) ex |= WS_EX_TRANSPARENT;
        else ex &= ~WS_EX_TRANSPARENT;
        SetWindowLongPtrW(host.popupHwnd, GWL_EXSTYLE, ex);
    }
    SetWindowPos(host.popupHwnd, HWND_TOPMOST, origin.x, origin.y, pw, ph,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    renderer.renderPopup(host.popupHwnd, popupList);
}

static bool applyWindowContentSize(Win32Host& host, float widthPt, float heightPt, WindowResizeOptions options) {
    if (!host.hwnd || !host.app) return false;
    int targetW = std::max(1, (int)std::round(widthPt * host.scale));
    int targetH = std::max(1, (int)std::round(heightPt * host.scale));
    RECT wr{};
    if (!GetWindowRect(host.hwnd, &wr)) return false;
    int curW = (int)(wr.right - wr.left);
    int curH = (int)(wr.bottom - wr.top);
    if (std::abs(curW - targetW) <= 1 && std::abs(curH - targetH) <= 1) {
        host.resizeAnim.active = false;
        return true;
    }
    bool shouldAnimate = options.animated && IsWindowVisible(host.hwnd) && !host.app->prefersReducedMotion();
    if (!shouldAnimate) {
        host.resizeAnim.active = false;
        LONG newY = options.preserveTopEdge ? wr.top : (wr.bottom - targetH);
        return SetWindowPos(host.hwnd, nullptr, wr.left, newY, targetW, targetH,
                            SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER) != FALSE;
    }
    host.resizeAnim.active = true;
    host.resizeAnim.startTime = std::chrono::steady_clock::now();
    host.resizeAnim.duration = options.durationSeconds > 0.0f ? options.durationSeconds : 0.20f;
    host.resizeAnim.startW = (float)curW;
    host.resizeAnim.startH = (float)curH;
    host.resizeAnim.targetW = (float)targetW;
    host.resizeAnim.targetH = (float)targetH;
    host.resizeAnim.preserveTopEdge = options.preserveTopEdge;
    host.resizeAnim.anchorY = options.preserveTopEdge ? wr.top : wr.bottom;
    return true;
}

static void stepResizeAnimation(Win32Host& host, std::chrono::steady_clock::time_point now) {
    auto& anim = host.resizeAnim;
    if (!anim.active || !host.hwnd) return;
    float elapsed = std::chrono::duration<float>(now - anim.startTime).count();
    float t = anim.duration > 0.0001f ? std::clamp(elapsed / anim.duration, 0.0f, 1.0f) : 1.0f;
    float eased = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
    int curW = std::max(1, (int)std::round(anim.startW + (anim.targetW - anim.startW) * eased));
    int curH = std::max(1, (int)std::round(anim.startH + (anim.targetH - anim.startH) * eased));
    RECT wr{};
    if (GetWindowRect(host.hwnd, &wr)) {
        LONG newY = anim.preserveTopEdge ? anim.anchorY : (anim.anchorY - curH);
        SetWindowPos(host.hwnd, nullptr, wr.left, newY, curW, curH,
                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    }
    if (t >= 1.0f) anim.active = false;
}

static void cancelFileDialog(Win32Host& host) {
    if (host.activeDialog) {
        host.activeDialog->Close(HRESULT_FROM_WIN32(ERROR_CANCELLED));
    } else if (host.queuedDialog) {
        auto request = std::move(*host.queuedDialog);
        host.queuedDialog.reset();
        request.completion({FileDialogStatus::Cancelled, {}, {}});
    }
}

static FileDialogResult showFileDialog(Win32Host& host, const FileDialogOptions& options) {
    if (options.mode == FileDialogMode::OpenFilesAndFolders) {
        return {FileDialogStatus::Unavailable, {}, "Windows native file dialogs cannot combine file and folder selection"};
    }
    HRESULT initialized = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    if (FAILED(initialized)) return {FileDialogStatus::Unavailable, {}, "Native file dialogs require a single-threaded COM apartment"};
    struct Uninitialize { ~Uninitialize() { CoUninitialize(); } } uninitialize;
    bool save = options.mode == FileDialogMode::SaveFile;
    IFileDialog* raw = nullptr;
    HRESULT hr = CoCreateInstance(save ? CLSID_FileSaveDialog : CLSID_FileOpenDialog, nullptr,
        CLSCTX_INPROC_SERVER, IID_IFileDialog, reinterpret_cast<void**>(&raw));
    COMPtr<IFileDialog> dialog(raw);
    if (FAILED(hr)) return fileDialogError(hr);
    FILEOPENDIALOGOPTIONS flags{};
    if (FAILED(hr = dialog->GetOptions(&flags))) return fileDialogError(hr);
    flags |= FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR | FOS_PATHMUSTEXIST;
    if (save) flags |= FOS_OVERWRITEPROMPT;
    else if (options.mode == FileDialogMode::OpenFolders) flags |= FOS_PICKFOLDERS;
    else flags |= FOS_FILEMUSTEXIST;
    if (!save && options.multiple) flags |= FOS_ALLOWMULTISELECT;
    if (FAILED(hr = dialog->SetOptions(flags))) return fileDialogError(hr);
    if (!options.title.empty()) dialog->SetTitle(utf8ToWideClip(options.title).c_str());
    if (!options.acceptLabel.empty()) dialog->SetOkButtonLabel(utf8ToWideClip(options.acceptLabel).c_str());
    if (save && !options.suggestedName.empty()) dialog->SetFileName(utf8ToWideClip(options.suggestedName).c_str());
    if (!options.initialDirectory.empty()) {
        IShellItem* folderRaw = nullptr;
        if (SUCCEEDED(SHCreateItemFromParsingName(utf8ToWideClip(options.initialDirectory).c_str(), nullptr,
            IID_IShellItem, reinterpret_cast<void**>(&folderRaw)))) {
            COMPtr<IShellItem> folder(folderRaw);
            dialog->SetFolder(folder.get());
        }
    }
    if (options.mode != FileDialogMode::OpenFolders) {
        std::vector<std::wstring> labels, patterns;
        for (const auto& filter : options.filters) {
            std::wstring pattern;
            for (const auto& ext : filter.extensions) {
                if (ext.empty()) continue;
                if (!pattern.empty()) pattern += L";";
                pattern += L"*." + utf8ToWideClip(ext);
            }
            if (pattern.empty()) continue;
            labels.push_back(utf8ToWideClip(filter.label));
            patterns.push_back(std::move(pattern));
        }
        std::vector<COMDLG_FILTERSPEC> specs;
        for (size_t i = 0; i < labels.size(); ++i) specs.push_back({labels[i].c_str(), patterns[i].c_str()});
        if (!specs.empty() && FAILED(hr = dialog->SetFileTypes(static_cast<UINT>(specs.size()), specs.data())))
            return fileDialogError(hr);
        if (save && !options.filters.empty() && !options.filters.front().extensions.empty())
            dialog->SetDefaultExtension(utf8ToWideClip(options.filters.front().extensions.front()).c_str());
    }
    host.activeDialog = dialog.get();
    hr = dialog->Show(host.hwnd);
    host.activeDialog = nullptr;
    if (FAILED(hr)) return fileDialogError(hr);
    FileDialogResult result{FileDialogStatus::Accepted, {}, {}};
    if (save) {
        IShellItem* itemRaw = nullptr;
        if (FAILED(hr = dialog->GetResult(&itemRaw))) return fileDialogError(hr);
        COMPtr<IShellItem> item(itemRaw);
        if (!shellItemPath(item.get(), result.paths)) return {FileDialogStatus::Failed, {}, "No filesystem path returned"};
    } else {
        IFileOpenDialog* openRaw = nullptr;
        hr = dialog->QueryInterface(IID_IFileOpenDialog, reinterpret_cast<void**>(&openRaw));
        if (FAILED(hr)) return fileDialogError(hr);
        COMPtr<IFileOpenDialog> open(openRaw);
        IShellItemArray* arrayRaw = nullptr;
        if (FAILED(hr = open->GetResults(&arrayRaw))) return fileDialogError(hr);
        COMPtr<IShellItemArray> array(arrayRaw);
        DWORD count = 0;
        if (FAILED(hr = array->GetCount(&count))) return fileDialogError(hr);
        for (DWORD i = 0; i < count; ++i) {
            IShellItem* itemRaw = nullptr;
            if (FAILED(hr = array->GetItemAt(i, &itemRaw))) return fileDialogError(hr);
            COMPtr<IShellItem> item(itemRaw);
            if (!shellItemPath(item.get(), result.paths)) return {FileDialogStatus::Failed, {}, "No filesystem path returned"};
        }
    }
    return result;
}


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

struct Win32MenuBarState {
    AppMenuBar menuBar;
    uint64_t revision = 0;
    MenuBarVisibility visibility = MenuBarVisibility::AutoToggle;
    MenuBarToggleBinding toggleBinding = MenuBarToggleBinding::altKey();
    MenuBarStyleConfig style{};
    bool revealed = false;
    uint64_t revealRevision = 0;
};
static Win32MenuBarState& win32MenuBar() {
    static Win32MenuBarState st;
    return st;
}
static void syncWin32MenuBar(Win32Host& host, uint64_t& lastRevealRev) {
    if (!host.app->windowConfig().showsApplicationMenuBar || host.fullscreen) {
        if (host.menuBarView.hasMenus()) host.menuBarView.setMenuBar({});
        host.menuBarRevision = 0;
        detail::WindowAccess::updateApplicationMenuBarInset(*host.app, 0);
        return;
    }
    auto& st = win32MenuBar();
    if (host.menuBarRevision != st.revision) {
        host.menuBarView.setMenuBar(st.menuBar);
        host.menuBarRevision = st.revision;
    }
    host.menuBarView.visibility = st.visibility;
    host.menuBarView.toggleBinding = st.toggleBinding;
    host.menuBarView.style = st.style;
    if (lastRevealRev != st.revealRevision) {
        host.menuBarView.setRevealed(st.revealed);
        lastRevealRev = st.revealRevision;
    }
}

static std::vector<HWND>& win32SessionWindows() {
    static std::vector<HWND> hwnds;
    return hwnds;
}
using WtsRegisterFn = BOOL (WINAPI*)(HWND, DWORD);
using WtsUnregisterFn = BOOL (WINAPI*)(HWND);
static WtsRegisterFn loadWtsRegister() {
    static HMODULE mod = LoadLibraryW(L"wtsapi32.dll");
    return mod ? reinterpret_cast<WtsRegisterFn>(GetProcAddress(mod, "WTSRegisterSessionNotification")) : nullptr;
}
static WtsUnregisterFn loadWtsUnregister() {
    static HMODULE mod = LoadLibraryW(L"wtsapi32.dll");
    return mod ? reinterpret_cast<WtsUnregisterFn>(GetProcAddress(mod, "WTSUnRegisterSessionNotification")) : nullptr;
}
static void registerWin32SessionWindow(Win32Host& host) {
    if (!host.hwnd) return;
    auto& hwnds = win32SessionWindows();
    if (std::find(hwnds.begin(), hwnds.end(), host.hwnd) == hwnds.end()) hwnds.push_back(host.hwnd);
    if (!host.wtsRegistered) {
        if (auto fn = loadWtsRegister()) host.wtsRegistered = fn(host.hwnd, NOTIFY_FOR_THIS_SESSION) != FALSE;
    }
    if (host.app) detail::WindowAccess::registerSessionApp(host.app);
}
static void unregisterWin32SessionWindow(Win32Host& host, HWND hwnd) {
    if (host.wtsRegistered) {
        if (auto fn = loadWtsUnregister()) fn(hwnd);
        host.wtsRegistered = false;
    }
    auto& hwnds = win32SessionWindows();
    hwnds.erase(std::remove(hwnds.begin(), hwnds.end(), hwnd), hwnds.end());
    if (host.app) detail::WindowAccess::unregisterSessionApp(host.app);
}
static void dispatchWin32SessionEventFromWindow(HWND hwnd, SystemSessionEvent ev) {
    auto& hwnds = win32SessionWindows();
    if (!hwnds.empty() && hwnds.front() != hwnd) return;
    static std::chrono::steady_clock::time_point lastWake{};
    if (ev == SystemSessionEvent::DidWake) {
        auto now = std::chrono::steady_clock::now();
        if (lastWake.time_since_epoch().count() != 0 &&
            std::chrono::duration<double>(now - lastWake).count() < 1.0) {
            return;
        }
        lastWake = now;
    }
    detail::WindowAccess::dispatchSystemSessionEvent(ev);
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
        case kBeginOleDrag: {
            if (!host->queuedDrag || host->oleDragActive) return 0;
            auto drag = std::move(*host->queuedDrag);
            host->queuedDrag.reset();
            auto* object = new NativeDataObject(drag.data);
            if (object->empty()) {
                object->Release();
                if (drag.completion) drag.completion(DragOperation::None);
                return 0;
            }
            auto* source = new NativeDropSource();
            configureNativeDragImage(object, drag.image, drag.hotspot, host->scale);
            host->trackedButton = 0;
            if (GetCapture() == hwnd) ReleaseCapture();
            host->oleDragActive = true;
            SetTimer(hwnd, kOleDragTick, 16, nullptr);
            DWORD effect = DROPEFFECT_NONE;
            const HRESULT result = DoDragDrop(object, source, toDropEffects(drag.allowedOps), &effect);
            KillTimer(hwnd, kOleDragTick);
            host->oleDragActive = false;
            source->Release(); object->Release();
            if (drag.completion) drag.completion(result == DRAGDROP_S_DROP ? fromDropEffects(effect) : DragOperation::None);
            return 0;
        }
        case WM_TIMER:
            if (wp == kOleDragTick && host->oleDragActive && !host->oleDragTicking) {
                host->oleDragTicking = true;
                host->app->tick(0.016f);
                if (host->hwnd) host->app->requestImmediateFrame();
                host->oleDragTicking = false;
                return 0;
            }
            return DefWindowProcW(hwnd, msg, wp, lp);
        case kFileDialogMessage: {
            if (host->queuedDialog) {
                auto request = std::move(*host->queuedDialog);
                host->queuedDialog.reset();
                auto result = showFileDialog(*host, request.options);
                request.completion(std::move(result));
            }
            return 0;
        }
        case kAuthCompleteMessage: {
            std::unique_ptr<Win32AuthDelivery> delivery(reinterpret_cast<Win32AuthDelivery*>(lp));
            if (delivery && delivery->completion) {
                delivery->completion(std::move(delivery->result));
            }
            return 0;
        }
        case WM_SETTINGCHANGE:
            if (host->hwnd) {
                detail::WindowAccess::updatePreferences(*host->app, querySystemPreferences());
                refreshWin32BehindWindowTint(*host);
            }
            return DefWindowProcW(hwnd, msg, wp, lp);
        case WM_DWMCOLORIZATIONCOLORCHANGED:
            if (host->hwnd) refreshWin32BehindWindowTint(*host);
            return DefWindowProcW(hwnd, msg, wp, lp);
        case WM_EXITSIZEMOVE:
            if (host->hwnd) refreshWin32BehindWindowTint(*host);
            return DefWindowProcW(hwnd, msg, wp, lp);
        case WM_WTSSESSION_CHANGE:
            switch (wp) {
                case WTS_SESSION_LOCK:
                    dispatchWin32SessionEventFromWindow(hwnd, SystemSessionEvent::ScreenLocked);
                    break;
                case WTS_SESSION_UNLOCK:
                    dispatchWin32SessionEventFromWindow(hwnd, SystemSessionEvent::ScreenUnlocked);
                    break;
                case WTS_CONSOLE_DISCONNECT:
                case WTS_REMOTE_DISCONNECT:
                    dispatchWin32SessionEventFromWindow(hwnd, SystemSessionEvent::SessionResigned);
                    break;
                case WTS_CONSOLE_CONNECT:
                case WTS_REMOTE_CONNECT:
                    dispatchWin32SessionEventFromWindow(hwnd, SystemSessionEvent::SessionActivated);
                    break;
                default: break;
            }
            return 0;
        case WM_POWERBROADCAST:
            if (wp == PBT_APMSUSPEND) {
                dispatchWin32SessionEventFromWindow(hwnd, SystemSessionEvent::WillSleep);
            } else if (wp == PBT_APMRESUMEAUTOMATIC || wp == PBT_APMRESUMESUSPEND) {
                dispatchWin32SessionEventFromWindow(hwnd, SystemSessionEvent::DidWake);
            }
            return TRUE;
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
            if (host->fullscreen) return HTCLIENT;
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            POINT cl = pt;
            ScreenToClient(hwnd, &cl);
            float lx = (float)cl.x / host->scale;
            float ly = (float)cl.y / host->scale;
            const bool overMaxButton = host->resizable && host->app && host->app->isMaximizeButton(lx, ly);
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
                if (T && !overMaxButton) return HTTOP;
                if (B) return HTBOTTOM;
            }
            // Expose HTMAXBUTTON to Windows 11 DWM so hovering the Maximize/Zoom button or pressing
            // Win+Z invokes native Windows 11 Snap Layouts full-screen/split-screen tiling.
            if (overMaxButton) {
                return HTMAXBUTTON;
            }
            if (host->app->windowConfig().movableByTitlebar && host->app->isEmptyTitlebar(lx, ly)) {
                return HTCAPTION;
            }
            return HTCLIENT;
        }
        case WM_NCMOUSEMOVE: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ScreenToClient(hwnd, &pt);
            if (!host->trackingNcLeave) {
                TRACKMOUSEEVENT tracking{sizeof(TRACKMOUSEEVENT), TME_LEAVE | TME_NONCLIENT, hwnd, 0};
                host->trackingNcLeave = TrackMouseEvent(&tracking) != FALSE;
            }
            if (host->ncMaxButtonPressed && (GetAsyncKeyState(VK_LBUTTON) & 0x8000) == 0) {
                host->ncMaxButtonPressed = false;
                InputEvent up{};
                up.type = InputEvent::MouseUp;
                up.x = -100.0f; up.y = -100.0f;
                fillMods(up);
                host->app->onInput(up);
            }
            InputEvent ie{};
            ie.type = InputEvent::MouseMove;
            ie.x = (float)pt.x / host->scale;
            ie.y = (float)pt.y / host->scale;
            fillMods(ie);
            host->app->onInput(ie);
            if (wp == HTMAXBUTTON) return 0;
            return DefWindowProcW(hwnd, msg, wp, lp);
        }
        case WM_NCMOUSELEAVE: {
            host->trackingNcLeave = false;
            POINT spt{};
            GetCursorPos(&spt);
            RECT client{};
            GetClientRect(hwnd, &client);
            POINT cpt = spt;
            ScreenToClient(hwnd, &cpt);
            if (!PtInRect(&client, cpt)) {
                if (host->ncMaxButtonPressed && (GetAsyncKeyState(VK_LBUTTON) & 0x8000) == 0) {
                    host->ncMaxButtonPressed = false;
                    InputEvent up{};
                    up.type = InputEvent::MouseUp;
                    up.x = -100.0f; up.y = -100.0f;
                    fillMods(up);
                    host->app->onInput(up);
                }
                InputEvent ie{};
                ie.type = InputEvent::PointerLeave;
                ie.x = (float)cpt.x / host->scale;
                ie.y = (float)cpt.y / host->scale;
                host->app->onInput(ie);
            }
            return 0;
        }
        case WM_NCLBUTTONDOWN: {
            if (wp == HTMAXBUTTON) {
                if (GetForegroundWindow() != hwnd) SetForegroundWindow(hwnd);
                POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
                ScreenToClient(hwnd, &pt);
                host->ncMaxButtonPressed = true;
                InputEvent ie{};
                ie.type = InputEvent::MouseDown;
                ie.x = (float)pt.x / host->scale;
                ie.y = (float)pt.y / host->scale;
                ie.clickCount = 1;
                fillMods(ie);
                host->app->onInput(ie);
                return 0; // Suppress classic Win32 GDI button draw over D3D11 chrome
            }
            return DefWindowProcW(hwnd, msg, wp, lp);
        }
        case WM_NCLBUTTONUP: {
            if (wp == HTMAXBUTTON) {
                POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
                ScreenToClient(hwnd, &pt);
                if (host->ncMaxButtonPressed) {
                    host->ncMaxButtonPressed = false;
                    InputEvent ie{};
                    ie.type = InputEvent::MouseUp;
                    ie.x = (float)pt.x / host->scale;
                    ie.y = (float)pt.y / host->scale;
                    fillMods(ie);
                    host->app->onInput(ie);
                }
                return 0;
            }
            return DefWindowProcW(hwnd, msg, wp, lp);
        }
        case WM_DISPLAYCHANGE:
            if (host->renderer) host->renderer->invalidateFrame();
            refreshWin32BehindWindowTint(*host);
            return DefWindowProcW(hwnd, msg, wp, lp);
        case WM_PAINT:
        case WM_SHOWWINDOW:
            if (host->renderer) host->renderer->invalidateFrame();
            return DefWindowProcW(hwnd, msg, wp, lp);
        case WM_ERASEBKGND:
            return 1;
        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lp);
            if (host->resizable) {
                const auto& wc = host->app->windowConfig();
                mmi->ptMinTrackSize.x = (LONG)std::round(wc.minWidth * host->scale);
                mmi->ptMinTrackSize.y = (LONG)std::round(wc.minHeight * host->scale);
            } else {
                mmi->ptMinTrackSize.x = 1;
                mmi->ptMinTrackSize.y = 1;
            }
            return 0;
        }
        case WM_DPICHANGED: {
            UINT dpi = HIWORD(wp);
            host->scale = std::max(1.0f, (float)dpi / 96.0f);
            auto* prc = reinterpret_cast<const RECT*>(lp);
            SetWindowPos(hwnd, nullptr, prc->left, prc->top,
                         prc->right - prc->left, prc->bottom - prc->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            updateWindowCornerRegion(*host, hwnd);
            return 0;
        }
        case WM_DROPFILES: {
            HDROP hdrop = reinterpret_cast<HDROP>(wp);
            if (hdrop && host->app) {
                DragData data;
                UINT count = DragQueryFileW(hdrop, 0xFFFFFFFFu, nullptr, 0);
                for (UINT i = 0; i < count; ++i) {
                    UINT len = DragQueryFileW(hdrop, i, nullptr, 0);
                    if (len == 0) continue;
                    std::wstring buf(len + 1, L'\0');
                    if (DragQueryFileW(hdrop, i, buf.data(), len + 1) > 0) {
                        buf.resize(len);
                        auto utf8 = wideToUtf8(buf.c_str(), static_cast<int>(buf.size()));
                        if (!utf8.empty()) {
                            data.filePaths.push_back(std::move(utf8));
                            data.isFile = true;
                        }
                    }
                }
                POINT pt{};
                DragQueryPoint(hdrop, &pt);
                DragFinish(hdrop);
                if (data.isFile) {
                    DragEvent ev{};
                    ev.x = (float)pt.x / host->scale;
                    ev.y = (float)pt.y / host->scale;
                    ev.allowedOps = DragOperation::Copy;
                    ev.ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
                    ev.shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
                    ev.alt = (GetKeyState(VK_MENU) & 0x8000) != 0;
                    host->app->onDragEntered(ev, data);
                    host->app->onDragPerformed(ev, data);
                }
            } else if (hdrop) {
                DragFinish(hdrop);
            }
            return 0;
        }
        case WM_SIZE: {
            if (wp != SIZE_MINIMIZED) updateWindowCornerRegion(*host, hwnd);
            int pw = LOWORD(lp);
            int ph = HIWORD(lp);
            if (pw > 1 && ph > 1 && host->renderer) {
                host->app->setViewport((float)pw / host->scale, (float)ph / host->scale);
                host->renderer->resize(pw, ph, host->scale);
            }
            if (wp == SIZE_MAXIMIZED || wp == SIZE_RESTORED) refreshWin32BehindWindowTint(*host);
            return 0;
        }
        case WM_SETFOCUS:
            host->app->onInput(InputEvent::signal(InputEvent::FocusGained));
            return 0;
        case WM_KILLFOCUS:
            finishWheelGesture(*host, ScrollPhase::Cancelled);
            cancelNativeGesture(*host);
            host->lastWheelMessageTime.reset();
            host->altDownSolo = false;
            host->menuBarView.input(InputEvent::signal(InputEvent::FocusLost), host->renderer);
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
            if (host->ncMaxButtonPressed && (GetAsyncKeyState(VK_LBUTTON) & 0x8000) == 0) {
                host->ncMaxButtonPressed = false;
                InputEvent up{};
                up.type = InputEvent::MouseUp;
                up.x = (float)GET_X_LPARAM(lp) / host->scale;
                up.y = (float)GET_Y_LPARAM(lp) / host->scale;
                fillMods(up);
                host->app->onInput(up);
            }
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
            syncWin32MenuBar(*host, host->menuRevealRevision);
            if (host->menuBarView.input(ie, host->renderer)) return 0;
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
            host->altDownSolo = false;
            syncWin32MenuBar(*host, host->menuRevealRevision);
            if (host->menuBarView.input(ie, host->renderer)) {
                win32MenuBar().revealed = host->menuBarView.isRevealed();
                return 0;
            }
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
            auto ie = InputEvent::signal(info.dwID == GID_ZOOM ? InputEvent::Magnify : InputEvent::Scroll);
            const auto now = std::chrono::steady_clock::now();
            if (host->nativeGestureActive && now >= host->nativeGestureDeadline) cancelNativeGesture(*host);
            const bool begins = (info.dwFlags & GF_BEGIN) || !host->nativeGestureActive ||
                                host->lastNativeGestureEvent.type != ie.type;
            if (begins) {
                cancelNativeGesture(*host);
                finishWheelGesture(*host);
                if (info.dwFlags & GF_END) {
                    CloseGestureInfoHandle(handle);
                    return 0;
                }
            }
            host->nativeGestureActive = !(info.dwFlags & GF_END);
            host->nativeGestureDeadline = now + std::chrono::milliseconds(500);
            POINT pt{info.ptsLocation.x,info.ptsLocation.y};
            ScreenToClient(hwnd,&pt);
            ie.x = pt.x/host->scale;
            ie.y = pt.y/host->scale;
            ie.precise = true;
            fillMods(ie);
            ie.phase = info.dwFlags & GF_END ? ScrollPhase::Ended :
                       begins ? ScrollPhase::Began : ScrollPhase::Changed;
            if (info.dwID == GID_ZOOM) {
                double distance = double(info.ullArguments & 0xffffffffu);
                if (!begins && host->zoomDistance > 0 && distance > 0)
                    ie.magnification = float(distance/host->zoomDistance-1);
                host->zoomDistance = distance;
            } else {
                if (!begins) {
                    ie.dx = (pt.x-host->panPoint.x)/host->scale;
                    ie.dy = (pt.y-host->panPoint.y)/host->scale;
                }
                host->panPoint = pt;
                if (begins) host->momentum = false;
                if (!begins && (info.dwFlags & GF_INERTIA) && !host->momentum) {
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
            host->lastNativeGestureEvent = ie;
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
            INPUT_MESSAGE_SOURCE source{};
            const bool touchpad = GetCurrentInputMessageSource(&source) && source.deviceType == IMDT_TOUCHPAD;
            const auto now = std::chrono::steady_clock::now();
            if (host->nativeGestureActive && now < host->nativeGestureDeadline) return 0;
            cancelNativeGesture(*host);
            // Measure the gap when Windows queued the messages. A blocked
            // present can deliver a whole burst at the start of the next frame.
            const DWORD messageTime = DWORD(GetMessageTime());
            const DWORD gap = host->lastWheelMessageTime ? messageTime - *host->lastWheelMessageTime : MAXDWORD;
            if (host->wheelGesture && gap >= wheelIdleMilliseconds(host->lastWheelEvent.type))
                finishWheelGesture(*host);
            const bool continuing = host->wheelGesture;
            const bool rapidStream = gap < 45;
            host->lastWheelMessageTime = messageTime;
            // Some virtualized precision touchpads report alternating whole and
            // fractional deltas or identify as a mouse. Keep the current stream
            // stable instead of changing its phase classification per message.
            ie.precise = touchpad || continuing || rapidStream || delta % WHEEL_DELTA != 0 || (ie.ctrl && msg == WM_MOUSEWHEEL);
            // InputEvent uses logical pixels for precise scrolling and wheel
            // steps for discrete scrolling. The host scales steps itself.
            const float steps = float(delta) / WHEEL_DELTA;
            const float distance = ie.precise ? steps * 40.0f : steps;
            if (msg == WM_MOUSEHWHEEL) ie.dx = -distance;
            else ie.dy = distance;
            if (ie.precise && ie.ctrl && msg == WM_MOUSEWHEEL) {
                ie.type = InputEvent::Magnify;
                ie.magnification = steps * .10f;
                ie.dx = ie.dy = 0.f;
            }
            if (ie.precise) {
                ie.inferredWheelPhase = ie.type == InputEvent::Scroll;
                if (host->wheelGesture && host->lastWheelEvent.type != ie.type) finishWheelGesture(*host);
                if (!host->wheelGesture) {
                    auto begin = ie;
                    begin.phase = ScrollPhase::Began;
                    begin.dx = begin.dy = begin.magnification = 0.f;
                    host->wheelGesture = true;
                    host->app->onInput(begin);
                }
                ie.phase = ScrollPhase::Changed;
                host->lastWheelEvent = ie;
                host->wheelDeadline = now + std::chrono::milliseconds(wheelIdleMilliseconds(ie.type));
            } else {
                finishWheelGesture(*host);
            }
            host->app->onInput(ie);
            return 0;
        }
        case WM_KEYUP:
        case WM_SYSKEYUP: {
            if (wp == VK_MENU && host->altDownSolo) {
                host->altDownSolo = false;
                syncWin32MenuBar(*host, host->menuRevealRevision);
                if (host->menuBarView.hasMenus()) {
                    host->menuBarView.handleStandaloneAltToggle();
                    win32MenuBar().revealed = host->menuBarView.isRevealed();
                }
                return 0;
            }
            return DefWindowProcW(hwnd, msg, wp, lp);
        }
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN: {
            if (msg == WM_SYSKEYDOWN && wp == VK_F4) {
                return DefWindowProcW(hwnd, msg, wp, lp);
            }
            if (wp == VK_MENU) {
                if ((lp & (1L << 30)) == 0) host->altDownSolo = true;
                return 0;
            }
            host->altDownSolo = false;
            InputEvent ie{};
            ie.type = InputEvent::KeyDown;
            fillMods(ie);
            syncWin32MenuBar(*host, host->menuRevealRevision);
            uint32_t mapped = mapVirtualKey(wp);
            if (mapped != 0) {
                ie.keyCode = mapped;
                if (host->menuBarView.input(ie, host->renderer)) {
                    win32MenuBar().revealed = host->menuBarView.isRevealed();
                    return 0;
                }
                host->app->onInput(ie);
                return 0;
            }
            if (wp >= 'A' && wp <= 'Z') {
                ie.ch = (char)('a' + (wp - 'A'));
            } else if (wp >= '0' && wp <= '9') {
                ie.ch = (char)wp;
            } else if (wp == VK_SPACE) {
                ie.ch = ' ';
            } else if (wp == VK_OEM_COMMA) {
                ie.ch = ',';
            } else if (wp == VK_OEM_PERIOD) {
                ie.ch = '.';
            } else if (wp == VK_OEM_4) {
                ie.ch = '[';
            } else if (wp == VK_OEM_6) {
                ie.ch = ']';
            } else if (wp == VK_OEM_PLUS) {
                ie.ch = '+';
            } else if (wp == VK_OEM_MINUS) {
                ie.ch = '-';
            } else if (wp == VK_OEM_5) {
                ie.ch = '\\';
            }
            if ((ie.ctrl || ie.cmd || ie.alt) && ie.ch != 0) {
                if (host->menuBarView.input(ie, host->renderer)) {
                    win32MenuBar().revealed = host->menuBarView.isRevealed();
                    return 0;
                }
                host->app->onInput(ie);
                return 0;
            }
            if (host->menuBarView.isDropdownOpen()) {
                host->menuBarView.input(ie, host->renderer);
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
            if (host->oleDropRegistered) {
                RevokeDragDrop(hwnd);
                host->oleDropRegistered = false;
            }
            if (host->queuedDrag) {
                auto done = std::move(host->queuedDrag->completion);
                host->queuedDrag.reset();
                if (done) done(DragOperation::None);
            }
            destroyWin32Popup(*host);
            unregisterWin32SessionWindow(*host, hwnd);
            detail::WindowAccess::detachDialogs(*host->app);
            detail::WindowAccess::detachDeviceAuth(*host->app);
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

FileDialogCapabilities queryFileDialogCapabilities() {
    return {true, true, false, true};
}

SystemPreferences querySystemPreferences() {
    BOOL enabled = TRUE;
    if (!SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0)) return {};
    return {!bool(enabled)};
}

MenuBarCapabilities queryMenuBarCapabilities() {
    return {true, false, true, false, true, false, false};
}

bool setApplicationMenuBar(AppMenuBar menuBar) {
    auto& st = win32MenuBar();
    st.menuBar = std::move(menuBar);
    ++st.revision;
    return true;
}

void clearApplicationMenuBar() {
    auto& st = win32MenuBar();
    st.menuBar.menus.clear();
    st.revealed = false;
    ++st.revision;
}

void refreshApplicationMenuBar() {
    ++win32MenuBar().revision;
}

void setMenuBarVisibility(MenuBarVisibility visibility) {
    win32MenuBar().visibility = visibility;
    if (visibility == MenuBarVisibility::AlwaysVisible) win32MenuBar().revealed = true;
    else if (visibility == MenuBarVisibility::AlwaysHidden) win32MenuBar().revealed = false;
    ++win32MenuBar().revealRevision;
}

MenuBarVisibility menuBarVisibility() { return win32MenuBar().visibility; }

void setMenuBarToggleBinding(MenuBarToggleBinding binding) {
    win32MenuBar().toggleBinding = binding;
}

MenuBarToggleBinding menuBarToggleBinding() { return win32MenuBar().toggleBinding; }

void setMenuBarStyle(MenuBarStyleConfig style) {
    win32MenuBar().style = std::move(style);
}

const MenuBarStyleConfig& menuBarStyle() { return win32MenuBar().style; }

void setMenuBarRevealed(bool revealed) {
    win32MenuBar().revealed = revealed;
    ++win32MenuBar().revealRevision;
}

bool isMenuBarRevealed() {
    const auto& st = win32MenuBar();
    if (st.visibility == MenuBarVisibility::AlwaysHidden) return false;
    if (st.visibility == MenuBarVisibility::AlwaysVisible) return !st.menuBar.menus.empty();
    return st.revealed && !st.menuBar.menus.empty();
}

void toggleMenuBar() {
    auto& st = win32MenuBar();
    if (st.visibility == MenuBarVisibility::AutoToggle) {
        st.revealed = !st.revealed;
        ++st.revealRevision;
    }
}

namespace {
constexpr UINT kTrayNotifyMessage = WM_APP + 17;
struct Win32NotificationState {
    HWND hwnd = nullptr;
    bool iconAdded = false;
    uint64_t nextId = 0;
    std::string activeId;
    ForegroundNotificationPolicy policy{};
    std::function<void(DesktopNotificationActivation)> onActivate;
};
static Win32NotificationState& win32Notifications() {
    static Win32NotificationState st;
    return st;
}
static LRESULT CALLBACK notifyHelperWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == kTrayNotifyMessage) {
        if (LOWORD(lp) == NIN_BALLOONUSERCLICK) {
            auto& st = win32Notifications();
            if (st.onActivate && !st.activeId.empty()) {
                auto cb = st.onActivate;
                std::string id = st.activeId;
                cb({std::move(id), "default"});
            }
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
static bool ensureNotifyWindow() {
    auto& st = win32Notifications();
    if (st.hwnd) return true;
    HINSTANCE hInst = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = notifyHelperWndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"LiquidGlassNotifyHelper";
    RegisterClassExW(&wc);
    st.hwnd = CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, hInst, nullptr);
    return st.hwnd != nullptr;
}
} // namespace

NotificationCapabilities queryNotificationCapabilities() {
    return {true, false, false, true, false};
}

void queryNotificationPermission(std::function<void(NotificationPermission, std::string)> completion) {
    if (completion) completion(NotificationPermission::Authorized, {});
}

void requestNotificationPermission(std::function<void(NotificationPermission, std::string)> completion) {
    if (completion) completion(NotificationPermission::Authorized, {});
}

void setForegroundNotificationPolicy(ForegroundNotificationPolicy policy) {
    win32Notifications().policy = policy;
}

void setNotificationActivationCallback(std::function<void(DesktopNotificationActivation)> callback) {
    win32Notifications().onActivate = std::move(callback);
}

void postDesktopNotification(DesktopNotificationRequest request,
                             std::function<void(DesktopNotificationResult)> completion) {
    auto& st = win32Notifications();
    std::string finalId = request.id.empty() ? ("lg-win-" + std::to_string(++st.nextId)) : request.id;
    if (!ensureNotifyWindow()) {
        if (completion) completion({NotificationPostStatus::Failed, finalId, "Could not create notification host window"});
        return;
    }
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = st.hwnd;
    nid.uID = 1;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = kTrayNotifyMessage;
    nid.hIcon = LoadIconW(nullptr, MAKEINTRESOURCEW(32512));
    std::wstring tip = utf8ToWideClip(request.title.empty() ? "Notification" : request.title);
    wcsncpy(nid.szTip, tip.c_str(), sizeof(nid.szTip) / sizeof(wchar_t) - 1);
    if (!st.iconAdded) {
        st.iconAdded = Shell_NotifyIconW(NIM_ADD, &nid) != FALSE;
        nid.uVersion = NOTIFYICON_VERSION_4;
        if (st.iconAdded) Shell_NotifyIconW(NIM_SETVERSION, &nid);
    }
    nid.uFlags = NIF_INFO;
    nid.dwInfoFlags = NIIF_INFO | (request.playSound ? 0 : NIIF_NOSOUND);
    std::wstring wTitle = utf8ToWideClip(request.title);
    std::string fullBody = request.subtitle.empty() ? request.body : (request.subtitle + "\n" + request.body);
    std::wstring wBody = utf8ToWideClip(fullBody);
    wcsncpy(nid.szInfoTitle, wTitle.c_str(), sizeof(nid.szInfoTitle) / sizeof(wchar_t) - 1);
    wcsncpy(nid.szInfo, wBody.c_str(), sizeof(nid.szInfo) / sizeof(wchar_t) - 1);
    BOOL ok = st.iconAdded && Shell_NotifyIconW(NIM_MODIFY, &nid);
    if (ok) st.activeId = finalId;
    if (completion) {
        completion({ok ? NotificationPostStatus::Posted : NotificationPostStatus::Failed,
                    finalId, ok ? "" : "Shell_NotifyIconW failed to post notification"});
    }
}

void removeDesktopNotification(const std::string& id) {
    auto& st = win32Notifications();
    if (!st.iconAdded || !st.hwnd) return;
    if (!id.empty() && st.activeId != id) return;
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = st.hwnd;
    nid.uID = 1;
    nid.uFlags = NIF_INFO;
    nid.szInfo[0] = L'\0';
    nid.szInfoTitle[0] = L'\0';
    Shell_NotifyIconW(NIM_MODIFY, &nid);
    st.activeId.clear();
}

namespace {

struct WideSecretScrubber {
    std::wstring& s;
    ~WideSecretScrubber() {
        if (!s.empty()) SecureZeroMemory(s.data(), s.size() * sizeof(wchar_t));
        s.clear();
    }
};

using CredUIPromptFn = DWORD (WINAPI*)(PCREDUI_INFOW, DWORD, ULONG*, LPCVOID, ULONG, LPVOID*, ULONG*, BOOL*, DWORD);
using CredUnPackFn = BOOL (WINAPI*)(DWORD, PVOID, DWORD, LPWSTR, DWORD*, LPWSTR, DWORD*, LPWSTR, DWORD*);
using GetUserNameExWFn = BOOLEAN (WINAPI*)(int, LPWSTR, PULONG);

static CredUIPromptFn loadWinCredPrompt() {
    static HMODULE mod = LoadLibraryW(L"credui.dll");
    return mod ? reinterpret_cast<CredUIPromptFn>(GetProcAddress(mod, "CredUIPromptForWindowsCredentialsW")) : nullptr;
}
static CredUnPackFn loadWinCredUnpack() {
    static HMODULE mod = LoadLibraryW(L"credui.dll");
    return mod ? reinterpret_cast<CredUnPackFn>(GetProcAddress(mod, "CredUnPackAuthenticationBufferW")) : nullptr;
}

static bool queryTokenUserSid(HANDLE token, std::vector<BYTE>& outBuf, PSID& outSid) {
    outBuf.clear();
    outSid = nullptr;
    DWORD needed = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &needed);
    if (needed == 0) return false;
    outBuf.resize(needed);
    if (!GetTokenInformation(token, TokenUser, outBuf.data(), needed, &needed)) {
        outBuf.clear();
        return false;
    }
    auto* tu = reinterpret_cast<TOKEN_USER*>(outBuf.data());
    if (!tu || !tu->User.Sid || !IsValidSid(tu->User.Sid)) {
        outBuf.clear();
        return false;
    }
    outSid = tu->User.Sid;
    return true;
}

static bool queryCurrentProcessUserSid(std::vector<BYTE>& outBuf, PSID& outSid) {
    HANDLE tok = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) return false;
    bool ok = queryTokenUserSid(tok, outBuf, outSid);
    CloseHandle(tok);
    return ok;
}

static bool resolveCurrentWindowsUser(std::wstring& outUser, std::wstring& outDomain) {
    outUser.clear();
    outDomain.clear();
    std::vector<BYTE> sidBuf;
    PSID sid = nullptr;
    if (!queryCurrentProcessUserSid(sidBuf, sid)) return false;
    DWORD userLen = 0, domLen = 0;
    SID_NAME_USE use = SidTypeUnknown;
    LookupAccountSidW(nullptr, sid, nullptr, &userLen, nullptr, &domLen, &use);
    if (userLen == 0) return false;
    std::wstring user(userLen, L'\0');
    std::wstring dom(std::max<DWORD>(domLen, 1), L'\0');
    if (!LookupAccountSidW(nullptr, sid, user.data(), &userLen, dom.data(), &domLen, &use)) return false;
    user.resize(wcslen(user.c_str()));
    dom.resize(wcslen(dom.c_str()));
    outUser = std::move(user);
    outDomain = std::move(dom);
    return !outUser.empty();
}

static std::string win32CurrentUserDisplayName() {
    static HMODULE sec = LoadLibraryW(L"secur32.dll");
    static auto getUserNameEx = sec ? reinterpret_cast<GetUserNameExWFn>(GetProcAddress(sec, "GetUserNameExW")) : nullptr;
    if (getUserNameEx) {
        ULONG len = 0;
        constexpr int kNameDisplay = 3;
        getUserNameEx(kNameDisplay, nullptr, &len);
        if (len > 1) {
            std::wstring buf(len, L'\0');
            if (getUserNameEx(kNameDisplay, buf.data(), &len)) {
                buf.resize(wcslen(buf.c_str()));
                std::string utf8 = wideToUtf8(buf.c_str());
                if (!utf8.empty()) return utf8;
            }
        }
    }
    std::wstring user, dom;
    if (resolveCurrentWindowsUser(user, dom)) return wideToUtf8(user.c_str());
    return {};
}

static bool verifySidMatchesCurrentUserSid(PSID candidateSid) {
    if (!candidateSid || !IsValidSid(candidateSid)) return false;
    std::vector<BYTE> currentBuf;
    PSID currentSid = nullptr;
    if (!queryCurrentProcessUserSid(currentBuf, currentSid)) return false;
    return EqualSid(candidateSid, currentSid) != FALSE;
}

static bool verifyTokenMatchesCurrentUserSid(HANDLE logonToken) {
    if (!logonToken) return false;
    std::vector<BYTE> logonBuf;
    PSID logonSid = nullptr;
    if (!queryTokenUserSid(logonToken, logonBuf, logonSid)) return false;
    return verifySidMatchesCurrentUserSid(logonSid);
}

static DeviceAuthResult verifyWindowsPasswordForAccount(const std::wstring& user,
                                                        const std::wstring& domain,
                                                        std::wstring& password) {
    WideSecretScrubber scrub{password};
    if (user.empty() || password.empty()) {
        return {DeviceAuthStatus::Failed, "Password is empty"};
    }
    HANDLE logonToken = nullptr;
    const wchar_t* domPtr = domain.empty() ? nullptr : domain.c_str();
    BOOL ok = LogonUserW(user.c_str(), domPtr, password.c_str(),
                         LOGON32_LOGON_INTERACTIVE, LOGON32_PROVIDER_DEFAULT, &logonToken);
    DWORD err = ok ? ERROR_SUCCESS : GetLastError();
    if (!ok && err == ERROR_LOGON_TYPE_NOT_GRANTED) {
        ok = LogonUserW(user.c_str(), domPtr, password.c_str(),
                        LOGON32_LOGON_NETWORK, LOGON32_PROVIDER_DEFAULT, &logonToken);
        err = ok ? ERROR_SUCCESS : GetLastError();
    }
    if (!password.empty()) {
        SecureZeroMemory(password.data(), password.size() * sizeof(wchar_t));
        password.clear();
    }
    if (!ok || !logonToken) {
        if (err == ERROR_PRIVILEGE_NOT_HELD) {
            return {DeviceAuthStatus::Unavailable, "Windows logon verification privilege unavailable"};
        }
        return {DeviceAuthStatus::Failed, "Windows credential verification failed (code " + std::to_string(err) + ")"};
    }
    bool sameUser = verifyTokenMatchesCurrentUserSid(logonToken);
    CloseHandle(logonToken);
    if (!sameUser) {
        return {DeviceAuthStatus::Failed, "Authenticated account does not match the current user"};
    }
    return {DeviceAuthStatus::Matched, {}};
}

// Raw WinRT COM ABI for Windows.Security.Credentials.UI.UserConsentVerifier (works on MSVC & MinGW).
using LgHSTRING = void*;
enum class WinRtAsyncStatus : UINT32 { Started = 0, Completed = 1, Canceled = 2, Error = 3 };
enum class WinRtConsentAvailability : INT32 {
    Available = 0, DeviceNotPresent = 1, NotConfiguredForUser = 2, DisabledByPolicy = 3, DeviceBusy = 4
};
enum class WinRtConsentResult : INT32 {
    Verified = 0, DeviceNotPresent = 1, NotConfiguredForUser = 2, DisabledByPolicy = 3,
    DeviceBusy = 4, RetriesExhausted = 5, Canceled = 6
};

struct LgIInspectable : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetIids(ULONG*, IID**) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetRuntimeClassName(LgHSTRING*) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetTrustLevel(INT32*) = 0;
};

struct LgIAsyncInfo : public LgIInspectable {
    virtual HRESULT STDMETHODCALLTYPE get_Id(UINT32*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Status(WinRtAsyncStatus*) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_ErrorCode(HRESULT*) = 0;
    virtual HRESULT STDMETHODCALLTYPE Cancel() = 0;
    virtual HRESULT STDMETHODCALLTYPE Close() = 0;
};

template<typename TResult> struct LgIAsyncOperation;
template<typename TResult>
struct LgIAsyncOperationCompletedHandler : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE Invoke(LgIAsyncOperation<TResult>* asyncInfo, WinRtAsyncStatus status) = 0;
};
template<typename TResult>
struct LgIAsyncOperation : public LgIInspectable {
    virtual HRESULT STDMETHODCALLTYPE put_Completed(LgIAsyncOperationCompletedHandler<TResult>* handler) = 0;
    virtual HRESULT STDMETHODCALLTYPE get_Completed(LgIAsyncOperationCompletedHandler<TResult>** handler) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetResults(TResult* results) = 0;
};

struct LgIUserConsentVerifierStatics : public LgIInspectable {
    virtual HRESULT STDMETHODCALLTYPE CheckAvailabilityAsync(LgIAsyncOperation<WinRtConsentAvailability>** op) = 0;
    virtual HRESULT STDMETHODCALLTYPE RequestVerificationAsync(LgHSTRING message, LgIAsyncOperation<WinRtConsentResult>** op) = 0;
};

struct LgIUserConsentVerifierInterop : public LgIInspectable {
    virtual HRESULT STDMETHODCALLTYPE RequestVerificationForWindowAsync(HWND appWindow, LgHSTRING message, REFIID riid, void** asyncOp) = 0;
};

static const IID kIidIAgileObject = {0x94ea2b94, 0xe9cc, 0x49e0, {0xc0, 0xff, 0xee, 0x64, 0xca, 0x8f, 0x5b, 0x90}};
static const IID kIidIAsyncInfo = {0x00000036, 0x0000, 0x0000, {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
static const IID kIidUserConsentVerifierStatics = {0xaf4f3f91, 0x564c, 0x4ddc, {0xb8, 0xb5, 0x97, 0x34, 0x47, 0x62, 0x7c, 0x65}};
static const IID kIidUserConsentVerifierInterop = {0x39e050c3, 0x4e74, 0x441a, {0x8d, 0xc0, 0xb8, 0x11, 0x04, 0xdf, 0x94, 0x9c}};
static const IID kIidAsyncHandlerAvail = {0x28988174, 0xace2, 0x5c15, {0xa0, 0xdf, 0x58, 0x0a, 0x26, 0xd9, 0x42, 0x94}};
static const IID kIidAsyncOpResult = {0xfd596ffd, 0x2318, 0x558f, {0x9d, 0xbe, 0xd2, 0x1d, 0xf4, 0x37, 0x64, 0xa5}};
static const IID kIidAsyncHandlerResult = {0x0cffc6c9, 0x4c2b, 0x5cd4, {0xb3, 0x8c, 0x7b, 0x8d, 0xf3, 0xff, 0x5a, 0xfb}};

struct WinRtCombase {
    using RoInitFn = HRESULT (WINAPI*)(int);
    using RoUninitFn = void (WINAPI*)();
    using RoGetFactoryFn = HRESULT (WINAPI*)(LgHSTRING, REFIID, void**);
    using WinCreateStrFn = HRESULT (WINAPI*)(LPCWSTR, UINT32, LgHSTRING*);
    using WinDeleteStrFn = HRESULT (WINAPI*)(LgHSTRING);
    RoInitFn roInit = nullptr;
    RoUninitFn roUninit = nullptr;
    RoGetFactoryFn roGetFactory = nullptr;
    WinCreateStrFn createString = nullptr;
    WinDeleteStrFn deleteString = nullptr;
    bool loaded() const { return roInit && roUninit && roGetFactory && createString && deleteString; }
};

static const WinRtCombase& loadWinRtCombase() {
    static WinRtCombase api = [] {
        WinRtCombase out;
        HMODULE mod = LoadLibraryW(L"combase.dll");
        if (!mod) return out;
        out.roInit = reinterpret_cast<WinRtCombase::RoInitFn>(GetProcAddress(mod, "RoInitialize"));
        out.roUninit = reinterpret_cast<WinRtCombase::RoUninitFn>(GetProcAddress(mod, "RoUninitialize"));
        out.roGetFactory = reinterpret_cast<WinRtCombase::RoGetFactoryFn>(GetProcAddress(mod, "RoGetActivationFactory"));
        out.createString = reinterpret_cast<WinRtCombase::WinCreateStrFn>(GetProcAddress(mod, "WindowsCreateString"));
        out.deleteString = reinterpret_cast<WinRtCombase::WinDeleteStrFn>(GetProcAddress(mod, "WindowsDeleteString"));
        return out;
    }();
    return api;
}

template<typename TResult>
class WinRtAsyncWaiter final : public LgIAsyncOperationCompletedHandler<TResult> {
public:
    explicit WinRtAsyncWaiter(const IID& handlerIid) : handlerIid_(handlerIid) {
        event_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    }
    ~WinRtAsyncWaiter() {
        if (event_) CloseHandle(event_);
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, handlerIid_) || IsEqualIID(riid, kIidIAgileObject)) {
            *ppv = static_cast<LgIAsyncOperationCompletedHandler<TResult>*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return static_cast<ULONG>(refs_.fetch_add(1) + 1); }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG r = static_cast<ULONG>(refs_.fetch_sub(1) - 1);
        if (r == 0) delete this;
        return r;
    }
    HRESULT STDMETHODCALLTYPE Invoke(LgIAsyncOperation<TResult>*, WinRtAsyncStatus status) override {
        status_.store(status);
        if (event_) SetEvent(event_);
        return S_OK;
    }
    bool wait(DWORD timeoutMs, WinRtAsyncStatus& outStatus) {
        if (!event_) return false;
        if (WaitForSingleObject(event_, timeoutMs) != WAIT_OBJECT_0) return false;
        outStatus = status_.load();
        return true;
    }
private:
    IID handlerIid_;
    HANDLE event_ = nullptr;
    std::atomic<ULONG> refs_{1};
    std::atomic<WinRtAsyncStatus> status_{WinRtAsyncStatus::Started};
};

struct ScopedHString {
    const WinRtCombase& api;
    LgHSTRING h = nullptr;
    ScopedHString(const WinRtCombase& a, const std::wstring& s) : api(a) {
        api.createString(s.c_str(), static_cast<UINT32>(s.size()), &h);
    }
    ~ScopedHString() { if (h) api.deleteString(h); }
};

static WinRtConsentAvailability queryWindowsHelloAvailabilityMta() {
    const auto& api = loadWinRtCombase();
    if (!api.loaded()) return WinRtConsentAvailability::DeviceNotPresent;
    WinRtConsentAvailability availability = WinRtConsentAvailability::DeviceNotPresent;
    std::thread([&] {
        HRESULT hrInit = api.roInit(1 /* RO_INIT_MULTITHREADED */);
        bool didInit = (hrInit == S_OK || hrInit == S_FALSE);
        if (FAILED(hrInit) && hrInit != RPC_E_CHANGED_MODE) return;
        ScopedHString cls(api, L"Windows.Security.Credentials.UI.UserConsentVerifier");
        LgIUserConsentVerifierStatics* rawStatics = nullptr;
        if (cls.h && SUCCEEDED(api.roGetFactory(cls.h, kIidUserConsentVerifierStatics, reinterpret_cast<void**>(&rawStatics))) && rawStatics) {
            COMPtr<LgIUserConsentVerifierStatics> statics(rawStatics);
            LgIAsyncOperation<WinRtConsentAvailability>* rawOp = nullptr;
            if (SUCCEEDED(statics->CheckAvailabilityAsync(&rawOp)) && rawOp) {
                COMPtr<LgIAsyncOperation<WinRtConsentAvailability>> op(rawOp);
                auto* waiter = new WinRtAsyncWaiter<WinRtConsentAvailability>(kIidAsyncHandlerAvail);
                if (SUCCEEDED(op->put_Completed(waiter))) {
                    WinRtAsyncStatus status = WinRtAsyncStatus::Error;
                    if (waiter->wait(2000, status) && status == WinRtAsyncStatus::Completed) {
                        WinRtConsentAvailability res = WinRtConsentAvailability::DeviceNotPresent;
                        if (SUCCEEDED(op->GetResults(&res))) availability = res;
                    }
                }
                waiter->Release();
            }
        }
        if (didInit) api.roUninit();
    }).join();
    return availability;
}

static bool runWindowsHelloVerification(HWND owner, const std::wstring& message,
                                        const std::shared_ptr<Win32Host::Win32AuthJob>& job,
                                        DeviceAuthResult& outResult) {
    const auto& api = loadWinRtCombase();
    if (!api.loaded()) return false;
    HRESULT hrInit = api.roInit(1 /* RO_INIT_MULTITHREADED */);
    bool didInit = (hrInit == S_OK || hrInit == S_FALSE);
    if (FAILED(hrInit) && hrInit != RPC_E_CHANGED_MODE) return false;
    struct Uninit { const WinRtCombase& a; bool active; ~Uninit() { if (active) a.roUninit(); } } guard{api, didInit};

    ScopedHString cls(api, L"Windows.Security.Credentials.UI.UserConsentVerifier");
    ScopedHString msg(api, message);
    if (!cls.h || !msg.h) return false;

    LgIAsyncOperation<WinRtConsentResult>* rawOp = nullptr;
    LgIUserConsentVerifierInterop* rawInterop = nullptr;
    if (owner && SUCCEEDED(api.roGetFactory(cls.h, kIidUserConsentVerifierInterop, reinterpret_cast<void**>(&rawInterop))) && rawInterop) {
        COMPtr<LgIUserConsentVerifierInterop> interop(rawInterop);
        HRESULT hr = interop->RequestVerificationForWindowAsync(owner, msg.h, kIidAsyncOpResult, reinterpret_cast<void**>(&rawOp));
        if (FAILED(hr)) rawOp = nullptr;
    }
    if (!rawOp) {
        LgIUserConsentVerifierStatics* rawStatics = nullptr;
        if (SUCCEEDED(api.roGetFactory(cls.h, kIidUserConsentVerifierStatics, reinterpret_cast<void**>(&rawStatics))) && rawStatics) {
            COMPtr<LgIUserConsentVerifierStatics> statics(rawStatics);
            if (FAILED(statics->RequestVerificationAsync(msg.h, &rawOp))) rawOp = nullptr;
        }
    }
    if (!rawOp) return false;
    COMPtr<LgIAsyncOperation<WinRtConsentResult>> op(rawOp);

    LgIAsyncInfo* rawInfo = nullptr;
    if (SUCCEEDED(op->QueryInterface(kIidIAsyncInfo, reinterpret_cast<void**>(&rawInfo))) && rawInfo) {
        std::lock_guard<std::mutex> lk(job->mu);
        if (job->cancelled.load()) {
            rawInfo->Cancel();
            rawInfo->Release();
            outResult = {DeviceAuthStatus::Cancelled, "Authentication cancelled"};
            return true;
        }
        job->asyncInfo = rawInfo; // ownership held until cleared below
    }

    auto clearAsyncInfo = [&] {
        std::lock_guard<std::mutex> lk(job->mu);
        if (job->asyncInfo) {
            job->asyncInfo->Release();
            job->asyncInfo = nullptr;
        }
    };

    auto* waiter = new WinRtAsyncWaiter<WinRtConsentResult>(kIidAsyncHandlerResult);
    HRESULT hrPut = op->put_Completed(waiter);
    if (FAILED(hrPut)) {
        waiter->Release();
        clearAsyncInfo();
        return false;
    }
    WinRtAsyncStatus status = WinRtAsyncStatus::Error;
    bool signaled = waiter->wait(INFINITE, status);
    waiter->Release();
    clearAsyncInfo();

    if (job->cancelled.load() || !signaled || status == WinRtAsyncStatus::Canceled) {
        outResult = {DeviceAuthStatus::Cancelled, "Authentication cancelled"};
        return true;
    }
    if (status != WinRtAsyncStatus::Completed) {
        outResult = {DeviceAuthStatus::Failed, "Windows Hello verification failed"};
        return true;
    }
    WinRtConsentResult consent = WinRtConsentResult::DeviceNotPresent;
    if (FAILED(op->GetResults(&consent))) {
        outResult = {DeviceAuthStatus::Failed, "Failed to read Windows Hello result"};
        return true;
    }
    switch (consent) {
        case WinRtConsentResult::Verified:
            outResult = {DeviceAuthStatus::Matched, {}};
            return true;
        case WinRtConsentResult::Canceled:
            outResult = {DeviceAuthStatus::Cancelled, {}};
            return true;
        case WinRtConsentResult::DeviceNotPresent:
        case WinRtConsentResult::NotConfiguredForUser:
        case WinRtConsentResult::DisabledByPolicy:
            outResult = {DeviceAuthStatus::Unavailable, "Windows Hello is not configured or available"};
            return true;
        default:
            outResult = {DeviceAuthStatus::Failed, "Windows Hello verification was rejected"};
            return true;
    }
}

} // namespace

DeviceAuthCapabilities queryDeviceAuthCapabilities() {
    DeviceAuthCapabilities caps;
    bool helloAvailable = (queryWindowsHelloAvailabilityMta() == WinRtConsentAvailability::Available);
    std::wstring user, domain;
    bool hasCurrentUser = resolveCurrentWindowsUser(user, domain);
    bool hasVerifiedCredUI = hasCurrentUser && loadWinCredPrompt() != nullptr && loadWinCredUnpack() != nullptr;
    caps.biometricsOrCompanion = helloAvailable;
    caps.deviceOwnerAuth = helloAvailable || hasVerifiedCredUI;
    caps.embeddedViewSupported = false;
    caps.biometryLabel = helloAvailable ? "Windows Hello" : "";
    caps.inlinePasswordVerification = hasCurrentUser;
    caps.currentUserDisplayName = win32CurrentUserDisplayName();
    return caps;
}

SystemSessionCapabilities querySystemSessionCapabilities() {
    bool hasWts = loadWtsRegister() != nullptr;
    return {hasWts, true, hasWts};
}

uint64_t addSystemSessionListener(SystemSessionHandler handler) {
    return detail::WindowAccess::addSystemSessionListenerInternal(std::move(handler));
}

void removeSystemSessionListener(uint64_t listenerId) {
    detail::WindowAccess::removeSystemSessionListenerInternal(listenerId);
}

namespace detail {
bool verifyWindowsSidMatchesCurrentUser(const void* sid) {
    return verifySidMatchesCurrentUserSid(const_cast<void*>(sid));
}
DeviceAuthResult verifyCurrentUserPasswordDirect(std::string password) {
    struct Scrub { std::string& s; ~Scrub() { secureZeroString(s); } } scrub{password};
    if (password.empty()) return {DeviceAuthStatus::Failed, "Password is empty"};
    std::wstring user, dom;
    if (!resolveCurrentWindowsUser(user, dom)) {
        return {DeviceAuthStatus::Unavailable, "Current Windows user identity unavailable"};
    }
    std::wstring widePw = utf8ToWideClip(password);
    secureZeroString(password);
    return verifyWindowsPasswordForAccount(user, dom, widePw);
}
}

PopupCanvasCapabilities queryPopupCanvasCapabilities() {
    return {true, true, true};
}

ShareCapabilities queryShareCapabilities() {
    // Classic Win32 desktop windows without an AppContainer/WinRT Share source
    // do not expose a native anchored share picker equivalent to NSSharingServicePicker.
    return {false, false, false};
}

AccessibilityCapabilities queryAccessibilityCapabilities() {
    return {true, false, true, false, true};
}

struct Win32AppHost {
    AppLifecycleConfig lifecycle;
    bool running = false;
    bool quitRequested = false;
    bool terminated = false;
    std::function<bool(std::shared_ptr<PlatformApp>)> openWindow;
    std::function<size_t()> countWindows;
};
static Win32AppHost& win32AppHost() {
    static Win32AppHost host;
    return host;
}

int runPlatformApp(PlatformApp& app) {
    return runPlatformApp(app, AppLifecycleConfig{});
}

bool openApplicationWindow(std::shared_ptr<PlatformApp> window) {
    auto& host = win32AppHost();
    if (!window || !host.running || host.terminated || !host.openWindow) return false;
    return host.openWindow(std::move(window));
}

void requestApplicationQuit() {
    auto& host = win32AppHost();
    if (host.terminated) return;
    if (host.lifecycle.onQuitRequested) {
        auto cb = host.lifecycle.onQuitRequested;
        if (!cb()) return;
    }
    host.quitRequested = true;
    PostQuitMessage(0);
}

void triggerApplicationReopen() {
    auto& host = win32AppHost();
    if (!host.running || host.terminated || !host.lifecycle.onReopen) return;
    auto cb = host.lifecycle.onReopen;
    cb(liveWindowCount() > 0);
}

size_t liveWindowCount() {
    auto& host = win32AppHost();
    return host.countWindows ? host.countWindows() : 0;
}

int runPlatformApp(PlatformApp& app, AppLifecycleConfig lifecycle) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const HRESULT oleStatus = OleInitialize(nullptr);
    const bool nativeDragAvailable = SUCCEEDED(oleStatus);
    struct OleLifetime { bool initialized; ~OleLifetime() { if (initialized) OleUninitialize(); } } ole{nativeDragAvailable};

    HINSTANCE hInst = GetModuleHandleW(nullptr);
    WNDCLASSEXW wcex{};
    wcex.cbSize = sizeof(wcex);
    wcex.style = CS_HREDRAW | CS_VREDRAW;
    wcex.lpfnWndProc = glassWndProc;
    wcex.hInstance = hInst;
    wcex.hIcon = static_cast<HICON>(LoadImageW(hInst, MAKEINTRESOURCEW(1), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE | LR_SHARED));
    wcex.hIconSm = static_cast<HICON>(LoadImageW(hInst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                                 GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED));
    wcex.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    wcex.lpszClassName = L"LiquidGlassCPPWindowClass";
    RegisterClassExW(&wcex);

    WNDCLASSEXW popupWc{};
    popupWc.cbSize = sizeof(popupWc);
    popupWc.lpfnWndProc = glassPopupWndProc;
    popupWc.hInstance = hInst;
    popupWc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    popupWc.lpszClassName = L"LiquidGlassCPPPopupClass";
    RegisterClassExW(&popupWc);

    struct Window {
        std::shared_ptr<PlatformApp> retained;
        Win32Host host{};
        MetalRenderer renderer;
        DrawList list;
        DrawList popupList;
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
        if (wc.openAtCursor && !owner) {
            POINT cursor{};
            if (GetCursorPos(&cursor)) {
                HMONITOR mon = MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST);
                MONITORINFO mi{};
                mi.cbSize = sizeof(mi);
                if (GetMonitorInfoW(mon, &mi)) {
                    int pad = (int)std::round(12.0f * host.scale);
                    int barOff = (int)std::round(26.0f * host.scale);
                    int minX = mi.rcWork.left + pad;
                    int maxX = std::max(minX, (int)mi.rcWork.right - pad - winW);
                    int minY = mi.rcWork.top + pad;
                    int maxY = std::max(minY, (int)mi.rcWork.bottom - pad - winH);
                    posX = std::clamp((int)cursor.x - winW / 2, minX, maxX);
                    posY = std::clamp((int)cursor.y - barOff, minY, maxY);
                }
            }
        }

        std::wstring title = utf8ToWideClip(wc.title);
        DWORD style = WS_CAPTION | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU |
                      (wc.resizable ? WS_THICKFRAME : 0);
        HWND hwnd = CreateWindowExW(WS_EX_APPWINDOW, wcex.lpszClassName, title.c_str(), style,
                                    posX, posY, winW, winH, owner, nullptr, hInst, &host);
        if (!hwnd) return false;
        host.hwnd = hwnd;
        // Register after the renderer and platform callbacks exist, avoiding
        // duplicate WM_DROPFILES delivery for OLE file drops.
        DragAcceptFiles(hwnd, TRUE);
        if (!wc.animateWindowVisibility) {
            const BOOL disableTransitions = TRUE;
            DwmSetWindowAttribute(hwnd, DWMWA_TRANSITIONS_FORCEDISABLED, &disableTransitions, sizeof(disableTransitions));
        }
        GESTURECONFIG gestures[] = {{GID_ZOOM,GC_ZOOM,0},{GID_PAN,GC_PAN | GC_PAN_WITH_INERTIA,0}};
        SetGestureConfig(hwnd,0,2,gestures,sizeof(GESTURECONFIG));

        UINT winDpi = GetDpiForWindow(hwnd);
        if (winDpi > 0) host.scale = std::max(1.0f, (float)winDpi / 96.0f);

        // The client window supplies its configured clipping region.
        int cornerPref = DWMWCP_DONOTROUND;
        DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &cornerPref, sizeof(cornerPref));
        if (wc.hasShadow) {
            MARGINS shadowMargins{0, 0, 0, 1};
            DwmExtendFrameIntoClientArea(hwnd, &shadowMargins);
        }
        SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                     SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        updateWindowCornerRegion(host, hwnd);

        auto& renderer = window->renderer;
        if (!renderer.init(hwnd, host.scale)) {
            DestroyWindow(hwnd);
            return false;
        }
        host.renderer = &renderer;
        refreshWin32BehindWindowTint(host);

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
        detail::WindowAccess::attachWindowManagement(app,
            [&host](float widthPt, float heightPt, WindowResizeOptions options) {
                return applyWindowContentSize(host, widthPt, heightPt, options);
            },
            [&host](const std::string& title) {
                if (!host.hwnd) return;
                SetWindowTextW(host.hwnd, utf8ToWideClip(title).c_str());
            },
            [&host](bool bringAppToFront) {
                if (!host.hwnd) return;
                if (IsIconic(host.hwnd)) ShowWindow(host.hwnd, SW_RESTORE);
                else ShowWindow(host.hwnd, SW_SHOW);
                BringWindowToTop(host.hwnd);
                if (bringAppToFront) {
                    SetForegroundWindow(host.hwnd);
                    SetActiveWindow(host.hwnd);
                }
            });
        detail::WindowAccess::attachWindowAlpha(app,
            [&host](float alpha, float durationSeconds) -> bool {
                return setWin32WindowAlpha(host, alpha, durationSeconds);
            });
        detail::WindowAccess::attachFullscreen(app,
            [&host](bool enable) -> bool {
                return setWin32WindowFullscreen(host, enable);
            });
        if (nativeDragAvailable) {
            auto* dropTarget = new NativeDropTarget(host);
            host.oleDropRegistered = SUCCEEDED(RegisterDragDrop(hwnd, dropTarget));
            dropTarget->Release();
            if (host.oleDropRegistered) DragAcceptFiles(hwnd, FALSE);
            detail::WindowAccess::attachDragSource(app,
                [&host](const DragData& data, uint32_t allowedOps, const Image* image,
                        Vec2 hotspot, DragSourceCompletion completion) {
                    if (!host.hwnd || host.queuedDrag || host.oleDragActive || !toDropEffects(allowedOps)) return false;
                    if (data.text.empty() && data.url.empty() && data.html.empty() && data.filePaths.empty()) return false;
                    host.queuedDrag = Win32Host::QueuedDrag{data, allowedOps, image ? *image : Image{}, hotspot, std::move(completion)};
                    if (PostMessageW(host.hwnd, kBeginOleDrag, 0, 0)) return true;
                    host.queuedDrag.reset();
                    return false;
                });
        }
        detail::WindowAccess::attachDialogs(app,
            [&host](FileDialogOptions options, FileDialogCompletion completion) {
                if (!host.hwnd || host.queuedDialog || host.activeDialog || !IsWindowEnabled(host.hwnd)) return false;
                host.queuedDialog = QueuedFileDialog{std::move(options), std::move(completion)};
                if (!PostMessageW(host.hwnd, kFileDialogMessage, 0, 0)) { host.queuedDialog.reset(); return false; }
                return true;
            }, [&host] { cancelFileDialog(host); });
        detail::WindowAccess::attachDeviceAuth(app,
            [&host](DeviceAuthRequest req, DeviceAuthCompletion completion) -> bool {
                if (!host.hwnd) return false;
                auto job = std::make_shared<Win32Host::Win32AuthJob>();
                job->completion = completion;
                host.activeAuthJob = job;
                HWND owner = host.hwnd;
                std::wstring msg = utf8ToWideClip(req.reason.empty() ? "Verify your identity to continue." : req.reason);
                bool allowPasswordFallback = req.allowPasswordFallback;
                std::thread([owner, msg, allowPasswordFallback, job, completion = std::move(completion)]() mutable {
                    DeviceAuthResult res{DeviceAuthStatus::Unavailable, "Device-owner authentication is unavailable"};
                    bool helloReady = (queryWindowsHelloAvailabilityMta() == WinRtConsentAvailability::Available);
                    if (helloReady) {
                        if (!runWindowsHelloVerification(owner, msg, job, res)) {
                            res = {DeviceAuthStatus::Unavailable, "Windows Hello verification could not start"};
                        }
                    } else if (allowPasswordFallback) {
                        auto promptFn = loadWinCredPrompt();
                        auto unpackFn = loadWinCredUnpack();
                        if (!promptFn || !unpackFn) {
                            res = {DeviceAuthStatus::Unavailable, "Windows credential prompt is unavailable"};
                        } else {
                            CREDUI_INFOW info{};
                            info.cbSize = sizeof(info);
                            info.hwndParent = owner;
                            std::wstring caption = L"Authentication Required";
                            info.pszCaptionText = caption.c_str();
                            info.pszMessageText = msg.c_str();
                            ULONG authPkg = 0;
                            LPVOID outBuf = nullptr;
                            ULONG outSize = 0;
                            DWORD err = promptFn(&info, 0, &authPkg, nullptr, 0, &outBuf, &outSize, nullptr,
                                                 CREDUIWIN_GENERIC | CREDUIWIN_ENUMERATE_CURRENT_USER);
                            if (job->cancelled.load() || err == ERROR_CANCELLED) {
                                if (outBuf) { SecureZeroMemory(outBuf, outSize); CoTaskMemFree(outBuf); }
                                res = {DeviceAuthStatus::Cancelled, {}};
                            } else if (err == ERROR_SUCCESS && outBuf && outSize > 0) {
                                DWORD userLen = 0, domLen = 0, passLen = 0;
                                unpackFn(0, outBuf, outSize, nullptr, &userLen, nullptr, &domLen, nullptr, &passLen);
                                std::wstring user(std::max<DWORD>(userLen, 1), L'\0');
                                std::wstring dom(std::max<DWORD>(domLen, 1), L'\0');
                                std::wstring pass(std::max<DWORD>(passLen, 1), L'\0');
                                WideSecretScrubber passScrub{pass};
                                BOOL unpacked = unpackFn(0, outBuf, outSize,
                                                         user.data(), &userLen,
                                                         dom.data(), &domLen,
                                                         pass.data(), &passLen);
                                SecureZeroMemory(outBuf, outSize);
                                CoTaskMemFree(outBuf);
                                if (!unpacked) {
                                    res = {DeviceAuthStatus::Failed, "Failed to unpack Windows credentials for verification"};
                                } else {
                                    user.resize(wcslen(user.c_str()));
                                    dom.resize(wcslen(dom.c_str()));
                                    pass.resize(wcslen(pass.c_str()));
                                    res = verifyWindowsPasswordForAccount(user, dom, pass);
                                }
                            } else {
                                if (outBuf) { SecureZeroMemory(outBuf, outSize); CoTaskMemFree(outBuf); }
                                res = {DeviceAuthStatus::Failed, "Windows credential prompt failed (code " + std::to_string(err) + ")"};
                            }
                        }
                    } else {
                        res = {DeviceAuthStatus::Unavailable, "Windows Hello is unavailable"};
                    }
                    if (job->cancelled.load()) return;
                    auto* del = new Win32AuthDelivery{std::move(completion), std::move(res)};
                    if (!PostMessageW(owner, kAuthCompleteMessage, 0, reinterpret_cast<LPARAM>(del))) {
                        delete del;
                    }
                }).detach();
                return true;
            },
            [&host] {
                if (!host.activeAuthJob) return;
                auto job = std::exchange(host.activeAuthJob, {});
                job->cancelled.store(true);
                {
                    std::lock_guard<std::mutex> lk(job->mu);
                    if (job->asyncInfo) {
                        static_cast<LgIAsyncInfo*>(job->asyncInfo)->Cancel();
                    }
                }
                auto done = std::exchange(job->completion, {});
                if (done) done({DeviceAuthStatus::Cancelled, "Authentication cancelled"});
            },
            [](std::optional<Rect>) -> bool { return false; });
        detail::WindowAccess::attachPasswordVerification(app,
            [&host](std::string password, DeviceAuthCompletion completion) -> bool {
                if (!host.hwnd) {
                    detail::secureZeroString(password);
                    return false;
                }
                auto job = std::make_shared<Win32Host::Win32AuthJob>();
                job->completion = completion;
                host.activePasswordJob = job;
                HWND owner = host.hwnd;
                auto pwBuf = std::make_shared<std::string>(std::move(password));
                std::thread([owner, job, pwBuf, completion = std::move(completion)]() mutable {
                    DeviceAuthResult res;
                    if (job->cancelled.load()) {
                        detail::secureZeroString(*pwBuf);
                        return;
                    }
                    if (pwBuf->empty()) {
                        res = {DeviceAuthStatus::Failed, "Password is empty"};
                    } else {
                        std::wstring user, dom;
                        if (!resolveCurrentWindowsUser(user, dom)) {
                            detail::secureZeroString(*pwBuf);
                            res = {DeviceAuthStatus::Unavailable, "Current Windows user identity unavailable"};
                        } else {
                            std::wstring widePw = utf8ToWideClip(*pwBuf);
                            detail::secureZeroString(*pwBuf);
                            res = verifyWindowsPasswordForAccount(user, dom, widePw);
                        }
                    }
                    detail::secureZeroString(*pwBuf);
                    if (job->cancelled.load()) return;
                    auto* del = new Win32AuthDelivery{std::move(completion), std::move(res)};
                    if (!PostMessageW(owner, kAuthCompleteMessage, 0, reinterpret_cast<LPARAM>(del))) {
                        delete del;
                    }
                }).detach();
                return true;
            },
            [&host] {
                if (!host.activePasswordJob) return;
                auto job = std::exchange(host.activePasswordJob, {});
                job->cancelled.store(true);
                auto done = std::exchange(job->completion, {});
                if (done) done({DeviceAuthStatus::Cancelled, "Password verification cancelled"});
            });
        registerWin32SessionWindow(host);
        detail::WindowAccess::attachSharing(app,
            [](ShareRequest, ShareCompletion completion) -> bool {
                if (completion) completion({ShareStatus::Unavailable, {}, "Native share picker is unavailable on Win32"});
                return false;
            });
        detail::WindowAccess::attachAccessibility(app,
            [&host](const std::vector<AccessibilityNode>& nodes) -> bool {
                if (!host.hwnd) return false;
                for (size_t i = 0; i < nodes.size(); ++i) {
                    if (nodes[i].focused) {
                        NotifyWinEvent(EVENT_OBJECT_FOCUS, host.hwnd, OBJID_CLIENT, (LONG)(i + 1));
                        break;
                    }
                }
                return true;
            },
            [&host](const std::string&) -> bool {
                if (!host.hwnd) return false;
                NotifyWinEvent(EVENT_SYSTEM_ALERT, host.hwnd, OBJID_CLIENT, CHILDID_SELF);
                return true;
            });
        auto* winPtr = window.get();
        detail::WindowAccess::attachImmediateFrame(app,
            [winPtr](FrameSubmissionOptions options, FrameSubmissionCompletion completion) -> FrameSubmissionResult {
                auto& h = winPtr->host;
                if (!h.hwnd || !IsWindow(h.hwnd) || !h.app) {
                    FrameSubmissionResult res{FrameSubmissionStatus::WindowUnavailable,
                                              FrameSubmissionGuarantee::Unconfirmed,
                                              "Win32 window is unavailable"};
                    if (completion) completion(res);
                    return res;
                }
                RECT cr{};
                GetClientRect(h.hwnd, &cr);
                int cw = (int)(cr.right - cr.left);
                int ch = (int)(cr.bottom - cr.top);
                bool hidden = !IsWindowVisible(h.hwnd) || IsIconic(h.hwnd) || cw < 2 || ch < 2;
                if (hidden && !options.allowWhileHidden) {
                    FrameSubmissionResult res{FrameSubmissionStatus::WindowHidden,
                                              FrameSubmissionGuarantee::Unconfirmed,
                                              "Win32 window is hidden, minimized, or zero-sized"};
                    if (completion) completion(res);
                    return res;
                }
                auto& r = winPtr->renderer;
                auto& dl = winPtr->list;
                auto& pl = winPtr->popupList;
                auto& a = *h.app;
                detail::WindowAccess::updateDisplayHeadroom(a, r.refreshDisplayHeadroom());
                if (!h.hwnd) {
                    FrameSubmissionResult res{FrameSubmissionStatus::WindowUnavailable,
                                              FrameSubmissionGuarantee::Unconfirmed,
                                              "Win32 window closed before immediate frame"};
                    if (completion) completion(res);
                    return res;
                }
                syncWin32MenuBar(h, h.menuRevealRevision);
                pl.clear();
                dl.popupTarget = &pl;
                dl.popupRoom = computeWin32PopupRoom(h);
                a.buildDrawList(dl, r);
                if (!h.hwnd) {
                    FrameSubmissionResult res{FrameSubmissionStatus::WindowUnavailable,
                                              FrameSubmissionGuarantee::Unconfirmed,
                                              "Win32 window closed during immediate frame build"};
                    if (completion) completion(res);
                    return res;
                }
                if (h.menuBarView.hasMenus()) {
                    ElementContext mctx;
                    mctx.vpW = std::max(1.0f, float(cw) / h.scale);
                    mctx.vpH = std::max(1.0f, float(ch) / h.scale);
                    mctx.darkMode = dl.backdrop.darkMode > 0.5f;
                    mctx.windowActive = (GetForegroundWindow() == h.hwnd);
                    h.menuBarView.draw(mctx, dl, r, a.applicationMenuBarTop());
                }
                if (h.textCursor != dl.textCursor) {
                    h.textCursor = dl.textCursor;
                    POINT pt;
                    if (GetCursorPos(&pt) && WindowFromPoint(pt) == h.hwnd)
                        SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(h.textCursor ? 32513 : 32512)));
                }
                bool ok = r.renderImmediate(dl, options.waitForCompletion, {});
                if (ok) syncWin32PopupAfterRender(h, r, pl);
                FrameSubmissionResult res;
                if (!ok) {
                    res = {hidden ? FrameSubmissionStatus::WindowHidden : FrameSubmissionStatus::Failed,
                           FrameSubmissionGuarantee::Unconfirmed,
                           "D3D11 immediate present failed"};
                } else if (options.waitForCompletion) {
                    res = {FrameSubmissionStatus::Presented,
                           hidden ? FrameSubmissionGuarantee::QueueSubmitted : FrameSubmissionGuarantee::CompositorHandedOff,
                           {}};
                } else {
                    res = {FrameSubmissionStatus::Submitted,
                           FrameSubmissionGuarantee::QueueSubmitted,
                           {}};
                }
                if (completion) completion(res);
                return res;
            });
        windows.push_back(std::move(window));
        if (owner) EnableWindow(owner,FALSE);
        app.onInput(InputEvent::signal(InputEvent::FocusLost));
        ShowWindow(hwnd, SW_SHOW);
        UpdateWindow(hwnd);
        detail::WindowAccess::updatePreferences(app, querySystemPreferences());

        return true;
    };
    if (!create(app,{},nullptr)) return 1;
    auto& appHost = win32AppHost();
    appHost.lifecycle = std::move(lifecycle);
    appHost.running = true;
    appHost.quitRequested = false;
    appHost.terminated = false;
    appHost.openWindow = [&](std::shared_ptr<PlatformApp> child) -> bool {
        if (!child) return false;
        auto* raw = child.get();
        return create(*raw, std::move(child), nullptr);
    };
    appHost.countWindows = [&]() -> size_t {
        size_t n = 0;
        for (const auto& w : windows) if (w && w->host.hwnd) ++n;
        return n;
    };
    auto lastBgTick = std::chrono::steady_clock::now();
    float bgInterval = appHost.lifecycle.backgroundTickIntervalSeconds;
    if (!std::isfinite(bgInterval) || bgInterval < 0.01f) bgInterval = 0.01f;

    MSG msg{};
    bool running = true;
    while (running && !appHost.quitRequested && (!windows.empty() || appHost.lifecycle.keepAliveWithoutWindows)) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                if (!appHost.quitRequested && appHost.lifecycle.onQuitRequested) {
                    auto cb = appHost.lifecycle.onQuitRequested;
                    if (!cb()) continue;
                }
                running = false;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!running || appHost.quitRequested) break;
        bool presented = false;
        bool visible = false;
        bool scrolling = false;
        HANDLE frameEvents[MAXIMUM_WAIT_OBJECTS - 1];
        detail::Win32FramePacer* busyWindows[MAXIMUM_WAIT_OBJECTS - 1];
        DWORD busyCount = 0;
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
            detail::WindowAccess::FrameScope frameScope(&app);
            if (host.wheelGesture && now >= host.wheelDeadline) {
                // A busy present may leave fresh wheel messages queued while
                // this frame is running. Do not synthesize a release before
                // the queued input has been dispatched.
                MSG queuedWheel{};
                if (!PeekMessageW(&queuedWheel, hwnd, WM_MOUSEWHEEL, WM_MOUSEWHEEL, PM_NOREMOVE) &&
                    !PeekMessageW(&queuedWheel, hwnd, WM_MOUSEHWHEEL, WM_MOUSEHWHEEL, PM_NOREMOVE))
                    finishWheelGesture(host);
            }
            if (host.nativeGestureActive && now >= host.nativeGestureDeadline) cancelNativeGesture(host);
            stepResizeAnimation(host, now);
            stepAlphaAnimation(host, now);
            syncWin32MenuBar(host, host.menuRevealRevision);
            host.menuBarView.tick(dt, app.prefersReducedMotion());
            detail::WindowAccess::updateApplicationMenuBarInset(app, host.menuBarView.visibleHeight());
            detail::WindowAccess::updateDisplayHeadroom(app,renderer.refreshDisplayHeadroom());
            if (!host.hwnd) continue;
            if (app.frameDelay() != 0 && renderer.canReuseFrame() &&
                !host.menuBarView.hasMenus() && !(host.popupHwnd && IsWindowVisible(host.popupHwnd)) &&
                !IsIconic(hwnd) && IsWindowVisible(hwnd)) {
                visible = true;
                continue;
            }
            app.tick(dt);
            if (!host.hwnd) continue;
            // Keep timers and background services alive without building
            // a full glass scene for a minimized or hidden window.
            if ((IsIconic(hwnd) || !IsWindowVisible(hwnd)) && !renderer.hasPendingCapture()) {
                renderer.invalidateFrame();
                if (host.popupHwnd && IsWindowVisible(host.popupHwnd)) ShowWindow(host.popupHwnd, SW_HIDE);
                continue;
            }
            visible = true;
            scrolling |= host.wheelGesture || host.nativeGestureActive;
            if (auto* pacer = detail::Win32FramePacer::forWindow(hwnd);
                pacer && !renderer.hasPendingCapture() && !pacer->tryAcquire()) {
                if (busyCount < MAXIMUM_WAIT_OBJECTS - 1) {
                    frameEvents[busyCount] = pacer->event;
                    busyWindows[busyCount++] = pacer;
                }
                continue;
            }
            window.popupList.clear();
            drawList.popupTarget = &window.popupList;
            drawList.popupRoom = computeWin32PopupRoom(host);
            app.buildDrawList(drawList, renderer);
            if (host.menuBarView.hasMenus()) {
                RECT cr{};
                GetClientRect(hwnd, &cr);
                ElementContext mctx;
                mctx.vpW = std::max(1.0f, float(cr.right - cr.left) / host.scale);
                mctx.vpH = std::max(1.0f, float(cr.bottom - cr.top) / host.scale);
                mctx.darkMode = drawList.backdrop.darkMode > 0.5f;
                mctx.windowActive = (GetForegroundWindow() == hwnd);
                host.menuBarView.draw(mctx, drawList, renderer, app.applicationMenuBarTop());
            }
            if (host.textCursor != drawList.textCursor) {
                host.textCursor = drawList.textCursor;
                POINT pt;
                if (GetCursorPos(&pt) && WindowFromPoint(pt) == hwnd)
                    SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(host.textCursor ? 32513 : 32512)));
            }
            presented |= renderer.renderIfChanged(drawList);
            syncWin32PopupAfterRender(host, renderer, window.popupList);
        }
        if (appHost.lifecycle.onBackgroundTick && running && !appHost.quitRequested) {
            auto nowBg = std::chrono::steady_clock::now();
            float dtBg = std::chrono::duration<float>(nowBg - lastBgTick).count();
            if (dtBg >= bgInterval) {
                lastBgTick = nowBg;
                auto cb = appHost.lifecycle.onBackgroundTick;
                cb(dtBg);
            }
        }
        if (!presented && running && !appHost.quitRequested &&
            (!windows.empty() || appHost.lifecycle.keepAliveWithoutWindows)) {
            // Wake on input, an available back buffer, or the next host deadline.
            const DWORD waitMs = visible ? (scrolling ? 8 : 16) : DWORD(std::clamp(bgInterval * 1000.0f, 10.0f, 50.0f));
            const DWORD ready = MsgWaitForMultipleObjectsEx(busyCount, frameEvents, waitMs, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            if (ready < WAIT_OBJECT_0 + busyCount)
                busyWindows[ready - WAIT_OBJECT_0]->ready = true;
        }
    }
    if (!appHost.terminated) {
        appHost.terminated = true;
        appHost.running = false;
        for (auto& w : windows) {
            destroyWin32Popup(w->host);
            if (w->host.hwnd) DestroyWindow(w->host.hwnd);
            detail::WindowAccess::detach(*w->host.app);
        }
        windows.clear();
        auto onTerm = std::exchange(appHost.lifecycle.onWillTerminate, {});
        if (onTerm) onTerm();
    }
    appHost.openWindow = {};
    appHost.countWindows = {};
    appHost.lifecycle = {};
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
