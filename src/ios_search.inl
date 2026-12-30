// Included by elements.hpp. A searchable bar shares SearchField's editor,
// validation, completions, submission, history and deferred delivery.
#pragma once
namespace lg::ios {

enum class SearchBarPlacement { Automatic, Integrated, Stacked, IntegratedCentered, IntegratedButton };

class SearchBar : public SearchField {
    enum class Part { None, Field, Search, Cancel, Bookmark, Results, Scopes };
    Part captured_ = Part::None;
    Spring1D fieldLift_{0,.20f,.82f};
    float fieldTime_=0;
    Vec2 contact_{};
    Button search_, cancel_, bookmark_, results_;
    bool scrolled_ = false;
    static void configure(Button& button, const char* symbol) {
        button.overlay = true;
        button.searchMotion = true;
        button.configuration.image = symbol;
        button.configuration.symbolSize = 18;
        button.configuration.symbolWeight = FontWeight::Medium;
    }
    Button* button(Part p) {
        switch (p) {
            case Part::Search: return &search_;
            case Part::Cancel: return &cancel_;
            case Part::Bookmark: return &bookmark_;
            case Part::Results: return &results_;
            default: return nullptr;
        }
    }
    void arrange() {
        auto l = layout();
        editorFrame_ = l.field;
        search_.frame = l.search;
        cancel_.frame = l.cancel;
        bookmark_.frame = l.bookmark;
        results_.frame = l.results;
        results_.setSelected(isSearchResultsButtonSelected);
        scopes.frame = l.scopes;
        for (auto* b : {&search_,&cancel_,&bookmark_,&results_}) {
            b->setEnabled(SearchField::state().enabled);
            b->overlay = overlay;
        }
        scopes.overlay = overlay;
    }
    Part hitPart(Vec2 p) const {
        auto l = layout();
        if (internal::contains(l.search,p)) return Part::Search;
        if (internal::contains(l.cancel,p)) return Part::Cancel;
        if (internal::contains(l.bookmark,p)) return Part::Bookmark;
        if (internal::contains(l.results,p)) return Part::Results;
        if (internal::contains(l.scopes,p)) return Part::Scopes;
        if (internal::contains(l.field,p)) return Part::Field;
        return Part::None;
    }
    void stopTracking() {
        captured_ = Part::None;
        fieldLift_.snap(0);
        fieldTime_=0;
        for (auto* b : {&search_,&cancel_,&bookmark_,&results_}) b->blur();
        scopes.blur();
    }
public:
    struct Layout {
        Rect field{}, search{}, cancel{}, bookmark{}, results{}, scopes{}, prompt{};
    };
    SearchBarPlacement preferredPlacement = SearchBarPlacement::Automatic;
    SearchToolbarBehavior toolbarBehavior = SearchToolbarBehavior::Automatic;
    LayoutDirection direction = LayoutDirection::LeftToRight;
    bool showsCancelButton = false, automaticallyShowsCancelButton = true;
    bool showsBookmarkButton = false, showsSearchResultsButton = false, isSearchResultsButtonSelected = false;
    bool showsScopeBar = false, clearsOnCancel = true, hidesSearchBarWhenScrolling = true;
    float spacing = 8, minimumFieldWidth = 100;
    std::string prompt;
    SegmentedControl scopes;
    std::function<void()> onBookmark, onResults;
    std::function<bool(Rect,Vec2)> hitTest;

