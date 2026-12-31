// Included by elements.hpp. Bar policies shared by tab, navigation and tool bars.
#pragma once
namespace lg::ios {

enum class MinimizeBehavior { Automatic, Never, OnScrollDown, OnScrollUp };
enum class SafeAreaAdjustment { Automatic, Enabled, Disabled };
enum class RestorationBehavior { Automatic, AtScrollEdge };
enum class ScrollEdgeEffectStyle { Automatic, Hard, Soft };
enum class SearchToolbarBehavior { Automatic, Minimize };
enum class TitleAlignment { Automatic, Leading, Center };
enum class VerticalBehavior { Automatic, Disabled };
enum class VerticalCompressionBehavior { Automatic, PrefersToolbarItems, PrefersTabBar };
enum class AxisBehavior { Automatic, HorizontalOnly, VerticalPreferred };
enum class Visibility { Automatic, Visible, Hidden };
enum class MenuPresentation { ContextMenu, Morphing };

class BarMinimization {
    Spring1D motion_{0,.29f,.87f};
    float previous_ = 0, travel_ = 0;
public:
    MinimizeBehavior minimizationBehavior = MinimizeBehavior::Automatic;
    SafeAreaAdjustment safeAreaAdjustment = SafeAreaAdjustment::Automatic;
    RestorationBehavior restorationBehavior = RestorationBehavior::Automatic;
    // The host can resolve Automatic according to the surrounding layout.
    MinimizeBehavior automaticBehavior = MinimizeBehavior::OnScrollDown;
    bool integratedCenteredSearch = false;
    float threshold = 18;
    std::function<void(bool)> onChange;

