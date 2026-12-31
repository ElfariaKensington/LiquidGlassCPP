// Included by elements.hpp. iOS button configurations reuse GlassButton's
// capture, key equivalents, repeat handling, selection and motion.
#pragma once
namespace lg::ios {

enum class MenuOrder { Automatic, Priority, Fixed };
enum class MenuElementSize { Automatic, Small, Medium, Large };

class Menu : public ContextMenu {
public:
    // The frame is the trigger, not the presented panel. Standalone menus
    // are inert until presented, then own keyboard and outside-click routing.
    Rect frame{};
    float preferredWidth=264;
    MenuOrder preferredMenuElementOrder=MenuOrder::Automatic;
    MenuElementSize preferredElementSize=MenuElementSize::Automatic;
    std::string identifier, title, image;
    std::vector<std::string> secondaryItemIdentifiers;
    std::optional<int> badgeCount, maximumNumberOfTitleLines;
    bool displayInline=false, destructive=false, displayAsPalette=false;
    bool presentFrom(Rect trigger,float vpW,float vpH,float width,bool trailing=false,
                     bool preferAbove=false,float gap=6) {
        return openAttached(trigger,vpW,vpH,width,trailing,preferAbove,
                            preferredMenuElementOrder==MenuOrder::Priority,gap);
    }
    bool isModal() const { return isOpen(); }
    ControlState state() const { return {.enabled=isOpen()}; }
    using ContextMenu::input;
    bool input(const InputEvent& event,const ElementContext&) {
        if (!isOpen()) return false;
        ContextMenu::input(event);
        return true;
    }
    void present(const ElementContext& c, bool popover=false) {
        auto width=std::min(c.vpW, std::max(1.f,preferredWidth));
        if (width<=0 || c.vpH<=0 || (items.empty() && !prepare)) return;
        if (popover) openPopover({frame.center().x,frame.bottom()},c.vpW,c.vpH,width);
        else presentFrom(frame,c.vpW,c.vpH,width,false,false,0);
    }
    Menu() {
        style.allowsTypeSelect = true;
        style.rowHeight = 44;
        style.fontSize = 17;
        style.subtitleSize = 13;
        style.selectionRadius = 16;
        style.menuPaddingX = 8;
        glassStyle.cornerRadius = 24;
    }
};

enum class ButtonRole { Normal, Primary, Cancel, Destructive, Confirm, Close };
enum class SymbolContentTransition { None, Automatic, Replace, DownUp, UpUp, OffUp, MagicReplace };

struct ButtonConfiguration {
    enum class Size { Mini, Small, Medium, Large, ExtraLarge };
    enum class CornerStyle { Fixed, Dynamic, Small, Medium, Large, Capsule };
    enum class TitleAlignment { Automatic, Leading, Center, Trailing };
    enum class Indicator { Automatic, None, Popup };
    enum class LineBreakMode { Clip, TruncateHead, TruncateTail, TruncateMiddle };
    struct TextAttributes {
        float size;
        FontWeight weight;
        Vec4 color;
    };
    using TextTransform = std::function<void(TextAttributes&)>;
    using ColorTransform = std::function<Vec4(Vec4)>;

    Glass material = Glass::regular().interactive();
    bool prominent = false;
    std::string title, subtitle, image;
    Size buttonSize = Size::Medium;
    CornerStyle cornerStyle = CornerStyle::Capsule;
    TitleAlignment titleAlignment = TitleAlignment::Automatic;
    Edge imagePlacement = Edge::Leading;
    LayoutDirection direction = LayoutDirection::LeftToRight;
    Indicator indicator = Indicator::Automatic;
    float imagePadding = 6, titlePadding = 2, imageReservation = 0;
    float symbolSize = 0, cornerRadius = 12, fontScale = 1;
    std::optional<FontWeight> symbolWeight;
    SymbolContentTransition symbolContentTransition = SymbolContentTransition::None;
    std::optional<Insets> contentInsets;
    std::optional<Vec4> baseForegroundColor, baseBackgroundColor;
    LineBreakMode titleLineBreakMode = LineBreakMode::TruncateTail;
    LineBreakMode subtitleLineBreakMode = LineBreakMode::TruncateTail;
    bool showsActivityIndicator = false, automaticallyUpdateForSelection = true;
    bool showsMenuAsPrimaryAction = false;
    TextTransform titleTextAttributesTransformer, subtitleTextAttributesTransformer;
    ColorTransform imageColorTransformer, activityIndicatorColorTransformer, indicatorColorTransformer;
    ControlPainter drawImage, attributedTitle, attributedSubtitle;
    GlassStyleOverride background;

