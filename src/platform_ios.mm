#import <TargetConditionals.h>
#if TARGET_OS_IOS
#import "platform_ios.hpp"
#import <QuartzCore/QuartzCore.h>
#include <cmath>

using LGAccess = lg::detail::WindowAccess;
using LGEvent = lg::InputEvent;

namespace {
NSString* stringFor(const std::string& value) {
    return [[NSString alloc] initWithBytes:value.data() length:value.size()
                                encoding:NSUTF8StringEncoding] ?: @"";
}
std::string utf8(NSString* value) {
    return value.UTF8String ?: "";
}
std::shared_ptr<lg::PlatformApp> rootApp;
lg::AppLifecycleConfig lifecycle;
size_t visibleViews = 0;
}

@interface LGMetalView : UIView <UIKeyInput>
- (instancetype)initWithApp:(std::shared_ptr<lg::PlatformApp>)app;
- (void)step:(CADisplayLink*)link;
- (void)wake;
@end

// CADisplayLink retains its target until invalidation. Do not retain the view
// through the run loop after the embedding controller releases it.
@interface LGDisplayTarget : NSObject
@property(nonatomic, weak) LGMetalView* view;
@end
@implementation LGDisplayTarget
- (void)step:(CADisplayLink*)link { [self.view step:link]; }
@end

@interface LGAccessibilityElement : UIAccessibilityElement {
@public
    lg::AccessibilityNode node;
}
@property(nonatomic, weak) LGMetalView* host;
@end
@implementation LGAccessibilityElement
- (BOOL)performAction:(const std::function<void()>&)callback {
    LGMetalView* view = self.host;
    if (!view || !node.enabled || !callback) return NO;
    auto perform = callback;
    perform();
    [view wake];
    return YES;
}
- (BOOL)accessibilityActivate { return [self performAction:node.onActivate]; }
- (void)accessibilityIncrement { [self performAction:node.onIncrement]; }
- (void)accessibilityDecrement { [self performAction:node.onDecrement]; }
- (void)accessibilityElementDidBecomeFocused { [self performAction:node.onFocus]; }
@end

@implementation LGMetalView {
    std::shared_ptr<lg::PlatformApp> _app;
    lg::MetalRenderer _renderer;
    lg::DrawList _commands;
    CADisplayLink* _link;
    NSTimer* _timer;
    __weak UITouch* _finger;
    CFTimeInterval _previous;
    CGSize _size;
    UIEdgeInsets _insets;
    CGFloat _scale;
    BOOL _active, _secure, _rtl, _statusHidden;
    lg::ios::InterfaceStyle _statusScheme;
}
+ (Class)layerClass { return CAMetalLayer.class; }

- (void)updateAccessibility:(const std::vector<lg::AccessibilityNode>&)nodes {
    // Preserve VoiceOver focus when only a slider value or a tab frame changed.
    NSMutableDictionary<NSString*,LGAccessibilityElement*>* prior=[NSMutableDictionary dictionary];
    for (id old in self.accessibilityElements) {
        if ([old isKindOfClass:LGAccessibilityElement.class] && [old accessibilityIdentifier].length)
            prior[[old accessibilityIdentifier]]=old;
    }
    NSMutableArray* elements = [NSMutableArray arrayWithCapacity:nodes.size()];
    for (const auto& n : nodes) {
        auto identifier=stringFor(n.identifier);
        LGAccessibilityElement* item = prior[identifier];
        if (item) [prior removeObjectForKey:identifier];
        else item = [[LGAccessibilityElement alloc] initWithAccessibilityContainer:self];
        item.host = self;
        item->node = n;
        item.accessibilityIdentifier = identifier;
        item.accessibilityLabel = stringFor(n.label);
        item.accessibilityHint = stringFor(n.hint);
        item.accessibilityValue = n.secureEntry ? nil : stringFor(n.value);
        item.accessibilityFrameInContainerSpace = CGRectMake(n.frame.x, n.frame.y, n.frame.w, n.frame.h);
        UIAccessibilityTraits traits = UIAccessibilityTraitNone;
        if (n.role == "button" || n.onActivate) traits |= UIAccessibilityTraitButton;
        if (n.role == "header") traits |= UIAccessibilityTraitHeader;
        if (n.role == "searchField") traits |= UIAccessibilityTraitSearchField;
        if (n.role == "switch") traits |= UIAccessibilityTraitToggleButton;
        if (n.role == "tab") traits |= UIAccessibilityTraitButton;
        if (n.role == "link") traits |= UIAccessibilityTraitLink;
        if (n.role == "image") traits |= UIAccessibilityTraitImage;
        if (n.onIncrement || n.onDecrement) traits |= UIAccessibilityTraitAdjustable;
        if (!n.enabled) traits |= UIAccessibilityTraitNotEnabled;
        if (n.selected) traits |= UIAccessibilityTraitSelected;
        item.accessibilityTraits = traits;
        [elements addObject:item];
    }
    for (LGAccessibilityElement* old in prior.allValues) old.host=nil;
    if (![self.accessibilityElements isEqualToArray:elements]) {
        self.accessibilityElements = elements;
        if (self.window && UIAccessibilityIsVoiceOverRunning())
            UIAccessibilityPostNotification(UIAccessibilityLayoutChangedNotification,nil);
    }
}

