// Included by elements.hpp. Fluid droplet-morphing iOS Liquid Glass menu with
// 2-shape SDF cap merging, sliding touch-tracking highlight capsule, and live
// liquid drag-stretch interaction.
#pragma once
#include <array>
namespace lg::ios {

class MorphingMenu {
public:
    using Item = ContextMenu::Item;

    struct Style {
        // Geometry & layout
        float width = 250.0f;
        float cornerRadius = 30.0f;
        float padding = 12.0f;
        float rowHeight = 36.0f;
        float captionHeight = 28.0f;
        float captionOnlyHeight = 30.0f;
        float dividerHeight = 10.0f;
        float horizontalInset = 14.0f;
        float iconFrameWidth = 18.0f;
        float iconSpacing = 12.0f;
        float openGap = 12.0f;
        float edgeMargin = 8.0f;
        float mergeSmoothness = 28.0f;

        // Typography
        float fontSize = 14.0f;
        float iconSize = 15.0f;
        float captionFontSize = 12.0f;
        float triggerIconSize = 19.0f;

        // Motion & interaction
        float openDurationMs = 290.0f;
        float closeDurationMs = 310.0f;
        float reversalDurationMs = 180.0f;
        bool interactiveDragStretch = true;
        DragStretchStyle dragStretchStyle = DragStretchStyle::Liquid;
        float pressScale = 1.032f;
        bool trackingCapsuleHighlight = true;
        float highlightRowScale = 1.02f;
        bool promoteFirstItem = false;
        bool drawTriggerIcon = true;

        // Color & optical overrides
        std::optional<Vec4> textColor;
        std::optional<Vec4> secondaryColor;
        std::optional<Vec4> destructiveColor;
        std::optional<Vec4> dividerColor;
        std::optional<Vec4> highlightFillColor;
        std::optional<Vec4> triggerInkColor;
        GlassVariant glassVariant = GlassVariant::Menu;
        GlassStyleOverride glass;
    };

    std::vector<Item> items;
    std::string caption;
    std::string triggerSymbol = "sf:ellipsis";
    Style style;
    std::function<void(const Item&)> onSelect;
    std::function<void()> onClose;
    std::function<void()> prepare;

    Item& addItem(std::string label, std::function<void()> action = {}) {
        Item item;
        item.label = std::move(label);
        item.action = std::move(action);
        return items.emplace_back(std::move(item));
    }
    Item& addSeparator() { return items.emplace_back(); }
    void clear() { items.clear(); }

    bool isOpen() const { return open_; }
    bool isActive() const { return open_ || animating_; }
    bool isModal() const { return open_; }
    Rect anchorBounds() const { return anchor_; }
    Rect bounds() const { return isActive() ? panelRectForPose(currentPose()) : Rect{}; }

    size_t presentedItemCount() const {
        rebuildLayoutCache();
        size_t count = 0;
        for (const auto& entry : entries_) {
            if (entry.kind == Entry::Kind::Command) ++count;
        }
        return count;
    }

    const Item* presentedItem(size_t index) const {
        rebuildLayoutCache();
        size_t seen = 0;
        for (const auto& entry : entries_) {
            if (entry.kind != Entry::Kind::Command) continue;
            if (seen++ == index) return &items[entry.itemIndex];
        }
        return nullptr;
    }

    Rect presentedItemRect(size_t index) const {
        if (!isActive()) return {};
        rebuildLayoutCache();
        Rect panel = panelRectForPose(currentPose());
        size_t seen = 0;
        for (const auto& entry : entries_) {
            if (entry.kind != Entry::Kind::Command) continue;
            if (seen++ == index) {
                return {panel.x + style.padding, panel.y + style.padding + entry.y,
                        std::max(0.0f, panel.w - 2.0f * style.padding), entry.h};
            }
        }
        return {};
    }

    bool activatePresentedItem(size_t index) {
        rebuildLayoutCache();
        size_t seen = 0;
        for (size_t i = 0; i < entries_.size(); ++i) {
            if (entries_[i].kind != Entry::Kind::Command) continue;
            if (seen++ == index) return activateEntry(i, false);
        }
        return false;
    }

