// Included by elements.hpp
#pragma once
namespace lg {

// Assign to View::layout. A zero column count adapts to the available width.
struct GridLayout {
    size_t columns = 0;
    float minWidth = 144, rowHeight = 100, columnGap = 12, rowGap = 12;
    size_t count(float width) const {
        float gap = std::max(0.f,columnGap);
        return columns ? columns : size_t(std::max(1.f,std::floor((width+gap)/(std::max(1.f,minWidth)+gap))));
    }
    float contentHeight(float width, size_t items) const {
        if (!items) return 0;
        auto rows = (items-1)/count(width)+1;
        return rows*std::max(0.f,rowHeight)+(rows-1)*std::max(0.f,rowGap);
    }
    std::vector<Rect> operator()(const View& view, Rect area, bool rtl) const {
        auto n = count(area.w);
        float gap = std::max(0.f,columnGap);
        float w = std::max(0.f,(area.w-gap*(n-1))/n);
        float h = std::max(0.f,rowHeight);
        std::vector<Rect> frames(view.children.size());
        for (size_t i=0; i<frames.size(); ++i) {
            auto col = rtl ? n-1-i%n : i%n;
            frames[i] = {area.x+col*(w+gap),area.y+(i/n)*(h+std::max(0.f,rowGap)),w,h};
        }
        return frames;
    }
};

// In-window alternative to a native WindowKind::Sheet. Route events here first.
// The host owns the content and can veto dismissal while validation is pending.
class ModalSheet {
    bool visible_ = false;
    Rect frame_{};
public:
    Vec2 size{420,280};
    float margin = 16;
    bool dismissOnEscape = true, dismissOnOutsideClick = false;
    GlassStyleOverride style;
    ControlPainter content;
    std::function<bool(const InputEvent&)> onInput;
    std::function<bool()> shouldDismiss;
    std::function<void()> onDismiss;

    bool isOpen() const { return visible_; }
    Rect frame() const { return frame_; }
    void open() { visible_ = true; }
    bool dismiss() {
        if (!visible_ || (shouldDismiss && !shouldDismiss())) return false;
        visible_ = false;
        frame_ = {};
        if (auto notify = onDismiss) notify();
        return true;
    }
    bool input(const InputEvent& e) {
        if (!visible_) return false;
        using E = InputEvent;
        const bool lifecycle = e.type == E::FocusLost || e.type == E::FocusGained || e.type == E::Cancel;
        if (onInput && onInput(e)) return !lifecycle;
        if ((e.type == E::KeyDown && e.keyCode == KeyCode::Escape && dismissOnEscape) ||
            ((e.type == E::MouseDown || e.type == E::ContextMenu || e.type == E::MiddleMouseDown) &&
             dismissOnOutsideClick && !frame_.contains({e.x,e.y}))) dismiss();
        return !lifecycle;
    }
    void draw(const ElementContext& ctx, DrawList& out) {
        if (!visible_) return;
        float pad = std::max(0.f,margin);
        float w = clampf(size.x,0,std::max(0.f,ctx.vpW-2*pad));
        float h = clampf(size.y,0,std::max(0.f,ctx.vpH-2*pad));
        frame_ = {(ctx.vpW-w)*.5f,pad,w,h};
        if (w<=0 || h<=0) return;
        DrawList::ScopedOverlayGroup sheetScope(out, DrawList::OverlayLayer::Panel);
        drawFloatingPanel(ctx,out,frame_,style);
        if (content) content(ctx,out,frame_,{});
    }
};
} // namespace lg
