// Included by elements.hpp. Portable iOS materials, in logical points.
#pragma once
namespace lg::ios {

enum class LayoutDirection { LeftToRight, RightToLeft };
enum class Edge { Top, Leading, Bottom, Trailing };

namespace internal {
inline bool visible(Rect r) { return r.w > 0 && r.h > 0; }
inline bool contains(Rect r, Vec2 p) { return visible(r) && r.contains(p); }
inline Rect inset(Rect r, Insets i, bool rtl = false) {
    return {r.x + (rtl ? i.trailing : i.leading), r.y + i.top,
            std::max(0.f, r.w - i.leading - i.trailing), std::max(0.f, r.h - i.top - i.bottom)};
}
inline Rect mirror(Rect r, Rect parent) {
    r.x = parent.right() - (r.right() - parent.x);
    return r;
}
inline Vec4 clip(Rect r) { return {r.x, r.y, r.w, r.h}; }
inline Vec4 opacity(Vec4 c, float a) { c.w *= clampf(a, 0, 1); return c; }
inline Rect enclosing(Rect a, Rect b) {
    float x = std::min(a.x, b.x), y = std::min(a.y, b.y);
    return {x, y, std::max(a.right(), b.right()) - x, std::max(a.bottom(), b.bottom()) - y};
}
// Join the two painted capsules, including the return spring after the
// pointer is up. Their layout rectangles and hit regions never move.
inline bool mergeSearchGlass(GlassCmdGPU& base, const GlassShapeGPU& b, float scale=1.f) {
    if (base.shapeCount!=1) return false;
    const auto& a=base.shapes[0];
    auto extent=[](const GlassShapeGPU& s) {
        return Vec2{s.hx*s.scale*s.stretchX,s.hy*s.scale*s.stretchY};
    };
    auto u=extent(a), v=extent(b);
    float radii=std::min(u.x,u.y)+std::min(v.x,v.y);
    float dx=std::max(0.f,std::abs(a.cx-b.cx)-u.x-v.x+radii);
    float dy=std::max(0.f,std::abs(a.cy-b.cy)-u.y-v.y+radii);
    float gap=std::hypot(dx,dy)-radii;
    // The cubic smooth minimum bridges a gap up to one third of k.
    // Taper its remaining influence before restoring separate shadows.
    float k=std::min(15.f*scale,5.f*(7.f*scale-gap));
    if (k<=.001f) return false;
    base.shapes[1]=b;
    base.shapeCount=2;
    base.mergeSmoothness=k;
    return true;
}
inline bool mergeCancelGlass(GlassCmdGPU& field, const GlassShapeGPU& cancel, float scale=1.f) {
    if (!mergeSearchGlass(field,cancel,scale)) return false;
    field.toolbarSurface=GlassCmdGPU::searchCancel;
    return true;
}
inline void combine(ControlState& to, ControlState from) {
    to.selected |= from.selected;
    to.focused |= from.focused;
    to.hovered |= from.enabled && from.hovered;
    to.pressed |= from.enabled && from.pressed;
    to.enabled |= from.enabled;
}
} // namespace internal

// The material is a value. Applying a modifier never changes the original.
struct Glass {
    enum class Style { Regular, Clear, Identity };
    Style style = Style::Regular;
    std::optional<Vec4> tintColor;
    bool isInteractive = false;