    bool openFrom(Rect anchor, float vpW, float vpH, bool trailing = false,
                  bool preferAbove = false, std::string anchorSymbol = {},
                  std::optional<Vec4> anchorInk = {}, bool reducedMotion = false) {
        if (prepare) prepare();
        if (!internal::visible(anchor)) return false;
        rebuildLayoutCache();
        if (entries_.empty()) return false;

        anchor_ = anchor;
        viewport_ = {vpW, vpH};
        trailing_ = trailing;
        above_ = preferAbove;
        if (!anchorSymbol.empty()) activeTriggerSymbol_ = std::move(anchorSymbol);
        else activeTriggerSymbol_ = triggerSymbol;
        activeTriggerInk_ = anchorInk;

        setOpenState(true, reducedMotion);
        return true;
    }

    bool reopen(bool reducedMotion = false) {
        if (!animating_ || open_) return false;
        setOpenState(true, reducedMotion);
        return true;
    }

    void close(bool reducedMotion = false) {
        if (!open_) return;
        setOpenState(false, reducedMotion);
        if (onClose) onClose();
    }

    void closeImmediately() {
        bool wasOpen = open_;
        open_ = false;
        animating_ = false;
        hasReversal_ = false;
        elapsedMs_ = 0.0f;
        trackingPointer_ = false;
        selectedEntry_ = kNoSelection;
        pillVisibleTarget_ = 0.0f;
        pillAlphaSpring_.snap(0.0f);
        pillScaleSpring_.snap(0.96f);
        menuTouch_.reset();
        for (auto& s : rowScales_) s.snap(1.0f);
        if (wasOpen && onClose) onClose();
    }

    bool needsAnimation() const {
        if (animating_) return true;
        if (menuTouch_.moving() || pillYSpring_.moving() ||
            pillAlphaSpring_.moving() || pillScaleSpring_.moving()) return true;
        for (const auto& s : rowScales_) if (s.moving()) return true;
        return false;
    }

    void tick(float seconds, bool reducedMotion = false) {
        rebuildLayoutCache();
        ensureRowSprings();
        if (animating_) {
            elapsedMs_ += std::max(0.0f, seconds) * 1000.0f;
            float duration = hasReversal_
                ? std::max(1.0f, style.reversalDurationMs)
                : std::max(1.0f, open_ ? style.openDurationMs : style.closeDurationMs);
            if (elapsedMs_ >= duration) {
                animating_ = false;
                hasReversal_ = false;
                elapsedMs_ = 0.0f;
            }
        }
        bool dragEnabled = open_ && !animating_ && style.interactiveDragStretch;
        menuTouch_.step(seconds, dragEnabled, reducedMotion,
                        std::max(1.0f, style.pressScale), 1.0f, style.dragStretchStyle);
        pillAlphaSpring_.target = pillVisibleTarget_;
        pillScaleSpring_.target = (pillVisibleTarget_ > 0.5f) ? 1.0f : 0.96f;
        for (size_t i = 0; i < rowScales_.size(); ++i) {
            bool activeRow = !reducedMotion && selectedEntry_ == static_cast<int>(i);
            rowScales_[i].target = activeRow ? std::max(1.0f, style.highlightRowScale) : 1.0f;
        }
        if (reducedMotion) {
            pillYSpring_.snap(pillYSpring_.target);
            pillAlphaSpring_.snap(pillAlphaSpring_.target);
            pillScaleSpring_.snap(pillScaleSpring_.target);
            for (auto& s : rowScales_) s.snap(s.target);
        } else if (seconds > 0.0f) {
            pillYSpring_.step(seconds);
            pillAlphaSpring_.step(seconds);
            pillScaleSpring_.step(seconds);
            for (auto& s : rowScales_) s.step(seconds);
        }
    }

