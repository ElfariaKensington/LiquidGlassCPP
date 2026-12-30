// Included by elements.hpp. Adaptive, grouped glass toolbars and navigation titles.
#pragma once
#include <climits>
#include <compare>
namespace lg::ios {

enum class ToolbarPlacement { Top, Bottom, Leading, Trailing };
enum class ToolbarItemPlacement { Leading, Principal, Trailing, TopBarPinnedTrailing, Overflow };
enum class ToolbarTitleDisplayMode { Automatic, Inline, InlineLarge, Large };

struct ToolbarItemVisibilityPriority {
    int value = 0;
    static constexpr ToolbarItemVisibilityPriority low() { return {-100}; }
    constexpr auto operator<=>(const ToolbarItemVisibilityPriority&) const = default;
    static constexpr ToolbarItemVisibilityPriority automatic() { return {}; }
    static constexpr ToolbarItemVisibilityPriority standard() { return {}; }
    static constexpr ToolbarItemVisibilityPriority high() { return {100}; }
    constexpr ToolbarItemVisibilityPriority higher() const { return {value < INT_MAX ? value + 1 : value}; }
    constexpr ToolbarItemVisibilityPriority lower() const { return {value > INT_MIN ? value - 1 : value}; }
};

struct BarButtonItem {
    enum class Style { Plain, Prominent, Destructive };
    std::string id, title, image;
    std::function<void()> action;
    ToolbarItemPlacement placement = ToolbarItemPlacement::Trailing;
    Style style = Style::Plain;
    ToolbarItemVisibilityPriority visibilityPriority;
    std::string group; // Adjacent members of a named group enter overflow together.
    Badge badge;
    std::optional<Vec4> tintColor;
    float width = 0;
    bool enabled = true, hidden = false, selected = false, togglesSelection = false;
    bool sharesBackground = true, hidesSharedBackground = false, isPaddingRemoved = false;
    AxisBehavior axisBehavior = AxisBehavior::Automatic;
    std::function<bool()> validate;
    std::string accessibilityLabel, toolTip;
    ControlPainter content;
    std::vector<ContextMenu::Item> menu;

