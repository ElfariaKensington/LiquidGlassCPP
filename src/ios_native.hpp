#pragma once
// Optional Objective-C++ adapters for a UIKit hierarchy. Each conversion
// creates an independent native object. Draw-list painters stay in C++.
// The caller owns controller delegates and can customize all UIKit properties.
#if defined(__APPLE__) && defined(__OBJC__) && defined(__cplusplus)
#import <TargetConditionals.h>
#if TARGET_OS_IOS && !TARGET_OS_MACCATALYST
#import <UIKit/UIKit.h>
#import <Symbols/Symbols.h>
#include "elements.hpp"

namespace lg::ios::native {
namespace impl {
inline NSString* string(const std::string& value) {
    return [[NSString alloc] initWithBytes:value.data() length:value.size()
                                encoding:NSUTF8StringEncoding] ?: @"";
}
inline UIUserInterfaceStyle interfaceStyle(InterfaceStyle style) {
    return style==InterfaceStyle::Dark ? UIUserInterfaceStyleDark :
           style==InterfaceStyle::Light ? UIUserInterfaceStyleLight : UIUserInterfaceStyleUnspecified;
}
inline UIColor* color(Vec4 rgba) {
    return [UIColor colorWithRed:rgba.x green:rgba.y blue:rgba.z alpha:rgba.w];
}
inline Vec4 rgba(UIColor* color) {
    CGFloat r=0, g=0, b=0, a=0;
    [color getRed:&r green:&g blue:&b alpha:&a];
    return {float(r),float(g),float(b),float(a)};
}
inline UIImage* image(const std::string& name) {
    if (name.empty()) return nil;
    return name.starts_with("sf:") ? [UIImage systemImageNamed:string(name.substr(3))]
                                    : [UIImage imageNamed:string(name)];
}
inline CGRect frame(Rect r) { return CGRectMake(r.x,r.y,r.w,r.h); }
inline NSLineBreakMode lineBreak(ButtonConfiguration::LineBreakMode mode) {
    using M=ButtonConfiguration::LineBreakMode;
    switch (mode) {
        case M::Clip: return NSLineBreakByClipping;
        case M::TruncateHead: return NSLineBreakByTruncatingHead;
        case M::TruncateMiddle: return NSLineBreakByTruncatingMiddle;
        default: return NSLineBreakByTruncatingTail;
    }
}
inline UIConfigurationColorTransformer colors(ButtonConfiguration::ColorTransform transform) {
    return ^UIColor*(UIColor* base) { return color(transform(rgba(base))); };
}
inline UIConfigurationTextAttributesTransformer attributes(ButtonConfiguration::TextTransform transform,
                                                             float scale, bool subtitle) {
    return ^NSDictionary<NSAttributedStringKey,id>*(NSDictionary<NSAttributedStringKey,id>* attrs) {
        NSMutableDictionary* result=[attrs mutableCopy];
        UIFont* font=attrs[NSFontAttributeName] ?: [UIFont systemFontOfSize:subtitle?13:17];
        UIColor* base=attrs[NSForegroundColorAttributeName] ?: UIColor.labelColor;
        ButtonConfiguration::TextAttributes value{float(font.pointSize*scale),
                                                 subtitle ? FontWeight::Regular : FontWeight::Semibold,rgba(base)};
        if (transform) transform(value);
        static const UIFontWeight weights[]={UIFontWeightRegular,UIFontWeightMedium,UIFontWeightSemibold,UIFontWeightBold};
        result[NSFontAttributeName]=[UIFont systemFontOfSize:value.size weight:weights[int(value.weight)]];
        result[NSForegroundColorAttributeName]=color(value.color);
        return result;
    };
}
inline UIAction* invoke(std::function<void()> callback) {
    if (!callback) return nil;
    return [UIAction actionWithHandler:^(UIAction*) { callback(); }];
}
// Use the last value reported during tracking. Momentary segments can already
// be deselected by the time UIKit delivers touch-up. Hardware keyboard and
// accessibility actions may deliver a value without any touch events.
template<class Control, class Model, class Read>
inline void bindValue(Control* control, const Model& model, Read read,
                      std::function<void(decltype(model.value()))> action={}) {
    using Value=decltype(model.value());
    auto editing=model.onEditingChanged;
    auto changed=model.onChange;
    auto committed=model.onCommit;
    if (!editing && !changed && !committed && !action) return;
    __block bool tracking=false;
    __block std::optional<Value> pending;
    auto accept=[committed,action](Value value) {
        if (committed) committed(value);
        if (action) action(value);
    };
    [control addAction:[UIAction actionWithHandler:^(UIAction*) {
        pending.reset();
        tracking=true;
        if (editing) editing(true);
    }] forControlEvents:UIControlEventTouchDown];
    [control addAction:[UIAction actionWithHandler:^(UIAction* event) {
        auto value=read((Control*)event.sender);
        bool inTouch=tracking;
        if (inTouch) pending=value;
        if (changed) changed(value);
        if (!inTouch) accept(value);
    }] forControlEvents:UIControlEventValueChanged];
    [control addAction:[UIAction actionWithHandler:^(UIAction*) {
        if (!std::exchange(tracking,false)) return;
        auto value=std::exchange(pending,std::nullopt);
        if (value) accept(*value);
        if (editing) editing(false);
    }] forControlEvents:UIControlEventTouchUpInside|UIControlEventTouchUpOutside];
    [control addAction:[UIAction actionWithHandler:^(UIAction*) {
        pending.reset();
        if (std::exchange(tracking,false) && editing) editing(false);
    }] forControlEvents:UIControlEventTouchCancel];
}
} // namespace impl

inline UIGlassEffect* glassEffect(const Glass& material = {}) {
    if (material.style==Glass::Style::Identity) return nil;
    auto effect=[UIGlassEffect effectWithStyle:material.style==Glass::Style::Clear ?
                                                  UIGlassEffectStyleClear : UIGlassEffectStyleRegular];
    effect.interactive=material.isInteractive;
    if (material.tintColor) effect.tintColor=impl::color(*material.tintColor);
    return effect;
}
inline UIVisualEffectView* glassView(Rect bounds, const Glass& material = {}, GlassShape shape = {}) {
    auto view=[[UIVisualEffectView alloc] initWithEffect:glassEffect(material)];
    view.frame=impl::frame(shape.path(bounds));
    view.cornerConfiguration=shape.kind==GlassShape::Kind::Rectangle ?
        [UICornerConfiguration configurationWithRadius:[UICornerRadius fixedRadius:shape.cornerRadius]] :
        [UICornerConfiguration capsuleConfiguration];
    return view;
}
inline UIVisualEffectView* glassContainer(Rect bounds, std::optional<float> spacing = {}) {
    auto effect=[UIGlassContainerEffect new];
    if (spacing) effect.spacing=std::max(0.f,*spacing);
    auto view=[[UIVisualEffectView alloc] initWithEffect:effect];
    view.frame=impl::frame(bounds);
    return view;
}

inline UIBackgroundExtensionView* backgroundExtensionView(UIView* content, bool autoPlace=true) {
    auto view=[UIBackgroundExtensionView new];
    view.automaticallyPlacesContentView=autoPlace;
    view.contentView=content;
    return view;
}

inline UISymbolContentTransition* symbolContentTransition(SymbolContentTransition mode) {
    using Mode=SymbolContentTransition;
    NSSymbolContentTransition* transition=nil;
    switch (mode) {
        case Mode::None: return nil;
        case Mode::Automatic: transition=[NSSymbolAutomaticContentTransition transition]; break;
        case Mode::Replace: transition=[NSSymbolReplaceContentTransition transition]; break;
        case Mode::DownUp: transition=[NSSymbolReplaceContentTransition replaceDownUpTransition]; break;
        case Mode::UpUp: transition=[NSSymbolReplaceContentTransition replaceUpUpTransition]; break;
        case Mode::OffUp: transition=[NSSymbolReplaceContentTransition replaceOffUpTransition]; break;
        case Mode::MagicReplace:
            transition=[NSSymbolReplaceContentTransition magicTransitionWithFallback:
                        [NSSymbolReplaceContentTransition transition]];
            break;
    }
    return [UISymbolContentTransition transitionWithContentTransition:transition];
}
inline UIButtonConfiguration* buttonConfiguration(const ButtonConfiguration& c) {
    using C=ButtonConfiguration;
    UIButtonConfiguration* result;
    if (c.material.style==Glass::Style::Identity) result=[UIButtonConfiguration plainButtonConfiguration];
    else if (c.material.style==Glass::Style::Clear)
        result=c.prominent ? [UIButtonConfiguration prominentClearGlassButtonConfiguration] :
                            [UIButtonConfiguration clearGlassButtonConfiguration];
    else result=c.prominent ? [UIButtonConfiguration prominentGlassButtonConfiguration] :
                              [UIButtonConfiguration glassButtonConfiguration];
    switch (c.buttonSize) {
        case C::Size::Mini: result.buttonSize=UIButtonConfigurationSizeMini; break;
        case C::Size::Small: result.buttonSize=UIButtonConfigurationSizeSmall; break;
        case C::Size::Medium: result.buttonSize=UIButtonConfigurationSizeMedium; break;
        default: result.buttonSize=UIButtonConfigurationSizeLarge; break;
    }
    switch (c.cornerStyle) {
        case C::CornerStyle::Fixed: result.cornerStyle=UIButtonConfigurationCornerStyleFixed; break;
        case C::CornerStyle::Dynamic: result.cornerStyle=UIButtonConfigurationCornerStyleDynamic; break;
        case C::CornerStyle::Small: result.cornerStyle=UIButtonConfigurationCornerStyleSmall; break;
        case C::CornerStyle::Medium: result.cornerStyle=UIButtonConfigurationCornerStyleMedium; break;
        case C::CornerStyle::Large: result.cornerStyle=UIButtonConfigurationCornerStyleLarge; break;
        case C::CornerStyle::Capsule: result.cornerStyle=UIButtonConfigurationCornerStyleCapsule; break;
    }
    if (c.cornerStyle==C::CornerStyle::Fixed || c.cornerStyle==C::CornerStyle::Dynamic) {
        UIBackgroundConfiguration* background=result.background;
        background.cornerRadius=c.cornerRadius;
        result.background=background;
    }
    if (!c.title.empty()) result.title=impl::string(c.title);
    if (!c.subtitle.empty()) result.subtitle=impl::string(c.subtitle);
    result.image=impl::image(c.image);
    result.symbolContentTransition=symbolContentTransition(c.symbolContentTransition);
    if (c.symbolSize>0 || c.symbolWeight) {
        static constexpr UIImageSymbolWeight weights[]={UIImageSymbolWeightRegular,UIImageSymbolWeightMedium,
                                                        UIImageSymbolWeightSemibold,UIImageSymbolWeightBold};
        auto weight=weights[int(c.symbolWeight.value_or(FontWeight::Regular))];
        result.preferredSymbolConfigurationForImage=c.symbolSize>0 ?
            [UIImageSymbolConfiguration configurationWithPointSize:c.symbolSize weight:weight] :
            [UIImageSymbolConfiguration configurationWithWeight:weight];
    }
    result.titleAlignment=static_cast<UIButtonConfigurationTitleAlignment>(c.titleAlignment);
    result.indicator=static_cast<UIButtonConfigurationIndicator>(c.indicator);
    result.titleLineBreakMode=impl::lineBreak(c.titleLineBreakMode);
    result.subtitleLineBreakMode=impl::lineBreak(c.subtitleLineBreakMode);
    if (c.baseForegroundColor) result.baseForegroundColor=impl::color(*c.baseForegroundColor);
    if (c.baseBackgroundColor) result.baseBackgroundColor=impl::color(*c.baseBackgroundColor);
    else if (c.material.tintColor) result.baseBackgroundColor=impl::color(*c.material.tintColor);
    if (c.contentInsets) {
        auto i=*c.contentInsets;
        result.contentInsets=NSDirectionalEdgeInsetsMake(i.top,i.leading,i.bottom,i.trailing);
    }
    switch (c.imagePlacement) {
        case Edge::Leading: result.imagePlacement=NSDirectionalRectEdgeLeading; break;
        case Edge::Trailing: result.imagePlacement=NSDirectionalRectEdgeTrailing; break;
        case Edge::Top: result.imagePlacement=NSDirectionalRectEdgeTop; break;
        case Edge::Bottom: result.imagePlacement=NSDirectionalRectEdgeBottom; break;
    }
    result.imagePadding=c.imagePadding;
    result.titlePadding=c.titlePadding;
    result.showsActivityIndicator=c.showsActivityIndicator;
    result.automaticallyUpdateForSelection=c.automaticallyUpdateForSelection;
    if (c.imageColorTransformer) result.imageColorTransformer=impl::colors(c.imageColorTransformer);
    if (c.activityIndicatorColorTransformer)
        result.activityIndicatorColorTransformer=impl::colors(c.activityIndicatorColorTransformer);
    if (c.indicatorColorTransformer) result.indicatorColorTransformer=impl::colors(c.indicatorColorTransformer);
    if (c.titleTextAttributesTransformer || c.fontScale!=1)
        result.titleTextAttributesTransformer=impl::attributes(c.titleTextAttributesTransformer,c.fontScale,false);
    if (c.subtitleTextAttributesTransformer || c.fontScale!=1)
        result.subtitleTextAttributesTransformer=impl::attributes(c.subtitleTextAttributesTransformer,c.fontScale,true);
    return result;
}
inline UIButton* button(const ButtonConfiguration& config, std::function<void()> onClick = {}) {
    auto control=[UIButton buttonWithConfiguration:buttonConfiguration(config) primaryAction:nil];
    if (onClick)
        [control addAction:impl::invoke(std::move(onClick)) forControlEvents:UIControlEventPrimaryActionTriggered];
    control.showsMenuAsPrimaryAction=config.showsMenuAsPrimaryAction;
    if (config.direction==LayoutDirection::RightToLeft)
        control.semanticContentAttribute=UISemanticContentAttributeForceRightToLeft;
    return control;
}

inline UISlider* slider(const Slider& model) {
    auto result=[[UISlider alloc] initWithFrame:impl::frame(model.bounds())];
    result.minimumValue=model.minimum();
    result.maximumValue=model.maximum();
    result.sliderStyle=model.sliderStyle==Slider::Style::Thumbless ? UISliderStyleThumbless : UISliderStyleDefault;
    result.continuous=model.continuous;
    result.enabled=model.state().enabled;
    result.minimumValueImage=impl::image(model.minimumValueImage);
    result.maximumValueImage=impl::image(model.maximumValueImage);
    if (model.config.trackColor) result.maximumTrackTintColor=impl::color(*model.config.trackColor);
    if (model.config.fillColor) result.minimumTrackTintColor=impl::color(*model.config.fillColor);
    if (model.config.thumbColor) result.thumbTintColor=impl::color(*model.config.thumbColor);
    if (model.rightToLeft) result.semanticContentAttribute=UISemanticContentAttributeForceRightToLeft;
    if (auto& track=model.trackConfiguration) {
        NSMutableArray<UISliderTick*>* ticks=[NSMutableArray array];
        for (auto& t : track->ticks) {
            [ticks addObject:[UISliderTick tickWithPosition:t.position
                title:t.title.empty() ? nil : impl::string(t.title) image:impl::image(t.image)]];
        }
        auto configuration=[UISliderTrackConfiguration configurationWithTicks:ticks];
        configuration.allowsTickValuesOnly=track->allowsTickValuesOnly;
        configuration.neutralValue=track->neutralValue;
        if (track->enabledRange) {
            configuration.minimumEnabledValue=track->enabledRange->first;
            configuration.maximumEnabledValue=track->enabledRange->second;
        }
        result.trackConfiguration=configuration;
    }
    result.value=model.value();
    impl::bindValue(result,model,[](UISlider* control) { return control.value; });
    return result;
}
inline UISwitch* toggle(const Switch& model) {
    auto result=[[UISwitch alloc] initWithFrame:impl::frame(model.bounds())];
    result.enabled=model.state().enabled;
    result.on=model.isOn();
    result.preferredStyle=model.preferredStyle==Switch::Style::Automatic ? UISwitchStyleAutomatic : UISwitchStyleSliding;
    result.onImage=impl::image(model.onImage);
    result.offImage=impl::image(model.offImage);
    if (model.config.onTrackColor) result.onTintColor=impl::color(*model.config.onTrackColor);
    if (model.config.knobColor) result.thumbTintColor=impl::color(*model.config.knobColor);
    impl::bindValue(result,model,[](UISwitch* control) { return bool(control.isOn); });
    return result;
}
inline UISegmentedControl* segmentedControl(const SegmentedControl& model) {
    auto result=[[UISegmentedControl alloc] initWithFrame:impl::frame(model.bounds())];
    result.enabled=model.state().enabled;
    if (model.pickerStyle==SegmentedControl::PickerStyle::Tabs)
        result.accessibilityTraits|=UIAccessibilityTraitTabBar;
    result.momentary=model.trackingMode==SegmentedControl::TrackingMode::Momentary;
    result.apportionsSegmentWidthsByContent=model.distribution!=SegmentedControl::Distribution::FillEqually;
    std::vector<std::function<void()>> actions;
    for (size_t i=0;i<model.numberOfSegments();++i) {
        if (auto icon=impl::image(model.segmentImage(i)))
            [result insertSegmentWithImage:icon atIndex:i animated:NO];
        else [result insertSegmentWithTitle:impl::string(model.labels[i]) atIndex:i animated:NO];
        [result setEnabled:model.isSegmentEnabled(i) forSegmentAtIndex:i];
        if (float width=model.segmentWidth(i); width>0) [result setWidth:width forSegmentAtIndex:i];
        auto offset=model.contentOffset(i);
        [result setContentOffset:CGSizeMake(offset.x,offset.y) forSegmentAtIndex:i];
        actions.push_back(model.segmentAction(i));
    }
    if (!result.isMomentary) result.selectedSegmentIndex=model.value();
    if (model.config.activeColor) result.selectedSegmentTintColor=impl::color(*model.config.activeColor);
    impl::bindValue(result,model,[](UISegmentedControl* control) { return int(control.selectedSegmentIndex); },
        [actions=std::move(actions)](int i) {
            if (i>=0 && size_t(i)<actions.size() && actions[i]) actions[i]();
        });
    return result;
}
// The returned progress object retains a delegate for the supplied hooks.
// A host can replace its delegate with its own UIKit object at any time.
UIPageControlProgress* pageProgress(const PageControlProgress& progress);
inline UIPageControl* pageControl(const PageControl& model) {
    auto result=[[UIPageControl alloc] initWithFrame:impl::frame(model.bounds())];
    result.enabled=model.state().enabled;
    result.numberOfPages=std::max(0,model.numberOfPages);
    result.currentPage=model.currentPage();
    result.hidesForSinglePage=model.hidesForSinglePage;
    result.allowsContinuousInteraction=model.allowsContinuousInteraction;
    result.backgroundStyle=static_cast<UIPageControlBackgroundStyle>(model.backgroundStyle);
    result.direction=static_cast<UIPageControlDirection>(model.direction);
    if (model.pageIndicatorTintColor) result.pageIndicatorTintColor=impl::color(*model.pageIndicatorTintColor);
    if (model.currentPageIndicatorTintColor)
        result.currentPageIndicatorTintColor=impl::color(*model.currentPageIndicatorTintColor);
    result.preferredIndicatorImage=impl::image(model.preferredIndicatorImage);
    result.preferredCurrentPageIndicatorImage=impl::image(model.preferredCurrentPageIndicatorImage);
    if (model.layoutDirection==LayoutDirection::RightToLeft)
        result.semanticContentAttribute=UISemanticContentAttributeForceRightToLeft;
    for (auto& [i,name] : model.indicatorImages())
        if (i<model.numberOfPages) [result setIndicatorImage:impl::image(name) forPage:i];
    for (auto& [i,name] : model.currentPageIndicatorImages())
        if (i<model.numberOfPages) [result setCurrentPageIndicatorImage:impl::image(name) forPage:i];
    if (model.progress) {
        result.progress=pageProgress(*model.progress);
        if (model.progress->isRunning() && [result.progress isKindOfClass:UIPageControlTimerProgress.class])
            [(UIPageControlTimerProgress*)result.progress resumeTimer];
    }
    impl::bindValue(result,model,[](UIPageControl* control) { return int(control.currentPage); });
    return result;
}

inline UIMenu* menu(const std::vector<ContextMenu::Item>& items, NSString* title = @"", UIImage* image = nil) {
    NSMutableArray<UIMenuElement*>* children=[NSMutableArray array];
    NSMutableArray<UIMenuElement*>* section=[NSMutableArray array];
    NSString* header=@"";
    auto flush=[&] {
        if (section.count)
            [children addObject:[UIMenu menuWithTitle:header image:nil identifier:nil
                                               options:UIMenuOptionsDisplayInline children:section]];
        section=[NSMutableArray array];
        header=@"";
    };
    for (const auto& item : items) {
        if (item.hidden) continue;
        NSString* label=impl::string(item.label);
        if (item.isSeparator() || item.isSectionHeader) {
            flush();
            if (item.isSectionHeader) header=label;
            continue;
        }
        auto configureItem=[&](UIMenuElement* value) {
            if (item.imageVisible)
                value.preferredImageVisibility=*item.imageVisible ? UIMenuElementImageVisibilityVisible :
                                                                    UIMenuElementImageVisibilityHidden;
            if (auto highlight=item.highlightStateUpdateHandler)
                value.highlightStateUpdateHandler=^(UIMenuElement*,BOOL active){ highlight(bool(active)); };
        };
        if (!item.children.empty()) {
            auto child=menu(item.children,label,impl::image(item.symbol));
            configureItem(child);
            [section addObject:child];
            continue;
        }
        auto callback=item.action;
        UIAction* action=[UIAction actionWithTitle:label image:impl::image(item.symbol)
            identifier:nil handler:^(UIAction*) { if (callback) callback(); }];
        configureItem(action);
        action.selectedImage=impl::image(item.selectedImage);
        if (!item.discoverabilityTitle.empty()) action.discoverabilityTitle=impl::string(item.discoverabilityTitle);
        if (!item.enabled) action.attributes|=UIMenuElementAttributesDisabled;
        if (item.destructive) action.attributes|=UIMenuElementAttributesDestructive;
        if (item.keepsMenuPresented) action.attributes|=UIMenuElementAttributesKeepsMenuPresented;
        if (!item.subtitle.empty()) action.subtitle=impl::string(item.subtitle);
        if (item.mixed) action.state=UIMenuElementStateMixed;
        else if (item.checked) action.state=UIMenuElementStateOn;
        [section addObject:action];
    }
    if (!children.count && !header.length) children=section;
    else flush();
    return [UIMenu menuWithTitle:title image:image identifier:nil options:0 children:children];
}
inline UIContextMenuConfigurationElementOrder elementOrder(MenuOrder order) {
    return order==MenuOrder::Fixed ? UIContextMenuConfigurationElementOrderFixed :
           order==MenuOrder::Priority ? UIContextMenuConfigurationElementOrderPriority :
                                        UIContextMenuConfigurationElementOrderAutomatic;
}
inline UIMenu* menu(const Menu& model) {
    auto items=model.items;
    auto prepare=model.prepare;
    auto validate=model.validate;
    auto order=model.preferredElementSize;
    auto lines=model.maximumNumberOfTitleLines;
    auto title=impl::string(model.title);
    auto image=impl::image(model.image);
    NSString* identifier=model.identifier.empty() ? nil : impl::string(model.identifier);
    UIMenuOptions options=UIMenuOptions(0);
    if (model.displayInline) options|=UIMenuOptionsDisplayInline;
    if (model.destructive) options|=UIMenuOptionsDestructive;
    if (model.displayAsPalette) options|=UIMenuOptionsDisplayAsPalette;
    if (model.style.selectionMode==Menu::SelectionMode::SelectOne) options|=UIMenuOptionsSingleSelection;
    if (prepare) prepare(items);
    if (validate) {
        auto check=[&](auto& self,auto& rows) -> void {
            for (auto& row : rows) {
                if (!row.isSeparator() && !row.isSectionHeader) row.enabled=validate(row);
                self(self,row.children);
            }
        };
        check(check,items);
    }
    auto content=menu(items);
    auto root=[UIMenu menuWithTitle:title image:image identifier:identifier options:options children:content.children];
    switch (order) {
        case MenuElementSize::Automatic: root.preferredElementSize=UIMenuElementSizeAutomatic; break;
        case MenuElementSize::Small: root.preferredElementSize=UIMenuElementSizeSmall; break;
        case MenuElementSize::Medium: root.preferredElementSize=UIMenuElementSizeMedium; break;
        case MenuElementSize::Large: root.preferredElementSize=UIMenuElementSizeLarge; break;
    }
    if (lines) {
        auto prefs=[UIMenuDisplayPreferences new];
        prefs.maximumNumberOfTitleLines=std::max(1,*lines);
        root.displayPreferences=prefs;
    }
    return root;
}
// Copy the C++ state and callbacks, never the address of the source button.
inline UIButton* button(const Button& model) {
    using Value=Button::Value;
    using Behavior=Button::Behavior;
    auto base=model.baseConfiguration();
    auto result=button(base);
    result.frame=impl::frame(model.bounds());
    result.enabled=model.state().enabled;
    result.selected=model.state().selected;
    switch (model.role) {
        case ButtonRole::Normal: result.role=UIButtonRoleNormal; break;
        case ButtonRole::Primary: case ButtonRole::Confirm: result.role=UIButtonRolePrimary; break;
        case ButtonRole::Cancel: case ButtonRole::Close: result.role=UIButtonRoleCancel; break;
        case ButtonRole::Destructive: result.role=UIButtonRoleDestructive; break;
    }
    result.preferredMenuElementOrder=elementOrder(model.menu.preferredMenuElementOrder);
    if (auto update=model.configurationUpdateHandler) {
        result.configurationUpdateHandler=^(UIButton* control) {
            ControlState state{.selected=bool(control.isSelected),.hovered=bool(control.isHovered),
                               .pressed=bool(control.isHighlighted || control.isHeld),
                               .focused=bool(control.isFocused),.enabled=bool(control.isEnabled)};
            auto config=base.updated(state);
            update(config,state);
            control.configuration=buttonConfiguration(config);
            control.showsMenuAsPrimaryAction=config.showsMenuAsPrimaryAction;
        };
        [result setNeedsUpdateConfiguration];
    }
    auto behavior=model.behavior;
    auto click=model.config.onClick;
    auto changed=model.onChange;
    bool allowsMixed=model.allowsMixedState;
    __block bool mixed=model.value()==Value::Mixed;
    if (click || behavior!=Behavior::Momentary)
        [result addAction:[UIAction actionWithHandler:^(UIAction* event) {
            UIButton* sender=(UIButton*)event.sender;
            Value previous=mixed ? Value::Mixed : sender.isSelected ? Value::On : Value::Off;
            Value next=previous;
            if (behavior==Behavior::Radio) next=Value::On;
            else if (behavior==Behavior::Toggle)
                next=previous==Value::On ? Value::Off :
                     previous==Value::Off && allowsMixed ? Value::Mixed : Value::On;
            if (next!=previous) {
                mixed=next==Value::Mixed;
                sender.selected=next==Value::On;
                if (changed) changed(next);
            }
            if (click) click();
        }] forControlEvents:UIControlEventPrimaryActionTriggered];
    if (!model.menu.items.empty() || model.menu.prepare) result.menu=menu(model.menu);
    return result;
}
inline UIContextMenuConfiguration* contextMenu(const Menu& model,UIContextMenuContentPreviewProvider preview=nil) {
    NSString* identifier=model.identifier.empty() ? nil : impl::string(model.identifier);
    // Keep an independent provider so prepare/validate see current data on
    // every presentation. Nothing retains the calling C++ control.
    auto snapshot=model;
    auto config=[UIContextMenuConfiguration configurationWithIdentifier:identifier previewProvider:preview
        actionProvider:^UIMenu*(NSArray<UIMenuElement*>*) { return menu(snapshot); }];
    config.allowsTypeSelect=model.style.allowsTypeSelect;
    config.preferredMenuElementOrder=elementOrder(model.preferredMenuElementOrder);
    if (model.badgeCount) config.badgeCount=*model.badgeCount;
    if (!model.secondaryItemIdentifiers.empty()) {
        NSMutableSet<id<NSCopying>>* ids=[NSMutableSet set];
        for (auto& id : model.secondaryItemIdentifiers) [ids addObject:impl::string(id)];
        config.secondaryItemIdentifiers=ids;
    }
    return config;
}
inline UIBarButtonItemBadge* badge(const Badge& source) {
    if (source.size<=0 || (!source.dot && source.value.empty())) return nil;
    auto result=source.dot ? [UIBarButtonItemBadge indicatorBadge] :
        [UIBarButtonItemBadge badgeWithString:impl::string(source.value)];
    if (source.foregroundColor) result.foregroundColor=impl::color(*source.foregroundColor);
    if (source.backgroundColor) result.backgroundColor=impl::color(*source.backgroundColor);
    if (!source.dot) result.font=[UIFont systemFontOfSize:source.size*.68f weight:UIFontWeightSemibold];
    return result;
}
inline UIBarButtonItem* barButtonItem(const BarButtonItem& item) {
    if (item.space==BarButtonItem::Space::Flexible) return [UIBarButtonItem flexibleSpaceItem];
    if (item.space==BarButtonItem::Space::Fixed) return [UIBarButtonItem fixedSpaceItemOfWidth:item.width];
    auto result=[[UIBarButtonItem alloc] initWithPrimaryAction:impl::invoke(item.action)
                                                        menu:item.menu.empty() ? nil : menu(item.menu)];
    result.title=impl::string(item.title);
    result.image=impl::image(item.image);
    result.identifier=impl::string(item.id);
    result.style=item.style==BarButtonItem::Style::Prominent ? UIBarButtonItemStyleProminent : UIBarButtonItemStylePlain;
    if (item.style==BarButtonItem::Style::Destructive) result.tintColor=UIColor.systemRedColor;
    if (item.tintColor) result.tintColor=impl::color(*item.tintColor);
    result.enabled=item.isEnabled();
    result.hidden=item.hidden;
    result.selected=item.selected;
    result.changesSelectionAsPrimaryAction=item.togglesSelection;
    if (item.width>0) result.width=item.width;
    result.sharesBackground=item.sharesBackground;
    result.hidesSharedBackground=item.hidesSharedBackground;
    result.paddingRemoved=item.isPaddingRemoved;
    result.badge=badge(item.badge);
    if (!item.toolTip.empty()) result.accessibilityHint=impl::string(item.toolTip);
    int priority=item.visibilityPriority.value;
    result.visibilityPriority=priority>=100 ? UIBarButtonItemVisibilityPriorityHigh+(priority-100) :
                              priority<=-100 ? UIBarButtonItemVisibilityPriorityLow+(priority+100) :
                                              UIBarButtonItemVisibilityPriorityStandard+priority;
    if (!item.accessibilityLabel.empty()) result.accessibilityLabel=impl::string(item.accessibilityLabel);
#if __IPHONE_OS_VERSION_MAX_ALLOWED >= 270100
    if (@available(iOS 27.1,*)) result.axisBehavior=static_cast<UIBarButtonItemAxisBehavior>(item.axisBehavior);
#endif
    return result;
}
inline UITab* tab(const Tab& source, UIViewController* (^provider)(__kindof UITab*)) {
    UITab* result;
    if (source.role==Tab::Role::Search) {
        auto search=[[UISearchTab alloc] initWithViewControllerProvider:provider];
        search.automaticallyActivatesSearch=source.automaticallyActivatesSearch;
        if (!source.title.empty()) search.title=impl::string(source.title);
        if (!source.image.empty()) search.image=impl::image(source.image);
        result=search;
    } else result=[[UITab alloc] initWithTitle:impl::string(source.title) image:impl::image(source.image)
                                   identifier:impl::string(source.id) viewControllerProvider:provider];
    result.enabled=source.enabled;
    result.hidden=source.hidden;
    result.hiddenByDefault=source.hiddenByDefault;
    result.allowsHiding=source.allowsHiding;
    result.preferredPlacement=static_cast<UITabPlacement>(source.preferredPlacement);
    result.selectedImage=impl::image(source.selectedImage);
    if (!source.subtitle.empty()) result.subtitle=impl::string(source.subtitle);
    if (!source.badge.value.empty()) result.badgeValue=impl::string(source.badge.value);
    return result;
}
// Set controller.tabs with your own view controller providers before applying
// display policies. UIKit assigns a system identifier to UISearchTab.
inline void configure(UITabBarController* controller, const TabBar& tabs, bool animated=false) {
    if (tabs.preferredPlacement==TabBarPlacement::Sidebar) controller.mode=UITabBarControllerModeTabSidebar;
    controller.sidebar.preferredPlacement=tabs.preferredPlacement==TabBarPlacement::Automatic ?
        UITabBarControllerSidebarPlacementAutomatic : tabs.preferredPlacement==TabBarPlacement::Sidebar ?
        UITabBarControllerSidebarPlacementSidebar : UITabBarControllerSidebarPlacementTabBar;
    controller.sidebar.preferredLayout=static_cast<UITabBarControllerSidebarLayout>(tabs.preferredSidebarLayout);
    controller.sidebar.hidden=tabs.sidebarHidden;
    auto id=tabs.prominentTabIdentifier();
    if (!id)
        for (const auto& t : tabs.tabs()) if (t.role==Tab::Role::Prominent) { id=t.id; break; }
    auto identifier=[&](const std::string& value) {
        auto item=tabs.find(value);
        return item && item->role==Tab::Role::Search ? UISearchTab.identifier : impl::string(value);
    };
    [controller setProminentTabIdentifier:id ? identifier(*id) : nil animated:animated];
    if (tabs.compactTabIdentifiers) {
        NSMutableArray<NSString*>* ids=[NSMutableArray array];
        for (auto& value : *tabs.compactTabIdentifiers) [ids addObject:identifier(value)];
        controller.compactTabIdentifiers=ids;
    } else controller.compactTabIdentifiers=nil;
    for (UITab* tab in controller.tabs)
        if ([tab.identifier isEqualToString:identifier(tabs.value())]) controller.selectedTab=tab;
    controller.tabBarMinimizeBehavior=static_cast<UITabBarMinimizeBehavior>(tabs.minimization.minimizationBehavior);
    auto appearance=[controller.tabBar.standardAppearance copy];
    appearance.overrideUserInterfaceStyle=impl::interfaceStyle(tabs.overrideUserInterfaceStyle);
    controller.tabBar.standardAppearance=appearance;
    if (tabs.tintColor) controller.tabBar.tintColor=impl::color(*tabs.tintColor);
    [controller setTabBarHidden:tabs.hidden animated:animated];
}
inline void setBottomAccessory(UITabBarController* controller, UIView* content, bool animated=false) {
    [controller setBottomAccessory:content ? [[UITabAccessory alloc] initWithContentView:content] : nil
                          animated:animated];
}
inline void configure(UIToolbar* toolbar, const Toolbar& bar, bool animated=false) {
    NSMutableArray<UIBarButtonItem*>* items=[NSMutableArray array];
    for (const auto& source : bar.items())
        if (!source.hidden) [items addObject:barButtonItem(source)];
    [toolbar setItems:items animated:animated];
    toolbar.hidden=bar.hidden;
    auto appearance=[toolbar.standardAppearance copy];
    appearance.overrideUserInterfaceStyle=impl::interfaceStyle(bar.overrideUserInterfaceStyle);
    toolbar.standardAppearance=appearance;
    if (bar.tintColor) toolbar.tintColor=impl::color(*bar.tintColor);
}

inline void configureItems(UINavigationItem* item, const NavigationBar& bar) {
    using Placement=ToolbarItemPlacement;
    // Keep adjacent named groups together when UIKit makes room for a title.
    auto groups=[&](Placement placement) {
        NSMutableArray<UIBarButtonItemGroup*>* result=[NSMutableArray array];
        NSMutableArray<UIBarButtonItem*>* members=[NSMutableArray array];
        auto flush=[&] {
            if (members.count) {
                [result addObject:[UIBarButtonItemGroup fixedGroupWithRepresentativeItem:nil items:members]];
                members=[NSMutableArray array];
            }
        };
        std::string group;
        for (auto& i : bar.items()) {
            if (i.hidden || i.placement!=placement) continue;
            if (placement!=Placement::TopBarPinnedTrailing && (group.empty() || group!=i.group)) flush();
            group=i.group;
            [members addObject:barButtonItem(i)];
        }
        flush();
        return result;
    };
    item.leadingItemGroups=groups(Placement::Leading);
    item.centerItemGroups=groups(Placement::Principal);
    item.trailingItemGroups=groups(Placement::Trailing);
    item.pinnedTrailingGroup=groups(Placement::TopBarPinnedTrailing).firstObject;
    std::vector<ContextMenu::Item> rows;
    for (auto& i : bar.items()) {
        if (i.hidden || i.placement!=Placement::Overflow || i.space!=BarButtonItem::Space::None) continue;
        auto& row=rows.emplace_back();
        row.label=i.title.empty() ? (i.accessibilityLabel.empty()?i.id:i.accessibilityLabel) : i.title;
        row.enabled=i.isEnabled();
        row.symbol=i.image;
        row.checked=i.selected;
        row.destructive=i.style==BarButtonItem::Style::Destructive;
        row.action=i.action;
        row.children=i.menu;
    }
    auto provider=bar.toolbarOverflowMenu;
    if (!rows.empty() || provider) {
        item.additionalOverflowItems=[UIDeferredMenuElement elementWithUncachedProvider:
            ^(void (^completion)(NSArray<UIMenuElement*>*)) {
                auto entries=rows;
                if (provider) provider(entries);
                completion(menu(entries).children);
            }];
    } else item.additionalOverflowItems=nil;
}

inline void configure(UINavigationItem* item, const NavigationBar& bar) {
    configureItems(item,bar);
    if (item.standardAppearance || bar.overrideUserInterfaceStyle!=InterfaceStyle::Unspecified) {
        UINavigationBarAppearance* appearance=[item.standardAppearance copy] ?: [UINavigationBarAppearance new];
        appearance.overrideUserInterfaceStyle=impl::interfaceStyle(bar.overrideUserInterfaceStyle);
        item.standardAppearance=appearance;
    }
    item.title=impl::string(bar.title);
    item.subtitle=bar.subtitle.empty()?nil:impl::string(bar.subtitle);
    item.hidesBackButton=bar.hidesBackButton;
    item.largeTitle=bar.largeTitle.empty()?nil:impl::string(bar.largeTitle);
    item.largeSubtitle=bar.largeSubtitle.empty()?nil:impl::string(bar.largeSubtitle);
    item.largeTitleDisplayMode=bar.titleDisplayMode==ToolbarTitleDisplayMode::Automatic ?
        UINavigationItemLargeTitleDisplayModeAutomatic : bar.titleDisplayMode==ToolbarTitleDisplayMode::Large ?
        UINavigationItemLargeTitleDisplayModeAlways : UINavigationItemLargeTitleDisplayModeNever;
    if (auto provider=bar.titleMenuProvider)
        item.titleMenuProvider=^UIMenu*(NSArray<UIMenuElement*>*) { return menu(provider()); };
    else item.titleMenuProvider=nil;
#if __IPHONE_OS_VERSION_MAX_ALLOWED >= 270100
    if (@available(iOS 27.1,*))
        item.verticalBarCompressionBehavior=static_cast<UIVerticalBarCompressionBehavior>(bar.verticalCompressionBehavior);
#endif
    if (!bar.backButtonTitle.empty()) item.backButtonTitle=impl::string(bar.backButtonTitle);
    auto minimization=item.navigationBarMinimization;
    minimization.minimizationBehavior=static_cast<UIBarMinimizationBehavior>(bar.minimization.minimizationBehavior);
    minimization.safeAreaAdjustment=static_cast<UIBarMinimizationSafeAreaAdjustment>(bar.minimization.safeAreaAdjustment);
    minimization.restorationBehavior=static_cast<UIBarMinimizationRestorationBehavior>(bar.minimization.restorationBehavior);
    item.navigationBarMinimization=minimization;
#if __IPHONE_OS_VERSION_MAX_ALLOWED >= 270200
    if (@available(iOS 27.2,*)) item.titleAlignment=static_cast<UINavigationItemTitleAlignment>(bar.titleAlignment);
#endif
}
inline void configure(UISearchBar* bar, const SearchBar& model) {
    bar.text=impl::string(model.value());
    bar.placeholder=impl::string(model.config.placeholder);
    bar.prompt=model.prompt.empty() ? nil : impl::string(model.prompt);
    bar.showsBookmarkButton=model.showsBookmarkButton;
    bar.showsSearchResultsButton=model.showsSearchResultsButton;
    bar.searchResultsButtonSelected=model.isSearchResultsButtonSelected;
    bar.showsCancelButton=model.showsCancelButton;
    NSMutableArray<NSString*>* titles=[NSMutableArray array];
    for (auto& title : model.scopes.labels) [titles addObject:impl::string(title)];
    bar.scopeButtonTitles=titles;
    if (titles.count) bar.selectedScopeButtonIndex=model.scopes.value();
    bar.showsScopeBar=model.showsScopeBar;
}
inline void configure(UINavigationItem* item, UISearchController* controller, const SearchBar& model) {
    configure(controller.searchBar,model);
    item.searchController=controller;
    item.hidesSearchBarWhenScrolling=model.hidesSearchBarWhenScrolling;
    item.preferredSearchBarPlacement=static_cast<UINavigationItemSearchBarPlacement>(model.preferredPlacement);
}
inline UIScrollEdgeElementContainerInteraction* trackEdge(UIView* container, UIScrollView* scroll, UIRectEdge edge) {
    auto interaction=[UIScrollEdgeElementContainerInteraction new];
    interaction.scrollView=scroll;
    interaction.edge=edge;
    [container addInteraction:interaction];
    return interaction;
}
inline void configure(UIScrollView* view, const ScrollEdgeEffect& edge) {
    bool rtl=edge.direction==LayoutDirection::RightToLeft;
    UIScrollEdgeEffect* effect=edge.edge==Edge::Top ? view.topEdgeEffect : edge.edge==Edge::Bottom ?
        view.bottomEdgeEffect : ((edge.edge==Edge::Leading)!=rtl ? view.leftEdgeEffect : view.rightEdgeEffect);
    effect.hidden=edge.hidden;
    effect.style=edge.style==ScrollEdgeEffectStyle::Hard ? UIScrollEdgeEffectStyle.hardStyle :
                 edge.style==ScrollEdgeEffectStyle::Soft ? UIScrollEdgeEffectStyle.softStyle :
                                                          UIScrollEdgeEffectStyle.automaticStyle;
}
// The presenter supplies the source view and its local anchor for an iPad
// action sheet. UIKit does not support custom accessories or suppression rows.
inline UIAlertController* alertController(const AlertOptions& options, AlertCompletion completion,
                                          UIAlertControllerStyle style=UIAlertControllerStyleAlert,
                                          UIView* source=nil, Rect anchor={}) {
    if ((options.prompt && style!=UIAlertControllerStyleAlert) || options.suppression ||
        options.accessory.draw || options.accessory.input) return nil;
    std::vector<AlertAction> actions=options.actions;
    if (actions.empty()) actions.push_back({1,"OK",AlertActionRole::Default,true,{}});
    std::map<int,bool> seen;
    bool hasCancel=false;
    for (auto& action : actions) {
        if (action.title.empty() || !seen.emplace(action.id,true).second) return nil;
        if (action.role==AlertActionRole::Cancel || action.id==options.cancelActionID) {
            if (hasCancel) return nil;
            hasCancel=true;
        }
    }
    if ((options.cancelActionID && !seen.contains(*options.cancelActionID)) ||
        (options.defaultActionID && !seen.contains(*options.defaultActionID))) return nil;
    auto result=[UIAlertController alertControllerWithTitle:impl::string(options.headline)
        message:options.informativeText.empty()?nil:impl::string(options.informativeText) preferredStyle:style];
    if (options.severity==AlertSeverity::Critical) result.severity=UIAlertControllerSeverityCritical;
    if (options.prompt) {
        auto prompt=*options.prompt;
        [result addTextFieldWithConfigurationHandler:^(UITextField* field) {
            field.placeholder=impl::string(prompt.placeholder);
            field.secureTextEntry=prompt.secure;
            field.text=impl::string(prompt.initialText);
            if (prompt.selectOnOpen) {
                [field addAction:[UIAction actionWithHandler:^(UIAction* event) {
                    [(UITextField*)event.sender selectAll:nil];
                }] forControlEvents:UIControlEventEditingDidBegin];
            }
        }];
    }
    __weak UIAlertController* weak=result;
    for (auto& a : actions) {
        int identifier=a.id;
        bool cancel=a.role==AlertActionRole::Cancel || identifier==options.cancelActionID;
        auto role=cancel ? UIAlertActionStyleCancel : a.role==AlertActionRole::Destructive ?
                  UIAlertActionStyleDestructive : UIAlertActionStyleDefault;
        auto action=[UIAlertAction actionWithTitle:impl::string(a.title) style:role handler:^(UIAlertAction*) {
            if (!completion) return;
            AlertResult data;
            data.actionID=identifier;
            data.kind=cancel ? AlertResultKind::Cancelled : AlertResultKind::Action;
            if (UITextField* field=weak.textFields.firstObject)
                data.promptText=std::string(field.text.UTF8String ?: "");
            completion(std::move(data));
        }];
        action.enabled=a.enabled;
        [result addAction:action];
        bool preferred=options.defaultActionID ? identifier==options.defaultActionID : a.role==AlertActionRole::Default;
        if (preferred && !cancel && style==UIAlertControllerStyleAlert) result.preferredAction=action;
    }
    if (style==UIAlertControllerStyleActionSheet && source) {
        result.popoverPresentationController.sourceView=source;
        result.popoverPresentationController.sourceRect=internal::visible(anchor) ? impl::frame(anchor) : source.bounds;
    }
    return result;
}

inline UISheetPresentationControllerDetent* detent(const PresentationDetent& source, Insets insets = {}) {
    UISheetPresentationControllerDetent* result;
    if (source.identifier=="large") result=[UISheetPresentationControllerDetent largeDetent];
    else if (source.identifier=="medium") result=[UISheetPresentationControllerDetent mediumDetent];
    else {
        auto copy=source;
        result=[UISheetPresentationControllerDetent customDetentWithIdentifier:impl::string(copy.identifier)
            resolver:^CGFloat(id<UISheetPresentationControllerDetentResolutionContext> c) {
                auto height=copy.resolvedValue({float(c.maximumDetentValue),
                    c.containerTraitCollection.verticalSizeClass==UIUserInterfaceSizeClassCompact,insets});
                return height ? CGFloat(*height) : UISheetPresentationControllerDetentInactive;
            }];
    }
    if (source.backgroundEffect) result.backgroundEffect=glassEffect(*source.backgroundEffect);
    return result;
}
inline void configure(UISheetPresentationController* controller, const Sheet& model) {
    auto id=model.selectedDetentIdentifier();
    NSMutableArray<UISheetPresentationControllerDetent*>* detents=[NSMutableArray array];
    NSString* selected=nil;
    NSString* undimmed=nil;
    auto host=controller.containerView ?: controller.presentingViewController.viewIfLoaded;
    float height=host ? float(CGRectGetHeight(host.bounds)-host.safeAreaInsets.top-host.safeAreaInsets.bottom) : 0;
    for (auto& source : model.orderedDetents(height)) {
        auto value=detent(source,model.safeArea);
        if (source.identifier==id) selected=value.identifier;
        if (source.identifier==model.largestUndimmedDetentIdentifier) undimmed=value.identifier;
        [detents addObject:value];
    }
    controller.detents=detents;
    controller.selectedDetentIdentifier=selected;
    controller.largestUndimmedDetentIdentifier=undimmed;
    controller.preferredPlacement=static_cast<UISheetPresentationControllerPlacement>(model.preferredPlacement);
    controller.prefersGrabberVisible=model.dragIndicator==Visibility::Visible ||
        (model.dragIndicator==Visibility::Automatic && model.detents().size()>1);
    controller.prefersPageSizing=model.sizing==PresentationSizing::Page ||
        (model.sizing==PresentationSizing::Automatic && model.prefersPageSizing);
    controller.prefersEdgeAttachedInCompactHeight=model.prefersEdgeAttachedInCompactHeight;
    controller.widthFollowsPreferredContentSizeWhenEdgeAttached=model.widthFollowsPreferredContentSizeWhenEdgeAttached;
    controller.prefersScrollingExpandsWhenScrolledToEdge=model.prefersScrollingExpandsWhenScrolledToEdge;
    controller.preferredCornerRadius=model.preferredCornerRadius;
    controller.presentedViewController.modalInPresentation=model.interactiveDismissDisabled;
}
inline void configure(UIPopoverPresentationController* controller, const Sheet& model, UIView* source) {
    controller.sourceView=source;
    controller.sourceRect=model.sourceView ? impl::frame(*model.sourceView) : source.bounds;
    bool rtl=model.direction==LayoutDirection::RightToLeft;
    controller.permittedArrowDirections=!model.arrowEdge ? UIPopoverArrowDirectionAny :
        *model.arrowEdge==Edge::Top ? UIPopoverArrowDirectionUp :
        *model.arrowEdge==Edge::Bottom ? UIPopoverArrowDirectionDown :
        ((*model.arrowEdge==Edge::Leading)!=rtl ? UIPopoverArrowDirectionLeft : UIPopoverArrowDirectionRight);
    controller.presentedViewController.modalInPresentation=model.interactiveDismissDisabled;
}

// Configure a new controller before presentation. UIKit resolves the final
// adaptive style and delegates. The source rectangle uses the view's coordinates.
inline bool configurePresentation(UIViewController* controller, const Sheet& model, UIView* source=nil) {
    if (!controller || (model.presentationStyle==PresentationStyle::Popover && !source)) return false;
    controller.modalInPresentation=model.interactiveDismissDisabled;
    auto size=model.preferredContentSize;
    if (size.x>0 || size.y>0) controller.preferredContentSize=CGSizeMake(size.x,size.y);
    if (model.presentationStyle==PresentationStyle::FullScreenCover) {
        controller.modalPresentationStyle=UIModalPresentationFullScreen;
    } else if (model.presentationStyle==PresentationStyle::Popover) {
        controller.modalPresentationStyle=UIModalPresentationPopover;
        auto popover=controller.popoverPresentationController;
        configure(popover,model,source);
        configure(popover.adaptiveSheetPresentationController,model);
    } else {
        controller.modalPresentationStyle=model.sizing==PresentationSizing::Form ||
            model.sizing==PresentationSizing::Fitted ? UIModalPresentationFormSheet : UIModalPresentationPageSheet;
        configure(controller.sheetPresentationController,model);
        if (source) controller.sheetPresentationController.sourceView=source;
    }
    return true;
}
} // namespace lg::ios::native
#endif
#endif