- (instancetype)initWithApp:(std::shared_ptr<lg::PlatformApp>)app {
    self = [super initWithFrame:CGRectZero];
    if (!self || !app || !_renderer.init((__bridge void*)self.layer, self.traitCollection.displayScale))
        return nil;
    _app = std::move(app);
    self.opaque = YES;
    self.isAccessibilityElement = NO;
    [self addGestureRecognizer:[[UIHoverGestureRecognizer alloc] initWithTarget:self action:@selector(hover:)]];
    [self registerForTraitChanges:@[UITraitDisplayScale.class, UITraitLayoutDirection.class,
                                    UITraitUserInterfaceStyle.class] withAction:@selector(environmentChanged)];
    NSNotificationCenter* center = NSNotificationCenter.defaultCenter;
    [center addObserver:self selector:@selector(environmentNotification:)
                   name:UIAccessibilityReduceMotionStatusDidChangeNotification object:nil];
    [center addObserver:self selector:@selector(environmentNotification:)
                   name:UIScreenBrightnessDidChangeNotification object:nil];
    [center addObserver:self selector:@selector(sceneChanged:) name:UISceneDidActivateNotification object:nil];
    [center addObserver:self selector:@selector(sceneChanged:) name:UISceneWillDeactivateNotification object:nil];
    [center addObserver:self selector:@selector(lowMemory:) name:UIApplicationDidReceiveMemoryWarningNotification object:nil];
    __weak LGMetalView* weak = self;
    _app->setFrameWake([weak] {
        if (NSThread.isMainThread) [weak wake];
        else dispatch_async(dispatch_get_main_queue(), ^{ [weak wake]; });
    });
    LGAccess::attachAccessibility(*_app, [weak](const auto& nodes) {
        LGMetalView* view = weak;
        [view updateAccessibility:nodes];
        return view != nil;
    }, [](const std::string& message) {
        UIAccessibilityPostNotification(UIAccessibilityAnnouncementNotification, stringFor(message));
        return true;
    });
    if (!_app->accessibilityNodes().empty()) [self updateAccessibility:_app->accessibilityNodes()];
    return self;
}
- (void)dealloc {
    [_link invalidate];
    [_timer invalidate];
    if (_app) LGAccess::detach(*_app);
}
- (void)environmentNotification:(NSNotification*)note { [self environmentChanged]; }
- (void)lowMemory:(NSNotification*)note { _renderer.releaseTransientResources(); }
- (void)didMoveToWindow {
    [super didMoveToWindow];
    if (_link) {
        [self setActive:NO];
        [_link invalidate];
        _link = nil;
        --visibleViews;
    }
    if (!self.window) return;
    ++visibleViews;
    LGDisplayTarget* target = [LGDisplayTarget new];
    target.view = self;
    _link = [CADisplayLink displayLinkWithTarget:target selector:@selector(step:)];
    _link.paused = YES;
    [_link addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
    [self environmentChanged];
    [self setActive:!self.hidden && self.window.windowScene.activationState == UISceneActivationStateForegroundActive];
}
- (void)setHidden:(BOOL)hidden {
    [super setHidden:hidden];
    if (_app && self.window)
        [self setActive:!hidden && self.window.windowScene.activationState == UISceneActivationStateForegroundActive];
}
- (void)sceneChanged:(NSNotification*)note {
    if (self.window.windowScene == note.object)
        [self setActive:!self.hidden && [note.name isEqualToString:UISceneDidActivateNotification]];
}
- (void)setActive:(BOOL)active {
    if (_active == active) return;
    _active = active;
    _finger = nil;
    _app->onInput(LGEvent::signal(active ? LGEvent::FocusGained : LGEvent::FocusLost));
    if (active) {
        [self environmentChanged];
        _renderer.invalidateFrame();
        [self wake];
    } else {
        [self resignFirstResponder];
        [_timer invalidate];
        _timer = nil;
        _link.paused = YES;
        _previous = 0;
    }
}
- (void)environmentChanged {
    if (!self.window || !_app) return;
    LGAccess::updatePreferences(*_app, lg::querySystemPreferences());
    LGAccess::updateDisplayHeadroom(*_app, self.window.windowScene.screen.currentEDRHeadroom);
    _app->onInterfaceStyleChanged(self.traitCollection.userInterfaceStyle == UIUserInterfaceStyleDark);
    [self setNeedsLayout];
    [self wake];
}
- (void)safeAreaInsetsDidChange {
    [super safeAreaInsetsDidChange];
    [self setNeedsLayout];
}
- (void)layoutSubviews {
    [super layoutSubviews];
    if (!self.window || !_app) return;
    const CGSize size = self.bounds.size;
    const CGFloat scale = self.traitCollection.displayScale;
    const UIEdgeInsets s = self.safeAreaInsets;
    const BOOL rtl = self.effectiveUserInterfaceLayoutDirection == UIUserInterfaceLayoutDirectionRightToLeft;
    if (CGSizeEqualToSize(_size, size) && _scale == scale &&
        UIEdgeInsetsEqualToEdgeInsets(_insets, s) && _rtl == rtl) return;
    _size = size;
    _scale = scale;
    _insets = s;
    _rtl = rtl;
    self.contentScaleFactor = scale;
    if (size.width <= 0 || size.height <= 0) { _link.paused = YES; _previous=0; return; }
    _renderer.resize(int(std::lround(size.width * scale)), int(std::lround(size.height * scale)), scale);
    _app->onSafeAreaChanged({float(s.top), float(rtl ? s.right : s.left),
                             float(s.bottom), float(rtl ? s.left : s.right)}, rtl);
    _app->setViewport(size.width, size.height);
    [self wake];
}
- (void)wake {
    if (!_active || _size.width <= 0 || _size.height <= 0) return;
    [_timer invalidate];
    _timer = nil;
    _link.paused = NO;
}
- (void)step:(CADisplayLink*)link {
    if (!_active || !_app || _size.width <= 0 || _size.height <= 0) return;
    LGAccess::FrameScope frame(_app.get());
    const double now = link.targetTimestamp;
    _app->tick(_previous ? std::clamp(now - _previous, .0001, .1) : now - link.timestamp);
    _previous = now;
    _app->buildDrawList(_commands, _renderer);
    _renderer.renderIfChanged(_commands);
    [self updateKeyboard];
    if (rootApp==_app && self.window.rootViewController.view==self) {
        const auto& config=_app->windowConfig();
        if (_statusHidden!=config.statusBarHidden || _statusScheme!=config.statusBarColorScheme) {
            _statusHidden=config.statusBarHidden;
            _statusScheme=config.statusBarColorScheme;
            [self.window.rootViewController setNeedsStatusBarAppearanceUpdate];
        }
    }
    const double delay = _app->frameDelay();
    if (delay == 0 || !_renderer.canPauseDisplayLink()) return;
    link.paused = YES;
    _previous = 0;
    if (delay > 0) {
        __weak LGMetalView* weak = self;
        _timer = [NSTimer timerWithTimeInterval:delay repeats:NO block:^(NSTimer*) { [weak wake]; }];
        [NSRunLoop.mainRunLoop addTimer:_timer forMode:NSRunLoopCommonModes];
    }
}

- (void)sendInput:(const LGEvent&)event {
    _app->onInput(event);
    [self updateKeyboard];
    [self wake];
}
- (void)sendPointer:(LGEvent::Type)type location:(CGPoint)p taps:(NSUInteger)count {
    auto event = LGEvent::signal(type);
    event.x = p.x;
    event.y = p.y;
    event.clickCount = int(count);
    [self sendInput:event];
}
- (void)touchesBegan:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
    if (_finger) return;
    UITouch* finger = touches.anyObject;
    _finger = finger;
    [self sendPointer:LGEvent::MouseDown location:[finger locationInView:self] taps:finger.tapCount];
}
- (void)touchesMoved:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
    UITouch* finger = _finger;
    if (finger && [touches containsObject:finger])
        [self sendPointer:LGEvent::MouseMove location:[finger locationInView:self] taps:finger.tapCount];
}
- (void)touchesEnded:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
    UITouch* finger = _finger;
    if (!finger || ![touches containsObject:finger]) return;
    _finger = nil;
    [self sendPointer:LGEvent::MouseUp location:[finger locationInView:self] taps:finger.tapCount];
    [self sendPointer:LGEvent::PointerLeave location:CGPointMake(-1,-1) taps:0];
}
- (void)touchesCancelled:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event {
    UITouch* finger = _finger;
    if (!finger || ![touches containsObject:finger]) return;
    _finger = nil;
    [self sendInput:LGEvent::signal(LGEvent::Cancel)];
    [self sendPointer:LGEvent::PointerLeave location:CGPointMake(-1,-1) taps:0];
}
- (void)hover:(UIHoverGestureRecognizer*)gesture {
    if (_finger) return;
    BOOL ended = gesture.state == UIGestureRecognizerStateEnded || gesture.state == UIGestureRecognizerStateCancelled;
    [self sendPointer:ended ? LGEvent::PointerLeave : LGEvent::MouseMove
             location:[gesture locationInView:self] taps:0];
}