    bool input(const InputEvent& e, bool reducedMotion = false) {
        if (!open_) return false;
        rebuildLayoutCache();

        if (e.type == InputEvent::KeyDown) {
            if (e.keyCode == KeyCode::Escape) {
                close(reducedMotion);
                return true;
            }
            if (e.keyCode == KeyCode::DownArrow || e.keyCode == KeyCode::UpArrow) {
                stepSelection(e.keyCode == KeyCode::DownArrow ? 1 : -1);
                return true;
            }
            if ((e.keyCode == KeyCode::Return || e.keyCode == KeyCode::KeypadEnter || e.ch == ' ') &&
                selectedEntry_ >= 0 && static_cast<size_t>(selectedEntry_) < entries_.size()) {
                activateEntry(static_cast<size_t>(selectedEntry_), reducedMotion);
                return true;
            }
            return true;
        }

        if (e.type == InputEvent::Cancel || e.type == InputEvent::FocusLost) {
            trackingPointer_ = false;
            menuTouch_.reset();
            setSelection(kNoSelection);
            if (e.type == InputEvent::FocusLost) close(reducedMotion);
            return true;
        }

        if (e.type != InputEvent::MouseDown && e.type != InputEvent::MouseMove &&
            e.type != InputEvent::MouseUp && e.type != InputEvent::PointerLeave) {
            return true;
        }

        Vec2 p{e.x, e.y};
        Pose pose = currentPose();
        Rect panel = panelRectForPose(pose);

        if (e.type == InputEvent::MouseDown) {
            if (!panel.contains(p)) {
                close(reducedMotion);
                return true;
            }
            if (pose.labels > 0.85f) {
                trackingPointer_ = true;
                if (style.interactiveDragStretch) menuTouch_.onPointerDown(p);
                setSelection(hitEntry(p, panel));
            }
            return true;
        }
        if (e.type == InputEvent::MouseMove) {
            if (trackingPointer_) {
                if (style.interactiveDragStretch) menuTouch_.onPointerMove(p, panel.contains(p), panel);
                setSelection(hitEntry(p, panel));
            }
            return true;
        }
        if (e.type == InputEvent::MouseUp) {
            if (trackingPointer_) {
                if (style.interactiveDragStretch) menuTouch_.onPointerUp(p, panel.contains(p), panel);
                int idx = hitEntry(p, panel);
                trackingPointer_ = false;
                setSelection(kNoSelection);
                if (idx >= 0 && static_cast<size_t>(idx) < entries_.size()) {
                    activateEntry(static_cast<size_t>(idx), reducedMotion);
                } else if (!panel.contains(p)) {
                    close(reducedMotion);
                }
            }
            return true;
        }
        if (e.type == InputEvent::PointerLeave) {
            if (!trackingPointer_) setSelection(kNoSelection);
            return true;
        }
        return true;
    }

