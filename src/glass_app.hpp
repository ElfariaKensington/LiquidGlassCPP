#pragma once
#include "elements.hpp"
#include "async_images.hpp"
#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#ifdef __APPLE__
#include <TargetConditionals.h>
#endif

namespace lg {

// A layer records commands in isolation. Rebase interleaved images and overlay
// boundaries when composing it, without retaining pointers into the host list.
namespace detail {
inline void appendCommands(DrawList& out, const DrawList& src) {
    const size_t backdrop = out.backdropRects.size(), main = out.uiMainRects.size();
    const size_t overlay = out.uiOverlayRects.size(), glass = out.glassOverlay.size();
    const size_t images = out.images.size(), texts = out.texts.size();
    auto append = [](auto& to, const auto& from) {
        if (!from.empty()) to.insert(to.end(), from.begin(), from.end());
    };
    append(out.backdropRects, src.backdropRects);
    append(out.toolbarReflections, src.toolbarReflections);
    append(out.glassMain, src.glassMain);
    append(out.uiMainRects, src.uiMainRects);
    append(out.glassChrome, src.glassChrome);
    append(out.glassOverlay, src.glassOverlay);
    append(out.uiOverlayRects, src.uiOverlayRects);
    append(out.glassTopLens, src.glassTopLens);
    append(out.texts, src.texts);
    // Text tint masks use one-based indices local to each cached part.
    if (!src.textTints.empty()) {
        size_t base = out.textTints.size();
        size_t count = std::min(src.textTints.size(),size_t(UINT16_MAX)-base);
        out.textTints.insert(out.textTints.end(),src.textTints.begin(),src.textTints.begin()+count);
        for (size_t i=texts; i<out.texts.size(); ++i) {
            auto& index = out.texts[i].tint;
            if (index) index = index<=count ? uint16_t(index+base) : 0;
        }
    }
    for (auto call : src.images) {
        call.afterRects += call.style.layer == ImageLayer::Backdrop ? backdrop :
                           call.style.layer == ImageLayer::Main ? main : overlay;
        out.images.push_back(std::move(call));
    }
    for (auto group : src.overlayStarts) {
        group.glass += glass;
        group.rects += overlay;
        group.texts += texts;
        group.images += images;
        if (!out.overlayStarts.empty() && out.overlayStarts.back().sameOffsets(group))
            out.overlayStarts.back().priority = group.priority;
        else out.overlayStarts.push_back(group);
    }
    if (src.currentOverlayPriority()) out.restoreOverlayPriority(0);
    out.textCursor |= src.textCursor;
    if (src.cursorShape != CursorShape::Arrow) out.cursorShape = src.cursorShape;
}
} // namespace detail

// Own controls once. Only the component receiving input, its spring and any
// explicitly invalidated model dependencies need to rebuild their commands.
class GlassApp : public PlatformApp {
    using Clock = std::chrono::steady_clock;
    using Event = InputEvent;
public:
    using Paint = std::function<void(const ElementContext&, DrawList&, Renderer&)>;
    struct Layer { Paint paint; };
    struct Stats {
        uint64_t frames = 0, layouts = 0, componentBuilds = 0, componentReuses = 0;
        uint64_t pointerEvents = 0, animationSteps = 0, producerWakeups = 0;
        size_t lastRebuilt = 0, lastCommands = 0;
        double lastBuildMs = 0;
    };

private:
    struct Wake {
        std::mutex mutex;
        std::function<void()> host;
        std::atomic<bool> pending{false};
        void notify() {
            std::function<void()> callback;
            { std::lock_guard lock(mutex); callback = host; }
            if (callback) callback();
        }
    };
    struct Part {
        DrawList commands;
        bool dirty = true, running = false, visible = true;
        virtual ~Part() = default;
        virtual const void* key() const = 0;
        virtual void paint(const ElementContext&, DrawList&, Renderer&) = 0;
        virtual bool hit(Vec2) const { return false; }
        virtual bool focusable() const { return false; }
        virtual void focus(bool) {}
        virtual bool send(const Event&) { return false; }
        virtual bool modal() const { return false; }
        virtual bool editing() const { return false; }
        virtual bool acceptsPointerFocus() const { return true; }
        virtual bool hasText() const { return false; }
        virtual bool secure() const { return false; }
        virtual bool canEndEditing() { return true; }
        virtual double delay() const { return -1; }
        virtual bool shortcut(const Event&) { return false; }
        virtual bool step(float, bool) { return false; }
        virtual void quickPress(bool) {}
    };
    struct Artwork final : Part {
        Layer layer;
        const void* key() const override { return &layer; }
        void paint(const ElementContext& c, DrawList& list, Renderer& r) override {
            if (layer.paint) layer.paint(c, list, r);
        }
    };
    template<class T> struct Control final : Part {
        T item;
        const ElementContext* context = nullptr;
        std::optional<Clock::time_point> caretDeadline;
        float editorTime = 0;
        Clock::time_point editorClock = Clock::now();
        void syncClock() {
            if constexpr (requires { item.editor; } || requires { item.promptEditor(); }) {
                auto now = Clock::now();
                editorTime += std::chrono::duration<float>(now - editorClock).count();
                editorClock = now;
            }
        }
        const void* key() const override { return &item; }
        bool hit(Vec2 p) const override {
            Rect r = item.bounds();
            if (!item.state().enabled) return false;
            if constexpr (requires { item.contains(p); }) return item.contains(p);
            if (r.w <= 0 || r.h <= 0) return false;
            if constexpr (requires { item.hitTest; })
                if (item.hitTest) return item.hitTest(r, p);
            return r.contains(p);
        }
        bool focusable() const override {
            if constexpr (!requires(T& t) { t.focus(); t.blur(); }) return false;
            if constexpr (requires { item.canBecomeFocused(); }) return item.canBecomeFocused();
            return item.state().enabled;
        }
        void focus(bool on) override {
            if constexpr (requires { item.focus(); item.blur(); }) {
                if (on) item.focus(); else item.blur();
            }
        }
        bool modal() const override {
            if constexpr (requires { item.isModal(); }) return item.isModal();
            return false;
        }
        bool acceptsPointerFocus() const override {
            // Fields resolve focus against the editor and its own accessory slots.
            return !requires { item.editor; };
        }
        bool editing() const override {
            if constexpr (requires { item.promptEditor(); }) return item.promptEditor()!=nullptr;
            if constexpr (requires { item.editor.canEdit(); })
                return item.state().focused && item.editor.canEdit();
            return false;
        }
        bool hasText() const override {
            if constexpr (requires { item.promptEditor(); })
                return item.promptEditor() && !item.promptEditor()->text.empty();
            if constexpr (requires { item.editor.text.empty(); }) return !item.editor.text.empty();
            return false;
        }
        bool secure() const override {
            if constexpr (requires { item.isSecureEntry(); }) return item.isSecureEntry();
            return false;
        }
        bool canEndEditing() override {
            if constexpr (requires { item.endEditing(); }) return item.endEditing();
            return true;
        }
        double delay() const override {
            if (!caretDeadline) return -1;
            return std::max(0., std::chrono::duration<double>(*caretDeadline - Clock::now()).count());
        }
        bool send(const Event& e) override {
            if constexpr (requires { item.input(e, *context); }) return item.input(e, *context);
            else if constexpr (requires { item.input(e, editorTime); }) {
                syncClock();
                return item.input(e, editorTime);
            } else return item.input(e);
        }
        bool shortcut(const Event& e) override {
            if constexpr (requires { item.performKeyEquivalent(e); }) return item.performKeyEquivalent(e);
            return false;
        }
        void quickPress(bool reduced) override {
            // A complete click can land between two display callbacks.
            // Give its return spring one step of contact, without key repeat.
            if constexpr (requires { item.quickPress(reduced); }) item.quickPress(reduced);
            else if constexpr (std::is_base_of_v<GlassButton, T>) {
                if (!item.continuous) item.tick(1.f/60, reduced);
            } else if constexpr (std::is_same_v<T, InteractiveGlass>) item.tick(1.f/60, reduced);
        }
        bool step(float dt, bool reduced) override {
            if constexpr (requires { item.tick(dt, reduced); }) item.tick(dt, reduced);
            else if constexpr (requires { item.tick(dt); }) item.tick(dt);
            bool more = false;
            if constexpr (requires { item.needsAnimation(); }) more = item.needsAnimation();
            if constexpr (requires { item.searchPending(); }) more |= item.searchPending();
            return more;
        }
        void paint(const ElementContext& c, DrawList& list, Renderer& renderer) override {
            if constexpr (requires { item.draw(c, list, &renderer); }) item.draw(c, list, &renderer);
            else if constexpr (requires { item.draw(c, list, renderer); }) {
                syncClock();
                auto local = c;
                local.time = editorTime;
                const TextEditState* editor=nullptr;
                if constexpr (requires { item.promptEditor(); }) {
                    item.draw(c,list,renderer,editorTime);
                    editor=item.promptEditor();
                } else {
                    item.draw(local, list, renderer);
                    if constexpr (requires { item.editor.lastEditTime; }) editor=&item.editor;
                }
                caretDeadline.reset();
                if (editor && editing() && !editor->hasSelection()) {
                    float phase = std::fmod(std::max(0.f,editorTime-editor->lastEditTime),1.f);
                    float remaining = (phase < .55f ? .55f : 1.f) - phase;
                    caretDeadline = Clock::now() + std::chrono::duration_cast<Clock::duration>(
                        std::chrono::duration<float>(remaining));
                }
            } else item.draw(c, list);
        }
    };

