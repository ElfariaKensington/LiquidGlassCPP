#pragma once
#include "renderer.hpp"
#include "customization.hpp"
#include <functional>
#include <cstdint>
#include <string>

namespace lg {

struct InputEvent {
    enum Type {
        MouseMove,
        MouseDown,
        MouseUp,
        Scroll,
        KeyDown,
        ContextMenu,
        FocusLost,
        FocusGained,
        PointerLeave,
        Cancel,
        MiddleMouseDown,
        MiddleMouseUp,
    };
    Type type;
    float x = 0.0f, y = 0.0f;
    float dx = 0.0f, dy = 0.0f;
    uint32_t keyCode = 0;
    char ch = 0;
    bool cmd = false;
    bool shift = false;
    bool alt = false;
    bool ctrl = false;
    int clickCount = 1;
    std::string text;

    static InputEvent signal(Type type) {
        InputEvent e{};
        e.type = type;
        return e;
    }
};

// Cross-platform unified virtual key codes (mapped identically on macOS, Windows, and Linux)
namespace KeyCode {
    inline constexpr uint32_t Tab = 48;
    inline constexpr uint32_t Return        = 36;
    inline constexpr uint32_t Backspace     = 51;
    inline constexpr uint32_t Escape        = 53;
    inline constexpr uint32_t KeypadEnter   = 76;
    inline constexpr uint32_t Home          = 115;
    inline constexpr uint32_t ForwardDelete = 117;
    inline constexpr uint32_t End           = 119;
    inline constexpr uint32_t LeftArrow     = 123;
    inline constexpr uint32_t RightArrow    = 124;
    inline constexpr uint32_t DownArrow     = 125;
    inline constexpr uint32_t UpArrow       = 126;
} // namespace KeyCode

// Native OS clipboard helpers (macOS NSPasteboard / Windows Win32 / Linux X11).
std::string getClipboardText();
void setClipboardText(const std::string& text);

// Abstract host interface implemented by any app built on LiquidGlassCPP.
class PlatformApp {
public:
    virtual ~PlatformApp() = default;
    virtual const WindowConfig& windowConfig() const = 0;
    virtual void setViewport(float widthPt, float heightPt) = 0;
    virtual void setWindowActionCallback(std::function<void(int)> cb) = 0;
    virtual bool isEmptyTitlebar(float x, float y) const = 0;
    virtual void onInput(const InputEvent& ev) = 0;
    virtual void tick(float dt) = 0;
    virtual void buildDrawList(DrawList& out, MetalRenderer& renderer) = 0;
};

// Launches the native frameless GPU-accelerated window hosting `app` (Metal / D3D11 / OpenGL).
int runPlatformApp(PlatformApp& app);

// Runs a non-activating offscreen headless session for automated tests and PNG captures.
int runHeadlessSession(PlatformApp& app, float scaleFactor,
                       const std::function<int(MetalRenderer&)>& fn);

} // namespace lg