    void draw(const ElementContext& c, DrawList& out, Renderer* renderer = nullptr) const {
        if (!isActive()) return;
        rebuildLayoutCache();
        if (entries_.empty()) return;

        Pose pose = currentPose();
        Rect panel = panelRectForPose(pose);
        bool presented = (!animating_ && open_);
        float targetR = style.glass.cornerRadius.value_or(style.cornerRadius);
        float radius = presented
            ? targetR
            : (pose.radius + (targetR - 30.0f) * clampf(pose.labels, 0.0f, 1.0f));
        radius = std::min(std::max(0.0f, radius), std::min(panel.w, panel.h) * 0.5f);

        DrawList::ScopedOverlayGroup layer(out, DrawList::OverlayLayer::Menu);

        GlassInteractionState::Pose menuDrag{};
        if (presented && style.interactiveDragStretch && !c.reducedMotion) {
            menuDrag = menuTouch_.pose(panel, true, style.dragStretchStyle, true);
            panel.x += menuDrag.offset.x;
            panel.y += menuDrag.offset.y;
        }

        // 1. Liquid Glass morphing surface (+ 2-shape SDF cap bridge on close)
        GlassVariant variant = style.glass.variant.value_or(style.glassVariant);
        auto cmd = makeGlassCmd(c, panel, radius, variant);
        if (variant == GlassVariant::Menu) cmd.menuSurface = 1u;
        applyGlassOverride(cmd, style.glass, variant == GlassVariant::LensKnob);
        // Preserve animated morph radius while still respecting open target corner radius
        cmd.shapes[0].radius = std::min(radius, std::min(cmd.shapes[0].hx, cmd.shapes[0].hy));
        if (presented && style.interactiveDragStretch && !c.reducedMotion &&
            style.glass.effectIsInteractive != false) {
            cmd.shapes[0].scale = menuDrag.scale;
            cmd.shapes[0].stretchX = menuDrag.stretch.x;
            cmd.shapes[0].stretchY = menuDrag.stretch.y;
            cmd.pressAmount = menuTouch_.effectivePress(true);
            cmd.hoverAmount = menuTouch_.effectiveHover(true);
            menuTouch_.applyShinePoint(cmd);
        }
        if (pose.cap > 0.005f) {
            float capBase = std::min(anchor_.w, anchor_.h);
            float capDia = capBase * clampf(pose.cap, 0.0f, 1.0f);
            Vec2 ctr = anchor_.center();
            cmd.shapes[1] = {ctr.x, ctr.y, capDia * 0.5f, capDia * 0.5f, capDia * 0.5f, 1.0f, 1.0f, 1.0f};
            cmd.shapeCount = 2;
            cmd.mergeSmoothness = style.glass.mergeSmoothness.value_or(style.mergeSmoothness);
        }
        out.glassOverlay.push_back(cmd);

        // 2. Trigger icon fading smoothly out on open and back in on close
        if (style.drawTriggerIcon && pose.icons > 0.01f && !activeTriggerSymbol_.empty()) {
            Vec4 col = style.triggerInkColor.value_or(
                activeTriggerInk_.value_or(themeFor(c).textPrimary));
            col.w *= clampf(pose.icons, 0.0f, 1.0f);
            putTextCmd(c, out, activeTriggerSymbol_, anchor_.center().x, anchor_.center().y,
                       style.triggerIconSize, FontWeight::Medium, col, 1, 2);
        }

        // 3. Content (clipped to morphing bounds while animating, stretched with drag when open)
        if (pose.labels > 0.01f && panel.w > 24.0f && panel.h > 24.0f) {
            detail::ControlContent menuContent(out);
            const float alpha = clampf(pose.labels, 0.0f, 1.0f);
            const Vec4 clip = presented ? Vec4{0, 0, 0, 0} : Vec4{panel.x, panel.y, panel.w, panel.h};
            const bool dark = c.darkMode;

            Vec4 ink = style.textColor.value_or(
                dark ? Vec4::rgba(1.00f, 1.00f, 1.00f, 0.94f)
                     : Vec4::rgba(0.102f, 0.110f, 0.125f, 1.0f));
            Vec4 secondary = style.secondaryColor.value_or(
                dark ? Vec4::rgba(1.00f, 1.00f, 1.00f, 0.58f)
                     : Vec4::rgba(0.357f, 0.376f, 0.412f, 1.0f));
            Vec4 danger = style.destructiveColor.value_or(
                dark ? Vec4::hex(0xFF453A)
                     : Vec4::rgba(0.745f, 0.235f, 0.235f, 1.0f));
            Vec4 dividerC = style.dividerColor.value_or(
                dark ? Vec4::rgba(1.00f, 1.00f, 1.00f, 0.14f)
                     : Vec4::rgba(0.102f, 0.110f, 0.125f, 0.10f));
            Vec4 pillFill = style.highlightFillColor.value_or(
                dark ? Vec4::rgba(1.0f, 1.0f, 1.0f, 0.15f)
                     : Vec4::rgba(0.0f, 0.0f, 0.0f, 0.095f));
            ink.w *= alpha;
            secondary.w *= alpha;
            danger.w *= alpha;
            dividerC.w *= alpha;

            const float pad = style.padding;
            const float rowH = style.rowHeight;

            if (style.trackingCapsuleHighlight) {
                float pAlpha = clampf(pillAlphaSpring_.value, 0.0f, 1.0f) * alpha;
                if (pAlpha > 0.005f) {
                    float pScale = clampf(pillScaleSpring_.value, 0.90f, 1.04f);
                    float baseW = std::max(0.0f, panel.w - 2.0f * pad);
                    float pillW = baseW * pScale;
                    float pillH = rowH * pScale;
                    float pillCx = panel.x + panel.w * 0.5f;
                    float pillCy = panel.y + pad + pillYSpring_.value + rowH * 0.5f;
                    Rect pillRect{pillCx - pillW * 0.5f, pillCy - pillH * 0.5f, pillW, pillH};
                    Vec4 fill = pillFill;
                    fill.w *= pAlpha;
                    out.uiOverlayRects.push_back(
                        makeRectCmd(c, pillRect, pillH * 0.5f, fill, {}, 0.0f, {}, 0.0f, 0.0f, clip));
                }
            }

            for (size_t i = 0; i < entries_.size(); ++i) {
                const auto& entry = entries_[i];
                float y = panel.y + pad + entry.y;
                if (entry.kind == Entry::Kind::Divider) {
                    float inset = pad + 10.0f;
                    Rect sep{panel.x + inset, y + entry.h * 0.5f - 0.5f,
                             std::max(0.0f, panel.w - 2.0f * inset), 1.0f};
                    out.uiOverlayRects.push_back(
                        makeRectCmd(c, sep, 0.5f, dividerC, {}, 0.0f, {}, 0.0f, 0.0f, clip));
                    continue;
                }
                if (entry.kind == Entry::Kind::Caption) {
                    const std::string& text = entry.itemIndex == kCaptionSlot
                        ? caption : items[entry.itemIndex].label;
                    float x = panel.x + pad + style.horizontalInset;
                    float availW = std::max(40.0f, panel.right() - x - pad - style.horizontalInset);
                    std::string fitted = renderer
                        ? renderer->fitText(text, availW, style.captionFontSize, FontWeight::Medium)
                        : text;
                    putTextCmd(c, out, fitted, x, y + entry.h * 0.5f, style.captionFontSize,
                               FontWeight::Medium, secondary, 0, 2, clip);
                    continue;
                }
                const auto& item = items[entry.itemIndex];
                float rowScale = (i < rowScales_.size()) ? rowScales_[i].value : 1.0f;
                Vec4 color = item.textColor.value_or(item.destructive ? danger : ink);
                if (item.textColor) color.w *= alpha;
                if (!item.enabled) color.w *= 0.42f;
                float cy = y + entry.h * 0.5f;
                float leadX = panel.x + pad + style.horizontalInset;
                const std::string& sym = item.displayedImage();
                float textX = leadX;
                if (!sym.empty() || hasAnyIcon_) {
                    if (!sym.empty()) {
                        float iconCx = leadX + style.iconFrameWidth * 0.5f;
                        putTextCmd(c, out, sym, iconCx, cy, style.iconSize,
                                   FontWeight::Medium, color, 1, 2, clip, rowScale);
                    }
                    textX = leadX + style.iconFrameWidth + style.iconSpacing;
                }
                float rightReserve = pad + style.horizontalInset + (item.checked ? 22.0f : 0.0f);
                float availW = std::max(40.0f, panel.right() - textX - rightReserve);
                std::string label = renderer
                    ? renderer->fitText(item.label, availW, style.fontSize, FontWeight::Regular)
                    : item.label;
                putTextCmd(c, out, label, textX, cy, style.fontSize,
                           FontWeight::Regular, color, 0, 2, clip, rowScale);
                if (item.checked && !item.onSymbol.empty()) {
                    putTextCmd(c, out, item.onSymbol, panel.right() - pad - style.horizontalInset - 6.0f,
                               cy, style.iconSize - 1.0f, FontWeight::Semibold, color, 1, 2, clip, rowScale);
                }
            }

            if (presented && style.interactiveDragStretch && !c.reducedMotion) {
                menuContent.transform(out, panel.center(), menuDrag.contentScale());
            }
        }
    }

private:
    static constexpr int kNoSelection = -1;
    static constexpr size_t kCaptionSlot = static_cast<size_t>(-1);

