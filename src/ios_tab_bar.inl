// Included by elements.hpp. IDs, rather than display indices, own selection.
#pragma once
namespace lg::ios {

enum class TabBarPlacement { Automatic, BottomBar, TopBar, Sidebar };
enum class TabSidebarLayout { Automatic, Overlap, Tile };
enum class BottomAccessoryPlacement { Expanded, Inline };
struct Tab {
    enum class Role { Standard, Search, Prominent };
    enum class Placement { Automatic, Default, Optional, Movable, Pinned, Fixed, SidebarOnly };
    std::string id, title, image, selectedImage, subtitle;
    Badge badge;
    Role role = Role::Standard;
    Placement preferredPlacement = Placement::Automatic;
    bool enabled = true, hidden = false, hiddenByDefault = false, allowsHiding = false;
    bool automaticallyActivatesSearch = true;
    std::optional<Vec4> tintColor;
    std::string accessibilityLabel;
    ControlPainter content;
    std::function<void()> action;
};

struct TabAccessory {
    std::function<void(const ElementContext&,DrawList&,Rect,ControlState,BottomAccessoryPlacement)> content;
    std::function<void()> action;
    float height = 50;
    bool enabled = true;
    std::string accessibilityLabel;
};

struct SidebarAccessory {
    ControlPainter content;
    std::function<void()> action;
    float height = 52;
    bool enabled = true;
};

struct TabBarLayout {
    struct Slot {
        std::string id;
        Rect frame{};
        bool prominent = false;
        float opacity = 1;
    };
    Rect track{}, accessory{}, more{};
    Rect sidebarHeader{}, sidebarFooter{}, sidebarBottomBar{};
    std::vector<Slot> slots;
    std::vector<std::string> overflow;
    BottomAccessoryPlacement accessoryPlacement = BottomAccessoryPlacement::Expanded;
    TabBarPlacement placement = TabBarPlacement::BottomBar;
    const Slot* find(const std::string& id) const {
        for (auto& s : slots) if (s.id == id) return &s;
        return nullptr;
    }
};

class TabBar : public internal::BarControl {
    using Slot = TabBarLayout::Slot;
    std::vector<Tab> tabs_;
    std::string selected_, preview_;
    std::optional<std::string> prominent_;
    std::optional<TabAccessory> accessory_;
    Rect exitingAccessory_{};
    bool sidebarAvailable_ = false, dragging_ = false;
    Animated<float> prominence_{1}, accessoryReveal_{1};
    Animated<Rect> selection_{Rect{}};
    static constexpr float movement = 4;
    static std::string key(const std::string& id) { return ":" + id; }
    static bool isTab(const std::string& id) { return !id.empty() && id[0] == ':'; }
    bool eligible(const Tab& t) const {
        if (t.hidden) return false;
        if (placement() == TabBarPlacement::Sidebar) return true;
        if (t.preferredPlacement == Tab::Placement::SidebarOnly) return false;
        return !compactTabIdentifiers || std::find(compactTabIdentifiers->begin(),compactTabIdentifiers->end(),t.id)
                                         != compactTabIdentifiers->end();
    }
    const Tab* available(const std::string& id) const {
        auto tab = find(id);
        return tab && tab->enabled && eligible(*tab) ? tab : nullptr;
    }
    std::vector<const Tab*> ordered() const {
        std::vector<const Tab*> items;
        for (auto& t : tabs_) if (eligible(t)) items.push_back(&t);
        auto rank = [](auto* tab) {
            return tab->preferredPlacement == Tab::Placement::Fixed ? 0 :
                   tab->preferredPlacement == Tab::Placement::Pinned ? 2 : 1;
        };
        std::stable_sort(items.begin(),items.end(),[&](auto a, auto b) { return rank(a)<rank(b); });
        return items;
    }
    const Tab* resolvedProminent(const std::vector<const Tab*>& items) const {
        for (auto* tab : items)
            if (prominent_ ? tab->id == *prominent_ : tab->role == Tab::Role::Prominent) return tab;
        if (!prominent_)
            for (auto* tab : items)
                if (tab->role==Tab::Role::Search && tab->automaticallyActivatesSearch) return tab;
        return nullptr;
    }
    static Rect slotFrame(const TabBarLayout& plan, const std::string& id) {
        if (auto slot = plan.find(id)) return slot->frame;
        return {};
    }
    const SidebarAccessory* sidebarPart(const std::string& id) const {
        if (id=="#header" && sidebarHeader) return &*sidebarHeader;
        if (id=="#footer" && sidebarFooter) return &*sidebarFooter;
        if (id=="#bottom" && sidebarBottomBar) return &*sidebarBottomBar;
        return nullptr;
    }
    std::string target(const TabBarLayout& plan, Vec2 p) const {
        if (plan.placement==TabBarPlacement::Sidebar) {
            for (auto [id,r] : {std::pair{"#header",plan.sidebarHeader}, {"#footer",plan.sidebarFooter},
                                {"#bottom",plan.sidebarBottomBar}}) {
                auto* part=sidebarPart(id);
                if (part && part->enabled && part->action && internal::contains(r,p)) return id;
            }
        }
        if (internal::contains(plan.more,p)) return more;
        if (accessory_ && accessory_->enabled && accessory_->action && internal::contains(plan.accessory,p))
            return accessory;
        for (auto& slot : plan.slots)
            if (slot.opacity > .5f && internal::contains(slot.frame,p) && available(slot.id)) return key(slot.id);
        return {};
    }
    void reset() {
        cancelTracking();
        preview_.clear();
        dragging_ = false;
    }
    void change(const std::string& id, bool animated) {
        if (id == selected_) return;
        auto before = layout();
        auto from = selection_.running() ? selection_.value() : slotFrame(before, value());
        selected_ = id;
        auto after = layout();
        auto to = slotFrame(after, selected_);
        selection_.snap(from);
        selection_.animateTo(to, {.duration=.28f,.curve=Animation::spring(1.05f,.82f)},
                             !animated || reduced_ || !internal::visible(from) || !internal::visible(to));
    }
    bool activate(std::string id) {
        auto tab = available(id);
        if (!tab || !state_.enabled || hidden || (shouldSelect && !shouldSelect(id))) return false;
        tab = available(id);
        if (!tab) return false;
        bool reselected = id == value();
        auto callback = reselected ? onReselect : onChange;
        auto action = tab->action;
        auto search = tab->role == Tab::Role::Search && tab->automaticallyActivatesSearch ? onSearch : nullptr;
        change(id,true);
        if (callback) callback(id);
        if (action) action();
        if (search) search();
        return true;
    }
    bool invoke(const std::string& id, const TabBarLayout& plan) {
        if (id == more) {
            contextMenu.clear();
            for (auto& key : plan.overflow) if (auto tab = find(key)) {
                auto& row = contextMenu.addItem(tab->title, [this,key] { activate(key); });
                row.enabled = tab->enabled;
                row.symbol = tab->image;
                row.checked = tab->id == value();
                row.badge = tab->badge.value;
                row.subtitle = tab->subtitle;
            }
            openOverflow(plan.more,plan.placement == TabBarPlacement::BottomBar);
            return true;
        }
        if (id == accessory && accessory_ && accessory_->enabled) {
            if (auto action = accessory_->action) action();
            return true;
        }
        if (auto* part=sidebarPart(id); part && part->enabled && plan.placement==TabBarPlacement::Sidebar) {
            if (auto action=part->action) action();
            return true;
        }
        if (!isTab(id)) return false;
        auto selected = id.substr(1);
        auto* slot = plan.find(selected);
        if (slot && !slot->prominent && minimization.minimized() && selected == value()) {
            minimization.setMinimized(false);
            return true;
        }
        return activate(selected);
    }

public:
    using Item = Tab;
    TabBarPlacement preferredPlacement = TabBarPlacement::Automatic;
    std::optional<std::vector<std::string>> compactTabIdentifiers;
    std::optional<SidebarAccessory> sidebarHeader, sidebarFooter, sidebarBottomBar;
    TabSidebarLayout preferredSidebarLayout = TabSidebarLayout::Automatic;
    bool sidebarHidden = false;
    std::function<bool(std::string)> shouldSelect;
    std::function<void(std::string)> onChange, onReselect, onPreview;
    std::function<void()> onSearch;
    std::function<void(bool)> onSidebarAvailabilityChange;
    float height = 62, spacing = 8, minimumItemWidth = 54, sidebarRowHeight = 52;
    float labelSize = 10.5f, imageSize = 21;
    int maximumVisibleTabs = 5;
    bool showsLabels = true, tracksOutside = true;
    const std::vector<Tab>& tabs() const { return tabs_; }
    const Tab* find(const std::string& id) const {
        for (auto& t : tabs_) if (t.id == id) return &t;
        return nullptr;
    }
    const Tab* selectedTab() const {
        if (auto* tab=available(selected_)) return tab;
        for (auto& tab : tabs_) if (tab.enabled && eligible(tab)) return &tab;
        return nullptr;
    }
    const std::string& value() const {
        static const std::string empty;
        auto tab=selectedTab();
        return tab ? tab->id : empty;
    }
    const std::string& preview() const { return preview_.empty() ? value() : preview_; }
    std::optional<std::string> resolvedProminentIdentifier() const {
        if (auto* tab=resolvedProminent(ordered())) return tab->id;
        return {};
    }
    std::optional<std::string> prominentTabIdentifier() const { return prominent_; }
    const std::optional<TabAccessory>& bottomAccessory() const { return accessory_; }
    bool isSidebarAvailable() const { return sidebarAvailable_; }
    TabBarPlacement placement() const {
        if (preferredPlacement == TabBarPlacement::Sidebar && sidebarAvailable_ && !sidebarHidden) return TabBarPlacement::Sidebar;
        return preferredPlacement == TabBarPlacement::TopBar ? TabBarPlacement::TopBar : TabBarPlacement::BottomBar;
    }
    void setSidebarAvailable(bool available) {
        if (std::exchange(sidebarAvailable_,available) == available) return;
        reset();
        if (onSidebarAvailabilityChange) onSidebarAvailabilityChange(available);
    }
    bool setTabs(std::vector<Tab> tabs) {
        std::map<std::string,bool> ids;
        for (auto& t : tabs) if (t.id.empty() || !ids.emplace(t.id,true).second) return false;
        contextMenu.closeImmediately();
        reset();
        selection_.stop();
        tabs_ = std::move(tabs);
        focusId_.clear();
        if (!available(selected_)) {
            selected_.clear();
            for (const auto* tab : ordered()) if (tab->enabled) { selected_ = tab->id; break; }
        }
        return true;
    }
    template<class Change> bool performBatchUpdates(Change&& update) {
        auto next = tabs_;
        update(next);
        return setTabs(std::move(next));
    }
    bool setValue(const std::string& id, bool animated = false) {
        if (!available(id)) return false;
        reset();
        change(id,animated);
        return true;
    }
    bool select(const std::string& id) { return activate(id); }
    void setProminentTabIdentifier(std::optional<std::string> id, bool animated = false) {
        if (id == prominent_) return;
        prominent_ = std::move(id);
        prominence_.snap(0);
        prominence_.animateTo(1,{.duration=.22f,.curve=Animation::easeOut()}, !animated || reduced_);
    }
    void setBottomAccessory(std::optional<TabAccessory> value, bool animated = false) {
        if (held_ == accessory) reset();
        if (focusId_ == accessory) focusId_.clear();
        // Keep only the departing surface. The old model and its callbacks
        // may be destroyed as soon as the accessory is removed.
        if (!value) {
            if (!accessory_) {
                if (!animated) { exitingAccessory_={}; accessoryReveal_.snap(0); }
                return;
            }
            exitingAccessory_ = layout().accessory;
            exitingAccessory_.y -= (1-accessoryReveal_.value())*12;
            accessory_.reset();
            accessoryReveal_.animateTo(0,{.duration=.20f,.curve=Animation::easeOut()},
                                       !animated || reduced_ || !internal::visible(exitingAccessory_));
            if (!accessoryReveal_.running()) exitingAccessory_={};
            return;
        }
        if (!internal::visible(exitingAccessory_)) accessoryReveal_.snap(0);
        exitingAccessory_={};
        accessory_ = std::move(value);
        accessoryReveal_.animateTo(1,{.duration=.24f,.curve=Animation::easeOut()},
                                   !animated || reduced_ || !accessory_->enabled);
    }
    bool setTabHidden(const std::string& id, bool hide) {
        const auto* t = find(id);
        if (!t || !t->allowsHiding || t->preferredPlacement == Tab::Placement::Fixed ||
            t->preferredPlacement == Tab::Placement::Pinned || t->preferredPlacement == Tab::Placement::Movable)
            return false;
        return performBatchUpdates([&](auto& tabs) { for (auto& tab : tabs) if (tab.id == id) tab.hidden = hide; });
    }
    void resetCustomization() {
        performBatchUpdates([](auto& tabs) { for (auto& tab : tabs) if (tab.allowsHiding) tab.hidden = tab.hiddenByDefault; });
    }
    Rect bounds() const {
        if (hidden) return {};
        return {frame.x,frame.y,frame.w,frame.h > 0 ? frame.h : height};
    }
    TabBarLayout layout() const {
        TabBarLayout plan;
        auto r = bounds();
        plan.placement = placement();
        auto items = ordered();
        if (!internal::visible(r) || items.empty()) return plan;
        bool sidebar = plan.placement == TabBarPlacement::Sidebar;
        bool rtl = direction == LayoutDirection::RightToLeft;
        float t = sidebar ? 0 : minimization.progress();
        if (sidebar) {
            plan.track = r;
            float row = std::max(1.f,sidebarRowHeight);
            auto reserve=[&](const std::optional<SidebarAccessory>& item, bool header=false) {
                if (!item) return Rect{};
                float h=clampf(item->height,0,std::max(0.f,r.h-row));
                Rect slot{r.x,header ? r.y : r.bottom()-h,r.w,h};
                if (header) r.y+=h;
                r.h-=h;
                return slot;
            };
            plan.sidebarHeader=reserve(sidebarHeader,true);
            plan.sidebarBottomBar=reserve(sidebarBottomBar);
            plan.sidebarFooter=reserve(sidebarFooter);
            size_t count = size_t(std::max(1.f,std::floor(r.h/row)));
            row = std::min(row,r.h);
            for (size_t i = 0; i < items.size(); ++i) {
                if (i >= count || (i+1 == count && items.size() > count)) {
                    plan.overflow.push_back(items[i]->id);
                    if (i < count) plan.more = {r.x,r.y+i*row,r.w,row};
                } else plan.slots.push_back({items[i]->id,{r.x,r.y+i*row,r.w,row}});
            }
            return plan;
        }
        const Tab* prominent = resolvedProminent(items);
        if (prominent) std::erase(items,prominent);
        float gap = clampf(spacing,0,r.w*.1f);
        float side = prominent ? std::min(r.h, items.empty() ? r.w : r.w*.36f) : 0;
        float span = r.w - side - (prominent && !items.empty() ? gap : 0);
        size_t count = size_t(std::clamp(int(span/std::max(1.f,minimumItemWidth)),1,std::max(1,maximumVisibleTabs)));
        if (items.size() > count) {
            // Reserve More, keeping the active tab reachable after overflow selection.
            auto firstOverflow = items.begin()+count-1;
            auto current = std::find_if(firstOverflow,items.end(),[&](auto* tab) { return tab->id == value(); });
            if (current != items.end() && count > 1) std::iter_swap(firstOverflow-1,current);
            for (auto it = firstOverflow; it != items.end(); ++it) plan.overflow.push_back((*it)->id);
            items.erase(firstOverflow,items.end());
        }
        float collapsed = std::min(r.h,span);
        float w = lerpf(span,collapsed,t);
        if (!items.empty() || !plan.overflow.empty()) plan.track = {r.x,r.y,w,r.h};
        auto n = items.size() + !plan.overflow.empty();
        float itemW = n ? span/n : 0;
        auto active = std::find_if(items.begin(),items.end(),[&](auto* item){ return item->id == value(); });
        if (active == items.end()) active = items.begin();
        for (size_t i = 0; i < n; ++i) {
            bool keep = i < items.size() ? items[i] == *active : items.empty();
            Rect slot{r.x+itemW*i,r.y,itemW,r.h};
            slot = Interpolate<Rect>{}(slot,{r.x,r.y,collapsed,r.h},t);
            if (rtl) slot = internal::mirror(slot,r);
            if (i == items.size()) { if (t < .5f || keep) plan.more = slot; }
            else plan.slots.push_back({items[i]->id,slot,false,keep ? 1.f : 1-t});
        }
        if (prominent) {
            Rect slot{r.right()-side,r.y,side,r.h};
            plan.slots.push_back({prominent->id, rtl ? internal::mirror(slot,r) : slot,true,1});
        }
        if (accessory_ && accessory_->enabled && plan.placement == TabBarPlacement::BottomBar) {
            float h = std::max(0.f,accessory_->height);
            Rect above{r.x,r.y-gap-h,r.w,h};
            float left = plan.track.w > 0 ? collapsed + gap : 0;
            Rect middle{r.x+left,r.y,std::max(0.f,span-left),r.h};
            if (middle.w >= 44) {
                plan.accessory = Interpolate<Rect>{}(above,middle,t);
                if (t >= .5f) plan.accessoryPlacement = BottomAccessoryPlacement::Inline;
            } else plan.accessory = above;
            plan.accessory.y += (1-accessoryReveal_.value())*12;
        }
        if (rtl) {
            if (internal::visible(plan.track)) plan.track = internal::mirror(plan.track,r);
            if (internal::visible(plan.accessory)) plan.accessory = internal::mirror(plan.accessory,r);
        }
        return plan;
    }
    bool contains(Vec2 p) const {
        if (hidden || !state_.enabled) return false;
        return hitTest ? hitTest(bounds(),p) : !target(layout(),p).empty();
    }
    void blur() { reset(); BarControl::blur(); }
    void setHidden(bool hide) { if (hide) reset(); BarControl::setHidden(hide); }
    void setEnabled(bool value) { if (!value) reset(); BarControl::setEnabled(value); }
    bool needsAnimation() const {
        return BarControl::needsAnimation() || selection_.running() || prominence_.running() || accessoryReveal_.running();
    }
    void tick(float seconds, bool reducedMotion = false) {
        BarControl::tick(seconds,reducedMotion);
        if (reducedMotion) {
            selection_.stop();
            prominence_.snap(1);
            accessoryReveal_.snap(accessory_ ? 1 : 0);
        } else {
            selection_.tick(seconds);
            prominence_.tick(seconds);
            accessoryReveal_.tick(seconds);
        }
        if (!accessoryReveal_.running()) exitingAccessory_={};
    }
    bool input(const InputEvent& e) {
        using E = InputEvent;
        if (routeMenu(e)) return true;
        if (e.type == E::FocusLost || e.type == E::Cancel || (e.type == E::KeyDown && e.keyCode == KeyCode::Escape)) {
            bool wasPressed = state_.pressed;
            reset();
            if (e.type == E::FocusLost) blur();
            return wasPressed;
        }
        if (hidden || !state_.enabled) return false;
        auto plan = layout();
        if (e.type == E::KeyDown && state_.focused && !state_.pressed && !e.cmd && !e.ctrl && !e.alt) {
            if (e.keyCode == KeyCode::Return || e.ch == ' ') return invoke(focusId_.empty() ? key(value()) : focusId_,plan);
            auto items = ordered();
            int dir = detail::arrowDirection(e.keyCode);
            if (e.keyCode == KeyCode::DownArrow || e.keyCode == KeyCode::UpArrow ||
                direction == LayoutDirection::RightToLeft) dir = -dir;
            int index = 0;
            while (index < int(items.size()) && items[index]->id != value()) ++index;
            if (e.keyCode == KeyCode::Home) { index = -1; dir = 1; }
            if (e.keyCode == KeyCode::End) { index = int(items.size()); dir = -1; }
            if (!dir) return false;
            for (index += dir; index >= 0 && index < int(items.size()); index += dir)
                if (items[index]->enabled) {
                    focusId_ = key(items[index]->id);
                    return activate(items[index]->id);
                }
            return false;
        }
        if (e.type != E::MouseMove && e.type != E::PointerLeave && e.type != E::MouseDown && e.type != E::MouseUp)
            return false;
        Vec2 p{e.x,e.y};
        auto id = e.type == E::PointerLeave ? std::string{} : target(plan,p);
        if (e.type == E::MouseDown) {
            if (id.empty() || (hitTest && !hitTest(bounds(),p))) return false;
            press(id,p);
            if (isTab(id)) preview_ = id.substr(1);
            return true;
        }
        if (state_.pressed && isTab(held_) && tracksOutside && e.type != E::PointerLeave) {
            bool side = plan.placement == TabBarPlacement::Sidebar;
            float d = side ? e.y-touch_.pressOrigin.y : e.x-touch_.pressOrigin.x;
            dragging_ |= std::abs(d) > movement;
            if (dragging_ && !isTab(id)) {
                Rect r = bounds();
                id = target(plan,side ? Vec2{r.center().x,clampf(e.y,r.y,r.bottom())}
                                      : Vec2{clampf(e.x,r.x,r.right()),r.center().y});
            }
        }
        if (e.type == E::MouseUp) {
            if (!state_.pressed) return false;
            bool commit = id == held_ || (dragging_ && isTab(id));
            release(id,p,bounds());
            preview_.clear();
            dragging_ = false;
            if (commit) { focusId_ = id; invoke(id,plan); }
            return true;
        }
        move(id,p,bounds());
        if (state_.pressed && dragging_ && isTab(id) && preview_ != id.substr(1)) {
            preview_ = id.substr(1);
            if (onPreview) onPreview(preview_);
        }
        return state_.pressed;
    }
    void draw(const ElementContext& c, DrawList& out, Renderer* renderer = nullptr);
};

} // namespace lg::ios