    std::shared_ptr<Wake> wake_ = std::make_shared<Wake>();
    std::vector<std::unique_ptr<Part>> parts_;
    Part *hover_ = nullptr, *capture_ = nullptr, *focus_ = nullptr;
    bool unstepped_ = false, dirty_ = true, running_ = false, needsStep_ = true;
    bool accessibilityDirty_ = true;
    int light_ = -1, heldLight_ = -1;
    std::function<void(int)> windowAction_;
    std::optional<Clock::time_point> deadline_;
    std::function<void()> timer_;
    Stats stats_;
    ElementContext ctx_;
    std::function<bool(float)> animation_;
    bool animatedCanvas() const {
        return backdrop == BackdropStyle::TahoeMesh || backdrop == BackdropStyle::SunsetPhoto;
    }
    void mark(Part* part = nullptr) {
        accessibilityDirty_ = true;
        if (part) { part->dirty = true; needsStep_ = true; }
        if (!std::exchange(dirty_, true)) wake_->notify();
    }
    Part* modal() const {
        for (auto it = parts_.rbegin(); it != parts_.rend(); ++it)
            if ((*it)->visible && (*it)->modal()) return it->get();
        return nullptr;
    }
    Part* inputOwner() const {
        if (auto* p=modal()) return p;
        return focus_;
    }
    Part* hit(Vec2 p) const {
        for (auto it = parts_.rbegin(); it != parts_.rend(); ++it) if ((*it)->visible && (*it)->hit(p)) return it->get();
        return nullptr;
    }
    int lightAt(Vec2 p) const {
        if (window.macOSNativeWindowButtons) return -1;
        const auto& c = window.trafficLights;
        return hitTestTrafficLights(p, c.offsetX, c.offsetY, &c);
    }
    bool focus(Part* part, bool forced = false, bool pointer = false) {
        if (part && !part->focusable()) part = nullptr;
        if (part == focus_) return true;
        if (focus_) {
            if (!forced && !focus_->canEndEditing()) return false;
            focus_->focus(false);
            mark(focus_);
        }
        focus_ = part;
        if (part) { if (!pointer || part->acceptsPointerFocus()) part->focus(true); mark(part); }
        return true;
    }
    void advanceFocus(bool reverse) {
        size_t n = parts_.size(), i = reverse ? 0 : n;
        for (size_t j = 0; j < n; ++j) if (parts_[j].get() == focus_) i = j;
        for (size_t j = 0; j < n; ++j) {
            i = reverse ? (i + n - 1) % n : (i == n ? 0 : (i + 1) % n);
            if (parts_[i]->visible && parts_[i]->focusable()) { focus(parts_[i].get()); return; }
        }
        focus(nullptr);
    }
    void cancel(const Event& e) {
        ctx_.pointerDown = unstepped_ = false;
        heldLight_ = light_ = -1;
        auto* captured = std::exchange(capture_, nullptr);
        auto* hovered = std::exchange(hover_, nullptr);
        if (captured) { captured->send(e); mark(captured); }
        if (hovered && hovered != captured) { hovered->send(e); mark(hovered); }
        mark();
    }
    void hover(Part* next, const Event& e) {
        if (next == hover_) return;
        if (auto* old = std::exchange(hover_, next)) {
            Event leave = Event::signal(Event::PointerLeave);
            leave.x = e.x; leave.y = e.y;
            old->send(leave);
            mark(old);
        }
    }
    bool route(const Event& e) {
        using E = InputEvent;
        if (e.type == E::FocusLost || e.type == E::FocusGained) {
            ctx_.windowActive = e.type == E::FocusGained;
            if (!ctx_.windowActive) {
                if (auto* p = modal(); p && p != capture_ && p != hover_) { p->send(e); mark(p); }
                cancel(e);
                focus(nullptr, true);
            } else if (auto* p=modal()) p->send(e);
            invalidate();
            return false;
        }
        // A presented menu or modal sheet owns outside clicks and keyboard
        // input too. Do not let a dismissal release activate a control below.
        if (auto* p = modal()) {
            if (capture_ && capture_ != p) cancel(E::signal(E::Cancel));
            if (e.type == E::MouseMove || e.type == E::MouseDown || e.type == E::MouseUp)
                ctx_.mouse = {e.x, e.y};
            if (e.type == E::KeyDown) ctx_.showButtonFocusRings = drawsKeyboardFocus;
            if (e.type == E::MouseDown) {
                ctx_.showButtonFocusRings = false;
                ctx_.pointerDown = true;
                capture_ = p;
            }
            if (e.type == E::MouseUp || e.type == E::Cancel ||
                (e.type == E::KeyDown && e.keyCode == KeyCode::Escape)) {
                ctx_.pointerDown = false;
                capture_ = nullptr;
            }
            p->send(e);
            mark(p);
            return true;
        }
        if (e.type == E::Cancel || (e.type == E::KeyDown && e.keyCode == KeyCode::Escape &&
                                   (capture_ || heldLight_ >= 0))) {
            cancel(E::signal(E::Cancel));
            return true;
        }
        if (e.type == E::KeyDown) {
            if (capture_) return false;
            if (drawsKeyboardFocus && !ctx_.showButtonFocusRings) {
                ctx_.showButtonFocusRings = true;
                if (focus_) mark(focus_);
            }
            if (e.keyCode == KeyCode::Tab && !e.ctrl && !e.alt && !e.cmd) {
                advanceFocus(e.shift);
                return true;
            }
            for (size_t i = 0; i < parts_.size(); ++i) {
                auto* part = parts_[i].get();
                if (part->visible && part->shortcut(e)) { mark(part); return true; }
            }
            if (focus_ && focus_->send(e)) { mark(focus_); return true; }
            return false;
        }
        if (e.type == E::Scroll || e.type == E::ContextMenu) {
            if (auto* part = hit({e.x, e.y}); part && part->send(e)) { mark(part); return true; }
            return false;
        }
        if (e.type != E::MouseDown && e.type != E::MouseMove && e.type != E::MouseUp &&
            e.type != E::PointerLeave) return false;
        ++stats_.pointerEvents;
        ctx_.mouse = {e.x, e.y};
        bool leave = e.type == E::PointerLeave;
        if (e.type == E::MouseDown && ctx_.pointerDown) cancel(E::signal(E::Cancel));
        int light = leave || capture_ ? -1 : lightAt(ctx_.mouse);
        if (light_ != light) { light_ = light; mark(); }
        Part* next = capture_ ? capture_ : leave || light >= 0 || heldLight_ >= 0 ? nullptr : hit(ctx_.mouse);
        hover(next, e);
        if (e.type == E::MouseDown) {
            ctx_.pointerDown = true;
            ctx_.showButtonFocusRings = false;
            if (!focus(next,false,true)) { ctx_.pointerDown = false; return true; }
            if (light >= 0) { heldLight_ = light; mark(); return true; }
            if (!next) return false;
            mark(next);
            capture_ = next;
            unstepped_ = true;
            if (!next->send(e)) { capture_ = nullptr; return false; }
            return true;
        }
        if (e.type == E::MouseUp) {
            ctx_.pointerDown = false;
            if (heldLight_ >= 0) {
                int held = std::exchange(heldLight_, -1);
                mark();
                if (held == light && windowAction_) { auto action = windowAction_; action(held); }
                return true;
            }
            auto* owner = std::exchange(capture_, nullptr);
            if (!owner) return false;
            if (unstepped_) owner->quickPress(prefersReducedMotion());
            mark(owner);
            owner->send(e);
            // A release over a different control only transfers hover.
            auto* target = hit(ctx_.mouse);
            hover(target, e);
            if (target && target != owner) {
                Event move = E::signal(E::MouseMove);
                move.x = e.x; move.y = e.y;
                target->send(move); mark(target);
            }
            return true;
        }
        if (next) { next->send(e); mark(next); }
        return next || light >= 0 || heldLight_ >= 0;
    }

public:
    WindowConfig window;
    Insets safeArea{};
    bool rightToLeft = false;
    bool followsSystemAppearance = true;
    // A host with focusable DOM elements supplies its own keyboard indicator.
    bool drawsKeyboardFocus = true;
    BackdropStyle backdrop = BackdropStyle::PureSurface;
    DragStretchStyle defaultDragStretchStyle = DragStretchStyle::Liquid;
    AsyncImages images;
    std::function<void(float, float)> layout;
    std::function<void(const InputEvent&)> unhandled;
    // Resolve semantic labels, actions and final frames after input/layout or
    // animation. Leave unset to manage accessibilityNodes() directly.
    std::function<std::vector<AccessibilityNode>()> accessibility;