    struct Pose {
        float gap = 0, top = 0, width = 44, height = 44, radius = 22;
        float icons = 1, labels = 0, cap = 0;

        static constexpr Pose rest() { return {0, 0, 44, 44, 22, 1, 0, 0}; }
        static constexpr Pose open() { return {12, 0, 250, 386, 30, 0, 1, 0}; }

        Pose blended(const Pose& b, float f) const {
            auto mix = [f](float x, float y) { return x + (y - x) * f; };
            return {
                mix(gap, b.gap), mix(top, b.top), mix(width, b.width), mix(height, b.height),
                mix(radius, b.radius), mix(icons, b.icons), mix(labels, b.labels), mix(cap, b.cap)
            };
        }

        static Pose sample(float ms, bool expanding, float durationMs) {
            struct Keyframe { float ms; Pose pose; };
            static constexpr std::array<Keyframe, 12> kOpening = {{
                {0,   {0,   0,  44,  44,  22, 1.00f, 0.00f, 0.00f}},
                {18,  {-3, -2,  50,  49,  25, 0.65f, 0.00f, 0.00f}},
                {45,  {1,   1,  44,  44,  23, 0.25f, 0.00f, 0.00f}},
                {64,  {6,   8,  56,  54,  27, 0.00f, 0.00f, 0.00f}},
                {104, {13, 43, 118, 157,  59, 0.00f, 0.00f, 0.00f}},
                {123, {14, 45, 147, 196,  73, 0.00f, 0.00f, 0.00f}},
                {148, {10, 43, 186, 270,  93, 0.00f, 0.12f, 0.00f}},
                {173, {11, 41, 212, 307, 106, 0.00f, 0.42f, 0.00f}},
                {198, {13, 34, 231, 338, 110, 0.00f, 0.68f, 0.00f}},
                {223, {14, 23, 242, 360,  90, 0.00f, 0.84f, 0.00f}},
                {248, {11,  8, 248, 378,  60, 0.00f, 0.97f, 0.00f}},
                {290, {12,  0, 250, 386,  30, 0.00f, 1.00f, 0.00f}},
            }};
            static constexpr std::array<Keyframe, 10> kClosing = {{
                {0,   {12,  0, 250, 386,  30, 0.00f, 1.00f, 0.00f}},
                {35,  {12,  0, 244, 371,  64, 0.00f, 0.74f, 0.00f}},
                {68,  {14,  4, 207, 309, 103, 0.00f, 0.28f, 0.00f}},
                {100, {19, 27, 157, 220,  78, 0.00f, 0.03f, 0.15f}},
                {130, {20, 39, 119, 164,  59, 0.00f, 0.00f, 0.32f}},
                {162, {20, 37,  86, 109,  43, 0.10f, 0.00f, 0.63f}},
                {195, {15, 27,  60,  75,  30, 0.77f, 0.00f, 0.88f}},
                {230, {10, 18,  42,  51,  21, 1.00f, 0.00f, 1.00f}},
                {263, {8,  16,  32,  38,  16, 1.00f, 0.00f, 1.00f}},
                {310, {12, 18,   4,   4,   2, 1.00f, 0.00f, 1.00f}},
            }};
            const float refDur = expanding ? 290.0f : 310.0f;
            const float scaledMs = ms * (refDur / std::max(1.0f, durationMs));
            if (expanding) {
                for (size_t i = 0; i + 1 < kOpening.size(); ++i) {
                    if (scaledMs <= kOpening[i + 1].ms) {
                        float f = clampf((scaledMs - kOpening[i].ms) /
                                         (kOpening[i + 1].ms - kOpening[i].ms), 0.0f, 1.0f);
                        return kOpening[i].pose.blended(kOpening[i + 1].pose, f);
                    }
                }
                return open();
            }
            for (size_t i = 0; i + 1 < kClosing.size(); ++i) {
                if (scaledMs <= kClosing[i + 1].ms) {
                    float f = clampf((scaledMs - kClosing[i].ms) /
                                     (kClosing[i + 1].ms - kClosing[i].ms), 0.0f, 1.0f);
                    return kClosing[i].pose.blended(kClosing[i + 1].pose, f);
                }
            }
            return rest();
        }
    };