    bool operator==(const Glass&) const = default;
    static Glass regular() { return {}; }
    static Glass clear() { return {Style::Clear, {}, false}; }
    static Glass identity() { return {Style::Identity, {}, false}; }
    Glass tint(std::optional<Vec4> color) const {
        auto copy = *this;
        copy.tintColor = color;
        return copy;
    }
    Glass interactive(bool enabled = true) const {
        auto copy = *this;
        copy.isInteractive = enabled;
        return copy;
    }
    void apply(GlassEffect& effect) const {
        effect.identity = style == Style::Identity;
        effect.style.variant = style == Style::Clear ? GlassVariant::Clear : GlassVariant::Regular;
        effect.style.effectIsInteractive = isInteractive && !effect.identity;
        effect.style.tintColor = tintColor;
    }
};

// The portable SDF renderer supports these shapes. Circle uses the inscribed square.
struct GlassShape {
    enum class Kind { Capsule, Circle, Rectangle };
    enum class Role { Fill, Stroke, Separator };
    enum class LayoutDirectionBehavior { Fixed, Mirrors };
    static constexpr Role role = Role::Fill;
    static constexpr LayoutDirectionBehavior layoutDirectionBehavior = LayoutDirectionBehavior::Mirrors;
    Kind kind = Kind::Capsule;
    float cornerRadius = 0;
    bool operator==(const GlassShape&) const = default;
    static GlassShape capsule() { return {}; }
    static GlassShape circle() { return {Kind::Circle, 0}; }
    static GlassShape rect(float radius = 0) { return {Kind::Rectangle, std::max(0.f, radius)}; }
    static GlassShape concentric(float outerRadius, float inset, float minimum = 0) {
        return rect(concentricRadius(outerRadius, inset, minimum));
    }
    Vec2 sizeThatFits(std::optional<float> width = {}, std::optional<float> height = {}) const {
        Vec2 size{std::max(0.f,width.value_or(10)),std::max(0.f,height.value_or(10))};
        if (kind==Kind::Circle) size.x=size.y=std::min(size.x,size.y);
        return size;
    }
    Rect path(Rect r) const {
        if (kind != Kind::Circle) return r;
        float d = std::min(r.w, r.h);
        return {r.center().x - d/2, r.center().y - d/2, d, d};
    }
    float radius(Rect r) const {
        float half = std::max(0.f, std::min(r.w, r.h) * .5f);
        return kind == Kind::Rectangle ? clampf(cornerRadius, 0, half) : half;
    }
};
using DefaultGlassEffectShape = GlassShape;
using GlassEffectTransition = GlassGroup::Transition;

inline void glassEffect(const ElementContext& c, DrawList& out, Rect frame, Glass glass = {},
                        GlassShape shape = {}, ControlPainter content = {}, ControlState state = {},
                        bool overlay = false, GlassStyleOverride optics = {}) {
    if (!internal::visible(frame)) return;
    GlassEffect effect;
    glass.apply(effect);
    if (!effect.identity) {
        auto baseVariant = effect.style.variant;
        auto baseInteractive = effect.style.effectIsInteractive;
        auto baseTint = effect.style.tintColor;
        effect.style = optics;
        if (!effect.style.variant) effect.style.variant = baseVariant;
        if (!effect.style.effectIsInteractive) effect.style.effectIsInteractive = baseInteractive;
        if (!effect.style.tintColor) effect.style.tintColor = baseTint;
    }
    effect.radius = shape.radius(frame);
    effect.overlay = overlay;
    effect.draw(c, out, shape.path(frame), state);
    if (content) content(c, out, frame, state);
}

// A retained glass effect for GlassApp. A passive or identity material lets
// touches reach controls below it. The view itself has no primary action.
class GlassEffectView {
    lg::InteractiveGlass surface_;
    bool interactive() const {
        return material.isInteractive && material.style!=Glass::Style::Identity && surface_.state().enabled;
    }
public:
    Glass material;
    GlassShape shape;
    Rect frame{};
    GlassEffect effect;
    DragStretchStyle dragStretchStyle = DragStretchStyle::Liquid;
    std::function<bool(Rect,Vec2)> hitTest;
    Rect bounds() const { return shape.path(frame); }
    ControlState state() const { return surface_.state(); }
    void setEnabled(bool value) { surface_.setEnabled(value); }
    bool contains(Vec2 p) const {
        auto r=bounds();
        return interactive() && internal::visible(r) && (hitTest ? hitTest(r,p) : r.contains(p));
    }
    bool input(const InputEvent& e) {
        if (!interactive()) {
            surface_.input(InputEvent::signal(InputEvent::Cancel));
            return false;
        }
        surface_.frame=bounds();
        surface_.hitTest=hitTest;
        return surface_.input(e);
    }
    void tick(float seconds,bool reducedMotion=false) {
        if (!interactive()) surface_.input(InputEvent::signal(InputEvent::Cancel));
        surface_.dragStretchStyle=dragStretchStyle;
        surface_.tick(seconds,reducedMotion);
    }
    void quickPress(bool reducedMotion) { tick(1.f/60,reducedMotion); }
    bool needsAnimation() const { return surface_.needsAnimation(); }
    void draw(const ElementContext& c, DrawList& out) const {
        auto copy=surface_;
        copy.frame=bounds();
        copy.touchSizing=true;
        copy.effect=effect;
        material.apply(copy.effect);
        copy.effect.radius=shape.radius(frame);
        copy.dragStretchStyle=dragStretchStyle;
        copy.draw(c,out);
    }
};

// A container owns one namespace. Unnamed effects use their structural index.
// Explicit unions form one enclosing shape even at rest. Other nearby shapes
// bridge in the shader, without sharing tints or interpolation across IDs.
class GlassEffectContainer {
public:
    struct Item {
        std::string id;
        Rect frame{};
        Glass glass{};
        GlassShape shape{};
        ControlPainter content;
        ControlState state;
        std::string unionId;
        GlassEffectTransition transition = GlassEffectTransition::MatchedGeometry;
    };
    std::optional<float> spacing;
    GlassStyleOverride optics;
    bool overlay = false;
    Vec4 clip{};

private:
    struct Material { Glass glass; GlassShape shape; };
    GlassGroup group_;
    std::map<std::string, Material> materials_;
    void purge() {
        std::erase_if(materials_, [&](auto& pair) { return !group_.frame(pair.first); });
    }
public:
    explicit GlassEffectContainer(std::optional<float> distance = {}) : spacing(distance) {}
    bool update(const std::vector<Item>& items, Playback motion = {.duration=0}, bool reducedMotion = false) {
        std::vector<GlassGroup::Shape> shapes;
        shapes.reserve(items.size());
        for (auto& i : items) {
            // Different prefixes make structural indices and user strings disjoint.
            std::string key = i.id.empty() ? "#" + std::to_string(shapes.size()) : ":" + i.id;
            shapes.push_back({std::move(key), i.frame, i.unionId, i.content, i.state, i.transition});
        }
        if (!group_.update(shapes, motion, reducedMotion)) return false;
        for (size_t i = 0; i < items.size(); ++i)
            materials_[shapes[i].id] = {items[i].glass, items[i].shape};
        purge();
        return true;
    }
    std::optional<Rect> frame(const std::string& id) const { return group_.frame(":" + id); }
    bool needsAnimation() const { return group_.needsAnimation(); }
    void tick(float seconds, bool reducedMotion = false) {
        if (!needsAnimation()) return;
        group_.tick(seconds, reducedMotion);
        if (!needsAnimation()) purge();
    }
    void draw(const ElementContext& c, DrawList& out) const {
        struct Surface {
            Material material;
            Rect frame;
            std::string unionId;
            ControlState state;
            float alpha;
        };
        std::vector<Surface> surfaces;
        group_.visit([&](const auto& item, Rect r, float a, bool) {
            const auto& mat = materials_.at(item.id);
            if (!internal::visible(r) || a <= 0 || mat.glass.style == Glass::Style::Identity) return;
            Rect path = mat.shape.path(r);
            if (!item.unionId.empty()) {
                for (auto& s : surfaces) {
                    if (s.unionId != item.unionId || s.material.glass != mat.glass ||
                        s.material.shape != mat.shape || s.alpha != a) continue;
                    s.frame = internal::enclosing(s.frame, path);
                    internal::combine(s.state, item.state);
                    return;
                }
            }
            surfaces.push_back({mat, path, item.unionId, item.state, a});
        });
        auto& layer = overlay ? out.glassOverlay : out.glassMain;
        struct Batch { Glass glass; float alpha; size_t index; };
        std::vector<Batch> batches;
        for (const auto& s : surfaces) {
            GlassEffect effect;
            effect.style = optics;
            s.material.glass.apply(effect);
            effect.overlay = overlay;
            effect.clip = clip;
            effect.radius = s.material.shape.radius(s.frame);
            // A shared material must not spread one item's focus to every shape.
            auto backdrop = s.state;
            backdrop.focused = false;
            effect.draw(c, out, s.frame, backdrop);
            auto& cmd = layer.back();
            auto found = std::find_if(batches.begin(), batches.end(), [&](const Batch& b) {
                return b.glass == s.material.glass && b.alpha == s.alpha &&
                       layer[b.index].shapeCount < kMaxShapesPerGroup;
            });
            if (found != batches.end()) {
                auto& batch = layer[found->index];
                batch.shapes[batch.shapeCount++] = cmd.shapes[0];
                batch.pressAmount = std::max(batch.pressAmount, cmd.pressAmount);
                batch.hoverAmount = std::max(batch.hoverAmount, cmd.hoverAmount);
                layer.pop_back();
            } else {
                // At the midpoint of a gap g, cubic smin gives g/2 - k/6.
                // Thus a spacing of g points needs k = 3g for first contact.
                cmd.mergeSmoothness = std::max(0.f, optics.mergeSmoothness.value_or(3 * spacing.value_or(8)));
                cmd.transparency = 1 - s.alpha * (1 - cmd.transparency);
                batches.push_back({s.material.glass, s.alpha, layer.size() - 1});
            }
        }
        group_.visit([&](const auto& item, Rect r, float a, bool exiting) {
            if (exiting || !item.content || !internal::visible(r) || a <= 0) return;
            detail::PaintRange mark(out);
            item.content(c, out, r, item.state);
            mark.apply(out, a, clip.z > 0 && clip.w > 0 ?
                std::optional<Rect>{{clip.x, clip.y, clip.z, clip.w}} : std::nullopt);
        });
    }
};

} // namespace lg::ios
