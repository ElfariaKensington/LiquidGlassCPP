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
    // Express travel in slots so a resize or an RTL layout never leaves
    // an absolute screen coordinate in the spring.
    Spring1D travel_{0,.21f,.76f}, lift_{0,.42f,.82f};
    LiquidGelWobble gel_;
    bool gliding_ = false, horizontal_ = true;
    float grab_ = 0, pointer_ = 0;
    static constexpr float movement = 4;
    float axis(Vec2 p) const { return horizontal_ ? p.x : p.y; }
    float pitch(Rect box) const { return std::max(1.f,horizontal_ ? box.w : box.h); }
    float location(const TabBarLayout& plan,Rect box) const {
        return (axis(box.center())-axis(plan.track.center()))/pitch(box);
    }
    void beginGlide(const TabBarLayout& plan, Vec2 p) {
        auto slot = plan.find(preview());
        if (!slot || slot->prominent || !material.isInteractive || material.style==Glass::Style::Identity ||
            !internal::visible(slot->frame)) return;
        horizontal_ = plan.placement!=TabBarPlacement::Sidebar;
        auto current = plan.find(value());
        auto from = current && !current->prominent ? current : slot;
        if (!gliding_) travel_.snap(location(plan,from->frame));
        selection_.stop();
        pointer_=axis(p);
        grab_=pointer_-axis(slot->frame.center());
        travel_.target=location(plan,slot->frame);
        gel_.reset();
        gel_.step(1.f/60,pointer_,true,true);
        gliding_=true;
    }
    void glide(const TabBarLayout& plan,Vec2 p) {
        auto origin=plan.find(held_.substr(1));
        if (!gliding_ || !origin || origin->prominent) return;
        pointer_=axis(p);
        auto box=origin->frame;
        float half=pitch(box)/2;
        float center=axis(plan.track.center());
        float limit=std::max(0.f,pitch(plan.track)/2-half);
        float raw=pointer_-grab_-center;
        float bounded=clampf(raw,-limit,limit);
        float edge=GlassInteractionState::resisted((raw-bounded)*.35f,8.f);
        travel_.target=(bounded+edge)/pitch(box);
    }
    void returnGlide() {
        if (!gliding_) return;
        auto plan=layout();
        auto slot=plan.find(value());
        if (slot && !slot->prominent && horizontal_==(plan.placement!=TabBarPlacement::Sidebar)) {
            travel_.target=location(plan,slot->frame);
        } else {
            gliding_=false;
            lift_.snap(0);
        }
    }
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
    void reset(bool rebound = false) {
        const auto returning = rebound ? activeSurface() : std::string{};
        cancelTracking();
        if (!returning.empty()) returning_=returning;
        preview_.clear();
        dragging_ = false;
        returnGlide();
    }
    void change(const std::string& id, bool animated) {
        if (id == selected_) return;
        auto before = layout();
        auto from = selection_.running() ? selection_.value() : slotFrame(before, value());
        selected_ = id;
        auto after = layout();
        auto to = slotFrame(after, selected_);
        if (gliding_) {
            returnGlide();
            if (!animated) { gliding_=false; lift_.snap(0); }
            if (gliding_) return;
        }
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
            openOverflow(plan.more,plan.placement == TabBarPlacement::BottomBar,more,"sf:ellipsis");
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
    // The most recent standard tab can remain visible while Search detaches.
    std::optional<std::string> minimizedTabIdentifier;
    // An optional trailing tab separates from a full-width rail when
    // minimization makes room for an inline bottom accessory.
    std::optional<std::string> minimizedProminentIdentifier;
    std::optional<SidebarAccessory> sidebarHeader, sidebarFooter, sidebarBottomBar;
    TabSidebarLayout preferredSidebarLayout = TabSidebarLayout::Automatic;
    bool sidebarHidden = false;
    std::function<bool(std::string)> shouldSelect;
    std::function<void(std::string)> onChange, onReselect, onPreview;
    std::function<void()> onSearch;
    std::function<void(bool)> onSidebarAvailabilityChange;
    GlassStyleOverride lensGlass;
    float height = 62, spacing = 8, minimumItemWidth = 54, sidebarRowHeight = 52;
    float labelSize = 10.5f, imageSize = 21;
    bool stretchesRail = false; // Carry the whole rail and its moving selection during a drag.
    float accessoryOpacity = 1; // Preserve layout during transitions to a larger surface.
    // Optional visual spacing for wide bottom rails. Keep the original full
    // hit regions and move the traveling lens with the painted labels.
    float contentInset = 0, selectionInset = 5, selectionExpansion = 0;
    FontWeight labelWeight = FontWeight::Semibold;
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
        closeMenusImmediately();
        reset();
        selection_.stop();
        gliding_=false;
        lift_.snap(0);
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
        bool splitting = !prominent && minimizedProminentIdentifier && t>0 &&
            plan.placement==TabBarPlacement::BottomBar && items.size()>1 &&
            items.back()->id==*minimizedProminentIdentifier &&
            items.size()<=size_t(std::max(1,maximumVisibleTabs)) &&
            r.w>=items.size()*std::max(1.f,minimumItemWidth);
        if (splitting) prominent=items.back();
        if (prominent) std::erase(items,prominent);
        // Finish narrowing before descending. Interpolating both dimensions
        // at once would pass the accessory through the tab labels.
        float narrow=splitting ? clampf(t/.60f,0,1) : t;
        float drop=splitting ? clampf((t-.60f)/.40f,0,1) : t;
        if (splitting) {
            narrow=narrow*narrow*(3-2*narrow);
            drop=drop*drop*(3-2*drop);
        }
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
        float w = lerpf(splitting?r.w:span,collapsed,narrow);
        if (!items.empty() || !plan.overflow.empty()) plan.track = {r.x,r.y,w,r.h};
        auto n = items.size() + !plan.overflow.empty();
        float itemW = n ? (splitting ? r.w/(n+1) : span/n) : 0;
        auto active = std::find_if(items.begin(),items.end(),[&](auto* item){ return item->id == value(); });
        if (active==items.end() && minimizedTabIdentifier)
            active=std::find_if(items.begin(),items.end(),[&](auto* item){return item->id==*minimizedTabIdentifier;});
        if (active == items.end()) active = items.begin();
        for (size_t i = 0; i < n; ++i) {
            bool keep = i < items.size() ? items[i] == *active : items.empty();
            Rect slot{r.x+itemW*i,r.y,itemW,r.h};
            slot = Interpolate<Rect>{}(slot,{r.x,r.y,collapsed,r.h},narrow);
            if (rtl) slot = internal::mirror(slot,r);
            if (i == items.size()) { if (t < .5f || keep) plan.more = slot; }
            else plan.slots.push_back({items[i]->id,slot,false,keep ? 1.f : splitting ? clampf(1-1.7f*narrow,0,1) : 1-t});
        }
        if (prominent) {
            Rect slot{r.right()-side,r.y,side,r.h};
            if (splitting) slot=Interpolate<Rect>{}({r.right()-itemW,r.y,itemW,r.h},slot,narrow);
            plan.slots.push_back({prominent->id, rtl ? internal::mirror(slot,r) : slot,true,1});
        }
        if (accessory_ && accessory_->enabled && plan.placement == TabBarPlacement::BottomBar) {
            float h = std::max(0.f,accessory_->height);
            Rect above{r.x,r.y-gap-h,r.w,h};
            float left = plan.track.w > 0 ? collapsed + gap : 0;
            Rect middle{r.x+left,r.y,std::max(0.f,span-left),r.h};
            if (middle.w >= 44) {
                plan.accessory = Interpolate<Rect>{}(above,middle,narrow);
                if (splitting) {
                    plan.accessory.y=lerpf(above.y,middle.y,drop);
                    plan.accessory.h=lerpf(above.h,middle.h,drop);
                }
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
        return (gliding_ && (travel_.moving() || lift_.moving() || lift_.target!=float(state_.pressed && !reduced_)
                || (state_.pressed && (gel_.wobble.moving() || std::abs(gel_.dragVelX)>.01f)))) ||
               BarControl::needsAnimation() || selection_.running() || prominence_.running() || accessoryReveal_.running();
    }
    void tick(float seconds, bool reducedMotion = false) {
        BarControl::tick(seconds,reducedMotion);
        if (gliding_) {
            if (reducedMotion) {
                travel_.snap(travel_.target);
                lift_.snap(0);
                gel_.reset();
            } else {
                travel_.step(seconds);
                lift_.target=state_.pressed;
                lift_.response=state_.pressed ? .28f : .31f;
                lift_.dampingRatio=.82f;
                lift_.step(seconds);
                gel_.step(seconds,pointer_,state_.pressed,state_.pressed);
            }
            if (!state_.pressed && !lift_.moving() && !travel_.moving()) gliding_=false;
        }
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
            reset(e.type!=E::FocusLost);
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
            if (isTab(id)) {
                preview_ = id.substr(1);
                if (auto slot=plan.find(preview_); slot && slot->prominent) {
                    auto item=find(slot->id);
                    touch_.searchContact=item && item->role==Tab::Role::Search;
                    gliding_=false;
                    lift_.snap(0);
                    preview_.clear();
                } else beginGlide(plan,p);
            }
            return true;
        }
        // The circular button beside the rail captures its own gesture.
        // Pulling it over a tab cannot transfer the press to that tab.
        if (state_.pressed && !preview_.empty() && isTab(held_) && tracksOutside && e.type != E::PointerLeave) {
            bool side = plan.placement == TabBarPlacement::Sidebar;
            float d = side ? e.y-touch_.pressOrigin.y : e.x-touch_.pressOrigin.x;
            dragging_ |= std::abs(d) > movement;
            if (dragging_ && gliding_) {
                glide(plan,p);
                // Detached Search has its own capture. A horizontal drag
                // originating on the strip cannot accidentally open it.
                auto r=plan.track;
                auto u=axis(p)-grab_;
                auto projected=side ? Vec2{r.center().x,clampf(u,r.y+.01f,r.bottom()-.01f)}
                                    : Vec2{clampf(u,r.x+.01f,r.right()-.01f),r.center().y};
                id=target(plan,projected);
            } else if (dragging_ && !isTab(id)) {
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
            returnGlide();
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
    const bool glideActive=gliding_ && !c.reducedMotion && c.windowActive && horizontal_!=side;
    const float lift=glideActive ? clampf(lift_.value,0,1) : 0;
    Rect track=plan.track;
    if (!side && internal::visible(track)) {
        float grow=std::min(7.f,spacing*.85f)*lift;
        track=track.inset(-grow,-lift);
    }
    // Spread only the painted items as the rail expands. Slot frames
    // and capture coordinates stay unchanged for both layout directions.
    float spread=track.w/std::max(1.f,plan.track.w);
    auto trackIndex=out.glassOverlay.size();
    // Sample the local backdrop under a bottom bar. Deep blur draws in
    // distant accent buttons, and regular glass boosts their chroma again.
    auto trackContext=c;
    if (plan.placement==TabBarPlacement::BottomBar && material.style==Glass::Style::Regular &&
        glassStyle.variant.value_or(GlassVariant::Regular)==GlassVariant::Regular) {
        const auto regular=makeGlassParams(GlassVariant::Regular,c.darkMode,{},c.materialStyle);
        trackContext.optBlur*=.5f/regular.blurMix;
        trackContext.optSaturation/=regular.saturation;
    }
    auto capturedSlot = isTab(active) ? plan.find(active.substr(1)) : nullptr;
    const bool movingRail = !side && stretchesRail && capturedSlot && !capturedSlot->prominent;
    auto railMotion=paintSurface(trackContext,out,track,movingRail,
                                 side ? GlassShape::rect(26) : GlassShape::capsule());
    SurfaceMotion detached;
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
        auto motion=paintSurface(c,out,plan.accessory,active == accessory);
        // The callback paints into the translated visual frame. Apply the
        // remaining stretch once, to the complete two-line accessory.
        detail::ControlContent content(out);
        ControlState s{.hovered=hovered_==accessory,.pressed=held_==accessory,.focused=focusId_==accessory && state_.focused,
                       .enabled=state_.enabled};
        if (accessory_->content)
            accessory_->content(c,out,motion.translated(plan.accessory),s,plan.accessoryPlacement);
        motion.apply(content,out);
        mark.apply(out,accessoryReveal_.value()*clampf(accessoryOpacity,0,1),{});
    }
    for (auto& slot : plan.slots) if (slot.prominent) {
        detail::PaintRange mark(out);
        auto tab=find(slot.id);
        bool searchMotion=tab && tab->role==Tab::Role::Search;
        detached=paintSurface(c,out,slot.frame,key(slot.id)==active,{},{},searchMotion);
        float opacity=prominence_.value();
        if(minimizedProminentIdentifier==slot.id)
            opacity*=clampf((minimization.progress()-.15f)*4.f,0,1);
        mark.apply(out,opacity,{});
        // Let the two surfaces meet without moving their hit targets.
        if (!side && out.glassOverlay.size()==trackIndex+2 && prominence_.value()>=.999f &&
            internal::visible(track) && !internal::visible(plan.accessory) && !internal::visible(exitingAccessory_)) {
            auto& base=out.glassOverlay[trackIndex];
            auto& button=out.glassOverlay.back();
            if (base.shapeCount==1 && button.shapeCount==1) {
                float contact=std::max(lift,button.pressAmount);
                bool joined=false;
                if (searchMotion && lift<=.001f) {
                    const auto& face=button.shapes[0];
                    if (!c.reducedMotion && (button.pressAmount>.001f || face.scale>1.025f ||
                        std::abs(face.cx-slot.frame.center().x)>.1f))
                        joined=internal::mergeSearchGlass(base,face);
                } else if (contact>.001f) {
                    base.shapes[1]=button.shapes[0];
                    base.shapeCount=2;
                    base.mergeSmoothness=15.f*contact;
                    joined=true;
                }
                if (joined) {
                    base.contactExposure=button.contactExposure;
                    if (searchMotion && button.pressAmount>.001f) base.hdrPressShine=button.hdrPressShine;
                    base.pointerX=button.pointerX;
                    base.pointerY=button.pointerY;
                    base.pressAmount=button.pressAmount;
                    out.glassOverlay.pop_back();
                }
            }
        }
    }
    detail::ControlContent railContent(out);
    bool railApplied=false;
    auto applyRail=[&] {
        if (!movingRail || railApplied) return;
        // The selected lens, both glyphs and their tint mask use the same
        // center as the glass. Keep detached controls outside this range.
        const auto& pose=railMotion.pose;
        railContent.transform(out,track.center(),pose.contentScale(),{},nullptr,pose.offset);
        railApplied=true;
    };
    auto positionContent = [&](Rect box) {
        if (side || contentInset <= 0 || plan.track.w <= 0) return box;
        float inset=std::min(contentInset,box.w*.2f)*(1-minimization.progress());
        box.x+=(plan.track.center().x-box.center().x)*(2*inset/plan.track.w);
        return box;
    };
    Rect mask{};
    if (selected && !selected->prominent) {
        Rect slot = selection_.running() && !state_.pressed && !c.reducedMotion ?
                    selection_.value() : selected->frame;
        if (glideActive) {
            if (side) slot.y=plan.track.center().y+(travel_.value-.5f)*slot.h;
            else slot.x=plan.track.center().x+(travel_.value-.5f)*slot.w;
        }
        slot=positionContent(slot);
        float inset=std::min({side?5.f:std::max(0.f,selectionInset),slot.w*.15f,slot.h*.15f});
        Rect mark=slot.inset(inset);
        if (!side && selectionExpansion>0) {
            float room=std::min(mark.x-track.x,track.right()-mark.right())-inset;
            mark=mark.inset(-std::max(0.f,std::min(selectionExpansion,room)),0);
        }
        if (internal::visible(mark)) {
            auto tint=selectionColor.value_or(toolbarInk(c,c.darkMode ? .14f : .06f));
            if (lift<.99f) out.uiOverlayRects.push_back(makeRectCmd(c,mark,std::min(mark.w,mark.h)/2,
                                            internal::opacity(tint,selected->opacity*(1-lift))));
            float h=slot.h+10, w=slot.w+(side?2.f:22.f);
            mask=detail::paintSelectionLens(c,out,mark,{w,h},lift,gel_.wobble.value*.5f,selected->opacity,&lensGlass);
        }
    }
    for (auto& slot : plan.slots) {
        if (slot.prominent) applyRail();
        auto tab = find(slot.id);
        auto box = slot.frame;
        if (!tab || !internal::visible(box) || slot.opacity <= 0) continue;
        auto id = key(slot.id);
        ControlState s{.selected=preview() == slot.id,.hovered=id==hovered_,
                       .pressed=state_.pressed && (slot.prominent ? held_==id : !preview_.empty() && preview()==slot.id),
                       .focused=state_.focused && focusId_==id,.enabled=state_.enabled && tab->enabled};
        detail::PaintRange mark(out);
        if (slot.prominent) box=detached.translated(box);
        else if (!side) {
            box=positionContent(box);
            if (lift>0) box.x+=(box.center().x-plan.track.center().x)*(spread-1);
        }
        if (c.showButtonFocusRings && s.focused)
            paintContact(c,out,box.inset(5),id,false,s,false);
        detail::ControlContent content(out);
        if (tab->content) tab->content(c,out,box,s);
        else {
            auto baseImage = tab->image;
            auto activeImage = !tab->selectedImage.empty() ? tab->selectedImage : baseImage;
            if (baseImage.empty() && tab->role == Tab::Role::Search) baseImage = activeImage = "sf:magnifyingglass";
            auto tint=tab->tintColor.value_or(tintColor.value_or(theme.accentBlue));
            auto normal=foregroundColor.value_or(theme.textPrimary);
            bool follows=internal::visible(mask) && !slot.prominent && s.enabled;
            bool hasFillMask = follows && !baseImage.empty() && !activeImage.empty() && baseImage != activeImage;
            auto image = s.selected ? activeImage : baseImage;
            Vec4 ink = s.selected ? tint : normal;
            bool search=tab->role==Tab::Role::Search;
            if (slot.prominent && s.pressed)
                ink.w*=search ? touch_.contactInk(.19f) : touch_.symbolOpacity();
            if (follows) ink=normal;
            const auto firstText=out.texts.size();
            float titleVisibility=minimizedProminentIdentifier && !side ?
                clampf(1-minimization.progress()*2.4f,0,1) : 1;
            bool showTitle = baseImage.empty() || (showsLabels &&
                (!slot.prominent || minimizedProminentIdentifier==slot.id) &&
                (side || (minimization.progress() < .6f && titleVisibility>0 && box.h >= 45)));
            float font = side ? 16 : labelSize;
            float iconSize = std::min({imageSize,box.w*.72f,box.h*.65f});
            float iconScale=slot.prominent && !search && !c.reducedMotion && !reduced_
                ? 1+.10f*touch_.effectivePress(active==id) : 1.f;
            float iconX = side ? (rtl ? box.right()-28 : box.x+28) : box.center().x;
            float iconY = box.center().y - (!side && showTitle ? font*.7f*titleVisibility : 0);
            size_t outlineIdx = SIZE_MAX;
            if (hasFillMask) {
                outlineIdx = out.texts.size();
                putTextCmd(c,out,baseImage,iconX,iconY,iconSize,FontWeight::Medium,
                           normal,1,2,internal::clip(box),iconScale);
                putTextCmd(c,out,activeImage,iconX,iconY,iconSize,FontWeight::Semibold,
                           {tint.x,tint.y,tint.z,0.f},1,2,internal::clip(box),iconScale);
            } else if (!image.empty()) {
                putTextCmd(c,out,image,iconX,iconY,iconSize,
                           s.selected ? FontWeight::Semibold : FontWeight::Medium,
                           ink,1,2,internal::clip(box),iconScale);
            }
            if (showTitle) {
                bool subtitle = side && !tab->subtitle.empty();
                float textX = side ? (rtl ? box.right()-50 : box.x+50) : box.center().x;
                float textY = box.center().y + (side ? (subtitle ? -8.f : 0.f) : baseImage.empty() ? 0.f : iconSize*.58f);
                float room = box.w - (side ? 70.f : 6.f);
                auto weight=side ? FontWeight::Semibold : labelWeight;
                auto text = internal::fit(renderer,tab->title,room,font,weight);
                putTextCmd(c,out,text,textX,textY,font,weight,internal::opacity(ink,titleVisibility),
                           side ? (rtl ? 2 : 0) : 1,2,internal::clip(box));
                if (subtitle) putTextCmd(c,out,internal::fit(renderer,tab->subtitle,room,12,FontWeight::Regular),
                    textX,textY+17,12,FontWeight::Regular,theme.textSecondary,rtl ? 2 : 0,2,internal::clip(box));
            }
            if (follows) {
                float distance=std::abs(axis(box.center())-axis(mask.center()));
                // The selected symbol lifts independently of the refracted rail.
                // Taper the lift as the rim crosses neighbouring labels.
                float emphasis=clampf((.78f-distance/pitch(box))/.4f,0,1);
                emphasis=emphasis*emphasis*(3-2*emphasis);
                float zoom=1+lift*(.045f+.14f*emphasis);
                float cross=zoom*(1+.12f*lift*emphasis);
                content.transform(out,box.center(),side ? Vec2{cross,zoom} : Vec2{zoom,cross});
                // Apply the same rounded, moving ink mask as desktop sidebar
                // items before the upper crystal layer refracts the glyphs.
                if (firstText<out.texts.size() && out.textTints.size()<UINT16_MAX) {
                    float maskRadius = std::min(mask.w,mask.h)/2;
                    out.textTints.push_back({mask,tint,maskRadius});
                    uint16_t fillTint = uint16_t(out.textTints.size());
                    uint16_t outlineTint = 0;
                    if (hasFillMask && out.textTints.size()<UINT16_MAX) {
                        out.textTints.push_back({mask,{normal.x,normal.y,normal.z,0.f},maskRadius});
                        outlineTint = uint16_t(out.textTints.size());
                    }
                    for (auto i=firstText;i<out.texts.size();++i)
                        out.texts[i].tint = (i==outlineIdx && outlineTint) ? outlineTint : fillTint;
                }
            }
            tab->badge.draw(c,out,{side ? (rtl ? box.x+18 : box.right()-18) : iconX+iconSize*.64f,
                                    side ? box.center().y : iconY-iconSize*.41f},renderer);
        }
        if (slot.prominent) detached.apply(content,out);
        mark.apply(out,slot.opacity*(s.enabled ? 1.f : .42f)*(slot.prominent ? prominence_.value() : 1.f),{});
    }
    if (internal::visible(plan.more) && !(morphingMenu.isActive() && morphingAnchorId_ == more)) {
        paintContact(c,out,plan.more.inset(5),more,false,state_);
        putTextCmd(c,out,"sf:ellipsis",plan.more.center().x,plan.more.center().y,
                   imageSize,FontWeight::Semibold,theme.textPrimary,1,2,internal::clip(plan.more));
    }
    applyRail();
    drawMenu(c,out,renderer);
}
} // namespace lg::ios