    static ButtonConfiguration glass(Glass value = Glass::regular().interactive()) {
        ButtonConfiguration cfg;
        cfg.material = value;
        return cfg;
    }
    static ButtonConfiguration prominentGlass() {
        auto cfg = glass();
        cfg.prominent = true;
        return cfg;
    }
    static ButtonConfiguration clearGlass() { return glass(Glass::clear().interactive()); }
    static ButtonConfiguration prominentClearGlass() {
        auto cfg = clearGlass();
        cfg.prominent = true;
        return cfg;
    }
    void setDefaultContentInsets() { contentInsets.reset(); }
    float height() const {
        switch (buttonSize) {
            case Size::Mini: return 28;
            case Size::Small: return 34;
            case Size::Medium: return 44;
            case Size::Large: return 52;
            case Size::ExtraLarge: return 60;
        }
        return 44;
    }
    float radius(Rect r) const {
        float half = std::min(r.w, r.h) * .5f;
        switch (cornerStyle) {
            case CornerStyle::Small: return std::min(half, 8.f);
            case CornerStyle::Medium: return std::min(half, 12.f);
            case CornerStyle::Large: return std::min(half, 18.f);
            case CornerStyle::Fixed: return clampf(cornerRadius, 0, half);
            case CornerStyle::Dynamic: return clampf(cornerRadius * fontScale, 0, half);
            case CornerStyle::Capsule: return half;
        }
        return half;
    }
    ButtonConfiguration updated(ControlState state) const {
        auto result = *this;
        if (state.selected && automaticallyUpdateForSelection) result.prominent = true;
        return result;
    }
};

namespace internal {
// Delegate width measurement to the active renderer. Bare draw-list clients
// still get clips and a conservative estimate without a device or font cache.
inline float width(Renderer* renderer, const std::string& text, float size, FontWeight weight) {
    if (text.empty()) return 0;
    if (renderer) return renderer->measureTextWidth(text, size, weight);
    return size * .55f * std::count_if(text.begin(), text.end(), [](unsigned char ch) {
        return (ch & 0xc0) != 0x80;
    });
}
inline std::string fit(Renderer* renderer, const std::string& text, float room, float size, FontWeight weight,
                       ButtonConfiguration::LineBreakMode mode = ButtonConfiguration::LineBreakMode::TruncateTail) {
    using M = ButtonConfiguration::LineBreakMode;
    if (room <= 0) return {};
    if (!renderer || mode == M::Clip) return text;
    if (mode == M::TruncateTail) return renderer->fitText(text, room, size, weight);
    if (width(renderer, text, size, weight) <= room) return text;
    if (width(renderer, "…", size, weight) > room) return {};
    std::vector<size_t> positions;
    for (size_t i = 0; i < text.size(); ++i)
        if ((static_cast<unsigned char>(text[i]) & 0xc0) != 0x80) positions.push_back(i);
    positions.push_back(text.size());
    auto candidate = [&](size_t n) {
        size_t left = mode == M::TruncateMiddle ? (n + 1)/2 : 0;
        return text.substr(0, positions[left]) + "…" + text.substr(positions[positions.size()-1-(n-left)]);
    };
    size_t lo = 0, hi = positions.size()-1;
    while (lo < hi) {
        size_t mid = (lo + hi + 1)/2;
        if (width(renderer, candidate(mid), size, weight) <= room) lo = mid;
        else hi = mid-1;
    }
    return candidate(lo);
}
} // namespace internal

class Button : public GlassButton {
    mutable Vec2 viewport_{};
    bool hasMenu() const { return !menu.items.empty() || menu.prepare; }
    bool primaryMenu() const { return configuration.showsMenuAsPrimaryAction && hasMenu(); }
    float phase_ = 0, symbolPhase_ = 1;
    std::string symbol_, previousSymbol_;
    bool reduced_ = false;
    void stepSymbol(const ButtonConfiguration& cfg,float seconds) {
        auto mode=cfg.symbolContentTransition;
        if (mode==SymbolContentTransition::None || reduced_ || cfg.drawImage || cfg.showsActivityIndicator) {
            symbol_=cfg.image;
            symbolPhase_=1;
            previousSymbol_.clear();
            return;
        }
        if (symbol_!=cfg.image) {
            previousSymbol_=std::exchange(symbol_,cfg.image);
            symbolPhase_=previousSymbol_.empty() || symbol_.empty() ? 1.f : 0.f;
        }
        symbolPhase_=std::min(1.f,symbolPhase_+std::max(0.f,seconds)/.26f);
        if (symbolPhase_>=1) previousSymbol_.clear();
    }
    void label(const ButtonConfiguration& cfg, const ElementContext& c, DrawList& out, Rect r,
               ControlState state, Renderer* renderer) const {
        using A = ButtonConfiguration::TitleAlignment;
        using I = ButtonConfiguration::Indicator;
        const bool rtl = cfg.direction == LayoutDirection::RightToLeft;
        const int tier = overlay ? 2 : 1;
        const bool hasTitle = !cfg.title.empty() || cfg.attributedTitle;
        const bool hasSubtitle = !cfg.subtitle.empty() || cfg.attributedSubtitle;
        const bool hasText = hasTitle || hasSubtitle;
        const bool hasImage = cfg.showsActivityIndicator || !cfg.image.empty() || cfg.drawImage;
        const bool popup = cfg.indicator == I::Popup || (cfg.indicator == I::Automatic && cfg.showsMenuAsPrimaryAction);
        const bool vertical = cfg.imagePlacement == Edge::Top || cfg.imagePlacement == Edge::Bottom;
        float pad = hasText ? std::min(r.w * .2f, cfg.height() * .34f) : 0;
        Rect box = internal::inset(r, cfg.contentInsets.value_or(Insets{0,pad,0,pad}), rtl);
        if (!internal::visible(box)) return;
        const float baseSize = (cfg.height() < 36 ? 13.f : cfg.height() < 52 ? 16.f : 17.f) *
                               std::max(.1f, cfg.fontScale);
        auto ink = cfg.baseForegroundColor.value_or(cfg.prominent ? Vec4::hex(0xffffff) : themeFor(c).textPrimary);
        bool circle = std::abs(r.w-r.h)<1 && cfg.cornerStyle==ButtonConfiguration::CornerStyle::Capsule;
        float alpha = !state.enabled || !c.windowActive ? .4f : state.pressed ? (circle ? touchSymbolOpacity() : .78f) : 1.f;
        ButtonConfiguration::TextAttributes title{baseSize, FontWeight::Semibold, ink};
        ButtonConfiguration::TextAttributes subtitle{baseSize * .78f, FontWeight::Regular, internal::opacity(ink,.78f)};
        if (cfg.titleTextAttributesTransformer) cfg.titleTextAttributesTransformer(title);
        if (cfg.subtitleTextAttributesTransformer) cfg.subtitleTextAttributesTransformer(subtitle);
        auto color = [&](const ButtonConfiguration::ColorTransform& transform) {
            return internal::opacity(transform ? transform(ink) : ink, alpha);
        };
        detail::PaintRange mark(out);
        if (popup) {
            float side = std::min(box.w, baseSize + 4);
            putTextCmd(c, out, "sf:chevron.up.chevron.down", rtl ? box.x+side/2 : box.right()-side/2,
                       box.center().y, baseSize*.76f, FontWeight::Medium, color(cfg.indicatorColorTransformer),
                       1, tier, internal::clip(box));
            if (rtl) box.x += side;
            box.w -= side;
        }
        const float symbol = hasImage ? std::min({box.w, box.h, cfg.symbolSize > 0 ? cfg.symbolSize : baseSize*1.1f}) : 0;
        const float reservation = std::min(vertical ? box.h : box.w, std::max(symbol, cfg.imageReservation));
        const float gap = reservation > 0 && hasText ? std::max(0.f, cfg.imagePadding) : 0;
        const float titleH = hasTitle ? title.size * 1.15f : 0;
        const float subtitleH = hasSubtitle ? subtitle.size * 1.15f : 0;
        const float textH = titleH + subtitleH + (hasTitle && hasSubtitle ? cfg.titlePadding : 0);
        float room = std::max(0.f, box.w - (vertical ? 0 : reservation + gap));
        float textW = std::max(internal::width(renderer, cfg.title, title.size, title.weight),
                               internal::width(renderer, cfg.subtitle, subtitle.size, subtitle.weight));
        textW = cfg.attributedTitle || cfg.attributedSubtitle ? room : std::min(textW, room);
        float centerX = box.center().x, centerY = box.center().y;
        Vec2 icon{centerX, centerY};
        if (vertical) {
            float sign = cfg.imagePlacement == Edge::Top ? 1.f : -1.f;
            icon.y -= sign * (textH + gap)/2;
            centerY += sign * (reservation + gap)/2;
        } else {
            float sign = (cfg.imagePlacement == Edge::Leading) != rtl ? 1.f : -1.f;
            icon.x -= sign * (textW + gap)/2;
            centerX += sign * (reservation + gap)/2;
        }
        if (symbol > 0) {
            Rect imageBox{icon.x-symbol/2, icon.y-symbol/2, symbol, symbol};
            if (cfg.showsActivityIndicator) {
                ProgressTrack progress;
                progress.frame = imageBox;
                progress.style = ProgressTrack::Style::Spinning;
                progress.phase = phase_;
                progress.indeterminate = true;
                progress.fillColor = color(cfg.activityIndicatorColorTransformer);
                progress.overlay = overlay;
                progress.drawTrack = [](const auto&, auto&, Rect, ControlState) {};
                progress.draw(c, out);
            } else if (cfg.drawImage) cfg.drawImage(c, out, imageBox, state);
            else {
                auto ink=color(cfg.imageColorTransformer);
                auto paint=[&](const std::string& name,float scale,float opacity) {
                    if (opacity<=.001f || name.empty()) return;
                    putTextCmd(c,out,name,icon.x,icon.y,symbol*scale,cfg.symbolWeight.value_or(title.weight),
                               internal::opacity(ink,opacity),1,tier,internal::clip(r));
                };
                using Mode=SymbolContentTransition;
                auto mode=cfg.symbolContentTransition;
                if (cfg.image==symbol_ && symbolPhase_<1 && mode!=Mode::None && !c.reducedMotion) {
                    float t=symbolPhase_*symbolPhase_*(3-2*symbolPhase_);
                    // The portable backend draws a whole symbol. UIKit can
                    // additionally match shared layers for Magic Replace.
                    if (mode!=Mode::OffUp)
                        paint(previousSymbol_,mode==Mode::UpUp?1+t*.28f:1-t*.43f,1-t);
                    paint(symbol_,.57f+.43f*t,t);
                } else paint(cfg.image,1,1);
            }
        }
        auto alignment = cfg.titleAlignment;
        if (alignment == A::Automatic) alignment = hasImage && !vertical ? A::Leading : A::Center;
        int align = alignment == A::Center ? 1 : (alignment == A::Leading) != rtl ? 0 : 2;
        auto paintLine = [&](const std::string& text, const auto& attrs, float y, float height,
                             const ControlPainter& painter, auto lineBreak) {
            if (height <= 0 || textW <= 0) return;
            Rect slot{centerX - textW/2, y, textW, height};
            if (painter) return painter(c, out, slot, state);
            auto line = internal::fit(renderer, text, textW, attrs.size, attrs.weight, lineBreak);
            if (line.empty()) return;
            // The bitmap has transparent padding on both sides of the measured
            // advance. Center the fitted run on its ink slot so neither edge clips.
            const float advance = align == 1 ? slot.w : internal::width(renderer, line, attrs.size, attrs.weight);
            const float x = slot.center().x + (align - 1) * (slot.w - advance) / 2;
            const auto clip = lineBreak == ButtonConfiguration::LineBreakMode::Clip
                ? Vec4{slot.x, box.y, slot.w, box.h} : internal::clip(box);
            putTextCmd(c, out, line, x, slot.center().y, attrs.size, attrs.weight,
                       internal::opacity(attrs.color, alpha), 1, tier, clip);
        };
        paintLine(cfg.title, title, centerY-textH/2, titleH, cfg.attributedTitle, cfg.titleLineBreakMode);
        paintLine(cfg.subtitle, subtitle, centerY+textH/2-subtitleH, subtitleH,
                  cfg.attributedSubtitle, cfg.subtitleLineBreakMode);
        mark.apply(out, 1, r);
    }

public:
    using Configuration = ButtonConfiguration;
    Configuration configuration;
    ButtonRole role = ButtonRole::Normal;
    std::function<void(Configuration&, ControlState)> configurationUpdateHandler;
    Menu menu;
    float menuWidth = 248;
    Button() { config.label.clear(); touchSizing = true; }
    explicit Button(Configuration cfg) : Button() { configuration = std::move(cfg); }
    Rect bounds() const {
        Rect r = frame;
        if (r.h <= 0) r.h = configuration.height();
        return r;
    }
    void setViewport(float w, float h) { viewport_={w,h}; }
    bool isModal() const { return menu.isOpen(); }
    bool showMenu() {
        auto r=bounds();
        if (!state().enabled || !hasMenu() || !internal::visible(r) || viewport_.x<=0 || viewport_.y<=0)
            return false;
        float width=std::min(viewport_.x,std::max(1.f,menuWidth));
        return menu.presentFrom(r,viewport_.x,viewport_.y,width,configuration.direction==LayoutDirection::RightToLeft);
    }
    void blur() { GlassButton::blur(); menu.closeImmediately(); }
    void setEnabled(bool value) {
        GlassButton::setEnabled(value);
        if (!value) menu.closeImmediately();
    }
    bool performClick() { return primaryMenu() ? showMenu() : GlassButton::performClick(); }
    bool performKeyEquivalent(const InputEvent& e) {
        return !isModal() && matchesShortcut(e) && performClick();
    }
    bool input(const InputEvent& e,const ElementContext& c) {
        setViewport(c.vpW,c.vpH);
        return input(e);
    }
    bool input(const InputEvent& e) {
        config.height = configuration.height();
        if (menu.isOpen()) {
            if (e.type==InputEvent::FocusLost || e.type==InputEvent::Cancel) GlassButton::input(e);
            menu.input(e);
            return true;
        }
        if (e.type==InputEvent::ContextMenu && bounds().contains({e.x,e.y})) return showMenu();
        return routePress(e,[this] { return performClick(); });
    }
    Configuration baseConfiguration() const {
        auto cfg = configuration;
        if (cfg.title.empty()) cfg.title=config.label;
        if (cfg.image.empty()) cfg.image=config.icon;
        if (cfg.title.empty() && cfg.image.empty() && !cfg.attributedTitle && !cfg.drawImage) {
            if (role==ButtonRole::Close) cfg.image="sf:xmark";
            else if (role==ButtonRole::Confirm) cfg.image="sf:checkmark";
        }
        if (!cfg.baseForegroundColor && config.labelColor) cfg.baseForegroundColor=config.labelColor;
        return cfg;
    }
    Configuration updatedConfiguration() const {
        auto cfg = baseConfiguration().updated(state());
        if (role==ButtonRole::Destructive) {
            if (cfg.prominent && !cfg.baseBackgroundColor && !cfg.material.tintColor)
                cfg.baseBackgroundColor=Vec4::hex(0xd62721);
            if (!cfg.prominent && !cfg.baseForegroundColor) cfg.baseForegroundColor=Vec4::hex(0xd62721);
        }
        if (configurationUpdateHandler) configurationUpdateHandler(cfg, state());
        return cfg;
    }
    void tick(float seconds, bool reducedMotion = false) {
        reduced_ = reducedMotion;
        if (!reducedMotion)
            phase_ = std::fmod(phase_ + std::max(0.f,seconds), 1.f);
        if (menu.needsAnimation()) menu.tick(seconds);
        stepPress(seconds,reducedMotion,continuous && !primaryMenu());
        if (configurationUpdateHandler || configuration.symbolContentTransition!=SymbolContentTransition::None ||
            !symbol_.empty()) stepSymbol(updatedConfiguration(),seconds);
    }
    bool needsAnimation() const {
        if (menu.needsAnimation() || needsPressAnimation(continuous && !primaryMenu())) return true;
        if (reduced_) return false;
        if (symbolPhase_<1) return true;
        return configurationUpdateHandler ? updatedConfiguration().showsActivityIndicator :
                                            configuration.showsActivityIndicator;
    }
    void draw(const ElementContext& c, DrawList& out, Renderer* renderer = nullptr) const {
        viewport_={c.vpW,c.vpH};
        auto cfg = updatedConfiguration();
        GlassButton button = *this;
        button.frame = bounds();
        button.config.cornerRadius = cfg.radius(button.frame);
        button.config.glass = cfg.background;
        auto& optical = button.config.glass;
        if (cfg.material.style == Glass::Style::Identity) button.bordered = false;
        else if (!optical.variant) optical.variant = cfg.material.style == Glass::Style::Clear ?
                                                    GlassVariant::Clear : GlassVariant::Regular;
        optical.effectIsInteractive = cfg.material.isInteractive;
        if (cfg.baseBackgroundColor) optical.tintColor = cfg.baseBackgroundColor;
        else if (cfg.material.tintColor) optical.tintColor = cfg.material.tintColor;
        else if (cfg.prominent && !optical.tintColor) optical.tintColor = themeFor(c).accentBlue;
        if (cfg.prominent && optical.tintColor) {
            auto tint = *optical.tintColor;
            tint.w *= state().enabled ? (state().pressed ? .96f : .89f) : .42f;
            optical.tintColor = tint;
            if (!optical.fillColor) optical.fillColor = tint;
        } else if (optical.variant == GlassVariant::Clear && !optical.fillColor) {
            optical.fillColor = Vec4{};
        }
        if (!button.drawLabel) button.drawLabel = [&](const auto& ctx, auto& list, Rect r, ControlState s) {
            label(cfg, ctx, list, r, s, renderer);
        };
        button.draw(c, out);
        if (menu.isOpen() || menu.isAnimatingClose()) menu.draw(c,out,renderer);
    }
};

// SwiftUI-style reusable button styles. The action stays on the button.
struct GlassButtonStyle {
    Glass material = Glass::regular().interactive();
    void apply(ButtonConfiguration& c) const { c.material=material; c.prominent=false; }
    Button makeBody(ButtonConfiguration configuration, std::function<void()> action = {}) const {
        apply(configuration);
        Button button(std::move(configuration));
        button.config.onClick=std::move(action);
        return button;
    }
};
struct GlassProminentButtonStyle {
    void apply(ButtonConfiguration& c) const { c.material=Glass::regular().interactive(); c.prominent=true; }
    Button makeBody(ButtonConfiguration configuration, std::function<void()> action = {}) const {
        apply(configuration);
        Button button(std::move(configuration));
        button.config.onClick=std::move(action);
        return button;
    }
};

} // namespace lg::ios
