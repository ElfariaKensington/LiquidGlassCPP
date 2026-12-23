#pragma once
#include <windows.h>

namespace lg::detail {

// The renderer owns the DXGI event. The window loop can wait on it alongside
// input messages and run app ticks while the compositor is busy.
struct Win32FramePacer {
    static constexpr wchar_t property[] = L"LiquidGlass.DxgiFramePacer";
    HANDLE event = nullptr;
    bool ready = false;

    static Win32FramePacer* forWindow(HWND window) {
        return static_cast<Win32FramePacer*>(GetPropW(window, property));
    }

    bool tryAcquire() {
        if (ready) return true;
        ready = WaitForSingleObject(event, 0) != WAIT_TIMEOUT;
        return ready;
    }
};

} // namespace lg::detail