// UIKit handles software keyboard composition. Deliver the committed UTF-8
// string as one editor event and keep native key presses from inserting twice.
- (BOOL)canBecomeFirstResponder { return _app && _app->wantsTextInput(); }
- (BOOL)hasText { return _app && _app->hasTextInput(); }
- (BOOL)isSecureTextEntry { return _secure; }
- (void)setSecureTextEntry:(BOOL)value { _secure = value; }
- (UITextAutocorrectionType)autocorrectionType { return UITextAutocorrectionTypeNo; }
- (void)updateKeyboard {
    if (!_active) return;
    if (!_app->wantsTextInput()) {
        if (self.isFirstResponder) [self resignFirstResponder];
        return;
    }
    const BOOL secure = _app->secureTextInput();
    BOOL changed = secure != _secure;
    _secure = secure;
    if (!self.isFirstResponder) [self becomeFirstResponder];
    else if (changed) [self reloadInputViews];
}
- (BOOL)accessibilityPerformEscape {
    if (!_active || !_app) return NO;
    auto escape=LGEvent::signal(LGEvent::KeyDown);
    escape.keyCode=lg::KeyCode::Escape;
    [self sendInput:escape];
    return YES;
}
- (void)insertText:(NSString*)text {
    auto event = LGEvent::signal(LGEvent::KeyDown);
    if ([text isEqualToString:@"\n"] || [text isEqualToString:@"\r"]) event.keyCode = lg::KeyCode::Return;
    else if ([text isEqualToString:@"\t"]) event.keyCode = lg::KeyCode::Tab;
    else event.text = utf8(text);
    [self sendInput:event];
}
- (void)deleteBackward {
    auto event = LGEvent::signal(LGEvent::KeyDown);
    event.keyCode = lg::KeyCode::Backspace;
    [self sendInput:event];
}
- (void)pressesBegan:(NSSet<UIPress*>*)presses withEvent:(UIPressesEvent*)event {
    NSMutableSet* remaining = [presses mutableCopy];
    for (UIPress* press in presses) {
        UIKey* key = press.key;
        if (!key) continue;
        auto input = LGEvent::signal(LGEvent::KeyDown);
        input.cmd = key.modifierFlags & UIKeyModifierCommand;
        input.ctrl = key.modifierFlags & UIKeyModifierControl;
        input.shift = key.modifierFlags & UIKeyModifierShift;
        input.alt = key.modifierFlags & UIKeyModifierAlternate;
        switch (key.keyCode) {
            case UIKeyboardHIDUsageKeyboardLeftArrow: input.keyCode = lg::KeyCode::LeftArrow; break;
            case UIKeyboardHIDUsageKeyboardRightArrow: input.keyCode = lg::KeyCode::RightArrow; break;
            case UIKeyboardHIDUsageKeyboardUpArrow: input.keyCode = lg::KeyCode::UpArrow; break;
            case UIKeyboardHIDUsageKeyboardDownArrow: input.keyCode = lg::KeyCode::DownArrow; break;
            case UIKeyboardHIDUsageKeyboardTab: input.keyCode = lg::KeyCode::Tab; break;
            case UIKeyboardHIDUsageKeyboardEscape: input.keyCode = lg::KeyCode::Escape; break;
            case UIKeyboardHIDUsageKeyboardHome: input.keyCode = lg::KeyCode::Home; break;
            case UIKeyboardHIDUsageKeyboardEnd: input.keyCode = lg::KeyCode::End; break;
            case UIKeyboardHIDUsageKeyboardDeleteForward: input.keyCode = lg::KeyCode::ForwardDelete; break;
            default:
                if ((!input.cmd && !input.ctrl) || key.charactersIgnoringModifiers.length != 1) continue;
                input.ch = char([key.charactersIgnoringModifiers characterAtIndex:0]);
                break;
        }
        [remaining removeObject:press];
        [self sendInput:input];
    }
    if (remaining.count) [super pressesBegan:remaining withEvent:event];
}
@end