    SearchBar() {
        config.height = 44;
        config.fontSize = 17;
        config.focusRingWidth = 0;
        config.glass.variant = GlassVariant::Regular;
        config.glass.shadowAlpha = .08f;
        config.glass.shadowBlur = 7;
        config.glass.effectIsInteractive = true;
        configure(search_,"sf:magnifyingglass");
        search_.contactLens=false;
        configure(cancel_,"sf:xmark");
        cancel_.configuration.background.hdrMaxHeadroom=1.38f;
        configure(bookmark_,"sf:bookmark");
        configure(results_,"sf:list.bullet");
        scopes.overlay = true;
    }
    Rect bounds() const {
        if (!config.visible) return {};
        auto r = frame;
        if (r.w <= 0) r.w = SearchField::state().focused ? config.focusedWidth : config.width;
        if (r.h <= 0) r.h = config.height;
        return r;
    }
    SearchBarPlacement placement() const {
        if (preferredPlacement != SearchBarPlacement::Automatic) return preferredPlacement;
        return toolbarBehavior == SearchToolbarBehavior::Minimize ? SearchBarPlacement::IntegratedButton :
                                                                   SearchBarPlacement::Stacked;
    }
    bool minimized() const {
        return !SearchField::state().focused && (placement()==SearchBarPlacement::IntegratedButton ||
            (scrolled_ && hidesSearchBarWhenScrolling && placement()==SearchBarPlacement::Stacked) ||
            bounds().w < minimumFieldWidth);
    }
    Layout layout() const {
        Layout plan;
        auto r = bounds();
        if (!internal::visible(r)) return plan;
        bool rtl = direction==LayoutDirection::RightToLeft;
        float gap = std::max(0.f,spacing);
        float side = std::min(r.h,r.w);
        auto take = [&]() {
            Rect slot{rtl ? r.x : r.right()-side,r.y,side,r.h};
            float cost = std::min(r.w,side+gap);
            if (rtl) r.x += cost;
            r.w -= cost;
            return slot;
        };
        if (minimized()) { plan.search=take(); return plan; }
        bool focused = SearchField::state().focused;
        if (!prompt.empty()) plan.prompt = {r.x,r.y-24,r.w,20};
        if (showsScopeBar && !scopes.labels.empty()) plan.scopes={r.x,r.bottom()+gap,r.w,scopes.config.height};
        auto fits = [&] { return r.w >= side+gap+std::max(60.f,minimumFieldWidth); };
        if ((showsCancelButton || (automaticallyShowsCancelButton && focused)) && fits()) plan.cancel=take();
        if (showsSearchResultsButton && fits()) plan.results=take();
        if (showsBookmarkButton && fits()) plan.bookmark=take();
        if (placement()==SearchBarPlacement::IntegratedCentered) {
            float w = std::min(r.w,focused ? config.focusedWidth : config.width);
            r.x += (r.w-w)/2;
            r.w=w;
        }
        plan.field=r;
        return plan;
    }
    void observeScroll(const ScrollView& view) { scrolled_ = view.offset().y > config.height; }
    bool contains(Vec2 p) const {
        return SearchField::state().enabled && (hitTest ? hitTest(bounds(),p) : hitPart(p)!=Part::None);
    }
    void focus() {
        if (!internal::visible(bounds())) return;
        editorFrame_=bounds();
        SearchField::focus();
        arrange();
    }
    void blur() { stopTracking(); SearchField::blur(); }
    void setEnabled(bool value) {
        if (!value) stopTracking();
        SearchField::setEnabled(value);
        scopes.setEnabled(value);
    }
    void cancelSearch() {
        blur();
        if (clearsOnCancel && !value().empty()) {
            setValue({});
            if (auto changed = onChange) changed({});
        }
        if (auto action = onCancel) action();
    }
    ControlState state() const {
        auto result = SearchField::state();
        result.pressed |= captured_ != Part::None;
        return result;
    }
    bool input(const InputEvent& e, float seconds = 0) {
        using E = InputEvent;
        if (e.type == E::FocusLost || e.type == E::Cancel) {
            bool held = captured_!=Part::None;
            stopTracking();
            SearchField::input(e,seconds);
            return held;
        }
        if (!state().enabled || !config.visible) return false;
        arrange();
        if (e.type==E::KeyDown) {
            if (e.keyCode==KeyCode::Escape && captured_!=Part::None) {
                input(E::signal(E::Cancel));
                return true;
            }
            if (e.keyCode==KeyCode::Escape && state().focused) { cancelSearch(); return true; }
            return SearchField::input(e,seconds);
        }
        if (e.type!=E::MouseDown && e.type!=E::MouseMove && e.type!=E::MouseUp && e.type!=E::PointerLeave)
            return false;
        auto hit=e.type==E::PointerLeave ? Part::None : hitPart({e.x,e.y});
        if (e.type==E::MouseDown) captured_=hit;
        auto part=captured_;
        if (e.type==E::MouseUp) captured_=Part::None;
        if (part==Part::None) {
            if (e.type==E::MouseMove || e.type==E::PointerLeave) {
                for (auto* b : {&search_,&cancel_,&bookmark_,&results_})
                    b->input(internal::visible(b->frame) ? e : E::signal(E::PointerLeave));
                if (!minimized()) SearchField::input(e,seconds);
                if (internal::visible(scopes.frame)) scopes.input(e);
            }
            return false;
        }
        if (part==Part::Scopes) return scopes.input(e);
        if (part==Part::Field) {
            if (e.type==E::MouseDown) fieldTime_=0;
            if (e.type!=E::PointerLeave) contact_={e.x,e.y};
            return SearchField::input(e,seconds);
        }
        auto* b=button(part);
        if (!b) return false;
        b->input(e);
        if (e.type == E::MouseUp && hit==part) {
            if (part==Part::Search) focus();
            if (part==Part::Cancel) cancelSearch();
            if (part==Part::Bookmark && onBookmark) onBookmark();
            if (part==Part::Results) {
                isSearchResultsButtonSelected = !isSearchResultsButtonSelected;
                if (onResults) onResults();
            }
        }
        return true;
    }
    void tick(float seconds,bool reducedMotion = false) {
        for (auto* b : {&search_,&cancel_,&bookmark_,&results_}) b->tick(seconds,reducedMotion);
        if (seconds>0) {
            bool held=captured_==Part::Field && config.glass.effectIsInteractive.value_or(true);
            fieldLift_.target=held && !reducedMotion;
            fieldLift_.response=held ? .17f : .32f;
            if (reducedMotion) fieldLift_.snap(0);
            else fieldLift_.step(seconds);
            if(held) fieldTime_=std::min(.55f,fieldTime_+seconds);
        }
        scopes.tick(seconds,reducedMotion);
        SearchField::tick(seconds);
    }
    bool needsAnimation() const {
        return fieldLift_.moving() || (fieldLift_.target>0 && fieldTime_<.55f) ||
               search_.needsAnimation() || cancel_.needsAnimation() || bookmark_.needsAnimation() ||
               results_.needsAnimation() || scopes.needsAnimation() || searchPending();
    }
    void draw(const ElementContext& c, DrawList& out, Renderer& renderer) {
        arrange();
        auto l = layout();
        auto& surfaces=overlay ? out.glassOverlay : out.glassMain;
        auto first=surfaces.size();
        if (internal::visible(l.field)) SearchField::draw(c,out,renderer);
        bool single=surfaces.size()==first+1 && surfaces[first].shapeCount==1;
        float lift=clampf(fieldLift_.value,0,1);
        if(single && (lift>0 || captured_==Part::Field) && config.glass.effectIsInteractive.value_or(true)) {
            auto& field=surfaces[first];
            if (c.reducedMotion || !c.windowActive) lift=0;
            field.shapes[0].scale=1+.044f*lift;
            detail::placeGlassShine(field,contact_);
            // Refract the lifted field before union so the lens never covers the other control.
            detail::paintContactLens(c,out,field,lift);
            if(lift>0 && field.hdrPressShine>0 && !c.darkMode){
                // The long surface collects a narrow highlight at the finger.
                // Keep the text editor, caret and selection in layout space.
                float flash=clampf((.54f-fieldTime_)/.22f,0,1);
                field.contactExposure=1-toolbarGlassCeiling(field,1+(.22f+.10f*flash)*lift);
                field.hdrPressShine=0;
            }
        }
        if (internal::visible(l.prompt)) putTextCmd(c,out,internal::fit(&renderer,prompt,l.prompt.w,13,FontWeight::Regular),
            l.prompt.center().x,l.prompt.center().y,13,FontWeight::Regular,themeFor(c).textSecondary,1,overlay?2:1);
        auto firstIcon=out.texts.size();
        for (auto* b : {&search_,&cancel_,&bookmark_,&results_})
            if (internal::visible(b->frame)) b->draw(c,out,&renderer);
        if (single && internal::visible(l.cancel) && surfaces.size()==first+2 &&
            !internal::visible(l.bookmark) && !internal::visible(l.results) && !c.reducedMotion) {
            auto& field=surfaces[first];
            auto& button=surfaces.back();
            // The close symbol grows with the press, never the idle layout.
            if(button.pressAmount>0 && firstIcon<out.texts.size()) {
                auto& icon=out.texts[firstIcon];
                float zoom=1+button.pressAmount/6.f;
                // Rasterize the symbol at its displayed size. Only an
                // anisotropic pull needs a residual texture transform.
                float sx=icon.drawScale*zoom;
                float sy=icon.drawScaleY>0 ? icon.drawScaleY*zoom : sx;
                float size=std::round(icon.sizePt*std::max(sx,sy));
                if (size>0) {
                    icon.drawScale=sx/std::max(sx,sy);
                    icon.drawScaleY=sy/std::max(sx,sy);
                    icon.sizePt=size;
                    icon.snapToPixels=true;
                }
            }
            const auto& face=button.shapes[0];
            bool moving=lift>.001f || button.pressAmount>.001f || face.scale>1.025f ||
                        std::abs(face.cx-l.cancel.center().x)>.1f;
            if (button.shapeCount==1 && moving && internal::mergeCancelGlass(field,face)) {
                if(button.pressAmount>lift) {
                    field.contactExposure=button.contactExposure;
                    field.pointerX=button.pointerX;
                    field.pointerY=button.pointerY;
                    field.hdrRestingSheenOpacity=0;
                    field.hdrRestingRimStrength=0;
                }
                surfaces.pop_back();
            }
        }
        if (internal::visible(l.scopes)) scopes.draw(c,out);
    }
};
} // namespace lg::ios