    MinimizeBehavior behavior() const {
        return minimizationBehavior == MinimizeBehavior::Automatic ? automaticBehavior : minimizationBehavior;
    }
    bool minimized() const { return behavior() != MinimizeBehavior::Never && motion_.target > .5f; }
    float progress() const { return behavior() == MinimizeBehavior::Never ? 0 : clampf(motion_.value,0,1); }
    bool needsAnimation() const { return motion_.moving(); }
    void setMinimized(bool minimized, bool animated = true) {
        minimized &= behavior() != MinimizeBehavior::Never;
        bool changed = motion_.target != float(minimized);
        motion_.target = float(minimized);
        if (!animated) motion_.snap(motion_.target);
        travel_ = 0;
        if (changed && onChange) onChange(minimized);
    }
    void tick(float seconds, bool reducedMotion = false) {
        if (behavior() == MinimizeBehavior::Never) motion_.target = 0;
        if (reducedMotion) motion_.snap(motion_.target);
        else if (seconds > 0) motion_.step(seconds);
    }
    float safeAreaInset(float expanded, float collapsed = 0) const {
        return safeAreaAdjustment == SafeAreaAdjustment::Disabled ? expanded :
               lerpf(expanded, collapsed, progress());
    }
    void resetScroll(float y = 0) { previous_ = std::max(0.f,y); travel_ = 0; }
    // Supply clamped content offsets, increasing as later content comes into view.
    void observeScroll(float y, float maxY) {
        maxY = std::max(0.f, maxY);
        y = clampf(y,0,maxY);
        float change = y - std::exchange(previous_, y);
        auto policy = behavior();
        if (policy == MinimizeBehavior::Never || maxY <= 0) return setMinimized(false);
        bool down = policy != MinimizeBehavior::OnScrollUp;
        if (down ? y <= 0 : y >= maxY) return setMinimized(false);
        if (!down) change = -change;
        if (down && minimized() && (restorationBehavior == RestorationBehavior::AtScrollEdge ||
                                    integratedCenteredSearch)) return;
        if (change * travel_ < 0) travel_ = 0;
        travel_ += change;
        if (std::abs(travel_) >= std::max(1.f, threshold)) setMinimized(travel_ > 0);
    }
    void observeScroll(const ScrollView& view) { observeScroll(view.offset().y, view.maxOffset().y); }
};

// Mirror the backdrop into the extra area behind a sidebar, inspector or
// safe area. The source rectangle remains sharp. Put intervening controls
// in the chrome or overlay pass so they sample the extended image.
struct BackgroundExtensionEffect {
    bool isEnabled = true;
    float blur = .82f, opacity = 1;
    void draw(const ElementContext& c, DrawList& out, Rect content, Rect extended) const {
        if (!isEnabled || opacity<=0 || !internal::visible(content) || !internal::visible(extended)) return;
        if (extended.x>=content.x && extended.y>=content.y && extended.right()<=content.right() &&
            extended.bottom()<=content.bottom()) return;
        auto cmd=makeGlassCmd(c,extended,0,GlassVariant::Regular);
        cmd.toolbarSurface=6;
        cmd.refractionHeight=cmd.refractionAmount=cmd.shadowAlpha=cmd.mergeSmoothness=0;
        cmd.transparency=1-clampf(opacity,0,1);
        cmd.blurMix=clampf(blur*c.optBlur,0,1);
        // Keep both rectangles in the sampled bounds for the partial blur planner.
        cmd.shapeCount=2;
        cmd.shapes[1]={content.center().x,content.center().y,content.w/2,content.h/2,0,1,1,1};
        out.glassMain.push_back(cmd);
    }
};
inline void backgroundExtensionEffect(const ElementContext& c, DrawList& out, Rect content,
                                      Rect extended, bool isEnabled = true) {
    BackgroundExtensionEffect{.isEnabled=isEnabled}.draw(c,out,content,extended);
}

struct ScrollEdgeEffect {
    ScrollEdgeEffectStyle style = ScrollEdgeEffectStyle::Automatic;
    Edge edge = Edge::Top;
    LayoutDirection direction = LayoutDirection::LeftToRight;
    bool hidden = false;
    float fadeLength = 28, opacity = 1, blur = .9f;
    std::optional<Vec4> tint;
    // The supplied frame includes the full fade and any solid portion.
    void draw(const ElementContext& c, DrawList& out, Rect frame, float contentUnderlap = 1) const {
        if (hidden || !internal::visible(frame) || opacity <= 0 || contentUnderlap <= 0) return;
        bool side = edge == Edge::Leading || edge == Edge::Trailing;
        float fade = style == ScrollEdgeEffectStyle::Hard ? 0 : clampf(fadeLength,0,side ? frame.w : frame.h);
        auto color = tint.value_or(Vec4::hex(c.darkMode ? 0x121214 : 0xffffff,
            style == ScrollEdgeEffectStyle::Soft ? .10f : style == ScrollEdgeEffectStyle::Hard ? .68f : .32f));
        size_t start = out.glassMain.size();
        drawScrollEdgeEffect(c,out,frame,fade,color,blur,opacity * clampf(contentUnderlap,0,1));
        if (out.glassMain.size() == start) return;
        auto& surface = out.glassMain.back();
        surface.shapes[0].radius = fade;
        if (edge == Edge::Bottom) surface.toolbarSurface = 3;
        if (side) surface.toolbarSurface = (edge == Edge::Leading) != (direction == LayoutDirection::RightToLeft) ? 4 : 5;
    }
    void draw(const ElementContext& c, DrawList& out, Rect frame, const ScrollView& view) const {
        auto p = view.offset(), maximum = view.maxOffset();
        float underlap = edge == Edge::Top ? p.y : edge == Edge::Bottom ? maximum.y - p.y :
            (edge == Edge::Leading) != (direction == LayoutDirection::RightToLeft) ? p.x : maximum.x-p.x;
        draw(c,out,frame,underlap / std::max(1.f,fadeLength));
    }
};

struct Badge {
    std::string value;
    std::optional<Vec4> backgroundColor, foregroundColor;
    float size = 16;
    Vec2 offset{};
    bool dot = false;
    ControlPainter content;
    void draw(const ElementContext& c, DrawList& out, Vec2 center, Renderer* renderer = nullptr) const {
        if ((!dot && value.empty() && !content) || size <= 0) return;
        float h = dot ? size*.55f : size;
        float labelSize = size*.68f;
        float w = dot ? h : std::max(h, 8 + internal::width(renderer,value,labelSize,FontWeight::Semibold));
        auto p = center + offset;
        Rect box{p.x-w/2,p.y-h/2,w,h};
        if (content) return content(c,out,box,{});
        out.uiOverlayRects.push_back(makeRectCmd(c,box,h/2,backgroundColor.value_or(Vec4::hex(0xff3b30))));
        if (!dot) putTextCmd(c,out,value,p.x,p.y,labelSize,FontWeight::Semibold,
                             foregroundColor.value_or(Vec4::hex(0xffffff)),1,2);
    }
};

namespace internal {
// Shared focus, capture and menu dispatch for composite bars. Internal ID
// prefixes keep the overflow and accessory targets disjoint from user keys.
class BarControl {
protected:
    ControlState state_;
    std::string held_, hovered_, focusId_, returning_, morphingAnchorId_;
    GlassInteractionState touch_;
    Vec2 viewport_{};
    bool reduced_ = false;
    static constexpr const char* more = "#overflow";
    static constexpr const char* accessory = "#accessory";
    static constexpr const char* expand = "#expand";
    std::string activeSurface() const {
        if (state_.pressed) return held_;
        // The release spring belongs to the original surface, even when
        // the pointer has crossed another button during the drag.
        if (!returning_.empty() && (touch_.pressSpring.moving() ||
            touch_.offsetSpring.x.moving() || touch_.offsetSpring.y.moving())) return returning_;
        return hovered_.empty() ? returning_ : hovered_;
    }
    void cancelTracking() {
#if defined(__EMSCRIPTEN__)
        // Losing DOM capture may be followed by blur in the same tick.
        // Keep the spring attached to the pressed item until it settles.
        returning_=activeSurface();
#else
        returning_.clear();
#endif
        held_.clear();
        hovered_.clear();
        state_.pressed = state_.hovered = false;
        touch_.reset();
    }
    void press(const std::string& id, Vec2 p) {
        if (activeSurface() != id) touch_ = {};
        returning_.clear();
        touch_.onPointerDown(p);
        state_.pressed = state_.hovered = true;
        held_ = hovered_ = focusId_ = id;
        focus();
    }
    void move(const std::string& id, Vec2 p, Rect bounds) {
#if defined(__EMSCRIPTEN__)
        if (id.empty() && !state_.pressed && !hovered_.empty()) returning_=hovered_;
#endif
        hovered_ = id;
        state_.hovered = !id.empty();
        touch_.onPointerMove(p, held_.empty() ? !id.empty() : id == held_, bounds);
    }
    void release(const std::string& id, Vec2 p, Rect bounds) {
        touch_.onPointerUp(p, !id.empty() && id == held_, bounds);
        state_.pressed = false;
        state_.hovered = !id.empty();
        hovered_ = id;
        returning_ = std::exchange(held_, {});
    }
    bool routeMenu(const InputEvent& e) {
        if (contextMenu.isOpen()) {
            if (e.type == InputEvent::FocusLost || e.type == InputEvent::Cancel) cancelTracking();
            contextMenu.input(e);
            return true;
        }
        if (morphingMenu.isOpen()) {
            if (e.type == InputEvent::FocusLost || e.type == InputEvent::Cancel) cancelTracking();
            morphingMenu.input(e, reduced_);
            return true;
        }
        if (morphingMenu.isActive() && e.type == InputEvent::MouseDown &&
            internal::contains(morphingMenu.anchorBounds(), {e.x, e.y})) {
            return morphingMenu.reopen(reduced_);
        }
        return false;
    }
    void closeMenusImmediately() {
        contextMenu.closeImmediately();
        morphingMenu.closeImmediately();
        morphingAnchorId_.clear();
    }
    void openOverflow(Rect anchor, bool above, std::string anchorId = {}, std::string anchorSymbol = {}) {
        if (contextMenu.items.empty() || !visible(anchor)) return;
        if (menuPresentation == MenuPresentation::Morphing) {
            morphingMenu.items = contextMenu.items;
            bool trailing = viewport_.x > 0
                ? (anchor.center().x > viewport_.x * 0.5f)
                : (direction == LayoutDirection::RightToLeft);
            cancelTracking();
            morphingAnchorId_ = std::move(anchorId);
            if (!morphingMenu.openFrom(anchor, viewport_.x, viewport_.y, trailing, above,
                                       std::move(anchorSymbol), foregroundColor, reduced_)) {
                morphingAnchorId_.clear();
            }
            return;
        }
        float w = std::min(viewport_.x, std::max(100.f,menuWidth));
        contextMenu.presentFrom(anchor,viewport_.x,viewport_.y,w,true,above);
    }
    void drawMenu(const ElementContext& c, DrawList& out, Renderer* renderer) const {
        contextMenu.draw(c, out, renderer);
        morphingMenu.draw(c, out, renderer);
    }
    // Only the rendered group moves. Layout, hit targets and menu anchors
    // stay in resting coordinates for the entire gesture.
    struct SurfaceMotion {
        Vec2 center{};
        GlassInteractionState::Pose pose{};
        Rect translated(Rect r) const {
            return {r.x+pose.offset.x,r.y+pose.offset.y,r.w,r.h};
        }
        void apply(const detail::ControlContent& content, DrawList& out) const {
            content.transform(out,center,pose.contentScale());
        }
    };
    SurfaceMotion paintSurface(const ElementContext& c, DrawList& out, Rect r, bool active,
                              GlassShape shape = {}, std::optional<Vec4> tint = {}, bool searchMotion = false) const {
        if (!visible(r) || material.style == Glass::Style::Identity) return {};
        bool responds = active && material.isInteractive && state_.enabled && c.windowActive;
        auto pose = touch_.pose(r,responds && !c.reducedMotion,dragStretchStyle,true,searchMotion);
        r.x += pose.offset.x;
        r.y += pose.offset.y;
        ControlState s{.hovered=responds && touch_.hovered, .pressed=responds && touch_.pressed,
                       .enabled=state_.enabled};
        auto style = material;
        if (tint) style.tintColor = tint;
        else if (!style.tintColor) style.tintColor = glassStyle.tintColor;
        glassEffect(c,out,r,style,shape,{},s,true,glassStyle);
        if (!responds) return {};
        auto& surface = out.glassOverlay.back();
        surface.hoverAmount = touch_.effectiveHover(true);
        surface.pressAmount = touch_.effectivePress(true);
        surface.shapes[0].scale = pose.scale;
        surface.shapes[0].stretchX = pose.stretch.x;
        surface.shapes[0].stretchY = pose.stretch.y;
        touch_.applyShinePoint(surface);
        if (searchMotion && !reduced_ && !c.reducedMotion) touch_.lightContact(surface);
        return {r.center(),pose};
    }
    void paintContact(const ElementContext& c, DrawList& out, Rect rect, const std::string& id,
                      bool selected, ControlState s, bool highlight = true) const {
        if (!visible(rect) || !s.enabled) return;
        bool held = highlight && state_.pressed && held_ == id;
        bool hovered = highlight && hovered_ == id && (!state_.pressed || held);
        bool focused = c.showButtonFocusRings && state_.focused && focusId_ == id;
        if (selected || held || hovered || focused) {
            Vec4 ink = selectionColor.value_or(toolbarInk(c,c.darkMode ? .16f : .08f));
            if (!selected) ink.w *= held ? 1.f : hovered ? .55f : 0.f;
            out.uiOverlayRects.push_back(makeRectCmd(c,rect,std::min(rect.w,rect.h)/2,ink,
                focused ? themeFor(c).accentBlue : Vec4{},focused ? 2 : 0));
        }
    }

public:
    Rect frame{};
    LayoutDirection direction = LayoutDirection::LeftToRight;
    BarMinimization minimization;
    Glass material = Glass::regular().interactive();
    GlassStyleOverride glassStyle;
    DragStretchStyle dragStretchStyle = DragStretchStyle::Liquid;
    std::optional<Vec4> tintColor, foregroundColor, selectionColor;
    InterfaceStyle overrideUserInterfaceStyle = InterfaceStyle::Unspecified;
    ElementContext barContext(ElementContext c) const {
        if (overrideUserInterfaceStyle!=InterfaceStyle::Unspecified)
            c.darkMode=overrideUserInterfaceStyle==InterfaceStyle::Dark;
        return c;
    }
    std::function<bool(Rect,Vec2)> hitTest;
    Menu contextMenu;
    MorphingMenu morphingMenu;
    MenuPresentation menuPresentation = MenuPresentation::ContextMenu;
    float menuWidth = 248;
    bool hidden = false;
    bool isModal() const { return contextMenu.isOpen() || morphingMenu.isOpen(); }
    ControlState state() const { return state_; }
    bool canBecomeFocused() const { return !hidden && state_.enabled; }
    void focus() { state_.focused = canBecomeFocused(); }
    void blur() {
        state_.focused = false;
        cancelTracking();
        closeMenusImmediately();
    }
    void setEnabled(bool enabled) { state_.enabled = enabled; if (!enabled) blur(); }
    void setHidden(bool hide) { hidden = hide; if (hide) blur(); }
    void tick(float seconds, bool reducedMotion = false) {
        reduced_ = reducedMotion;
        minimization.tick(seconds,reducedMotion);
        touch_.stepControl(seconds,state_.enabled,reducedMotion,dragStretchStyle);
        if (!touch_.moving()) returning_.clear();
        contextMenu.tick(seconds);
        morphingMenu.tick(seconds,reducedMotion);
        if (!morphingMenu.isActive()) morphingAnchorId_.clear();
    }
    void quickPress(bool reduced) { touch_.stepControl(1.f/60,state_.enabled,reduced,dragStretchStyle); }
    bool needsAnimation() const {
        return minimization.needsAnimation() || touch_.moving() ||
               contextMenu.needsAnimation() || morphingMenu.needsAnimation();
    }
    void observeScroll(const ScrollView& view) { minimization.observeScroll(view); }
};
} // namespace internal
} // namespace lg::ios