@interface LGRootViewController : UIViewController
@end
@implementation LGRootViewController
- (BOOL)prefersStatusBarHidden { return rootApp && rootApp->windowConfig().statusBarHidden; }
- (UIStatusBarStyle)preferredStatusBarStyle {
    if (!rootApp) return UIStatusBarStyleDefault;
    auto scheme=rootApp->windowConfig().statusBarColorScheme;
    return scheme==lg::ios::InterfaceStyle::Dark ? UIStatusBarStyleLightContent :
           scheme==lg::ios::InterfaceStyle::Light ? UIStatusBarStyleDarkContent : UIStatusBarStyleDefault;
}
@end

@interface LGSceneDelegate : UIResponder <UIWindowSceneDelegate>
@property(nonatomic, strong) UIWindow* window;
@end
@implementation LGSceneDelegate
- (void)scene:(UIScene*)scene willConnectToSession:(UISceneSession*)session
      options:(UISceneConnectionOptions*)options {
    if (![scene isKindOfClass:UIWindowScene.class] || !rootApp) return;
    UIView* view = lg::ios::makeView(rootApp);
    if (!view) {
        NSLog(@"LiquidGlassCPP: unable to initialize Metal. Check shaders.metal in the app bundle.");
        return;
    }
    self.window = [[UIWindow alloc] initWithWindowScene:(UIWindowScene*)scene];
    UIViewController* controller = [LGRootViewController new];
    controller.view = view;
    self.window.rootViewController = controller;
    [self.window makeKeyAndVisible];
}
@end