    enum class Space { None, Fixed, Flexible };
    Space space = Space::None;
    static BarButtonItem fixedSpace(std::string id, float width = 8,
                                    ToolbarItemPlacement placement = ToolbarItemPlacement::Trailing) {
        BarButtonItem result;
        result.id=std::move(id);
        result.placement=placement;
        result.width=std::max(0.f,width);
        result.space=Space::Fixed;
        return result;
    }
    static BarButtonItem flexibleSpace(std::string id,
                                       ToolbarItemPlacement placement = ToolbarItemPlacement::Trailing) {
        auto result=fixedSpace(std::move(id),0,placement);
        result.space=Space::Flexible;
        return result;
    }
    bool isEnabled() const { return space==Space::None && enabled && (!validate || validate()); }
};

struct ToolbarLayout {
    struct Slot {
        std::string id;
        Rect frame{};
        size_t group = 0;
    };
    struct Group {
        Rect frame{};
        bool hidden = false;
        std::optional<Vec4> tint;
    };
    std::vector<Slot> slots;
    std::vector<Group> groups;
    std::vector<Rect> spacers;
    std::vector<std::string> overflow;
    Rect title{}, largeTitle{}, more{}, back{};
    bool vertical = false;
    const Slot* find(const std::string& id) const {
        for (const auto& s : slots) if (s.id == id) return &s;
        return nullptr;
    }
};

class Toolbar : public internal::BarControl {
    using Placement = ToolbarItemPlacement;
    using Style = BarButtonItem::Style;
    static constexpr const char* back = "#back";
    static constexpr const char* titleAction = "#title";
    static std::string key(const std::string& id) { return ":" + id; }
    std::vector<BarButtonItem> items_;
    std::string target(const ToolbarLayout& plan, Vec2 p) const {
        if (internal::contains(plan.more,p)) return more;
        if (internal::contains(plan.back,p) && backAction) return back;
        if (internal::contains(plan.title,p) && titleMenuProvider) return titleAction;
        for (auto& s : plan.slots) if (internal::contains(s.frame,p)) {
            auto* item = find(s.id);
            if (item && item->isEnabled()) return key(s.id);
        }
        return {};
    }
    bool invoke(const std::string& id, const ToolbarLayout& plan) {
        if (id == back) {
            if (auto action = backAction) action();
            return true;
        }
        if (id == titleAction && titleMenuProvider) {
            contextMenu.clear();
            contextMenu.items = titleMenuProvider();
            openOverflow(plan.title,placement == ToolbarPlacement::Bottom,titleAction,{});
            return true;
        }
        if (id == more) {
            contextMenu.clear();
            for (auto& name : plan.overflow) if (auto* item = find(name)) {
                auto& row = contextMenu.addItem(item->title.empty() ? item->accessibilityLabel : item->title,
                                                [this,name] { perform(name); });
                if (row.label.empty()) row.label = name;
                row.symbol = item->image;
                row.checked = item->selected;
                row.badge = item->badge.value;
                row.enabled = item->isEnabled();
                row.destructive = item->style == Style::Destructive;
                row.children = item->menu;
            }
            if (toolbarOverflowMenu) toolbarOverflowMenu(contextMenu.items);
            openOverflow(plan.more,placement == ToolbarPlacement::Bottom,more,"sf:ellipsis");
            return true;
        }
        if (id.empty() || id[0] != ':') return false;
        auto name = id.substr(1);
        auto* item = find(name);
        if (!item || !item->isEnabled()) return false;
        if (!item->menu.empty()) {
            auto slot = plan.find(name);
            if (!slot) return false;
            contextMenu.clear();
            contextMenu.items = item->menu;
            openOverflow(slot->frame,placement == ToolbarPlacement::Bottom,key(name),item->image);
            return true;
        }
        return perform(name);
    }
    bool large() const { return titleDisplayMode == ToolbarTitleDisplayMode::Large; }
public:
    using Item = BarButtonItem;
    ToolbarPlacement placement = ToolbarPlacement::Bottom;
    VerticalBehavior verticalBehavior = VerticalBehavior::Automatic;
    VerticalCompressionBehavior verticalCompressionBehavior = VerticalCompressionBehavior::Automatic;
    TitleAlignment titleAlignment = TitleAlignment::Automatic;
    ToolbarTitleDisplayMode titleDisplayMode = ToolbarTitleDisplayMode::Automatic;
    Visibility sharedBackgroundVisibility = Visibility::Automatic;
    std::string title, subtitle, largeTitle, largeSubtitle;
    ControlPainter titleView, subtitleView, largeTitleView, largeSubtitleView;
    std::function<void()> backAction;
    bool hidesBackButton = false;
    std::string backButtonTitle;
    std::function<std::vector<ContextMenu::Item>()> titleMenuProvider;
    std::function<void(std::vector<ContextMenu::Item>&)> toolbarOverflowMenu;
    float controlSize = 44, groupSpacing = 8, itemSpacing = 0, minimumTitleWidth = 72;
    float largeTitleHeight = 62, imageSize = 19, fontSize = 17;
    float reservedTabBarExtent = 0;
    std::function<void(std::string,bool)> onSelectionChange;
    bool isVertical() const {
        return verticalBehavior != VerticalBehavior::Disabled &&
               (placement == ToolbarPlacement::Leading || placement == ToolbarPlacement::Trailing);
    }
    Rect bounds() const {
        if (hidden) return {};
        return {frame.x, frame.y, frame.w > 0 ? frame.w : isVertical() ? controlSize : 0,
                frame.h > 0 ? frame.h : isVertical() ? 0 : controlSize + (large() ? largeTitleHeight : 0)};
    }
    const std::vector<Item>& items() const { return items_; }
    const Item* find(const std::string& id) const {
        for (const auto& item : items_) if (item.id == id) return &item;
        return nullptr;
    }
    bool setItems(std::vector<Item> items) {
        std::map<std::string,bool> ids;
        for (auto& item : items)
            if (item.id.empty() || !ids.emplace(item.id,true).second || !std::isfinite(item.width) || item.width<0)
                return false;
        closeMenusImmediately();
        cancelTracking();
        items_ = std::move(items);
        return true;
    }
    bool append(Item item) {
        if (item.id.empty() || find(item.id) || !std::isfinite(item.width) || item.width<0) return false;
        items_.push_back(std::move(item));
        return true;
    }
    bool remove(const std::string& id) {
        if (!find(id)) return false;
        auto name = id;
        if (key(name) == held_) cancelTracking();
        std::erase_if(items_,[&](const auto& i) { return i.id == name; });
        return true;
    }
    bool replace(Item item) {
        if (!std::isfinite(item.width) || item.width<0) return false;
        for (auto& current : items_) if (current.id == item.id) {
            if (key(item.id)==held_ && (item.hidden || !item.enabled)) cancelTracking();
            current = std::move(item);
            return true;
        }
        return false;
    }
    bool perform(const std::string& id) {
        if (hidden || !state_.enabled) return false;
        for (auto& item : items_) if (item.id == id) {
            if (item.hidden || !item.isEnabled()) return false;
            auto action = item.action;
            if (item.togglesSelection) {
                item.selected = !item.selected;
                if (auto changed = onSelectionChange) changed(item.id,item.selected);
            } else if (!action) return false;
            if (action) action();
            return true;
        }
        return false;
    }
    ToolbarLayout layout() const;
    bool contains(Vec2 p) const {
        if (hidden || !state_.enabled) return false;
        return hitTest ? hitTest(bounds(),p) : !target(layout(),p).empty();
    }
    bool input(const InputEvent& e);
    void draw(const ElementContext& c, DrawList& out, Renderer* renderer = nullptr);
};

class NavigationBar : public Toolbar {
public:
    NavigationBar() { placement = ToolbarPlacement::Top; }
};

inline ToolbarLayout Toolbar::layout() const {
    ToolbarLayout result;
    result.vertical = isVertical();
    bool vertical = result.vertical;
    auto r = bounds();
    float progress = minimization.progress();
    if (!internal::visible(r) || progress >= .999f) return result;
    bool rtl = direction == LayoutDirection::RightToLeft;
    float side = std::min(std::max(1.f,controlSize), vertical ? r.w : r.h);
    float gap = std::max(0.f,groupSpacing), inner = std::max(0.f,itemSpacing);
    float span = vertical ? r.h : r.w;
    if (vertical && verticalCompressionBehavior != VerticalCompressionBehavior::PrefersToolbarItems)
        span = std::max(0.f,span - std::max(0.f,reservedTabBarExtent));
    if (span <= 0) return result;
    if (vertical) r.x += side * progress * ((placement==ToolbarPlacement::Leading) != rtl ? -1 : 1);
    else r.y += r.h * progress * (placement == ToolbarPlacement::Bottom ? 1 : -1);
    auto box = [&](float offset, float length) {
        if (vertical) return Rect{r.x,r.y+offset,side,length};
        Rect rect{r.x+offset,r.y,length,side};
        return rtl ? internal::mirror(rect,r) : rect;
    };
    bool titleVisible = !vertical && !large() && (!title.empty() || !subtitle.empty() || titleView || subtitleView);
    float backWidth = backAction && !hidesBackButton ? std::min(span,side +
        (backButtonTitle.empty() || vertical ? 0.f : std::min(120.f,8.f*backButtonTitle.size()))) : 0;
    if (backWidth > 0) result.back = box(0,backWidth);
    float start = backWidth > 0 ? std::min(span,backWidth+gap) : 0;
    float available = span-start;
    struct Unit {
        std::vector<const Item*> items;
        Placement placement;
        float width;
        int priority;
        bool shown;
        bool spacer() const { return items.front()->space!=Item::Space::None; }
    };
    std::vector<Unit> units;
    auto itemWidth = [&](const Item& item) {
        if (item.width > 0) return item.width;
        float width = !item.image.empty() ? imageSize + 4 : std::max(1.f,internal::width(nullptr,item.title,fontSize,FontWeight::Medium));
        return item.isPaddingRemoved ? width : std::max(side,width+24);
    };
    bool overflow = bool(toolbarOverflowMenu);
    for (auto& item : items_) {
        if (item.hidden || (vertical && item.axisBehavior == AxisBehavior::HorizontalOnly)) continue;
        if (item.space!=Item::Space::None) {
            if (item.placement!=Placement::Overflow)
                units.push_back({{&item},item.placement,item.width,0,true});
            continue;
        }
        bool shown = item.placement != Placement::Overflow;
        overflow |= !shown;
        int priority = item.visibilityPriority.value;
        if (vertical && item.axisBehavior == AxisBehavior::VerticalPreferred) priority = std::max(101,priority);
        if (!item.group.empty() && !units.empty() && units.back().items.front()->group == item.group &&
            units.back().placement == item.placement) {
            auto& u = units.back();
            u.items.push_back(&item);
            u.width += inner+itemWidth(item);
            u.priority = std::max(priority,u.priority);
        } else units.push_back({{&item},item.placement,itemWidth(item),priority,shown});
    }
    auto joins = [](const Unit* previous, const Unit& u) {
        if (!previous || previous->spacer() || u.spacer() || previous->placement != u.placement ||
            !u.items.front()->group.empty() ||
            !previous->items.front()->group.empty()) return false;
        auto share = [](const Item* i) { return i->sharesBackground && !i->hidesSharedBackground && i->style==Style::Plain; };
        return share(previous->items.back()) && share(u.items.front());
    };
    auto separation = [&](const Unit* prev,const Unit& u) {
        return !prev || prev->spacer() || u.spacer() ? 0.f : joins(prev,u) ? inner : gap;
    };
    auto extent = [&](Placement placement) {
        float total = 0;
        const Unit* prev = nullptr;
        for (auto& u : units) if (u.shown && u.placement == placement) {
            total += separation(prev,u);
            total += u.width;
            prev = &u;
        }
        return total;
    };
    const float moreWidth = std::min(side,available);
    auto total = [&](float titleWidth) {
        float sum = 0;
        for (float w : {extent(Placement::Leading),extent(Placement::Principal),titleWidth,
                        extent(Placement::Trailing),overflow ? moreWidth : 0.f,extent(Placement::TopBarPinnedTrailing)})
            if (w>0) sum += (sum > 0 ? gap : 0) + w;
        return sum;
    };
    float titleWidth = titleVisible ? std::max(0.f,minimumTitleWidth) : 0;
    while (total(titleWidth) > available) {
        Unit* remove = nullptr;
        for (auto& u : units) if (u.spacer() && u.width>0) {
            float deficit=total(titleWidth)-available;
            u.width=std::max(0.f,u.width-std::max(0.f,deficit));
        }
        if (total(titleWidth)<=available) break;
        for (auto& u : units) {
            if (!u.shown || u.spacer() || u.placement == Placement::TopBarPinnedTrailing) continue;
            if (!remove || u.priority <= remove->priority) remove = &u;
        }
        if (!remove && titleWidth > 0) { titleWidth=0; continue; }
        if (!remove) {
            for (auto& u : units) if (u.shown && !u.spacer()) { remove = &u; break; }
        }
        if (!remove) break;
        remove->shown = false;
        overflow = true;
    }
    for (auto& u : units) if (!u.shown)
        for (auto* item : u.items) result.overflow.push_back(item->id);

    std::vector<Unit*> flexible;
    for (auto& u : units) if (u.items.front()->space==Item::Space::Flexible && extent(u.placement)>0)
        flexible.push_back(&u);
    if (!flexible.empty()) {
        float share=std::max(0.f,available-total(titleWidth))/flexible.size();
        for (auto* u : flexible) u->width=share;
    }
    auto add = [&](Placement placement, float at) {
        const Unit* prev = nullptr;
        for (auto& u : units) if (u.shown && u.placement==placement) {
            bool merge = joins(prev,u);
            at += separation(prev,u);
            if (u.spacer()) {
                result.spacers.push_back(box(at,u.width));
                at+=u.width;
                prev=&u;
                continue;
            }
            if (!merge) {
                auto* first = u.items.front();
                bool hide = sharedBackgroundVisibility == Visibility::Hidden ||
                    (u.items.size()==1 && first->hidesSharedBackground);
                result.groups.push_back({{},hide,{}});
            }
            auto& group = result.groups.back();
            for (size_t i=0; i<u.items.size(); ++i) {
                auto* item = u.items[i];
                float w = itemWidth(*item);
                if (i) at += inner;
                Rect slot = box(at,w);
                if (item->style==Style::Prominent) group.tint = item->tintColor.value_or(tintColor.value_or(Vec4::hex(0x007aff)));
                group.frame = internal::visible(group.frame) ? internal::enclosing(group.frame,slot) : slot;
                result.slots.push_back({item->id,slot,result.groups.size()-1});
                at += w;
            }
            prev = &u;
        }
    };
    float leading = extent(Placement::Leading);
    if (leading > 0) { add(Placement::Leading,start); start += leading+gap; }
    float end = span;
    auto takeEnd = [&](float w) {
        end -= w;
        float at = end;
        end -= gap;
        return at;
    };
    float pinned = extent(Placement::TopBarPinnedTrailing);
    if (pinned>0) add(Placement::TopBarPinnedTrailing,takeEnd(pinned));
    if (overflow && moreWidth>0) result.more = box(takeEnd(moreWidth),moreWidth);
    float trailing = extent(Placement::Trailing);
    if (trailing>0) add(Placement::Trailing,takeEnd(trailing));
    float principal = extent(Placement::Principal);
    if (principal>0) {
        float at = clampf((span-principal)/2,start,std::max(start,end-principal-titleWidth));
        add(Placement::Principal,at);
        start = at+principal+gap;
    }
    if (titleVisible && end > start) {
        if (titleAlignment != TitleAlignment::Leading && titleDisplayMode != ToolbarTitleDisplayMode::InlineLarge) {
            float margin = std::max(start,span-end);
            if (span-2*margin >= std::min(titleWidth,end-start)) { start=margin; end=span-margin; }
        }
        result.title = box(start,end-start);
    }
    if (large() && !vertical) result.largeTitle = {r.x,r.y+side,r.w,std::max(0.f,r.h-side)};
    return result;
}

} // namespace lg::ios

