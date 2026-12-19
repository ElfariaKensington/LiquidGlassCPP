#pragma once
#include "renderer.hpp"
#include "customization.hpp"
#include <functional>
#include <cstdint>
#include <string>

namespace lg {

enum class ScrollPhase {
    Unspecified, MayBegin, Began, Changed, Ended, Cancelled,
    MomentumBegan, MomentumChanged, MomentumEnded
};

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
        Magnify,
        Swipe,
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
    ScrollPhase phase = ScrollPhase::Unspecified;
    bool precise = false;
    float magnification = 0; // Relative zoom delta, +0.1 means 10% larger.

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

enum class WindowKind { Independent, Sheet };
namespace detail { struct WindowAccess; }

// Abstract host interface implemented by any app built on LiquidGlassCPP.
class PlatformApp {
public:
    // Call on the UI thread. Each live window owns a distinct app and renderer.
    bool openWindow(std::shared_ptr<PlatformApp> child, WindowKind kind = WindowKind::Independent) {
        if (!child || child.get() == this || !open_ || child->open_) return false;
        auto open = open_;
        return open(std::move(child),kind);
    }
    bool closeWindow() {
        if (!close_) return false;
        auto close = close_;
        close();
        return true;
    }
    virtual void onWindowClosed() {}
    virtual ~PlatformApp() = default;
    virtual const WindowConfig& windowConfig() const = 0;
    virtual void setViewport(float widthPt, float heightPt) = 0;
    virtual void setWindowActionCallback(std::function<void(int)> cb) = 0;
    virtual bool isEmptyTitlebar(float x, float y) const = 0;
    virtual void onInput(const InputEvent& ev) = 0;
    virtual void tick(float dt) = 0;
    virtual void buildDrawList(DrawList& out, MetalRenderer& renderer) = 0;
private:
    friend struct detail::WindowAccess;
    std::function<bool(std::shared_ptr<PlatformApp>,WindowKind)> open_;
    std::function<void()> close_;
};

namespace detail {
struct WindowAccess {
    template<class Open, class Close> static void attach(PlatformApp& app, Open open, Close close) {
        app.open_ = std::move(open);
        app.close_ = std::move(close);
    }
    static void detach(PlatformApp& app) {
        app.open_ = {};
        app.close_ = {};
        app.setWindowActionCallback({});
        app.onWindowClosed();
    }
};
}

// Launches the native frameless GPU-accelerated window hosting `app` (Metal / D3D11 / OpenGL).
int runPlatformApp(PlatformApp& app);

// Runs a non-activating offscreen headless session for automated tests and PNG captures.
int runHeadlessSession(PlatformApp& app, float scaleFactor,
                       const std::function<int(MetalRenderer&)>& fn);

} // namespace lg