    struct Entry {
        enum class Kind { Command, Divider, Caption };
        Kind kind = Kind::Command;
        size_t itemIndex = 0;
        float y = 0.0f;
        float h = 36.0f;
    };

    bool open_ = false;
    bool animating_ = false;
    bool hasReversal_ = false;
    float elapsedMs_ = 0.0f;
    Pose reversal_{};

    Rect anchor_{0, 0, 44, 44};
    Vec2 viewport_{400, 800};
    bool trailing_ = false;
    bool above_ = false;
    std::string activeTriggerSymbol_;
    std::optional<Vec4> activeTriggerInk_;

    GlassInteractionState menuTouch_{};
    bool trackingPointer_ = false;
    int selectedEntry_ = kNoSelection;
    float pillVisibleTarget_ = 0.0f;
    Spring1D pillYSpring_{0.0f, 0.22f, 0.88f};
    Spring1D pillAlphaSpring_{0.0f, 0.16f, 1.0f};
    Spring1D pillScaleSpring_{0.96f, 0.16f, 1.0f};
    std::vector<Spring1D> rowScales_;

    mutable std::vector<Entry> entries_;
    mutable float contentHeight_ = 0.0f;
    mutable bool hasAnyIcon_ = false;

    void setOpenState(bool next, bool reducedMotion) {
        if (open_ == next) return;
        if (animating_) {
            reversal_ = currentPose();
            hasReversal_ = true;
        } else {
            hasReversal_ = false;
        }
        open_ = next;
        trackingPointer_ = false;
        selectedEntry_ = kNoSelection;
        pillVisibleTarget_ = 0.0f;
        menuTouch_.reset();
        if (reducedMotion) {
            animating_ = false;
            hasReversal_ = false;
            elapsedMs_ = 0.0f;
        } else {
            animating_ = true;
            elapsedMs_ = 0.0f;
        }
    }

