// Compile against both SDKs. These must stay real, mutable UIKit objects.
#include "platform_ios.hpp"
#include "ios_native.hpp"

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
    button.menu=native::menu(options.items);
    button.showsMenuAsPrimaryAction=YES;
    [container.contentView addSubview:button];
    [root addSubview:container];

    Slider slider;
    slider.trackConfiguration=Slider::TrackConfiguration::evenlySpaced(4);
    [root addSubview:native::slider(slider)];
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
    model.setTabs({{"home","Home","sf:house"}});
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
    native::configure(sheet,Sheet{});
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
} // namespace lg::ios
#endif