@interface LGAppDelegate : UIResponder <UIApplicationDelegate>
@end
@implementation LGAppDelegate
- (UISceneConfiguration*)application:(UIApplication*)application
      configurationForConnectingSceneSession:(UISceneSession*)session options:(UISceneConnectionOptions*)options {
    UISceneConfiguration* config = [[UISceneConfiguration alloc] initWithName:nil sessionRole:session.role];
    config.delegateClass = LGSceneDelegate.class;
    return config;
}
- (void)applicationWillTerminate:(UIApplication*)application {
    if (auto callback = std::exchange(lifecycle.onWillTerminate, {})) callback();
}
@end

namespace lg {
namespace ios {
UIView* makeView(std::shared_ptr<PlatformApp> app) {
    return [[LGMetalView alloc] initWithApp:std::move(app)];
}
}
int runPlatformApp(PlatformApp& app) { return runPlatformApp(app, {}); }
int runPlatformApp(PlatformApp& app, AppLifecycleConfig config) {
    @autoreleasepool {
        rootApp = std::shared_ptr<PlatformApp>(&app, [](PlatformApp*) {});
        lifecycle = std::move(config);
        std::string path = utf8(NSBundle.mainBundle.executablePath);
        char* argv[] = {path.data(), nullptr};
        return UIApplicationMain(1, argv, nil, NSStringFromClass(LGAppDelegate.class));
    }
}
size_t liveWindowCount() { return visibleViews; }
std::string getClipboardText() { return utf8(UIPasteboard.generalPasteboard.string); }
void setClipboardText(const std::string& value) { UIPasteboard.generalPasteboard.string = stringFor(value); }
SystemPreferences querySystemPreferences() { return {bool(UIAccessibilityIsReduceMotionEnabled())}; }
AccessibilityCapabilities queryAccessibilityCapabilities() { return {true, true, true, true, true}; }
} // namespace lg
#endif