    void rebuildLayoutCache() const {
        entries_.clear();
        hasAnyIcon_ = false;
        float y = 0.0f;
        bool promoted = false;
        bool captionInserted = false;

        std::vector<size_t> visibleIdx;
        visibleIdx.reserve(items.size());
        for (size_t i = 0; i < items.size(); ++i) {
            if (items[i].hidden) continue;
            visibleIdx.push_back(i);
            if (!items[i].isSeparator() && !items[i].isSectionHeader && !items[i].displayedImage().empty()) {
                hasAnyIcon_ = true;
            }
        }

        auto appendCaption = [&](bool afterPromoted) {
            if (caption.empty() || captionInserted) return;
            float h = afterPromoted ? style.captionHeight : style.captionOnlyHeight;
            entries_.push_back({Entry::Kind::Caption, kCaptionSlot, y, h});
            y += h;
            captionInserted = true;
        };

        for (size_t k = 0; k < visibleIdx.size(); ++k) {
            size_t i = visibleIdx[k];
            const auto& item = items[i];
            if (style.promoteFirstItem && !promoted && !item.isSeparator() && !item.isSectionHeader) {
                float h = item.height.value_or(style.rowHeight);
                entries_.push_back({Entry::Kind::Command, i, y, h});
                y += h;
                promoted = true;
                if (k + 1 < visibleIdx.size() || !caption.empty()) {
                    entries_.push_back({Entry::Kind::Divider, 0, y, style.dividerHeight});
                    y += style.dividerHeight;
                    appendCaption(true);
                }
                continue;
            }
            if (!promoted && !captionInserted) {
                appendCaption(false);
            }
            if (item.isSeparator()) {
                entries_.push_back({Entry::Kind::Divider, 0, y, style.dividerHeight});
                y += style.dividerHeight;
            } else if (item.isSectionHeader) {
                float h = item.height.value_or(style.captionHeight);
                entries_.push_back({Entry::Kind::Caption, i, y, h});
                y += h;
            } else {
                float h = item.height.value_or(style.rowHeight);
                entries_.push_back({Entry::Kind::Command, i, y, h});
                y += h;
            }
        }
        if (!captionInserted) appendCaption(promoted);
        contentHeight_ = y;
    }

    void ensureRowSprings() {
        if (rowScales_.size() != entries_.size()) {
            rowScales_.assign(entries_.size(), Spring1D{1.0f, 0.20f, 0.88f});
        }
    }

    void setSelection(int next) {
        if (next == selectedEntry_) return;
        int prev = selectedEntry_;
        selectedEntry_ = next;
        if (next >= 0 && static_cast<size_t>(next) < entries_.size()) {
            float targetY = entries_[static_cast<size_t>(next)].y;
            if (prev == kNoSelection) pillYSpring_.snap(targetY);
            else pillYSpring_.target = targetY;
            pillVisibleTarget_ = 1.0f;
        } else {
            pillVisibleTarget_ = 0.0f;
        }
    }