namespace lg::ios {
inline void TabBar::draw(const ElementContext& parent, DrawList& out, Renderer* renderer) {
    auto c=barContext(parent);
    viewport_ = {c.vpW,c.vpH};
    if (hidden) return;
    auto plan = layout();
    auto theme = themeFor(c);
    bool side = plan.placement == TabBarPlacement::Sidebar;
    bool rtl = direction == LayoutDirection::RightToLeft;
    auto active = activeSurface();
    auto selected = plan.find(preview());
    auto activeSlot = isTab(active) ? plan.find(active.substr(1)) : nullptr;
    paintSurface(c,out,plan.track,(activeSlot && !activeSlot->prominent) || active == more,
                 side ? GlassShape::rect(26) : GlassShape::capsule());
    if (side) {
        auto paint=[&](const std::string& id,Rect box) {
            auto* item=sidebarPart(id);
            if (!item || !item->content || !internal::visible(box)) return;
            ControlState s{.hovered=hovered_==id,.pressed=held_==id,.focused=state_.focused && focusId_==id,
                           .enabled=state_.enabled && item->enabled};
            detail::PaintRange mark(out);
            if (item->action) paintContact(c,out,box.inset(5),id,false,s);
            item->content(c,out,box,s);
            mark.apply(out,s.enabled?1.f:.42f,box);
        };
        paint("#header",plan.sidebarHeader);
        paint("#footer",plan.sidebarFooter);
        paint("#bottom",plan.sidebarBottomBar);
    }
    if (internal::visible(exitingAccessory_) && plan.placement==TabBarPlacement::BottomBar) {
        detail::PaintRange mark(out);
        auto box=exitingAccessory_;
        box.y+=(1-accessoryReveal_.value())*12;
        paintSurface(c,out,box,false);
        mark.apply(out,accessoryReveal_.value(),{});
    }
    if (internal::visible(plan.accessory) && accessory_) {
        detail::PaintRange mark(out);
        paintSurface(c,out,plan.accessory,active == accessory);
        ControlState s{.hovered=hovered_==accessory,.pressed=held_==accessory,.focused=focusId_==accessory && state_.focused,
                       .enabled=state_.enabled};
        if (accessory_->content) accessory_->content(c,out,plan.accessory,s,plan.accessoryPlacement);
        mark.apply(out,accessoryReveal_.value(),{});
    }
    for (auto& slot : plan.slots) if (slot.prominent) {
        detail::PaintRange mark(out);
        paintSurface(c,out,slot.frame,key(slot.id)==active);
        mark.apply(out,prominence_.value(),{});
    }
    if (selected) {
        Rect bubble = selection_.running() && !state_.pressed && !c.reducedMotion ?
                      selection_.value() : selected->frame;
        float inset = std::min({5.f, bubble.w*.15f, bubble.h*.15f});
        bubble = bubble.inset(inset);
        if (internal::visible(bubble)) {
            auto tint = selectionColor.value_or(toolbarInk(c,c.darkMode ? .16f : .085f));
            float alpha = selected->opacity;
            if (state_.pressed && isTab(held_)) {
                auto lens = makeGlassCmd(c,bubble,std::min(bubble.w,bubble.h)/2,GlassVariant::LensKnob,
                                          {},{},true,true);
                lens.tintColor = internal::opacity(tint,.6f);
                lens.fillColor = internal::opacity(tint,.6f);
                lens.shadowAlpha = .1f;
                lens.transparency = 1-alpha;
                out.glassOverlay.push_back(lens);
            } else {
                out.uiOverlayRects.push_back(makeRectCmd(c,bubble,std::min(bubble.w,bubble.h)/2,
                                              internal::opacity(tint,alpha)));
            }
        }
    }
    for (auto& slot : plan.slots) {
        auto tab = find(slot.id);
        auto box = slot.frame;
        if (!tab || !internal::visible(box) || slot.opacity <= 0) continue;
        auto id = key(slot.id);
        ControlState s{.selected=preview() == slot.id,.hovered=id==hovered_,.pressed=state_.pressed && preview()==slot.id,
                       .focused=state_.focused && focusId_==id,.enabled=state_.enabled && tab->enabled};
        detail::PaintRange mark(out);
        if (!s.selected || (c.showButtonFocusRings && s.focused))
            paintContact(c,out,box.inset(5),id,false,s);
        if (tab->content) tab->content(c,out,box,s);
        else {
            auto image = s.selected && !tab->selectedImage.empty() ? tab->selectedImage : tab->image;
            if (image.empty() && tab->role == Tab::Role::Search) image = "sf:magnifyingglass";
            Vec4 ink = s.selected ? tab->tintColor.value_or(tintColor.value_or(theme.accentBlue))
                                  : foregroundColor.value_or(theme.textPrimary);
            bool showTitle = image.empty() || (showsLabels && !slot.prominent &&
                (side || (minimization.progress() < .6f && box.h >= 45)));
            float font = side ? 16 : labelSize;
            float iconSize = std::min({imageSize,box.w*.72f,box.h*.65f});
            float iconX = side ? (rtl ? box.right()-28 : box.x+28) : box.center().x;
            float iconY = box.center().y - (!side && showTitle ? font*.7f : 0);
            if (!image.empty()) putTextCmd(c,out,image,iconX,iconY,iconSize,
                                           s.selected ? FontWeight::Semibold : FontWeight::Medium,
                                           ink,1,2,internal::clip(box));
            if (showTitle) {
                bool subtitle = side && !tab->subtitle.empty();
                float textX = side ? (rtl ? box.right()-50 : box.x+50) : box.center().x;
                float textY = box.center().y + (side ? (subtitle ? -8.f : 0.f) : image.empty() ? 0.f : iconSize*.58f);
                float room = box.w - (side ? 70.f : 6.f);
                auto text = internal::fit(renderer,tab->title,room,font,FontWeight::Semibold);
                putTextCmd(c,out,text,textX,textY,font,FontWeight::Semibold,ink,
                           side ? (rtl ? 2 : 0) : 1,2,internal::clip(box));
                if (subtitle) putTextCmd(c,out,internal::fit(renderer,tab->subtitle,room,12,FontWeight::Regular),
                    textX,textY+17,12,FontWeight::Regular,theme.textSecondary,rtl ? 2 : 0,2,internal::clip(box));
            }
            tab->badge.draw(c,out,{side ? (rtl ? box.x+18 : box.right()-18) : iconX+iconSize*.64f,
                                    side ? box.center().y : iconY-iconSize*.41f},renderer);
        }
        mark.apply(out,slot.opacity*(s.enabled ? 1.f : .42f)*(slot.prominent ? prominence_.value() : 1.f),{});
    }
    if (internal::visible(plan.more)) {
        paintContact(c,out,plan.more.inset(5),more,false,state_);
        putTextCmd(c,out,"sf:ellipsis",plan.more.center().x,plan.more.center().y,
                   imageSize,FontWeight::Semibold,theme.textPrimary,1,2,internal::clip(plan.more));
    }
    contextMenu.draw(c,out,renderer);
}
} // namespace lg::ios