namespace lg::ios {
inline bool Toolbar::input(const InputEvent& e) {
    using E = InputEvent;
    if (routeMenu(e)) return true;
    if (e.type == E::FocusLost || e.type == E::Cancel || (e.type == E::KeyDown && e.keyCode == KeyCode::Escape)) {
        bool held = state_.pressed;
        cancelTracking();
        if (e.type==E::FocusLost) blur();
        return held;
    }
    if (hidden || !state_.enabled) return false;
    auto plan = layout();
    if (e.type == E::KeyDown && state_.focused && !state_.pressed && !e.cmd && !e.alt && !e.ctrl) {
        std::vector<std::pair<float,std::string>> order;
        auto add = [&](Rect r, std::string id) {
            if (internal::visible(r)) order.emplace_back(plan.vertical ? r.y : r.x,std::move(id));
        };
        add(plan.back,back);
        add(plan.more,more);
        if (titleMenuProvider) add(plan.title,titleAction);
        for (auto& s : plan.slots) if (find(s.id)->isEnabled()) add(s.frame,key(s.id));
        if (order.empty()) return false;
        std::sort(order.begin(),order.end());
        auto it = std::find_if(order.begin(),order.end(),[&](auto& pair) { return pair.second==focusId_; });
        if (e.keyCode==KeyCode::Return || e.ch==' ' || e.keyCode==KeyCode::KeypadEnter)
            return invoke(it==order.end() ? order.front().second : focusId_,plan);
        int dir = detail::arrowDirection(e.keyCode);
        if (e.keyCode==KeyCode::UpArrow || e.keyCode==KeyCode::DownArrow) dir = -dir;
        if (e.keyCode==KeyCode::Home) focusId_ = order.front().second;
        else if (e.keyCode==KeyCode::End) focusId_ = order.back().second;
        else if (dir) {
            int n = int(order.size());
            int i = it==order.end() ? (dir > 0 ? -1 : n) : int(it-order.begin());
            focusId_ = order[(i+dir+n)%n].second;
        } else return false;
        return true;
    }
    if (e.type!=E::MouseDown && e.type!=E::MouseUp && e.type!=E::MouseMove &&
        e.type!=E::PointerLeave && e.type!=E::ContextMenu) return false;
    Vec2 p{e.x,e.y};
    auto id = e.type == E::PointerLeave ? std::string{} : target(plan,p);
    if (e.type == E::MouseDown) {
        if (id.empty() || (hitTest && !hitTest(bounds(),p))) return false;
        press(id,p);
        return true;
    }
    if (e.type == E::ContextMenu) {
        if (id.empty() || (id[0]==':' && find(id.substr(1))->menu.empty())) return false;
        return (id == more || id == titleAction || id[0]==':') && invoke(id,plan);
    }
    if (e.type == E::MouseUp) {
        if (!state_.pressed) return false;
        bool commit = !id.empty() && id==held_;
        release(id,p,bounds());
        if (commit) invoke(id,plan);
        return true;
    }
    move(id,p,bounds());
    return state_.pressed;
}

inline void Toolbar::draw(const ElementContext& parent, DrawList& out, Renderer* renderer) {
    auto c=barContext(parent);
    viewport_ = {c.vpW,c.vpH};
    if (hidden) return;
    auto plan = layout();
    detail::PaintRange mark(out);
    auto theme = themeFor(c);
    auto active = activeSurface();
    auto foreground = foregroundColor.value_or(theme.textPrimary);
    bool rtl = direction == LayoutDirection::RightToLeft;
    bool morphingActive = morphingMenu.isActive() && !morphingAnchorId_.empty();
    auto morphingSlot = morphingActive && morphingAnchorId_[0]==':' ? plan.find(morphingAnchorId_.substr(1)) : nullptr;
    auto activeSlot = !active.empty() && active[0]==':' ? plan.find(active.substr(1)) : nullptr;
    SurfaceMotion motion;
    for (size_t i=0; i<plan.groups.size(); ++i) {
        auto& group = plan.groups[i];
        if (group.hidden) continue;
        if (morphingSlot && morphingSlot->group==i && group.frame==morphingSlot->frame) continue;
        bool responding = activeSlot && activeSlot->group==i;
        auto pose = paintSurface(c,out,group.frame,responding,{},group.tint);
        if (responding) motion = pose;
    }
    for (auto& slot : plan.slots) {
        auto& item = *find(slot.id);
        auto id = key(item.id);
        if (morphingActive && id == morphingAnchorId_) continue;
        auto pose = activeSlot && activeSlot->group==slot.group ? motion : SurfaceMotion{};
        auto r = pose.translated(slot.frame);
        detail::ControlContent content(out);
        ControlState s{.selected=item.selected,.hovered=id==hovered_,.pressed=id==held_,
                       .focused=state_.focused && id==focusId_,.enabled=state_.enabled && item.isEnabled()};
        const auto& group=plan.groups[slot.group];
        bool single = !group.hidden && group.frame==slot.frame && material.style!=Glass::Style::Identity;
        paintContact(c,out,r.inset(3),id,s.selected,s,!single);
        if (item.content) item.content(c,out,r,s);
        else {
            auto color = item.style == Style::Prominent ? Vec4::hex(0xffffff) :
                         item.tintColor.value_or(item.style==Style::Destructive ? Vec4::hex(0xff3b30) : foreground);
            if (!s.enabled) color.w *= .4f;
            else if (s.pressed) color.w *= .72f;
            bool icon = !item.image.empty();
            auto text = icon ? item.image : internal::fit(renderer,item.title,r.w-4,fontSize,FontWeight::Medium);
            if (!text.empty()) putTextCmd(c,out,text,r.center().x,r.center().y,icon?imageSize:fontSize,
                                          FontWeight::Medium,color,1,2,internal::clip(r));
        }
        item.badge.draw(c,out,{rtl ? r.x+5 : r.right()-5,r.y+4},renderer);
        pose.apply(content,out);
    }
    auto special = [&](Rect r, const std::string& id, const std::string& image, const std::string& label) {
        if (!internal::visible(r)) return;
        if (morphingActive && id == morphingAnchorId_) return;
        auto pose = paintSurface(c,out,r,active==id);
        r = pose.translated(r);
        detail::ControlContent content(out);
        paintContact(c,out,r.inset(3),id,false,state_,material.style==Glass::Style::Identity);
        bool hasText = !label.empty() && !plan.vertical;
        float center = !hasText ? r.center().x : rtl ? r.right()-19 : r.x+19;
        putTextCmd(c,out,image,center,r.center().y,imageSize,FontWeight::Semibold,foreground,1,2,internal::clip(r));
        if (hasText) putTextCmd(c,out,internal::fit(renderer,label,r.w-40,fontSize,FontWeight::Medium),
            rtl ? r.right()-32 : r.x+32,r.center().y,fontSize,FontWeight::Medium,foreground,rtl?2:0,2,internal::clip(r));
        pose.apply(content,out);
    };
    special(plan.more,more,"sf:ellipsis",{});
    special(plan.back,back,rtl ? "sf:chevron.right" : "sf:chevron.left",backButtonTitle);
    auto heading = [&](Rect r, bool big) {
        if (!internal::visible(r)) return;
        bool leading = big || titleAlignment == TitleAlignment::Leading ||
                       titleDisplayMode == ToolbarTitleDisplayMode::InlineLarge;
        int align = leading ? (rtl ? 2 : 0) : 1;
        float x = leading ? (rtl ? r.right() : r.x) : r.center().x;
        const auto& label = big && !largeTitle.empty() ? largeTitle : title;
        const auto& sub = big && !largeSubtitle.empty() ? largeSubtitle : subtitle;
        auto& primary = big && largeTitleView ? largeTitleView : titleView;
        auto& secondary = big && largeSubtitleView ? largeSubtitleView : subtitleView;
        bool hasSub = !sub.empty() || secondary;
        float titleSize = big ? 33 : titleDisplayMode == ToolbarTitleDisplayMode::InlineLarge ? 22 : fontSize;
        float subHeight = hasSub ? std::min(r.h*.4f,big ? 21.f : 16.f) : 0.f;
        Rect top{r.x,r.y,r.w,r.h-subHeight}, bottom{r.x,r.bottom()-subHeight,r.w,subHeight};
        if (primary) primary(c,out,top,state_);
        else putTextCmd(c,out,internal::fit(renderer,label,r.w,titleSize,FontWeight::Bold),x,
                        top.center().y,titleSize,big ? FontWeight::Bold : FontWeight::Semibold,
                        foreground,align,2,internal::clip(top));
        if (secondary) secondary(c,out,bottom,state_);
        else if (hasSub) putTextCmd(c,out,internal::fit(renderer,sub,r.w,big ? 15 : 12,FontWeight::Regular),x,
            bottom.center().y,big ? 15 : 12,FontWeight::Regular,theme.textSecondary,align,2,internal::clip(bottom));
    };
    heading(plan.title,false);
    heading(plan.largeTitle,true);
    mark.apply(out,(state_.enabled ? 1.f : .55f)*(1-minimization.progress()),{});
    drawMenu(c,out,renderer);
}
} // namespace lg::ios