    void stepSelection(int delta) {
        if (entries_.empty()) return;
        int n = static_cast<int>(entries_.size());
        int cur = selectedEntry_;
        for (int step = 0; step < n; ++step) {
            cur = (cur < 0) ? (delta > 0 ? 0 : n - 1) : ((cur + delta + n) % n);
            const auto& entry = entries_[static_cast<size_t>(cur)];
            if (entry.kind == Entry::Kind::Command && items[entry.itemIndex].enabled) {
                setSelection(cur);
                return;
            }
        }
    }

    int hitEntry(Vec2 p, Rect panel) const {
        float lx = p.x - panel.x;
        float ly = p.y - panel.y - style.padding;
        if (lx < 6.0f || lx > panel.w - 6.0f || ly < 0.0f || ly >= contentHeight_) return kNoSelection;
        for (size_t i = 0; i < entries_.size(); ++i) {
            const auto& entry = entries_[i];
            if (ly >= entry.y && ly < entry.y + entry.h) {
                if (entry.kind == Entry::Kind::Command && items[entry.itemIndex].enabled) {
                    return static_cast<int>(i);
                }
                return kNoSelection;
            }
        }
        return kNoSelection;
    }

    bool activateEntry(size_t entryIdx, bool reducedMotion) {
        if (entryIdx >= entries_.size() || entries_[entryIdx].kind != Entry::Kind::Command) return false;
        const auto itemCopy = items[entries_[entryIdx].itemIndex];
        if (!itemCopy.enabled) return false;
        if (!itemCopy.keepsMenuPresented) close(reducedMotion);
        if (itemCopy.action) itemCopy.action();
        if (onSelect) onSelect(itemCopy);
        return true;
    }

    Pose currentPose() const {
        if (!animating_) return open_ ? Pose::open() : Pose::rest();
        if (hasReversal_) {
            float t = clampf(elapsedMs_ / std::max(1.0f, style.reversalDurationMs), 0.0f, 1.0f);
            float f = 1.0f - std::pow(1.0f - t, 3.0f);
            return reversal_.blended(open_ ? Pose::open() : Pose::rest(), f);
        }
        return Pose::sample(elapsedMs_, open_, open_ ? style.openDurationMs : style.closeDurationMs);
    }

    float targetOpenHeight() const {
        float natural = contentHeight_ + 2.0f * style.padding;
        float avail = viewport_.y > 0.0f
            ? (above_ ? (anchor_.bottom() - style.edgeMargin) : (viewport_.y - anchor_.y - style.edgeMargin))
            : natural;
        return std::max(44.0f, std::min(natural, std::max(120.0f, avail)));
    }

    Rect panelRectForPose(const Pose& pose) const {
        float targetW = std::max(120.0f, style.width);
        float targetH = targetOpenHeight();
        float baseW = std::max(1.0f, anchor_.w);
        float baseH = std::max(1.0f, anchor_.h);

        float w = pose.width;
        if (w > 44.0f) w = baseW + (w - 44.0f) * ((targetW - baseW) / (250.0f - 44.0f));
        else w = w * (baseW / 44.0f);

        float h = pose.height;
        if (h > 44.0f) h = baseH + (h - 44.0f) * ((targetH - baseH) / (386.0f - 44.0f));
        else h = h * (baseH / 44.0f);
        h = std::min(targetH, h);

        float gapScale = style.openGap / 12.0f;
        float gap = pose.gap * gapScale;
        float x = trailing_
            ? (anchor_.right() - gap - w)
            : (anchor_.x + gap);
        if (viewport_.x > 0.0f) {
            x = clampf(x, style.edgeMargin, std::max(style.edgeMargin, viewport_.x - w - style.edgeMargin));
        }

        float y = above_
            ? (anchor_.bottom() - pose.top - h)
            : (anchor_.y + pose.top);
        if (viewport_.y > 0.0f) {
            y = clampf(y, style.edgeMargin, std::max(style.edgeMargin, viewport_.y - h - style.edgeMargin));
        }
        return {x, y, w, h};
    }
};

} // namespace lg::ios