    explicit GlassApp(size_t imageBudget = 32u*1024*1024) : images(imageBudget) {
        window.title = "Liquid Glass";
        ctx_.showButtonFocusRings = false;
#if defined(__APPLE__) && TARGET_OS_IOS
        window.titlebarHeight = 0;
        window.trafficLights.visible = window.showsApplicationMenuBar = false;
#elif defined(__APPLE__)
        window.macOSNativeWindowButtons = true;
#endif
        images.setWake(wakeCallback());
    }
    GlassApp(const GlassApp&) = delete;
    GlassApp& operator=(const GlassApp&) = delete;
    const Stats& stats() const { return stats_; }
    const ElementContext& context() const { return ctx_; }
    void setRetainInactiveGlass(bool retain) {
        if (ctx_.retainInactiveGlass == retain) return;
        ctx_.retainInactiveGlass = retain;
        invalidate();
    }
    void setDarkMode(bool dark) {
        if (dark != ctx_.darkMode) { ctx_.darkMode = dark; invalidate(); }
    }
    template<class T> T& add(Rect frame = {}) {
        static_assert(requires(T& t, const T& ct) { t.frame = frame; ct.state().enabled; ct.bounds(); },
                      "GlassApp controls require frame, bounds() and state()");
        auto part = std::make_unique<Control<T>>();
        part->context = &ctx_;
        auto& item = part->item;
        item.frame = frame;
        if constexpr (requires { item.dragStretchStyle; }) item.dragStretchStyle = defaultDragStretchStyle;
        if constexpr (requires { item.animated = true; }) item.animated = true;
        parts_.push_back(std::move(part));
        mark(parts_.back().get());
        return item;
    }
    GlassButton& button(std::string label, Rect frame, std::function<void()> action) {
        auto& b = add<GlassButton>(frame);
        b.config.label = std::move(label);
        b.config.onClick = std::move(action);
        return b;
    }
    Layer& layer(Paint paint) {
        auto part = std::make_unique<Artwork>();
        auto& layer = part->layer;
        layer.paint = std::move(paint);
        parts_.push_back(std::move(part));
        mark();
        return layer;
    }
    // Recycle controls for scrolling or conditional content. Hiding a part
    // drops its retained commands, ends any gesture and stops its springs.
    template<class T> bool isVisible(const T& item) const {
        for (auto& entry : parts_) if (entry->key() == &item) return entry->visible;
        return false;
    }
    template<class T> void setVisible(const T& item, bool visible) {
        for (auto& entry : parts_) if (entry->key() == &item) {
            Part* p = entry.get();
            if (std::exchange(p->visible, visible) == visible) return;
            if (!visible) {
                if (capture_ == p || hover_ == p) cancel(Event::signal(Event::Cancel));
                else if (p->modal()) p->send(Event::signal(Event::Cancel));
                if (focus_ == p) focus(nullptr, true);
                p->running = false;
                p->commands = {};
            }
            mark(p);
            return;
        }
    }
    // Programmatic focus follows the same validation rules as Tab navigation.
    template<class T> bool requestFocus(const T& item) {
        for (auto& entry : parts_) if (entry->key() == &item) {
            auto* p = entry.get();
            if (!p->visible || !p->focusable() || (modal() && modal() != p)) return false;
            if (focus_ == p) { p->focus(true); mark(p); return true; }
            return focus(p);
        }
        return false;
    }
    bool clearFocus() { return focus(nullptr); }
    // Direct model/style edits outside event dispatch need a dependency.
    template<class T> void invalidate(const T& item) {
        for (auto& part : parts_) if (part->key() == &item) { mark(part.get()); return; }
    }
    void invalidate() {
        needsStep_ = true;
        for (auto& p : parts_) p->dirty = true;
        mark();
    }
    // Worker-safe, coalesced, and does not keep a closed application alive.
    std::function<void()> wakeCallback() const {
        return [weak = std::weak_ptr<Wake>(wake_)] {
            if (auto state = weak.lock(); state && !state->pending.exchange(true)) state->notify();
        };
    }
    void setFrameWake(std::function<void()> wake) override {
        std::lock_guard lock(wake_->mutex);
        wake_->host = std::move(wake);
    }
    // One replaceable UI-thread timer. It can rearm itself from its callback.
    void wakeAfter(double seconds, std::function<void()> action) {
        if (!std::isfinite(seconds)) return;
        deadline_ = Clock::now() + std::chrono::duration_cast<Clock::duration>(
            std::chrono::duration<double>(std::clamp(seconds, 0., 31536000.)));
        timer_ = std::move(action);
        wake_->notify();
    }
    void animate(std::function<bool(float)> step) {
        animation_ = std::move(step);
        mark();
    }
    double frameDelay() const override {
        if (dirty_ || needsStep_ || running_ || animation_ || animatedCanvas() || wake_->pending.load()) return 0;
        double result = deadline_ ? std::max(0., std::chrono::duration<double>(*deadline_ - Clock::now()).count()) : -1;
        if (auto* owner=inputOwner()) {
            double caret = owner->delay();
            if (caret >= 0 && (result < 0 || caret < result)) result = caret;
        }
        return result;
    }
    bool wantsTextInput() const override { auto* p=inputOwner(); return p && p->editing(); }
    bool secureTextInput() const override { auto* p=inputOwner(); return p && p->editing() && p->secure(); }
    bool hasTextInput() const override { auto* p=inputOwner(); return p && p->editing() && p->hasText(); }
    void onSafeAreaChanged(Insets insets, bool rtl) override {
        safeArea = insets;
        rightToLeft = rtl;
    }
    void onInterfaceStyleChanged(bool dark) override {
        if (followsSystemAppearance) setDarkMode(dark);
    }
    const WindowConfig& windowConfig() const override { return window; }
    void setViewport(float w, float h) override {
        ctx_.vpW = w; ctx_.vpH = h;
        if (layout) { layout(w, h); ++stats_.layouts; }
        invalidate();
    }
    void setWindowActionCallback(std::function<void(int)> cb) override { windowAction_ = std::move(cb); }
    bool isEmptyTitlebar(float x, float y) const override {
        return y >= 0 && y < window.titlebarHeight && !hit({x,y}) && lightAt({x,y}) < 0;
    }
    void onDisplayHeadroomChanged(float headroom) override {
        ctx_.displayHeadroom = headroom;
        invalidate();
    }
    void onSystemPreferencesChanged(const SystemPreferences&) override {
        ctx_.reducedMotion = prefersReducedMotion();
        invalidate();
    }
    void onInput(const Event& e) override {
        if (!route(e) && unhandled) unhandled(e);
    }
    void tick(float dt) override {
        if (wake_->pending.exchange(false)) { ++stats_.producerWakeups; invalidate(); }
        if (deadline_ && Clock::now() >= *deadline_) {
            deadline_.reset();
            if (auto cb = std::exchange(timer_, {})) cb();
        }
        if (auto* p=inputOwner(); p && p->delay() == 0) mark(p);
        dt = std::clamp(dt, .0001f, .1f);
        ctx_.time += dt;
        if (auto step = std::exchange(animation_, {})) {
            if (step(dt) && !animation_) animation_ = std::move(step);
        }
        bool wasRunning = running_;
        running_ = unstepped_ = needsStep_ = false;
        for (size_t i = 0; i < parts_.size(); ++i) {
            auto& p = *parts_[i];
            if (!p.visible || (!p.running && !p.dirty)) continue;
            if (p.running) ++stats_.animationSteps;
            p.running = p.step(dt, prefersReducedMotion());
            p.dirty = true;
            running_ |= p.running;
        }
        if (wasRunning && !running_) accessibilityDirty_ = true;
    }
    void buildDrawList(DrawList& out, Renderer& renderer) override {
        auto start = Clock::now();
        dirty_ = false;
        stats_.lastRebuilt = 0;
        ++stats_.frames;
        out.clear();
        out.backdrop = {ctx_.vpW, ctx_.vpH, ctx_.time, 0, uint32_t(ctx_.darkMode), uint32_t(backdrop), 0, 0};
#if defined(__EMSCRIPTEN__)
        // Embedded controls still receive FocusLost and cancel their gestures.
        // Keep painting their release springs when the webview loses focus.
        auto paintContext = ctx_;
        if (ctx_.retainInactiveGlass) paintContext.windowActive = true;
#else
        const auto& paintContext = ctx_;
#endif
        for (size_t i = 0; i < parts_.size(); ++i) {
            auto& part = *parts_[i];
            if (!part.visible) continue;
            // Synchronous frame requests may arrive between input and tick.
            // Keep work pending until a tick has picked up the new targets.
            if (part.dirty) {
                part.dirty = needsStep_;
                part.commands.clear();
                part.paint(paintContext, part.commands, renderer);
                ++stats_.lastRebuilt;
                ++stats_.componentBuilds;
            } else ++stats_.componentReuses;
            if (part.visible) detail::appendCommands(out, part.commands);
        }
        if (accessibility && std::exchange(accessibilityDirty_,false))
            setAccessibilityNodes(accessibility());
        const auto& c = window.trafficLights;
        if (!window.macOSNativeWindowButtons && c.visible)
            drawTrafficLights(ctx_, out, c.offsetX, c.offsetY, light_ >= 0, &c,
                              ctx_.windowActive, heldLight_ == light_ ? light_ : -1);
        stats_.lastCommands = out.toolbarReflections.size() +
            out.glassMain.size() + out.glassChrome.size() + out.glassOverlay.size() +
            out.glassTopLens.size() + out.backdropRects.size() + out.uiMainRects.size() +
            out.uiOverlayRects.size() + out.images.size() + out.texts.size();
        stats_.lastBuildMs = std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    }
};
} // namespace lg
