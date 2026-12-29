// Compile against both SDKs. These must stay real, mutable UIKit objects.
#include "platform_ios.hpp"
#include "ios_native.hpp"
#include "glass_app.hpp"
#include <cstdlib>

#if TARGET_OS_IOS && !TARGET_OS_MACCATALYST
namespace lg::ios {
UIView* nativeSmokeTest(std::shared_ptr<PlatformApp> app, UITabBarController* tabs,
                        UISheetPresentationController* sheet, UIScrollView* scroll) {
    auto root=makeView(std::move(app));
    [root addSubview:native::backgroundExtensionView([UIView new])];
    auto container=native::glassContainer({0,0,320,84},12);
    auto glass=native::glassView({0,0,52,52},Glass::clear().tint(Vec4::hex(0x33aaff,.35f)).interactive());
    glass.cornerConfiguration=[UICornerConfiguration configurationWithRadius:
                               [UICornerRadius containerConcentricRadiusWithMinimum:16]];
    [container.contentView addSubview:glass];
    auto config=ButtonConfiguration::prominentClearGlass();
    config.title="Continue";
    auto button=native::button(config);
    button.frame=CGRectMake(58,0,180,52);
    Menu options;
    options.addItem("Continue",[]{});
    options.identifier="edit";
    options.secondaryItemIdentifiers={"a","b"};
    options.preferredMenuElementOrder=MenuOrder::Fixed;
    options.preferredElementSize=MenuElementSize::Large;
    options.maximumNumberOfTitleLines=2;
    options.badgeCount=3;
    auto context=native::contextMenu(options);
    if (context.secondaryItemIdentifiers.count!=2 || context.badgeCount!=3 ||
        context.preferredMenuElementOrder!=UIContextMenuConfigurationElementOrderFixed) return nil;
    button.menu=native::menu(options);
    if (button.menu.preferredElementSize!=UIMenuElementSizeLarge ||
        button.menu.displayPreferences.maximumNumberOfTitleLines!=2) return nil;
    button.showsMenuAsPrimaryAction=YES;
    [container.contentView addSubview:button];
    Button favorite;
    favorite.frame={250,0,52,52};
    favorite.behavior=Button::Behavior::Toggle;
    favorite.config.icon="sf:heart";
    favorite.configuration.symbolContentTransition=SymbolContentTransition::MagicReplace;
    favorite.configurationUpdateHandler=[](auto& c,ControlState state){
        c.image=state.selected ? "sf:heart.fill" : "sf:heart";
    };
    favorite.menu.addItem("Edit",[]{});
    auto nativeFavorite=native::button(favorite);
    [container.contentView addSubview:nativeFavorite];
    [nativeFavorite sendActionsForControlEvents:UIControlEventPrimaryActionTriggered];
    if (!nativeFavorite.selected || !nativeFavorite.menu || !nativeFavorite.configuration.symbolContentTransition)
        return nil;
    [root addSubview:container];

    Slider slider;
    slider.trackConfiguration=Slider::TrackConfiguration::evenlySpaced(4);
    struct Trace { int changes=0, commits=0; bool editing=false; };
    auto trace=std::make_shared<Trace>();
    slider.onChange=[trace](float){ ++trace->changes; };
    slider.onCommit=[trace](float){ ++trace->commits; };
    slider.onEditingChanged=[trace](bool editing){ trace->editing=editing; };
    auto nativeSlider=native::slider(slider);
    [root addSubview:nativeSlider];
    [nativeSlider sendActionsForControlEvents:UIControlEventTouchDown];
    nativeSlider.value=.5f;
    [nativeSlider sendActionsForControlEvents:UIControlEventValueChanged];
    if (!trace->editing || trace->changes!=1 || trace->commits) return nil;
    [nativeSlider sendActionsForControlEvents:UIControlEventTouchCancel];
    if (trace->editing || trace->commits) return nil;
    [nativeSlider sendActionsForControlEvents:UIControlEventTouchDown];
    [nativeSlider sendActionsForControlEvents:UIControlEventValueChanged];
    [nativeSlider sendActionsForControlEvents:UIControlEventTouchUpInside];
    if (trace->editing || trace->changes!=2 || trace->commits!=1) return nil;
    [root addSubview:native::toggle(Switch{})];
    PageControl pages;
    pages.numberOfPages=3;
    pages.progress.emplace();
    pages.progress->preferredDuration=2;
    pages.progress->setDuration(4,1);
    pages.progress->shouldAdvanceToPage=[](int index) { return index>0; };
    [root addSubview:native::pageControl(pages)];
    [root addSubview:native::segmentedControl(SegmentedControl{})];
    TabBar model;
    model.setTabs({{.id="home",.title="Home",.image="sf:house"}});
    tabs.tabs=@[native::tab(model.tabs().front(), ^UIViewController*(UITab*) { return [UIViewController new]; })];
    native::configure(tabs,model);
    native::setBottomAccessory(tabs,[UIView new]);
    NavigationBar bar;
    BarButtonItem save{.id="save",.title="Save",.image="sf:bookmark",.action=[]{},
                       .placement=ToolbarItemPlacement::TopBarPinnedTrailing};
    save.badge.dot=true;
    bar.setItems({save,BarButtonItem{.id="print",.title="Print",.placement=ToolbarItemPlacement::Overflow}});
    native::configure(tabs.navigationItem,bar);
    native::configure([UIToolbar new],bar);
    native::configure(tabs.navigationItem,[[UISearchController alloc] initWithSearchResultsController:nil],SearchBar{});
    native::configure(scroll,ScrollEdgeEffect{});
    native::trackEdge(container,scroll,UIRectEdgeTop);
    Sheet optionsSheet;
    optionsSheet.setViewport(390,844);
    optionsSheet.setDetents({PresentationDetent::large(),PresentationDetent::medium()});
    optionsSheet.setSelectedDetentIdentifier("medium");
    native::configure(sheet,optionsSheet);
    if (sheet && ![sheet.detents.firstObject.identifier isEqual:UISheetPresentationControllerDetentIdentifierMedium])
        return nil;
    native::configurePresentation([UIViewController new],Popover{},button);
    native::configurePresentation([UIViewController new],FullScreenCover{});
    AlertOptions optionsForAlert;
    optionsForAlert.headline="Save changes?";
    auto dialog=native::alertController(optionsForAlert,[](auto){},UIAlertControllerStyleActionSheet,button);
    optionsForAlert.prompt.emplace();
    auto prompt=native::alertController(optionsForAlert,[](auto){});
    if (!dialog || !prompt) return nil;
    return root;
}

// Invoked only by the optional GlassPhone --native-check launch argument.
// Wait for a scene before constructing UIKit views and loading bundled shaders.
void runChecksOnActivation() {
    @autoreleasepool {
        __block id observer=nil;
        observer=[NSNotificationCenter.defaultCenter addObserverForName:UISceneDidActivateNotification
            object:nil queue:NSOperationQueue.mainQueue usingBlock:^(NSNotification* note) {
                if (![note.object isKindOfClass:UIWindowScene.class]) return;
                [NSNotificationCenter.defaultCenter removeObserver:observer];
                observer=nil;
                auto host=[UIViewController new];
                host.modalPresentationStyle=UIModalPresentationPageSheet;
                auto sheet=host.sheetPresentationController;
                auto view=nativeSmokeTest(std::make_shared<GlassApp>(), [UITabBarController new],
                                          sheet, [UIScrollView new]);
                if (!view || !sheet) {
                    NSLog(@"LiquidGlassCPP native checks failed");
                    std::abort();
                }
                NSLog(@"LiquidGlassCPP native checks passed");
            }];
    }
}
} // namespace lg::ios
#endif
