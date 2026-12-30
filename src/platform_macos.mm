#import <Cocoa/Cocoa.h>
#import <ImageIO/ImageIO.h>
#import <QuartzCore/QuartzCore.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#import <UserNotifications/UserNotifications.h>
#import <LocalAuthentication/LocalAuthentication.h>
#import <LocalAuthenticationEmbeddedUI/LocalAuthenticationEmbeddedUI.h>
#import <OpenDirectory/OpenDirectory.h>

#include "platform_macos.hpp"
#include "behind_window_tint.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <sys/stat.h>
#include <unordered_map>

namespace lg::detail {
namespace {

struct MacWallpaperThumb {
    std::string path;
    int64_t mtimeSec = 0;
    int width = 0;
    int height = 0;
    std::vector<uint8_t> rgba;
};

std::mutex& macWallpaperCacheMutex() {
    static std::mutex m;
    return m;
}

MacWallpaperThumb& macWallpaperCache() {
    static MacWallpaperThumb cache;
    return cache;
}

bool decodeMacWallpaperThumbnail(NSString* path, int64_t mtimeSec, MacWallpaperThumb& out) {
    if (!path || path.length == 0) return false;
    NSURL* url = [NSURL fileURLWithPath:path];
    CGImageSourceRef src = CGImageSourceCreateWithURL((__bridge CFURLRef)url, nullptr);
    if (!src) return false;
    NSDictionary* opts = @{
        (__bridge NSString*)kCGImageSourceCreateThumbnailFromImageAlways: @YES,
        (__bridge NSString*)kCGImageSourceCreateThumbnailWithTransform: @YES,
        (__bridge NSString*)kCGImageSourceThumbnailMaxPixelSize: @64,
    };
    CGImageRef cgImg = CGImageSourceCreateThumbnailAtIndex(src, 0, (__bridge CFDictionaryRef)opts);
    CFRelease(src);
    if (!cgImg) return false;
    const int w = std::clamp(int(CGImageGetWidth(cgImg)), 1, 64);
    const int h = std::clamp(int(CGImageGetHeight(cgImg)), 1, 64);
    std::vector<uint8_t> rgba(size_t(w) * size_t(h) * 4u, 0);
    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    if (!cs) cs = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(
        rgba.data(), size_t(w), size_t(h), 8, size_t(w) * 4u, cs,
        uint32_t(kCGImageAlphaPremultipliedLast) | uint32_t(kCGBitmapByteOrder32Big));
    if (ctx) {
        CGContextSetInterpolationQuality(ctx, kCGInterpolationLow);
        CGContextDrawImage(ctx, CGRectMake(0, 0, w, h), cgImg);
        CGContextRelease(ctx);
    }
    if (cs) CGColorSpaceRelease(cs);
    CGImageRelease(cgImg);
    if (!ctx) return false;
    out.path = path.UTF8String ? path.UTF8String : "";
    out.mtimeSec = mtimeSec;
    out.width = w;
    out.height = h;
    out.rgba = std::move(rgba);
    return true;
}

Vec4 sampleMacBehindWindowTint(NSString* wallpaperPath, int64_t mtimeSec,
                               Rect winBounds, Rect screenBounds,
                               bool hasFillFallback, Vec4 fillFallback) {
    if (wallpaperPath && wallpaperPath.length > 0) {
        std::string key = wallpaperPath.UTF8String ? wallpaperPath.UTF8String : "";
        MacWallpaperThumb local;
        bool hit = false;
        {
            std::lock_guard<std::mutex> lock(macWallpaperCacheMutex());
            auto& cache = macWallpaperCache();
            if (cache.path == key && cache.mtimeSec == mtimeSec && !cache.rgba.empty()) {
                local = cache;
                hit = true;
            }
        }
        if (!hit) {
            if (decodeMacWallpaperThumbnail(wallpaperPath, mtimeSec, local)) {
                std::lock_guard<std::mutex> lock(macWallpaperCacheMutex());
                macWallpaperCache() = local;
                hit = true;
            }
        }
        if (hit && !local.rgba.empty()) {
            const auto region = behindWindowRegionOnScreen(winBounds, screenBounds, false);
            Vec4 sampled = sampleBehindWindowRGBA(local.rgba.data(), local.width, local.height, region, true);
            if (sampled.w > 0.001f) return sampled;
        }
    }
    if (hasFillFallback) {
        return {fillFallback.x, fillFallback.y, fillFallback.z,
                computeAmbientRimStrength(fillFallback.x, fillFallback.y, fillFallback.z)};
    }
    return {0.0f, 0.0f, 0.0f, 0.0f};
}

} // namespace
} // namespace lg::detail

@class LGAccessibleElement;

@interface GlassBehindWindowBlurView : NSVisualEffectView
@end

@interface GlassMetalSurfaceView : NSView
@property (strong, readonly) CAMetalLayer* metalLayer;
@end

@interface GlassMetalView : NSView <NSDraggingDestination, NSDraggingSource> {
@public
    uint32_t _dragSourceAllowedOps;
    lg::DragSourceCompletion _dragSourceCompletion;
    lg::DragData _cachedDragData;
    NSInteger _cachedDragSequence;
}
@property (strong, readonly) CAMetalLayer* metalLayer;
@property (strong) GlassBehindWindowBlurView* backdropBlurView;
@property (strong) GlassMetalSurfaceView* metalSurfaceView;
@property (nonatomic) BOOL behindWindowBlurActive;
@property (nonatomic) BOOL behindWindowBlurDark;
@property (nonatomic) BOOL behindWindowBlurUnderlay;
@property (nonatomic) BOOL behindWindowBlurInitialized;
- (void)syncBehindWindowBlur:(BOOL)enabled darkMode:(BOOL)dark;
- (void)syncBehindWindowBlur:(BOOL)enabled darkMode:(BOOL)dark hasUnderlay:(BOOL)hasUnderlay;
@property (nonatomic) lg::MetalRenderer* renderer;
@property (nonatomic) lg::PlatformApp* app;
@property (nonatomic) NSInteger trackedButton;
@property (nonatomic) BOOL focused;
@property (nonatomic) BOOL focusKnown;
@property (nonatomic) NSInteger indirectContactCount;
- (void)observeIndirectContacts:(NSEvent*)event;
@property (strong) NSEvent* lastPointerEvent;
@property (strong) NSMutableArray<NSEvent*>* firstClick;
@property (strong) NSArray<LGAccessibleElement*>* a11yElements;
- (void)updateAccessibilityNodes:(const std::vector<lg::AccessibilityNode>&)nodes;
- (void)updateFocus;
- (lg::Vec2)ptFromEvent:(NSEvent*)ev;
- (void)pointerDown:(NSEvent*)event;
- (void)pointerMotion:(NSEvent*)event;
- (BOOL)startDragWithData:(const lg::DragData&)data
               allowedOps:(uint32_t)allowedOps
                    image:(const lg::Image*)dragImage
                  hotspot:(lg::Vec2)hotspot
               completion:(lg::DragSourceCompletion)completion;
- (void)cancelDragSource;
@end

@interface LGAccessibleElement : NSAccessibilityElement {
@public
    lg::AccessibilityNode _node;
}
@property (weak) GlassMetalView* ownerView;
- (instancetype)initWithNode:(const lg::AccessibilityNode&)node owner:(GlassMetalView*)owner;
@end

@implementation LGAccessibleElement
static NSAccessibilityRole mapA11yRole(const std::string& role) {
    if (role == "button") return NSAccessibilityButtonRole;
    if (role == "textField" || role == "secureTextField" || role == "searchField" || role == "textArea")
        return NSAccessibilityTextFieldRole;
    if (role == "checkBox" || role == "switch") return NSAccessibilityCheckBoxRole;
    if (role == "radioButton") return NSAccessibilityRadioButtonRole;
    if (role == "slider") return NSAccessibilitySliderRole;
    if (role == "popUpButton") return NSAccessibilityPopUpButtonRole;
    if (role == "table") return NSAccessibilityTableRole;
    if (role == "outline") return NSAccessibilityOutlineRole;
    if (role == "row") return NSAccessibilityRowRole;
    if (role == "list") return NSAccessibilityListRole;
    if (role == "link") return NSAccessibilityLinkRole;
    if (role == "tab") return NSAccessibilityRadioButtonRole;
    if (role == "staticText" || role == "label") return NSAccessibilityStaticTextRole;
    if (role == "datePicker") return NSAccessibilityGroupRole;
    return NSAccessibilityGroupRole;
}
static NSAccessibilitySubrole mapA11ySubrole(const lg::AccessibilityNode& node) {
    if (node.secureEntry || node.role == "secureTextField") return NSAccessibilitySecureTextFieldSubrole;
    if (node.role == "searchField") return NSAccessibilitySearchFieldSubrole;
    if (node.role == "switch") return NSAccessibilitySwitchSubrole;
    if (node.role == "tab") return NSAccessibilityTabButtonSubrole;
    return nil;
}
- (instancetype)initWithNode:(const lg::AccessibilityNode&)node owner:(GlassMetalView*)owner {
    self = [super init];
    if (self) {
        _node = node;
        if (_node.secureEntry || _node.role == "secureTextField") {
            _node.secureEntry = true;
            _node.value.clear();
        }
        _ownerView = owner;
        self.accessibilityParent = owner;
        self.accessibilityRole = mapA11yRole(_node.role);
        NSAccessibilitySubrole sub = mapA11ySubrole(_node);
        if (sub) self.accessibilitySubrole = sub;
        if (!_node.identifier.empty())
            self.accessibilityIdentifier = [NSString stringWithUTF8String:_node.identifier.c_str()] ?: @"";
        if (!_node.label.empty())
            self.accessibilityLabel = [NSString stringWithUTF8String:_node.label.c_str()] ?: @"";
        if (!_node.hint.empty())
            self.accessibilityHelp = [NSString stringWithUTF8String:_node.hint.c_str()] ?: @"";
        self.accessibilityEnabled = _node.enabled ? YES : NO;
        self.accessibilitySelected = _node.selected ? YES : NO;
        self.accessibilityDisclosed = _node.expanded ? YES : NO;
    }
    return self;
}
- (BOOL)isAccessibilityElement { return YES; }
- (NSRect)accessibilityFrame {
    GlassMetalView* v = self.ownerView;
    if (!v || !v.window) return NSMakeRect(_node.frame.x, _node.frame.y, _node.frame.w, _node.frame.h);
    NSRect local = NSMakeRect(_node.frame.x, _node.frame.y, _node.frame.w, _node.frame.h);
    return [v.window convertRectToScreen:[v convertRect:local toView:nil]];
}
- (id)accessibilityValue {
    if (_node.secureEntry) return @"";
    if (_node.value.empty()) return nil;
    return [NSString stringWithUTF8String:_node.value.c_str()] ?: @"";
}
- (BOOL)isAccessibilityFocused { return _node.focused ? YES : NO; }
- (void)setAccessibilityFocused:(BOOL)focused {
    if (focused && _node.onFocus) {
        auto cb = _node.onFocus;
        cb();
    }
}
- (BOOL)accessibilityPerformPress {
    if (!_node.enabled || !_node.onActivate) return NO;
    auto cb = _node.onActivate;
    cb();
    return YES;
}
- (BOOL)accessibilityPerformIncrement {
    if (!_node.enabled || !_node.onIncrement) return NO;
    auto cb = _node.onIncrement;
    cb();
    return YES;
}
- (BOOL)accessibilityPerformDecrement {
    if (!_node.enabled || !_node.onDecrement) return NO;
    auto cb = _node.onDecrement;
    cb();
    return YES;
}
@end

@implementation GlassBehindWindowBlurView
- (NSView*)hitTest:(NSPoint)point { (void)point; return nil; }
- (BOOL)mouseDownCanMoveWindow { return NO; }
@end

@implementation GlassMetalSurfaceView
+ (Class)layerClass { return [CAMetalLayer class]; }
- (instancetype)initWithFrame:(NSRect)frame {
    self = [super initWithFrame:frame];
    if (self) {
        self.wantsLayer = YES;
        CAMetalLayer* ml = [CAMetalLayer layer];
        ml.opaque = YES;
        self.layer = ml;
        _metalLayer = ml;
    }
    return self;
}
- (BOOL)isFlipped { return YES; }
- (NSView*)hitTest:(NSPoint)point { (void)point; return nil; }
- (BOOL)mouseDownCanMoveWindow { return NO; }
@end

@implementation GlassMetalView

- (CAMetalLayer*)metalLayer { return self.metalSurfaceView.metalLayer; }

- (instancetype)initWithFrame:(NSRect)frame {
    self = [super initWithFrame:frame];
    if (self) {
        self.wantsLayer = YES;
        GlassBehindWindowBlurView* blur = [[GlassBehindWindowBlurView alloc] initWithFrame:self.bounds];
        blur.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
        blur.blendingMode = NSVisualEffectBlendingModeBehindWindow;
        blur.material = NSVisualEffectMaterialUnderWindowBackground;
        blur.state = NSVisualEffectStateFollowsWindowActiveState;
        blur.hidden = YES;
        [self addSubview:blur];
        _backdropBlurView = blur;

        GlassMetalSurfaceView* surface = [[GlassMetalSurfaceView alloc] initWithFrame:self.bounds];
        surface.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
        [self addSubview:surface];
        _metalSurfaceView = surface;

        self.allowedTouchTypes = NSTouchTypeMaskIndirect;
        self.wantsRestingTouches = YES;
        self.indirectContactCount = -1;
        _cachedDragSequence = -1;
        [self registerForDraggedTypes:@[NSPasteboardTypeFileURL, NSPasteboardTypeURL, NSPasteboardTypeHTML, NSPasteboardTypeString, NSPasteboardTypePNG, NSPasteboardTypeTIFF]];
        NSTrackingArea* ta = [[NSTrackingArea alloc] initWithRect:self.bounds
                                                          options:(NSTrackingMouseMoved | NSTrackingMouseEnteredAndExited | NSTrackingEnabledDuringMouseDrag | NSTrackingActiveAlways | NSTrackingInVisibleRect)
                                                            owner:self
                                                         userInfo:nil];
        [self addTrackingArea:ta];
    }
    return self;
}

- (void)syncBehindWindowBlur:(BOOL)enabled darkMode:(BOOL)dark {
    [self syncBehindWindowBlur:enabled darkMode:dark hasUnderlay:NO];
}

- (void)syncBehindWindowBlur:(BOOL)enabled darkMode:(BOOL)dark hasUnderlay:(BOOL)hasUnderlay {
    if (_behindWindowBlurInitialized && _behindWindowBlurActive == enabled &&
        _behindWindowBlurUnderlay == hasUnderlay &&
        ((!enabled && !hasUnderlay) || _behindWindowBlurDark == dark)) {
        return;
    }
    _behindWindowBlurInitialized = YES;
    _behindWindowBlurActive = enabled;
    _behindWindowBlurDark = dark;
    _behindWindowBlurUnderlay = hasUnderlay;
    if (enabled) {
        NSAppearanceName appName = dark ? NSAppearanceNameDarkAqua : NSAppearanceNameAqua;
        self.backdropBlurView.appearance = [NSAppearance appearanceNamed:appName];
        self.backdropBlurView.hidden = NO;
        self.metalSurfaceView.metalLayer.opaque = NO;
        if (self.window) {
            self.window.opaque = NO;
            self.window.backgroundColor = NSColor.clearColor;
        }
    } else {
        self.metalSurfaceView.metalLayer.opaque = !hasUnderlay;
        if (self.window) {
            self.window.backgroundColor = dark
                ? [NSColor colorWithSRGBRed:0.086 green:0.086 blue:0.094 alpha:1.0]
                : NSColor.whiteColor;
            self.window.opaque = YES;
        }
        self.backdropBlurView.hidden = YES;
    }
}

- (BOOL)acceptsFirstResponder { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent*)event { return YES; }
- (BOOL)isFlipped { return YES; }
- (BOOL)mouseDownCanMoveWindow { return NO; }

- (void)setFrameSize:(NSSize)newSize {
    [super setFrameSize:newSize];
    self.backdropBlurView.frame = self.bounds;
    self.metalSurfaceView.frame = self.bounds;
    if (self.renderer && self.app) {
        CGFloat scale = self.window.backingScaleFactor > 0 ? self.window.backingScaleFactor : 2.0;
        self.app->setViewport((float)newSize.width, (float)newSize.height);
        self.renderer->resize((int)std::lround(newSize.width * scale), (int)std::lround(newSize.height * scale), (float)scale);
    }
}

- (lg::Vec2)ptFromEvent:(NSEvent*)ev {
    NSPoint point = ev.locationInWindow;
    if (ev.window && ev.window != self.window)
        point = [self.window convertPointFromScreen:[ev.window convertPointToScreen:point]];
    NSPoint p = [self convertPoint:point fromView:nil];
    return {(float)p.x, (float)p.y};
}

- (void)mouseMoved:(NSEvent*)ev {
    // During capture only the matching dragged event owns the pointer.
    // A tracking-area hover must not move a held tab or overwrite its drop.
    if (self.trackedButton || self.firstClick) return;
    auto p = [self ptFromEvent:ev];
    lg::InputEvent ie{}; ie.type = lg::InputEvent::MouseMove; ie.x = p.x; ie.y = p.y;
    self.app->onInput(ie);
}
- (void)mouseExited:(NSEvent*)ev {
    auto p = [self ptFromEvent:ev];
    lg::InputEvent ie{}; ie.type = lg::InputEvent::PointerLeave; ie.x = p.x; ie.y = p.y;
    if (self.app) self.app->onInput(ie);
}
- (void)dispatchPointerEvent:(NSEvent*)ev type:(lg::InputEvent::Type)type {
    auto p = [self ptFromEvent:ev];
    lg::InputEvent ie{};
    ie.type = type;
    ie.x = p.x;
    ie.y = p.y;
    NSEventModifierFlags mods = ev.modifierFlags;
    ie.cmd   = (mods & NSEventModifierFlagCommand) != 0;
    ie.shift = (mods & NSEventModifierFlagShift) != 0;
    ie.alt   = (mods & NSEventModifierFlagOption) != 0;
    ie.ctrl  = (mods & NSEventModifierFlagControl) != 0;
    ie.clickCount = std::max(1, (int)ev.clickCount);
    self.app->onInput(ie);
}
static lg::ScrollPhase eventPhase(NSEvent* event) {
    using Phase = lg::ScrollPhase;
    switch (event.type == NSEventTypeScrollWheel ? event.momentumPhase : NSEventPhaseNone) {
        case NSEventPhaseBegan: return Phase::MomentumBegan;
        case NSEventPhaseChanged: return Phase::MomentumChanged;
        case NSEventPhaseEnded: return Phase::MomentumEnded;
        case NSEventPhaseCancelled: return Phase::Cancelled;
        default: break;
    }
    switch (event.phase) {
        case NSEventPhaseMayBegin: return Phase::MayBegin;
        case NSEventPhaseBegan: return Phase::Began;
        case NSEventPhaseChanged: return Phase::Changed;
        case NSEventPhaseEnded: return Phase::Ended;
        case NSEventPhaseCancelled: return Phase::Cancelled;
        default: return Phase::Unspecified;
    }
}
- (void)observeIndirectContacts:(NSEvent*)event {
    if (!self.app || event.type != NSEventTypeGesture) return;
    NSInteger count = 0;
    for (NSTouch* touch in [event touchesMatchingPhase:NSTouchPhaseTouching inView:nil])
        if (touch.type == NSTouchTypeIndirect) ++count;
    NSInteger before = self.indirectContactCount;
    if (before == count) return;
    self.indirectContactCount = count;
    auto input = lg::InputEvent::signal(lg::InputEvent::GestureContacts);
    input.contactCount = (int)count;
    input.contactSource = lg::GestureContactSource::PhysicalIndirect;
    input.phase = count == 0 ? lg::ScrollPhase::Ended : before <= 0 ? lg::ScrollPhase::Began : lg::ScrollPhase::Changed;
    auto p = [self ptFromEvent:event]; input.x = p.x; input.y = p.y;
    input.precise = true;
    self.app->onInput(input);
}

- (void)dispatchGesture:(NSEvent*)ev type:(lg::InputEvent::Type)type {
    auto p = [self ptFromEvent:ev];
    auto e = lg::InputEvent::signal(type);
    e.x = p.x; e.y = p.y;
    e.phase = eventPhase(ev);
    e.precise = true;
    e.cmd = (ev.modifierFlags & NSEventModifierFlagCommand) != 0;
    e.ctrl = (ev.modifierFlags & NSEventModifierFlagControl) != 0;
    e.alt = (ev.modifierFlags & NSEventModifierFlagOption) != 0;
    e.shift = (ev.modifierFlags & NSEventModifierFlagShift) != 0;
    if (type == lg::InputEvent::Scroll) {
        e.precise = ev.hasPreciseScrollingDeltas;
        e.dx = ev.scrollingDeltaX * (e.precise ? 1 : 12);
        e.dy = ev.scrollingDeltaY * (e.precise ? 1 : 12);
    } else if (type == lg::InputEvent::Magnify) e.magnification = ev.magnification;
    else if (type == lg::InputEvent::SmartMagnify) e.phase = lg::ScrollPhase::Ended;
    else { e.dx = ev.deltaX; e.dy = ev.deltaY; }
    if (type != lg::InputEvent::Scroll && self.indirectContactCount >= 0) {
        e.contactCount = (int)self.indirectContactCount;
        e.contactSource = lg::GestureContactSource::PhysicalIndirect;
    }
    self.app->onInput(e);
}
- (void)scrollWheel:(NSEvent*)ev { [self dispatchGesture:ev type:lg::InputEvent::Scroll]; }
- (void)magnifyWithEvent:(NSEvent*)ev { [self dispatchGesture:ev type:lg::InputEvent::Magnify]; }
- (void)smartMagnifyWithEvent:(NSEvent*)ev { [self dispatchGesture:ev type:lg::InputEvent::SmartMagnify]; }
- (void)swipeWithEvent:(NSEvent*)ev { [self dispatchGesture:ev type:lg::InputEvent::Swipe]; }
- (BOOL)dispatchKeyEvent:(NSEvent*)ev {
    NSEventModifierFlags mods = ev.modifierFlags;
    bool cmd   = (mods & NSEventModifierFlagCommand) != 0;
    bool shift = (mods & NSEventModifierFlagShift) != 0;
    bool alt   = (mods & NSEventModifierFlagOption) != 0;
    bool ctrl  = (mods & NSEventModifierFlagControl) != 0;
    NSString* rawChars = ev.charactersIgnoringModifiers;
    unichar u0 = (rawChars.length > 0) ? [rawChars characterAtIndex:0] : 0;
    char ch = (u0 > 0 && u0 < 0x80) ? (char)u0 : 0;
    if (cmd && !shift && !alt && !ctrl) {
        if (ch == 'q' || ch == 'Q') {
            [NSApp terminate:nil];
            return YES;
        }
        if ((ch == 'w' || ch == 'W') && !self.app->windowConfig().forwardCloseShortcut) {
            [self.window performClose:nil];
            return YES;
        }
        if (ch == 'm' || ch == 'M') {
            [self.window miniaturize:nil];
            return YES;
        }
        if (ch == 'h' || ch == 'H') {
            [NSApp hide:nil];
            return YES;
        }
    }
    lg::InputEvent ie{};
    ie.type    = lg::InputEvent::KeyDown;
    ie.keyCode = (uint32_t)ev.keyCode;
    ie.ch      = ch;
    ie.cmd     = cmd;
    ie.shift   = shift;
    ie.alt     = alt;
    ie.ctrl    = ctrl;
    NSString* typed = ev.characters;
    if (typed.length > 0) {
        const char* utf8 = [typed UTF8String];
        if (utf8) ie.text = utf8;
    }
    self.app->onInput(ie);
    return YES;
}

- (BOOL)performKeyEquivalent:(NSEvent*)ev {
    if (ev.type == NSEventTypeKeyDown) {
        const bool hasCmd = (ev.modifierFlags & NSEventModifierFlagCommand) != 0;
        if (!hasCmd && !(ev.modifierFlags & NSEventModifierFlagControl)) return NO;
        if (NSApp.mainMenu && NSApp.mainMenu.numberOfItems > 0 &&
            [NSApp.mainMenu performKeyEquivalent:ev]) {
            return YES;
        }
        if (hasCmd) {
            return [self dispatchKeyEvent:ev];
        }
    }
    return NO;
}
- (void)keyDown:(NSEvent*)ev {
    [self dispatchKeyEvent:ev];
}

// NSWindow performs its normal activation, hit testing and mouse tracking.
// Keep our click-through behavior on the actual first responder.
static NSInteger pointerButton(NSEvent* event) {
    switch (event.type) {
        case NSEventTypeLeftMouseDown:
        case NSEventTypeLeftMouseDragged:
        case NSEventTypeLeftMouseUp: return 1;
        case NSEventTypeRightMouseDown:
        case NSEventTypeRightMouseDragged:
        case NSEventTypeRightMouseUp: return 2;
        default: return event.buttonNumber + 1;
    }
}

- (void)deliverPointer:(NSEvent*)event {
    using E = lg::InputEvent;
    self.lastPointerEvent = event;
    NSInteger button = pointerButton(event);
    switch (event.type) {
        case NSEventTypeLeftMouseDown:
        case NSEventTypeRightMouseDown:
        case NSEventTypeOtherMouseDown: {
            self.trackedButton = button;
            BOOL context = button == 2 || (event.modifierFlags & NSEventModifierFlagControl);
            [self dispatchPointerEvent:event type:button == 3 ? E::MiddleMouseDown : context ? E::ContextMenu : E::MouseDown];
            break;
        }
        case NSEventTypeLeftMouseUp:
        case NSEventTypeRightMouseUp:
        case NSEventTypeOtherMouseUp:
            self.trackedButton = 0;
            [self dispatchPointerEvent:event type:button == 3 ? E::MiddleMouseUp : E::MouseUp];
            break;
        default: [self dispatchPointerEvent:event type:E::MouseMove]; break;
    }
}

- (void)updateFocus {
    if (!self.app) return;
    BOOL active = NSApp.isActive && self.window.isKeyWindow;
    if (self.focusKnown && active == self.focused) return;
    self.focusKnown = YES;
    self.focused = active;
    using E = lg::InputEvent;
    if (!active) {
        self.firstClick = nil;
        self.trackedButton = 0;
        if (self.indirectContactCount > 0) {
            auto cancelled = E::signal(E::GestureContacts);
            cancelled.phase = lg::ScrollPhase::Cancelled;
            self.indirectContactCount = -1;
            self.app->onInput(cancelled);
            if (!self.app) return;
        }
        self.indirectContactCount = -1;
    }
    self.app->onInput(E::signal(active ? E::FocusGained : E::FocusLost));
    // A background application may finish activating after mouse-up.
    NSArray<NSEvent*>* click = self.firstClick;
    self.firstClick = nil;
    if (click && NSProcessInfo.processInfo.systemUptime - click.firstObject.timestamp < 1.0) {
        for (NSEvent* event in click) {
            if (!self.focused) break;
            [self deliverPointer:event];
        }
    }
}

- (void)pointerDown:(NSEvent*)event {
    if (!self.app) return;
    if (self.trackedButton) {
        if (pointerButton(event) != self.trackedButton) return;
        self.trackedButton = 0;
        self.app->onInput(lg::InputEvent::signal(lg::InputEvent::Cancel));
    }
    self.firstClick = nil;
    NSWindow* window = self.window;
    if (!NSApp.isActive) [NSApp activateIgnoringOtherApps:YES];
    [window makeKeyAndOrderFront:nil];
    [window makeFirstResponder:self];
    [self updateFocus];

    auto p = [self ptFromEvent:event];
    if (event.window == window && event.type == NSEventTypeLeftMouseDown &&
        !(event.modifierFlags & NSEventModifierFlagControl) && self.app->windowConfig().movableByTitlebar &&
        self.app->isEmptyTitlebar(p.x, p.y)) {
        if (event.clickCount == 2) [window performZoom:nil];
        else {
            window.movable = YES;
            [window performWindowDragWithEvent:event];
            window.movable = self.app->windowConfig().movableByTitlebar ? YES : NO;
        }
        return;
    }
    if (self.focused) {
        [self deliverPointer:event];
        return;
    }
    self.firstClick = [NSMutableArray arrayWithObject:event];
    // An activation denied by macOS must not suppress future hover or
    // replay the click when the user later switches applications.
    __weak GlassMetalView* view = self;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC), dispatch_get_main_queue(), ^{
        if (view.firstClick.firstObject == event) view.firstClick = nil;
    });
}
- (void)pointerMotion:(NSEvent*)event {
    if (self.firstClick) {
        if (pointerButton(self.firstClick.firstObject) == pointerButton(event)) [self.firstClick addObject:event];
    } else if (self.trackedButton == pointerButton(event)) {
        [self deliverPointer:event];
    }
}
- (void)mouseDown:(NSEvent*)ev { [self pointerDown:ev]; }
- (void)rightMouseDown:(NSEvent*)ev { [self pointerDown:ev]; }
- (void)otherMouseDown:(NSEvent*)ev {
    if (ev.buttonNumber == 2) [self pointerDown:ev];
    else [super otherMouseDown:ev];
}
- (void)mouseDragged:(NSEvent*)ev { [self pointerMotion:ev]; }
- (void)rightMouseDragged:(NSEvent*)ev { [self pointerMotion:ev]; }
- (void)otherMouseDragged:(NSEvent*)ev { [self pointerMotion:ev]; }
- (void)mouseUp:(NSEvent*)ev { [self pointerMotion:ev]; }
- (void)rightMouseUp:(NSEvent*)ev { [self pointerMotion:ev]; }
- (void)otherMouseUp:(NSEvent*)ev { [self pointerMotion:ev]; }

static uint32_t fromNSDragOperation(NSDragOperation op) {
    if (op == NSDragOperationEvery) return lg::DragOperation::Every;
    uint32_t mask = lg::DragOperation::None;
    if (op & NSDragOperationCopy)    mask |= lg::DragOperation::Copy;
    if (op & NSDragOperationLink)    mask |= lg::DragOperation::Link;
    if (op & NSDragOperationGeneric) mask |= lg::DragOperation::Generic;
    if (op & NSDragOperationPrivate) mask |= lg::DragOperation::Private;
    if (op & NSDragOperationMove)    mask |= lg::DragOperation::Move;
    if (op & NSDragOperationDelete)  mask |= lg::DragOperation::Delete;
    return mask;
}

static NSDragOperation toNSDragOperation(uint32_t mask) {
    if (mask == lg::DragOperation::Every) return NSDragOperationEvery;
    NSDragOperation op = NSDragOperationNone;
    if (mask & lg::DragOperation::Copy)    op |= NSDragOperationCopy;
    if (mask & lg::DragOperation::Link)    op |= NSDragOperationLink;
    if (mask & lg::DragOperation::Generic) op |= NSDragOperationGeneric;
    if (mask & lg::DragOperation::Private) op |= NSDragOperationPrivate;
    if (mask & lg::DragOperation::Move)    op |= NSDragOperationMove;
    if (mask & lg::DragOperation::Delete)  op |= NSDragOperationDelete;
    return op;
}

static lg::DragData extractMacDragData(NSPasteboard* pb, const std::string& extraScheme) {
    lg::DragData data;
    if (!pb) return data;
    @autoreleasepool {
        NSArray<NSURL*>* fileUrls = [pb readObjectsForClasses:@[NSURL.class]
                                                      options:@{NSPasteboardURLReadingFileURLsOnlyKey: @YES}];
        for (NSURL* u in fileUrls) {
            NSURL* pathUrl = u.filePathURL ?: u;
            if (pathUrl.isFileURL && pathUrl.path.UTF8String) {
                data.filePaths.emplace_back(pathUrl.path.UTF8String);
                data.isFile = true;
                if (data.url.empty() && pathUrl.absoluteString.UTF8String) {
                    data.url = pathUrl.absoluteString.UTF8String;
                }
            }
        }
        if (!data.isFile) {
            NSArray<NSURL*>* urls = [pb readObjectsForClasses:@[NSURL.class] options:nil];
            for (NSURL* u in urls) {
                if (u.absoluteString.length > 0 && u.absoluteString.UTF8String) {
                    data.url = u.absoluteString.UTF8String;
                    data.isLink = true;
                    break;
                }
            }
            if (!data.isLink) {
                NSString* urlStr = [pb stringForType:NSPasteboardTypeURL];
                if (urlStr.length > 0 && urlStr.UTF8String) {
                    data.url = urlStr.UTF8String;
                    data.isLink = true;
                }
            }
            NSString* title = [pb stringForType:(NSPasteboardType)@"public.url-name"];
            if (title.length > 0 && title.UTF8String) data.urlTitle = title.UTF8String;
        }
        NSString* html = [pb stringForType:NSPasteboardTypeHTML];
        if (html.length > 0 && html.UTF8String) {
            data.html = html.UTF8String;
            data.isFragment = true;
        }
        NSString* text = [pb stringForType:NSPasteboardTypeString];
        if (text.length > 0 && text.UTF8String) {
            data.text = text.UTF8String;
            data.isFragment = true;
            if (!data.isFile && !data.isLink) {
                NSString* trimmed = [text stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
                NSURL* parsed = trimmed.length > 0 ? [NSURL URLWithString:trimmed] : nil;
                NSString* scheme = parsed.scheme.lowercaseString;
                if (scheme && ([scheme isEqualToString:@"http"] || [scheme isEqualToString:@"https"] ||
                               [scheme isEqualToString:@"file"] ||
                               (!extraScheme.empty() && [scheme isEqualToString:[NSString stringWithUTF8String:extraScheme.c_str()]]))) {
                    if (parsed.absoluteString.UTF8String) {
                        data.url = parsed.absoluteString.UTF8String;
                        data.isLink = true;
                    }
                }
            }
        }
        if (!data.isFile && !data.isLink &&
            [pb availableTypeFromArray:@[NSPasteboardTypePNG, NSPasteboardTypeTIFF]] != nil) {
            data.hasImageData = true;
        }
    }
    return data;
}

static std::string materializeDroppedImageFile(NSPasteboard* pb) {
    if (!pb) return {};
    @autoreleasepool {
        NSData* png = [pb dataForType:NSPasteboardTypePNG];
        if (!png.length) {
            NSData* tiff = [pb dataForType:NSPasteboardTypeTIFF];
            if (tiff.length) {
                NSBitmapImageRep* rep = [NSBitmapImageRep imageRepWithData:tiff];
                if (rep) png = [rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
            }
        }
        if (!png.length) return {};
        NSString* dir = [NSTemporaryDirectory() stringByAppendingPathComponent:@"liquidglass-drops"];
        [[NSFileManager defaultManager] createDirectoryAtPath:dir
                                  withIntermediateDirectories:YES
                                                   attributes:nil
                                                        error:nil];
        NSString* name = [NSString stringWithFormat:@"dropped-image-%@.png", NSUUID.UUID.UUIDString];
        NSString* path = [dir stringByAppendingPathComponent:name];
        if (![png writeToFile:path atomically:YES]) return {};
        return path.UTF8String ? std::string(path.UTF8String) : std::string{};
    }
}

- (lg::DragEvent)dragEventFromInfo:(id<NSDraggingInfo>)sender {
    NSPoint local = [self convertPoint:sender.draggingLocation fromView:nil];
    lg::DragEvent ev{};
    ev.x = (float)local.x;
    ev.y = (float)local.y;
    ev.allowedOps = fromNSDragOperation(sender.draggingSourceOperationMask);
    NSEventModifierFlags mods = NSEvent.modifierFlags;
    ev.cmd   = (mods & NSEventModifierFlagCommand) != 0;
    ev.shift = (mods & NSEventModifierFlagShift) != 0;
    ev.alt   = (mods & NSEventModifierFlagOption) != 0;
    ev.ctrl  = (mods & NSEventModifierFlagControl) != 0;
    return ev;
}

- (const lg::DragData&)dragDataForInfo:(id<NSDraggingInfo>)sender {
    NSInteger seq = sender.draggingSequenceNumber;
    if (_cachedDragSequence != seq) {
        _cachedDragData = extractMacDragData(sender.draggingPasteboard, self.app->windowConfig().macOSDropURLScheme);
        _cachedDragSequence = seq;
    }
    return _cachedDragData;
}

- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)sender {
    if (!self.app) return NSDragOperationNone;
    _cachedDragSequence = -1;
    const auto& data = [self dragDataForInfo:sender];
    auto ev = [self dragEventFromInfo:sender];
    return toNSDragOperation(self.app->onDragEntered(ev, data));
}

- (NSDragOperation)draggingUpdated:(id<NSDraggingInfo>)sender {
    if (!self.app) return NSDragOperationNone;
    const auto& data = [self dragDataForInfo:sender];
    auto ev = [self dragEventFromInfo:sender];
    return toNSDragOperation(self.app->onDragUpdated(ev, data));
}

- (void)draggingExited:(id<NSDraggingInfo>)sender {
    (void)sender;
    _cachedDragSequence = -1;
    _cachedDragData = {};
    if (self.app) self.app->onDragExited();
}

- (BOOL)prepareForDragOperation:(id<NSDraggingInfo>)sender {
    (void)sender;
    return self.app != nullptr;
}

- (BOOL)performDragOperation:(id<NSDraggingInfo>)sender {
    if (!self.app) return NO;
    lg::DragData data = [self dragDataForInfo:sender];
    if (data.filePaths.empty() && data.url.empty() && data.hasImageData) {
        std::string saved = materializeDroppedImageFile(sender.draggingPasteboard);
        if (!saved.empty()) {
            data.filePaths.push_back(saved);
            data.isFile = true;
            NSURL* fileUrl = [NSURL fileURLWithPath:[NSString stringWithUTF8String:saved.c_str()]];
            if (fileUrl.absoluteString.UTF8String) data.url = fileUrl.absoluteString.UTF8String;
        }
    }
    auto ev = [self dragEventFromInfo:sender];
    bool accepted = self.app->onDragPerformed(ev, data);
    _cachedDragSequence = -1;
    _cachedDragData = {};
    return accepted ? YES : NO;
}

- (BOOL)startDragWithData:(const lg::DragData&)data
               allowedOps:(uint32_t)allowedOps
                    image:(const lg::Image*)dragImage
                  hotspot:(lg::Vec2)hotspot
               completion:(lg::DragSourceCompletion)completion {
    if (!self.window) return NO;
    NSPasteboardItem* pbItem = [[NSPasteboardItem alloc] init];
    BOOL hasContent = NO;
    if (!data.filePaths.empty()) {
        NSURL* fileUrl = [NSURL fileURLWithPath:[NSString stringWithUTF8String:data.filePaths.front().c_str()]];
        if (fileUrl.absoluteString) {
            [pbItem setString:fileUrl.absoluteString forType:NSPasteboardTypeFileURL];
            hasContent = YES;
        }
    }
    if (!data.url.empty()) {
        NSString* urlStr = [NSString stringWithUTF8String:data.url.c_str()];
        if (urlStr) {
            [pbItem setString:urlStr forType:NSPasteboardTypeURL];
            hasContent = YES;
        }
        if (!data.urlTitle.empty()) {
            NSString* titleStr = [NSString stringWithUTF8String:data.urlTitle.c_str()];
            if (titleStr) [pbItem setString:titleStr forType:(NSPasteboardType)@"public.url-name"];
        }
    }
    if (!data.html.empty()) {
        NSString* htmlStr = [NSString stringWithUTF8String:data.html.c_str()];
        if (htmlStr) {
            [pbItem setString:htmlStr forType:NSPasteboardTypeHTML];
            hasContent = YES;
        }
    }
    if (!data.text.empty()) {
        NSString* textStr = [NSString stringWithUTF8String:data.text.c_str()];
        if (textStr) {
            [pbItem setString:textStr forType:NSPasteboardTypeString];
            hasContent = YES;
        }
    } else if (!data.url.empty()) {
        NSString* urlStr = [NSString stringWithUTF8String:data.url.c_str()];
        if (urlStr) [pbItem setString:urlStr forType:NSPasteboardTypeString];
    }
    if (!hasContent) return NO;

    NSImage* nsImage = nil;
    NSSize imgSize = NSMakeSize(32, 32);
    if (dragImage && *dragImage && dragImage->width() > 0 && dragImage->height() > 0) {
        int iw = dragImage->width(), ih = dragImage->height();
        const auto& px = dragImage->pixels();
        if (px.size() >= size_t(iw) * size_t(ih) * 4) {
            CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
            NSData* copyData = [NSData dataWithBytes:px.data() length:size_t(iw) * size_t(ih) * 4];
            CGDataProviderRef prov = CGDataProviderCreateWithCFData((__bridge CFDataRef)copyData);
            CGImageRef cg = CGImageCreate(iw, ih, 8, 32, size_t(iw) * 4, cs,
                                          CGBitmapInfo(kCGImageAlphaPremultipliedLast) | kCGBitmapByteOrder32Big,
                                          prov, nullptr, true, kCGRenderingIntentDefault);
            if (cg) {
                CGFloat s = self.window.backingScaleFactor > 0 ? self.window.backingScaleFactor : 2.0;
                imgSize = NSMakeSize(std::max(1.0, iw / s), std::max(1.0, ih / s));
                nsImage = [[NSImage alloc] initWithCGImage:cg size:imgSize];
                CGImageRelease(cg);
            }
            CGDataProviderRelease(prov);
            CGColorSpaceRelease(cs);
        }
    }
    if (!nsImage) {
        nsImage = [[NSImage alloc] initWithSize:imgSize];
    }

    NSEvent* trigger = self.lastPointerEvent ?: NSApp.currentEvent;
    NSPoint locInWin = trigger ? trigger.locationInWindow : [self.window mouseLocationOutsideOfEventStream];
    if (!trigger || (trigger.type != NSEventTypeLeftMouseDown && trigger.type != NSEventTypeLeftMouseDragged)) {
        trigger = [NSEvent mouseEventWithType:NSEventTypeLeftMouseDragged
                                     location:locInWin
                                modifierFlags:NSEvent.modifierFlags
                                    timestamp:NSProcessInfo.processInfo.systemUptime
                                 windowNumber:self.window.windowNumber
                                      context:nil
                                  eventNumber:0
                                   clickCount:1
                                     pressure:1.0];
    }
    NSPoint local = [self convertPoint:locInWin fromView:nil];
    NSRect dragFrame = NSMakeRect(local.x - hotspot.x, local.y - hotspot.y, imgSize.width, imgSize.height);
    NSDraggingItem* item = [[NSDraggingItem alloc] initWithPasteboardWriter:pbItem];
    [item setDraggingFrame:dragFrame contents:nsImage];

    self.trackedButton = 0;
    _dragSourceAllowedOps = allowedOps;
    _dragSourceCompletion = std::move(completion);
    NSDraggingSession* session = [self beginDraggingSessionWithItems:@[item] event:trigger source:self];
    if (!session) {
        _dragSourceCompletion = {};
        return NO;
    }
    return YES;
}

- (NSDragOperation)draggingSession:(NSDraggingSession*)session
sourceOperationMaskForDraggingContext:(NSDraggingContext)context {
    (void)session;
    (void)context;
    return toNSDragOperation(_dragSourceAllowedOps);
}

- (void)cancelDragSource {
    _dragSourceCompletion = {};
    _dragSourceAllowedOps = lg::DragOperation::None;
}

- (void)draggingSession:(NSDraggingSession*)session
           endedAtPoint:(NSPoint)screenPoint
              operation:(NSDragOperation)operation {
    (void)session;
    (void)screenPoint;
    auto done = std::exchange(_dragSourceCompletion, {});
    if (!self.app) return;
    if (done) done(fromNSDragOperation(operation));
}

- (BOOL)isAccessibilityElement { return NO; }
- (NSArray*)accessibilityChildren { return self.a11yElements ?: @[]; }
- (id)accessibilityFocusedUIElement {
    for (LGAccessibleElement* el in self.a11yElements) {
        if (el.isAccessibilityFocused) return el;
    }
    return self;
}
- (id)accessibilityHitTest:(NSPoint)point {
    if (self.window) {
        NSPoint winPt = [self.window convertPointFromScreen:point];
        NSPoint local = [self convertPoint:winPt fromView:nil];
        for (NSInteger i = (NSInteger)self.a11yElements.count - 1; i >= 0; --i) {
            LGAccessibleElement* el = self.a11yElements[(NSUInteger)i];
            if (el->_node.frame.contains({(float)local.x, (float)local.y})) return el;
        }
    }
    return [super accessibilityHitTest:point];
}
- (void)updateAccessibilityNodes:(const std::vector<lg::AccessibilityNode>&)nodes {
    NSMutableArray<LGAccessibleElement*>* list = [NSMutableArray arrayWithCapacity:nodes.size()];
    LGAccessibleElement* focusedEl = nil;
    for (const auto& n : nodes) {
        LGAccessibleElement* el = [[LGAccessibleElement alloc] initWithNode:n owner:self];
        [list addObject:el];
        if (n.focused) focusedEl = el;
    }
    self.a11yElements = list;
    NSAccessibilityPostNotification(self, NSAccessibilityLayoutChangedNotification);
    if (focusedEl && self.window.isKeyWindow) {
        NSAccessibilityPostNotification(focusedEl, NSAccessibilityFocusedUIElementChangedNotification);
    }
}
@end

@interface GlassWindow : NSWindow {
    BOOL _pointerWasInside;
}
@property (copy) void (^wakeDisplay)(void);
@end
@interface LGUnifiedChromeToolbar : NSToolbar <NSToolbarDelegate>
@property (weak, nonatomic) NSWindow* hostWindow;
@property (nonatomic) BOOL allowFullscreenHide;
@end

@implementation LGUnifiedChromeToolbar
- (NSArray<NSToolbarItemIdentifier>*)toolbarAllowedItemIdentifiers:(NSToolbar*)toolbar { (void)toolbar; return @[]; }
- (NSArray<NSToolbarItemIdentifier>*)toolbarDefaultItemIdentifiers:(NSToolbar*)toolbar { (void)toolbar; return @[]; }
- (void)setVisible:(BOOL)shown {
    if (!shown) {
        NSWindow* w = self.hostWindow;
        const BOOL inFullscreen = w && ((w.styleMask & NSWindowStyleMaskFullScreen) != 0);
        if (!self.allowFullscreenHide && !inFullscreen) {
            if (!super.isVisible) [super setVisible:YES];
            return;
        }
    }
    [super setVisible:shown];
}
@end

@implementation GlassWindow
- (void)toggleToolbarShown:(id)sender { (void)sender; }
- (void)runToolbarCustomizationPalette:(id)sender { (void)sender; }
// AppKit may consume Control-Tab for key-view traversal before keyDown:.
- (BOOL)handleTabShortcut:(NSEvent*)event {
    if (event.type != NSEventTypeKeyDown || event.keyCode != lg::KeyCode::Tab ||
        !(event.modifierFlags & NSEventModifierFlagControl) || !self.contentView) return NO;
    return [(GlassMetalView*)self.contentView dispatchKeyEvent:event];
}
- (BOOL)performKeyEquivalent:(NSEvent*)event {
    if (self.wakeDisplay) self.wakeDisplay();
    if (event.type == NSEventTypeKeyDown) {
        const NSEventModifierFlags chordMods =
            event.modifierFlags & (NSEventModifierFlagCommand | NSEventModifierFlagControl);
        if (!chordMods) return NO;
    }
    return [self handleTabShortcut:event] || [super performKeyEquivalent:event];
}
- (BOOL)pointOverStandardWindowButton:(NSPoint)winPt {
    for (NSWindowButton which : {NSWindowCloseButton, NSWindowMiniaturizeButton, NSWindowZoomButton}) {
        NSButton* btn = [self standardWindowButton:which];
        if (!btn || btn.hidden) continue;
        NSRect r = NSInsetRect([btn convertRect:btn.bounds toView:nil], -6.0, -6.0);
        if (NSPointInRect(winPt, r)) return YES;
    }
    return NO;
}
- (void)sendEvent:(NSEvent*)event {
    if (event.type == NSEventTypeMouseMoved) {
        const NSRect winBounds = NSMakeRect(-2.0, -2.0, self.frame.size.width + 4.0, self.frame.size.height + 4.0);
        const BOOL inside = !self.ignoresMouseEvents && NSPointInRect(event.locationInWindow, winBounds);
        const BOOL shouldWake = inside || _pointerWasInside;
        _pointerWasInside = inside;
        if (shouldWake && self.wakeDisplay) self.wakeDisplay();
    } else {
        if (self.wakeDisplay) self.wakeDisplay();
    }
    if ([self handleTabShortcut:event]) return;
    if ([self.contentView isKindOfClass:GlassMetalView.class]) {
        GlassMetalView* view = (GlassMetalView*)self.contentView;
        if (view.app) {
            const BOOL allowMove = view.app->windowConfig().movableByTitlebar ? YES : NO;
            if (event.type == NSEventTypeLeftMouseDown) {
                auto p = [view ptFromEvent:event];
                const BOOL overEmpty = view.app->isEmptyTitlebar(p.x, p.y);
                const BOOL overBtn = [self pointOverStandardWindowButton:event.locationInWindow];
                self.movable = (allowMove && (overEmpty || overBtn)) ? YES : NO;
            } else if (event.type == NSEventTypeMouseMoved && NSEvent.pressedMouseButtons == 0) {
                auto p = [view ptFromEvent:event];
                const BOOL overEmpty = view.app->isEmptyTitlebar(p.x, p.y);
                const BOOL overBtn = [self pointOverStandardWindowButton:event.locationInWindow];
                self.movable = (allowMove && (overEmpty || overBtn)) ? YES : NO;
            } else if (event.type == NSEventTypeLeftMouseUp) {
                auto p = [view ptFromEvent:event];
                const BOOL overEmpty = view.app->isEmptyTitlebar(p.x, p.y);
                const BOOL overBtn = [self pointOverStandardWindowButton:event.locationInWindow];
                self.movable = (allowMove && (overEmpty || overBtn)) ? YES : NO;
            }
        }
    }
    [super sendEvent:event];
}
@end

namespace {
struct MacMenuItemBinding {
    std::string id;
    bool enabled = true;
    std::function<void()> onAction;
    std::function<void(lg::AppMenuItemState&)> onValidate;
};
struct MacDynamicMenuBinding {
    std::function<void(std::vector<lg::AppMenuItem>&)> onWillOpen;
    std::vector<lg::AppMenuItem> items;
};
} // namespace

@interface LGMenuItemBox : NSObject
@property (nonatomic) std::shared_ptr<MacMenuItemBinding> binding;
@end
@implementation LGMenuItemBox
@end

@interface LGMenuBarController : NSObject <NSMenuDelegate> {
    std::unordered_map<void*, std::shared_ptr<MacDynamicMenuBinding>> _dynamicMenus;
}
+ (instancetype)shared;
- (void)applyMenuBar:(lg::AppMenuBar)menuBar;
- (void)clearMenuBar;
- (void)refreshMenuBar;
@end

@implementation LGMenuBarController
+ (instancetype)shared {
    static LGMenuBarController* instance = nil;
    static dispatch_once_t onceToken;
    dispatch_once(&onceToken, ^{ instance = [[LGMenuBarController alloc] init]; });
    return instance;
}

static NSString* nsStringUtf8(const std::string& s) {
    return [NSString stringWithUTF8String:s.c_str()] ?: @"";
}

static void defaultRoleShortcut(lg::MenuBarRole role, NSString* __strong& key, NSEventModifierFlags& mods) {
    using R = lg::MenuBarRole;
    switch (role) {
        case R::HideApp:          key = @"h"; mods = NSEventModifierFlagCommand; break;
        case R::HideOthers:       key = @"h"; mods = NSEventModifierFlagCommand | NSEventModifierFlagOption; break;
        case R::QuitApp:          key = @"q"; mods = NSEventModifierFlagCommand; break;
        case R::CloseWindow:      key = @"w"; mods = NSEventModifierFlagCommand; break;
        case R::MinimizeWindow:   key = @"m"; mods = NSEventModifierFlagCommand; break;
        case R::ToggleFullScreen: key = @"f"; mods = NSEventModifierFlagCommand | NSEventModifierFlagControl; break;
        case R::Undo:             key = @"z"; mods = NSEventModifierFlagCommand; break;
        case R::Redo:             key = @"Z"; mods = NSEventModifierFlagCommand | NSEventModifierFlagShift; break;
        case R::Cut:              key = @"x"; mods = NSEventModifierFlagCommand; break;
        case R::Copy:             key = @"c"; mods = NSEventModifierFlagCommand; break;
        case R::Paste:            key = @"v"; mods = NSEventModifierFlagCommand; break;
        case R::SelectAll:        key = @"a"; mods = NSEventModifierFlagCommand; break;
        default: break;
    }
}

static void roleSelectorAndTarget(lg::MenuBarRole role, SEL& sel, id __strong& target) {
    using R = lg::MenuBarRole;
    sel = nil;
    target = nil;
    switch (role) {
        case R::About:            sel = @selector(orderFrontStandardAboutPanel:); target = NSApp; break;
        case R::HideApp:          sel = @selector(hide:); target = NSApp; break;
        case R::HideOthers:       sel = @selector(hideOtherApplications:); target = NSApp; break;
        case R::ShowAll:          sel = @selector(unhideAllApplications:); target = NSApp; break;
        case R::QuitApp:          sel = @selector(terminate:); target = NSApp; break;
        case R::CloseWindow:      sel = @selector(performClose:); break;
        case R::MinimizeWindow:   sel = @selector(performMiniaturize:); break;
        case R::ZoomWindow:       sel = @selector(performZoom:); break;
        case R::MergeAllWindows:  sel = @selector(mergeAllWindows:); break;
        case R::BringAllToFront:  sel = @selector(arrangeInFront:); target = NSApp; break;
        case R::ToggleFullScreen: sel = @selector(toggleFullScreen:); break;
        case R::Undo:             sel = @selector(undo:); break;
        case R::Redo:             sel = @selector(redo:); break;
        case R::Cut:              sel = @selector(cut:); break;
        case R::Copy:             sel = @selector(copy:); break;
        case R::Paste:            sel = @selector(paste:); break;
        case R::SelectAll:        sel = @selector(selectAll:); break;
        default: break;
    }
}

static void applyItemState(NSMenuItem* nsItem, const lg::AppMenuItemState& state) {
    nsItem.title = nsStringUtf8(state.title);
    nsItem.enabled = state.enabled ? YES : NO;
    nsItem.hidden = state.hidden ? YES : NO;
    if (state.mixed) nsItem.state = NSControlStateValueMixed;
    else nsItem.state = state.checked ? NSControlStateValueOn : NSControlStateValueOff;
}

- (NSMenuItem*)buildItem:(const lg::AppMenuItem&)item {
    if (item.separator) return [NSMenuItem separatorItem];

    NSString* keyEq = @"";
    NSEventModifierFlags modMask = 0;
    bool hasCustomMods = false;
    if (!item.shortcut.key.empty()) {
        keyEq = nsStringUtf8(item.shortcut.key);
        if (item.shortcut.shift && keyEq.length == 1) {
            unichar kc = [keyEq characterAtIndex:0];
            if (kc >= 'a' && kc <= 'z') keyEq = [keyEq uppercaseString];
        }
        hasCustomMods = true;
        if (item.shortcut.explicitModifiers) {
            if (item.shortcut.cmd || item.shortcut.primary) modMask |= NSEventModifierFlagCommand;
            if (item.shortcut.shift) modMask |= NSEventModifierFlagShift;
            if (item.shortcut.alt)   modMask |= NSEventModifierFlagOption;
            if (item.shortcut.ctrl)  modMask |= NSEventModifierFlagControl;
        } else if (item.shortcut.primary) {
            modMask = NSEventModifierFlagCommand;
        }
    } else if (item.role != lg::MenuBarRole::None) {
        defaultRoleShortcut(item.role, keyEq, modMask);
        if (keyEq.length > 0) hasCustomMods = true;
    }

    SEL actionSel = nil;
    id actionTarget = nil;
    bool hasSubmenu = !item.submenu.empty() || item.onWillOpen || item.role == lg::MenuBarRole::ServicesSubmenu;
    if (!hasSubmenu) {
        if (item.onAction) {
            actionSel = @selector(invokeMenuItem:);
            actionTarget = self;
        } else if (item.role != lg::MenuBarRole::None) {
            roleSelectorAndTarget(item.role, actionSel, actionTarget);
        }
    }

    NSMenuItem* nsItem = [[NSMenuItem alloc] initWithTitle:nsStringUtf8(item.title)
                                                    action:actionSel
                                             keyEquivalent:keyEq];
    if (hasCustomMods) nsItem.keyEquivalentModifierMask = modMask;
    nsItem.target = actionTarget;
    nsItem.indentationLevel = std::max(0, item.indentationLevel);
    if (!item.symbol.empty()) {
        if (@available(macOS 11.0, *)) {
            nsItem.image = [NSImage imageWithSystemSymbolName:nsStringUtf8(item.symbol) accessibilityDescription:nil];
        }
    }

    lg::AppMenuItemState st;
    st.title = item.title;
    st.enabled = item.enabled;
    st.checked = item.checked;
    st.mixed = item.mixed;
    st.hidden = item.hidden;
    applyItemState(nsItem, st);

    auto binding = std::make_shared<MacMenuItemBinding>();
    binding->id = item.id;
    binding->enabled = item.enabled;
    binding->onAction = item.onAction;
    binding->onValidate = item.onValidate;
    LGMenuItemBox* box = [[LGMenuItemBox alloc] init];
    box.binding = std::move(binding);
    nsItem.representedObject = box;

    if (hasSubmenu) {
        NSMenu* sub = [[NSMenu alloc] initWithTitle:nsStringUtf8(item.title)];
        sub.delegate = self;
        sub.autoenablesItems = YES;
        for (const auto& child : item.submenu) {
            [sub addItem:[self buildItem:child]];
        }
        if (item.onWillOpen) {
            auto dyn = std::make_shared<MacDynamicMenuBinding>();
            dyn->onWillOpen = item.onWillOpen;
            dyn->items = item.submenu;
            _dynamicMenus[(__bridge void*)sub] = std::move(dyn);
        }
        nsItem.submenu = sub;
        if (item.role == lg::MenuBarRole::ServicesSubmenu) {
            NSApp.servicesMenu = sub;
        }
    }
    return nsItem;
}

- (void)validateItemsInMenu:(NSMenu*)menu {
    for (NSMenuItem* nsItem in menu.itemArray) {
        if (nsItem.isSeparatorItem) continue;
        LGMenuItemBox* box = [nsItem.representedObject isKindOfClass:[LGMenuItemBox class]]
            ? (LGMenuItemBox*)nsItem.representedObject : nil;
        if (box && box.binding && box.binding->onValidate) {
            lg::AppMenuItemState st;
            st.title = nsItem.title ? std::string(nsItem.title.UTF8String) : std::string{};
            st.enabled = box.binding->enabled;
            st.checked = (nsItem.state == NSControlStateValueOn);
            st.mixed = (nsItem.state == NSControlStateValueMixed);
            st.hidden = nsItem.isHidden ? true : false;
            auto validate = box.binding->onValidate;
            validate(st);
            box.binding->enabled = st.enabled;
            applyItemState(nsItem, st);
        }
    }
}

- (void)menuNeedsUpdate:(NSMenu*)menu {
    auto it = _dynamicMenus.find((__bridge void*)menu);
    if (it != _dynamicMenus.end() && it->second && it->second->onWillOpen) {
        auto dyn = it->second;
        auto cb = dyn->onWillOpen;
        cb(dyn->items);
        // Remove stale dynamic child menu entries before rebuilding
        for (NSMenuItem* existing in menu.itemArray) {
            if (existing.submenu) _dynamicMenus.erase((__bridge void*)existing.submenu);
        }
        [menu removeAllItems];
        for (const auto& item : dyn->items) {
            [menu addItem:[self buildItem:item]];
        }
    }
    [self validateItemsInMenu:menu];
}

- (BOOL)validateMenuItem:(NSMenuItem*)menuItem {
    LGMenuItemBox* box = [menuItem.representedObject isKindOfClass:[LGMenuItemBox class]]
        ? (LGMenuItemBox*)menuItem.representedObject : nil;
    if (!box || !box.binding) return menuItem.isEnabled;
    if (box.binding->onValidate) {
        lg::AppMenuItemState st;
        st.title = menuItem.title ? std::string(menuItem.title.UTF8String) : std::string{};
        st.enabled = box.binding->enabled;
        st.checked = (menuItem.state == NSControlStateValueOn);
        st.mixed = (menuItem.state == NSControlStateValueMixed);
        st.hidden = menuItem.isHidden ? true : false;
        auto validate = box.binding->onValidate;
        validate(st);
        box.binding->enabled = st.enabled;
        applyItemState(menuItem, st);
    }
    return box.binding->enabled ? YES : NO;
}

static void wakeAllMacHostDisplays();

- (void)invokeMenuItem:(NSMenuItem*)sender {
    LGMenuItemBox* box = [sender.representedObject isKindOfClass:[LGMenuItemBox class]]
        ? (LGMenuItemBox*)sender.representedObject : nil;
    if (!box || !box.binding || !box.binding->onAction) return;
    auto cb = box.binding->onAction;
    if (NSThread.isMainThread) {
        wakeAllMacHostDisplays();
        cb();
        wakeAllMacHostDisplays();
    } else {
        dispatch_async(dispatch_get_main_queue(), ^{
            wakeAllMacHostDisplays();
            cb();
            wakeAllMacHostDisplays();
        });
    }
}

- (void)applyMenuBar:(lg::AppMenuBar)menuBar {
    _dynamicMenus.clear();
    NSMenu* mainMenu = [[NSMenu alloc] initWithTitle:@""];
    NSMenu* windowsMenu = nil;
    NSMenu* helpMenu = nil;
    for (const auto& top : menuBar.menus) {
        NSMenuItem* topItem = [[NSMenuItem alloc] initWithTitle:nsStringUtf8(top.title) action:nil keyEquivalent:@""];
        NSMenu* sub = [[NSMenu alloc] initWithTitle:nsStringUtf8(top.title)];
        sub.delegate = self;
        sub.autoenablesItems = YES;
        for (const auto& item : top.items) {
            [sub addItem:[self buildItem:item]];
        }
        if (top.onWillOpen) {
            auto dyn = std::make_shared<MacDynamicMenuBinding>();
            dyn->onWillOpen = top.onWillOpen;
            dyn->items = top.items;
            _dynamicMenus[(__bridge void*)sub] = std::move(dyn);
        }
        topItem.submenu = sub;
        [mainMenu addItem:topItem];
        if (top.role == lg::MenuBarRole::WindowsMenu) windowsMenu = sub;
        if (top.role == lg::MenuBarRole::HelpMenu) helpMenu = sub;
    }
    NSApplication* app = [NSApplication sharedApplication];
    app.mainMenu = mainMenu;
    if (windowsMenu) app.windowsMenu = windowsMenu;
    if (helpMenu) app.helpMenu = helpMenu;
}

- (void)clearMenuBar {
    _dynamicMenus.clear();
    if (NSApp) NSApp.mainMenu = nil;
}

- (void)refreshMenuBar {
    if (!NSApp || !NSApp.mainMenu) return;
    for (NSMenuItem* top in NSApp.mainMenu.itemArray) {
        if (top.submenu) [self validateItemsInMenu:top.submenu];
    }
}
@end

// Keep keyboard focus and command routing on the owning window.
@interface GlassPopupPanel : NSPanel
@property (weak) GlassMetalView* owner;
@end
@implementation GlassPopupPanel
- (BOOL)canBecomeKeyWindow { return NO; }
- (void)sendEvent:(NSEvent*)event {
    switch (event.type) {
        case NSEventTypeLeftMouseDown:
        case NSEventTypeRightMouseDown:
            [self.owner pointerDown:event];
            break;
        case NSEventTypeLeftMouseUp:
        case NSEventTypeRightMouseUp:
        case NSEventTypeLeftMouseDragged:
        case NSEventTypeRightMouseDragged:
            [self.owner pointerMotion:event];
            break;
        case NSEventTypeMouseMoved: [self.owner mouseMoved:event]; break;
        case NSEventTypeScrollWheel: [self.owner scrollWheel:event]; break;
        default: [super sendEvent:event]; break;
    }
}
@end

static NSMutableSet* activeHosts;

namespace {
struct MacLifecycleState {
    lg::AppLifecycleConfig config;
    bool running = false;
    bool terminated = false;
    NSTimer* backgroundTimer = nil;
    std::chrono::steady_clock::time_point lastBackgroundTick = std::chrono::steady_clock::now();
};
static MacLifecycleState& macLifecycle() {
    static MacLifecycleState state;
    return state;
}
} // namespace

@interface LGSharePickerDelegate : NSObject <NSSharingServicePickerDelegate>
@property (nonatomic) lg::ShareCompletion completion;
@property (nonatomic) bool completed;
@end
@implementation LGSharePickerDelegate
- (void)sharingServicePicker:(NSSharingServicePicker*)picker didChooseSharingService:(NSSharingService*)service {
    if (self.completed) return;
    self.completed = true;
    auto cb = std::exchange(_completion, {});
    if (!cb) return;
    lg::ShareResult res;
    if (service) {
        res.status = lg::ShareStatus::Shared;
        res.serviceName = service.title ? service.title.UTF8String : "";
    } else {
        res.status = lg::ShareStatus::Cancelled;
    }
    if (NSThread.isMainThread) cb(std::move(res));
    else dispatch_async(dispatch_get_main_queue(), ^{ cb(std::move(res)); });
}
@end

@interface LGEmbeddedAuthScaleHost : NSView
@property (nonatomic) CGFloat scale;
@property (nonatomic) NSSize naturalSize;
- (void)applyScaleTransform;
@end

@implementation LGEmbeddedAuthScaleHost
- (instancetype)initWithFrame:(NSRect)frameRect {
    if ((self = [super initWithFrame:frameRect])) {
        _scale = 1.0;
        _naturalSize = NSMakeSize(64.0, 64.0);
        self.wantsLayer = YES;
        self.layer.masksToBounds = YES;
    }
    return self;
}
- (BOOL)wantsUpdateLayer { return YES; }
- (void)setScale:(CGFloat)scale {
    _scale = scale;
    [self applyScaleTransform];
}
- (void)updateLayer { [self applyScaleTransform]; }
- (void)layout {
    [super layout];
    [self applyScaleTransform];
}
- (void)applyScaleTransform {
    if (!self.layer) return;
    self.layer.masksToBounds = YES;
    self.layer.cornerRadius = MIN(self.bounds.size.width, self.bounds.size.height) * 0.5;
    self.layer.sublayerTransform = CATransform3DMakeScale(_scale, _scale, 1.0);
}
- (NSView*)hitTest:(NSPoint)point {
    (void)point;
    return nil;
}
@end

@interface LiquidGlassHostDelegate : NSObject <NSApplicationDelegate, NSWindowDelegate>
@property (strong) GlassWindow* window;
@property (nonatomic) BOOL nativeButtonsVisible;
- (BOOL)showWithParent:(NSWindow*)parent;
- (void)setRetainedApp:(std::shared_ptr<lg::PlatformApp>)app;
- (void)startBackgroundTimerIfNeeded;
- (void)runIdempotentShutdown;
@property (strong) GlassPopupPanel* popup;
@property (strong) GlassMetalView* metalView;
@property (strong) CADisplayLink* displayLink;
@property (nonatomic) BOOL idleRequested;
- (void)wakeDisplay;
@property (strong) NSSavePanel* filePanel;
@property (strong) LAContext* embeddedAuthContext;
@property (strong) NSView* embeddedAuthView;
@property (strong) LAContext* activeAuthContext;
@property (strong) LGSharePickerDelegate* shareDelegate;
@property (strong) id gestureMonitor;
@property (nonatomic) lg::PlatformApp* app;
@end

struct MacPasswordVerifyJob {
    std::atomic<bool> cancelled{false};
    lg::DeviceAuthCompletion completion;
};

static std::string macCurrentUserDisplayName() {
    @autoreleasepool {
        NSString* full = [NSFullUserName() stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
        if (full && full.length > 0 && full.UTF8String) return std::string(full.UTF8String);
        NSString* shortName = NSUserName();
        return (shortName && shortName.UTF8String) ? std::string(shortName.UTF8String) : std::string{};
    }
}

static bool macCanVerifyCurrentUserPassword() {
    @autoreleasepool {
        NSString* userName = NSUserName();
        if (!userName || userName.length == 0) return false;
        NSError* err = nil;
        ODNode* node = [ODNode nodeWithSession:[ODSession defaultSession] type:kODNodeTypeLocalNodes error:&err];
        if (!node || err) return false;
        ODRecord* record = [node recordWithRecordType:kODRecordTypeUsers name:userName attributes:nil error:&err];
        return record != nil && err == nil;
    }
}

static lg::DeviceAuthResult macVerifyCurrentUserPasswordSync(std::string& password) {
    if (password.empty()) {
        return {lg::DeviceAuthStatus::Failed, "Password is empty"};
    }
    @autoreleasepool {
        NSString* pw = [[NSString alloc] initWithBytes:password.data()
                                                length:password.size()
                                              encoding:NSUTF8StringEncoding];
        lg::detail::secureZeroString(password);
        if (!pw || pw.length == 0) {
            return {lg::DeviceAuthStatus::Failed, "Invalid password encoding"};
        }
        NSString* userName = NSUserName();
        if (!userName || userName.length == 0) {
            return {lg::DeviceAuthStatus::Unavailable, "Current user identity unavailable"};
        }
        NSError* err = nil;
        ODNode* node = [ODNode nodeWithSession:[ODSession defaultSession] type:kODNodeTypeLocalNodes error:&err];
        if (!node || err) {
            std::string msg = (err && err.localizedDescription && err.localizedDescription.UTF8String)
                                  ? std::string(err.localizedDescription.UTF8String)
                                  : "OpenDirectory local node unavailable";
            return {lg::DeviceAuthStatus::Unavailable, std::move(msg)};
        }
        ODRecord* record = [node recordWithRecordType:kODRecordTypeUsers name:userName attributes:nil error:&err];
        if (!record || err) {
            std::string msg = (err && err.localizedDescription && err.localizedDescription.UTF8String)
                                  ? std::string(err.localizedDescription.UTF8String)
                                  : "Current user directory record unavailable";
            return {lg::DeviceAuthStatus::Unavailable, std::move(msg)};
        }
        BOOL ok = [record verifyPassword:pw error:&err];
        if (ok && !err) {
            return {lg::DeviceAuthStatus::Matched, {}};
        }
        std::string msg = (err && err.localizedDescription && err.localizedDescription.UTF8String)
                              ? std::string(err.localizedDescription.UTF8String)
                              : "Incorrect password";
        return {lg::DeviceAuthStatus::Failed, std::move(msg)};
    }
}

static void ensureMacSystemSessionObservers() {
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        NSNotificationCenter* ws = NSWorkspace.sharedWorkspace.notificationCenter;
        NSDistributedNotificationCenter* dist = NSDistributedNotificationCenter.defaultCenter;
        auto observe = [](NSNotificationCenter* center, NSNotificationName name, lg::SystemSessionEvent ev) {
            [center addObserverForName:name object:nil queue:NSOperationQueue.mainQueue usingBlock:^(NSNotification*) {
                lg::detail::WindowAccess::dispatchSystemSessionEvent(ev);
            }];
        };
        observe(ws, NSWorkspaceWillSleepNotification, lg::SystemSessionEvent::WillSleep);
        observe(ws, NSWorkspaceDidWakeNotification, lg::SystemSessionEvent::DidWake);
        observe(ws, NSWorkspaceScreensDidSleepNotification, lg::SystemSessionEvent::DisplaysDidSleep);
        observe(ws, NSWorkspaceScreensDidWakeNotification, lg::SystemSessionEvent::DisplaysDidWake);
        observe(ws, NSWorkspaceSessionDidResignActiveNotification, lg::SystemSessionEvent::SessionResigned);
        observe(ws, NSWorkspaceSessionDidBecomeActiveNotification, lg::SystemSessionEvent::SessionActivated);
        observe(dist, @"com.apple.screenIsLocked", lg::SystemSessionEvent::ScreenLocked);
        observe(dist, @"com.apple.screenIsUnlocked", lg::SystemSessionEvent::ScreenUnlocked);
        observe(dist, @"com.apple.screensaver.didstart", lg::SystemSessionEvent::ScreenSaverStarted);
        observe(dist, @"com.apple.screensaver.didstop", lg::SystemSessionEvent::ScreenSaverStopped);
    });
}

@implementation LiquidGlassHostDelegate {
    std::shared_ptr<lg::PlatformApp> _retainedApp;
    std::shared_ptr<MacPasswordVerifyJob> _passwordJob;
    lg::MetalRenderer _renderer;
    lg::DrawList _drawList, _popupList;
    std::chrono::steady_clock::time_point _lastTime;
    bool _windowResizeActive;
    std::chrono::steady_clock::time_point _windowResizeStart;
    NSRect _windowResizeFrom;
    NSRect _windowResizeTo;
    double _windowResizeDuration;
    int _unchangedFrames;
    bool _presentedBackdropValid;
    bool _presentedBehindBlur;
    bool _presentedHasUnderlay;
    lg::Rect _presentedUnderlayRect;
    NSTimer* _wakeTimer;
    std::chrono::steady_clock::time_point _wakeDeadline;
}

- (BOOL)needsTransactionSyncForBehindBlur:(BOOL)behindBlur hasUnderlay:(BOOL)hasUnderlay {
    if (!_presentedBackdropValid) return hasUnderlay || behindBlur;
    if (hasUnderlay != _presentedHasUnderlay || behindBlur != _presentedBehindBlur) return YES;
    if (hasUnderlay && _drawList.underlayPunchoutRect != _presentedUnderlayRect) return YES;
    return NO;
}

- (void)recordPresentedBackdrop:(BOOL)behindBlur hasUnderlay:(BOOL)hasUnderlay {
    _presentedBackdropValid = true;
    _presentedBehindBlur = behindBlur;
    _presentedHasUnderlay = hasUnderlay;
    _presentedUnderlayRect = hasUnderlay ? _drawList.underlayPunchoutRect : lg::Rect{};
}

- (void)cancelScheduledWake {
    if (_wakeTimer) {
        [_wakeTimer invalidate];
        _wakeTimer = nil;
    }
}

- (void)wakeDisplay {
    [self cancelScheduledWake];
    self.idleRequested = NO;
    _unchangedFrames = 0;
    if (self.displayLink.paused) {
        _lastTime = std::chrono::steady_clock::now();
        self.displayLink.paused = NO;
    }
}

- (void)requestIdleWithWakeAfter:(double)nextWakeSeconds {
    self.idleRequested = YES;
    if (nextWakeSeconds > 0.0 && std::isfinite(nextWakeSeconds)) {
        const double clamped = std::max(0.004, nextWakeSeconds);
        const auto due = std::chrono::steady_clock::now() +
                         std::chrono::duration_cast<std::chrono::steady_clock::duration>(
                             std::chrono::duration<double>(clamped));
        if (_wakeTimer && _wakeTimer.isValid) {
            const double diff = std::abs(std::chrono::duration<double>(due - _wakeDeadline).count());
            if (due >= _wakeDeadline - std::chrono::milliseconds(8) && diff < 0.020) return;
        }
        [self cancelScheduledWake];
        _wakeDeadline = due;
        __weak LiquidGlassHostDelegate* weakSelf = self;
        _wakeTimer = [NSTimer timerWithTimeInterval:clamped repeats:NO block:^(NSTimer* _Nonnull timer) {
            LiquidGlassHostDelegate* strongSelf = weakSelf;
            if (!strongSelf) return;
            if (strongSelf->_wakeTimer == timer) strongSelf->_wakeTimer = nil;
            [strongSelf wakeDisplay];
        }];
        _wakeTimer.tolerance = (clamped <= 0.030) ? 0.0 : std::min(0.050, clamped * 0.15);
        [[NSRunLoop mainRunLoop] addTimer:_wakeTimer forMode:NSRunLoopCommonModes];
    } else {
        [self cancelScheduledWake];
    }
}

- (void)setRetainedApp:(std::shared_ptr<lg::PlatformApp>)app {
    _retainedApp = std::move(app);
    self.app = _retainedApp.get();
}

- (void)startBackgroundTimerIfNeeded {
    auto& lc = macLifecycle();
    if (lc.backgroundTimer) {
        [lc.backgroundTimer invalidate];
        lc.backgroundTimer = nil;
    }
    if (!lc.config.onBackgroundTick) return;
    double interval = lc.config.backgroundTickIntervalSeconds;
    if (!std::isfinite(interval) || interval < 0.01) interval = 0.01;
    lc.lastBackgroundTick = std::chrono::steady_clock::now();
    lc.backgroundTimer = [NSTimer timerWithTimeInterval:interval repeats:YES block:^(NSTimer* _Nonnull) {
        auto& st = macLifecycle();
        if (st.terminated || !st.config.onBackgroundTick) return;
        auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - st.lastBackgroundTick).count();
        st.lastBackgroundTick = now;
        auto cb = st.config.onBackgroundTick;
        cb(dt);
    }];
    lc.backgroundTimer.tolerance = std::min(0.25, interval * 0.25);
    [[NSRunLoop mainRunLoop] addTimer:lc.backgroundTimer forMode:NSRunLoopCommonModes];
}

- (void)runIdempotentShutdown {
    auto& lc = macLifecycle();
    if (lc.terminated) return;
    lc.terminated = true;
    lc.running = false;
    if (lc.backgroundTimer) {
        [lc.backgroundTimer invalidate];
        lc.backgroundTimer = nil;
    }
    NSArray* hosts = activeHosts ? [activeHosts allObjects] : @[];
    for (LiquidGlassHostDelegate* host in hosts) {
        if (host.window && host.app) {
            [host.window close];
        }
    }
    auto cb = std::exchange(lc.config.onWillTerminate, {});
    if (cb) cb();
}

- (void)applicationDidFinishLaunching:(NSNotification*)note {
    activeHosts = [NSMutableSet set];
    macLifecycle().running = true;
    macLifecycle().terminated = false;
    if (![self showWithParent:nil]) {
        [self runIdempotentShutdown];
        [NSApp terminate:nil];
        return;
    }
    [self startBackgroundTimerIfNeeded];
}

- (BOOL)showFileDialog:(const lg::FileDialogOptions&)options completion:(lg::FileDialogCompletion)completion {
    if (!self.window || self.window.attachedSheet || self.filePanel) return NO;
    auto string = [](const std::string& value) { return [NSString stringWithUTF8String:value.c_str()]; };
    NSSavePanel* panel = nil;
    if (options.mode == lg::FileDialogMode::SaveFile) {
        panel = [NSSavePanel savePanel];
        if (!options.suggestedName.empty()) panel.nameFieldStringValue = string(options.suggestedName) ?: @"";
    } else {
        NSOpenPanel* open = [NSOpenPanel openPanel];
        open.canChooseFiles = options.mode == lg::FileDialogMode::OpenFiles ||
                              options.mode == lg::FileDialogMode::OpenFilesAndFolders;
        open.canChooseDirectories = options.mode == lg::FileDialogMode::OpenFolders ||
                                    options.mode == lg::FileDialogMode::OpenFilesAndFolders;
        open.allowsMultipleSelection = options.multiple;
        panel = open;
    }
    if (!options.title.empty()) panel.title = string(options.title) ?: @"";
    if (!options.acceptLabel.empty()) panel.prompt = string(options.acceptLabel) ?: @"";
    if (!options.initialDirectory.empty()) {
        NSString* directory = string(options.initialDirectory);
        if (directory) panel.directoryURL = [NSURL fileURLWithPath:directory isDirectory:YES];
    }
    if (options.mode != lg::FileDialogMode::OpenFolders) {
        NSMutableArray<UTType*>* types = [NSMutableArray array];
        for (const auto& filter : options.filters) for (const auto& extension : filter.extensions) {
            NSString* ext = string(extension);
            if (!ext) continue;
            UTType* type = [UTType typeWithFilenameExtension:ext];
            if (type && ![types containsObject:type]) [types addObject:type];
        }
        if (types.count) panel.allowedContentTypes = types;
    }
    if ([panel isKindOfClass:NSOpenPanel.class]) {
        NSOpenPanel* open = (NSOpenPanel*)panel;
        // Set after allowedContentTypes because AppKit can reset canChooseDirectories when content types change.
        open.canChooseFiles = options.mode == lg::FileDialogMode::OpenFiles ||
                              options.mode == lg::FileDialogMode::OpenFilesAndFolders;
        open.canChooseDirectories = options.mode == lg::FileDialogMode::OpenFolders ||
                                    options.mode == lg::FileDialogMode::OpenFilesAndFolders;
        open.allowsMultipleSelection = options.multiple;
    }
    self.filePanel = panel;
    __weak LiquidGlassHostDelegate* weakSelf = self;
    [panel beginSheetModalForWindow:self.window completionHandler:^(NSModalResponse response) {
        LiquidGlassHostDelegate* owner = weakSelf;
        if (owner.filePanel == panel) owner.filePanel = nil;
        lg::FileDialogResult result;
        result.status = response == NSModalResponseOK ? lg::FileDialogStatus::Accepted : lg::FileDialogStatus::Cancelled;
        if (response == NSModalResponseOK) {
            NSArray<NSURL*>* urls = [panel isKindOfClass:NSOpenPanel.class] ? [(NSOpenPanel*)panel URLs] : (panel.URL ? @[panel.URL] : @[]);
            for (NSURL* url in urls) {
                if (const char* path = url.path.UTF8String) result.paths.emplace_back(path);
            }
        }
        completion(std::move(result));
    }];
    return YES;
}

- (void)applyNativeWindowButtons:(BOOL)visible {
    // Keep the standard buttons in their original titlebar hierarchy so
    // AppKit retains hover tracking, accessibility and the zoom menu.
    self.nativeButtonsVisible = visible;
    for (auto button : {NSWindowCloseButton, NSWindowMiniaturizeButton, NSWindowZoomButton})
        [self.window standardWindowButton:button].hidden = !visible;
}

- (BOOL)showWithParent:(NSWindow*)parent {
    const auto& wc = self.app->windowConfig();
    NSRect frame = NSMakeRect(120, 100, wc.defaultWidth, wc.defaultHeight);
    NSWindowStyleMask mask = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                             NSWindowStyleMaskMiniaturizable |
                             (wc.resizable ? NSWindowStyleMaskResizable : 0) |
                             NSWindowStyleMaskFullSizeContentView;
    self.window = [[GlassWindow alloc] initWithContentRect:frame
                                                 styleMask:mask
                                                   backing:NSBackingStoreBuffered
                                                     defer:NO];
    self.window.releasedWhenClosed = NO;
    if (!wc.animateWindowVisibility) self.window.animationBehavior = NSWindowAnimationBehaviorNone;
    self.window.hasShadow = wc.hasShadow ? YES : NO;
    self.window.titlebarAppearsTransparent = YES;
    self.window.titleVisibility = NSWindowTitleHidden;
    self.window.title = [NSString stringWithUTF8String:wc.title.c_str()] ?: @"";
    NSString* tbIdent = [NSString stringWithFormat:@"UnifiedChromeToolbar.%p", self.window];
    LGUnifiedChromeToolbar* tb = [[LGUnifiedChromeToolbar alloc] initWithIdentifier:tbIdent];
    tb.hostWindow = self.window;
    tb.delegate = tb;
    tb.displayMode = NSToolbarDisplayModeIconOnly;
    tb.allowsUserCustomization = NO;
    tb.autosavesConfiguration = NO;
    self.window.toolbar = tb;
    self.window.toolbarStyle = NSWindowToolbarStyleUnified;
    self.window.movable = wc.movableByTitlebar ? YES : NO;
    self.window.movableByWindowBackground = NO;
    self.window.minSize = wc.resizable ? NSMakeSize(wc.minWidth, wc.minHeight) : NSMakeSize(1, 1);
    if (wc.resizable) {
        self.window.collectionBehavior |= NSWindowCollectionBehaviorFullScreenPrimary;
    }
    [self applyNativeWindowButtons:wc.macOSNativeWindowButtons];

    self.metalView = [[GlassMetalView alloc] initWithFrame:NSMakeRect(0, 0, wc.defaultWidth, wc.defaultHeight)];
    self.metalView.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    self.metalView.renderer = &_renderer;
    self.metalView.app = self.app;
    self.window.contentView = self.metalView;
    self.window.delegate = self;
    [self.window makeFirstResponder:self.metalView];
    __weak GlassWindow* gestureWindow = self.window;
    __weak GlassMetalView* gestureView = self.metalView;
    self.gestureMonitor = [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskGesture handler:^NSEvent*(NSEvent* event) {
        if (event.window == gestureWindow) [gestureView observeIndirectContacts:event];
        return event;
    }];

    CGFloat scale = self.window.backingScaleFactor > 0 ? self.window.backingScaleFactor : 2.0;
    if (!_renderer.init((__bridge void*)self.metalView.metalLayer, (float)scale)) {
        fprintf(stderr, "MetalRenderer init failed!\n");
        if (self.gestureMonitor) { [NSEvent removeMonitor:self.gestureMonitor]; self.gestureMonitor = nil; }
        return NO;
    }
    self.app->setViewport(wc.defaultWidth, wc.defaultHeight);
    __weak NSWindow* weakWin = self.window;
    lg::detail::WindowAccess::attach(*self.app,
        [weakWin](std::shared_ptr<lg::PlatformApp> child, lg::WindowKind kind) {
            NSWindow* owner = weakWin;
            if (!owner || (kind == lg::WindowKind::Sheet && owner.attachedSheet)) return false;
            auto* host = [[LiquidGlassHostDelegate alloc] init];
            host->_retainedApp = std::move(child);
            host.app = host->_retainedApp.get();
            return bool([host showWithParent:kind == lg::WindowKind::Sheet ? owner : nil]);
        }, [weakWin] {
            NSWindow* w = weakWin;
            if (w.sheetParent) [w.sheetParent endSheet:w];
            else [w close];
        });
    __weak LiquidGlassHostDelegate* weakHost = self;
    self.window.wakeDisplay = ^{ [weakHost wakeDisplay]; };
    // A producer can finish after this window closes. Copy the weak host
    // into the block, never the lifetime of a worker's C++ closure.
    self.app->setFrameWake([weakHost] {
        __weak LiquidGlassHostDelegate* target = weakHost;
        if (NSThread.isMainThread) [target wakeDisplay];
        else dispatch_async(dispatch_get_main_queue(), ^{ [target wakeDisplay]; });
    });
    lg::detail::WindowAccess::attachWindowManagement(*self.app,
        [weakWin, weakHost](float widthPt, float heightPt, lg::WindowResizeOptions options) -> bool {
            NSWindow* w = weakWin;
            LiquidGlassHostDelegate* host = weakHost;
            if (!w || !host || !host.app) return false;
            NSRect targetContentRect = NSMakeRect(0, 0, widthPt, heightPt);
            NSSize newFrameSize = [w frameRectForContentRect:targetContentRect].size;
            if (!host.app->windowConfig().resizable) {
                w.minSize = NSMakeSize(1, 1);
            }
            NSRect currentFrame = w.frame;
            CGFloat newOriginY = options.preserveTopEdge
                ? (NSMaxY(currentFrame) - newFrameSize.height)
                : currentFrame.origin.y;
            NSRect newFrame = NSMakeRect(currentFrame.origin.x, newOriginY,
                                         newFrameSize.width, newFrameSize.height);
            if (std::fabs(currentFrame.size.width - newFrame.size.width) < 0.5 &&
                std::fabs(currentFrame.size.height - newFrame.size.height) < 0.5) {
                host->_windowResizeActive = false;
                return true;
            }
            BOOL shouldAnimate = options.animated && w.isVisible && host.displayLink && !host.app->prefersReducedMotion();
            if (shouldAnimate) {
                [host wakeDisplay];
                // Advance geometry and draw the new viewport in the same
                // display-link frame instead of stretching the old drawable
                // through AppKit's independent implicit window animation.
                host->_windowResizeActive = true;
                host->_windowResizeStart = std::chrono::steady_clock::now();
                host->_windowResizeFrom = currentFrame;
                host->_windowResizeTo = newFrame;
                host->_windowResizeDuration = options.durationSeconds > 0.0f
                    ? options.durationSeconds : 0.20;
            } else {
                host->_windowResizeActive = false;
                [w setFrame:newFrame display:w.isVisible animate:NO];
            }
            return true;
        },
        [weakWin](const std::string& title) {
            NSWindow* w = weakWin;
            if (!w) return;
            w.title = [NSString stringWithUTF8String:title.c_str()] ?: @"";
        },
        [weakWin, weakHost](bool bringAppToFront) {
            NSWindow* w = weakWin;
            if (!w) return;
            if (w.isMiniaturized) [w deminiaturize:nil];
            [w makeKeyAndOrderFront:nil];
            if (bringAppToFront) [NSApp activateIgnoringOtherApps:YES];
            LiquidGlassHostDelegate* host = weakHost;
            if (host && host.metalView) [host.metalView updateFocus];
        });
    lg::detail::WindowAccess::attachWindowAlpha(*self.app,
        [weakWin, weakHost](float alpha, float durationSeconds) -> bool {
            NSWindow* w = weakWin;
            LiquidGlassHostDelegate* host = weakHost;
            if (!w || !host || !host.app) return false;
            CGFloat target = (CGFloat)lg::clampf(alpha, 0.0f, 1.0f);
            BOOL shouldAnimate = durationSeconds > 0.001f && w.isVisible && !host.app->prefersReducedMotion();
            if (shouldAnimate) {
                [NSAnimationContext runAnimationGroup:^(NSAnimationContext* ctx) {
                    ctx.duration = (NSTimeInterval)durationSeconds;
                    ctx.timingFunction = [CAMediaTimingFunction functionWithName:kCAMediaTimingFunctionEaseOut];
                    w.animator.alphaValue = target;
                } completionHandler:nil];
            } else {
                w.alphaValue = target;
            }
            return true;
        });
    lg::detail::WindowAccess::attachFullscreen(*self.app,
        [weakWin](bool fullscreen) -> bool {
            NSWindow* w = weakWin;
            if (!w) return false;
            bool current = (w.styleMask & NSWindowStyleMaskFullScreen) != 0;
            if (current != fullscreen) [w toggleFullScreen:nil];
            return true;
        });
    lg::detail::WindowAccess::attachDragSource(*self.app,
        [weakHost](const lg::DragData& data, uint32_t allowedOps,
                   const lg::Image* dragImage, lg::Vec2 hotspot,
                   lg::DragSourceCompletion onEnded) -> bool {
            LiquidGlassHostDelegate* host = weakHost;
            if (!host || !host.metalView) return false;
            return bool([host.metalView startDragWithData:data
                                               allowedOps:allowedOps
                                                    image:dragImage
                                                  hotspot:hotspot
                                               completion:std::move(onEnded)]);
        });
    lg::detail::WindowAccess::attachDialogs(*self.app,
        [weakHost](lg::FileDialogOptions options, lg::FileDialogCompletion completion) {
            LiquidGlassHostDelegate* host = weakHost;
            return host && [host showFileDialog:options completion:std::move(completion)];
        }, [weakHost] {
            LiquidGlassHostDelegate* host = weakHost;
            NSSavePanel* panel = host.filePanel;
            if (panel && host.window.attachedSheet == panel)
                [host.window endSheet:panel returnCode:NSModalResponseCancel];
        });
    lg::detail::WindowAccess::attachDeviceAuth(*self.app,
        [weakHost](lg::DeviceAuthRequest req, lg::DeviceAuthCompletion completion) -> bool {
            LiquidGlassHostDelegate* host = weakHost;
            if (!host || !host.window) return false;
            auto caps = lg::queryDeviceAuthCapabilities();
            bool usePassword = req.allowPasswordFallback || !caps.biometricsOrCompanion;
            LAContext* ctx = nil;
            LAPolicy bioPolicy;
            if (@available(macOS 15.0, *)) bioPolicy = LAPolicyDeviceOwnerAuthenticationWithBiometricsOrCompanion;
            else bioPolicy = LAPolicyDeviceOwnerAuthenticationWithBiometricsOrWatch;
            LAPolicy policy = usePassword ? LAPolicyDeviceOwnerAuthentication : bioPolicy;
            if (usePassword) {
                if (host.activeAuthContext && host.activeAuthContext != host.embeddedAuthContext) {
                    [host.activeAuthContext invalidate];
                }
                ctx = [[LAContext alloc] init];
                ctx.touchIDAuthenticationAllowableReuseDuration = 0;
                if (!req.cancelTitle.empty()) ctx.localizedCancelTitle = nsStringUtf8(req.cancelTitle);
                host.activeAuthContext = ctx;
            } else {
                if (!host.embeddedAuthContext) {
                    host.embeddedAuthContext = [[LAContext alloc] init];
                    host.embeddedAuthContext.touchIDAuthenticationAllowableReuseDuration = 0;
                }
                ctx = host.embeddedAuthContext;
                ctx.touchIDAuthenticationAllowableReuseDuration = 0;
                if (!req.fallbackTitle.empty()) ctx.localizedFallbackTitle = nsStringUtf8(req.fallbackTitle);
                if (!req.cancelTitle.empty()) ctx.localizedCancelTitle = nsStringUtf8(req.cancelTitle);
                host.activeAuthContext = ctx;
            }
            NSError* canErr = nil;
            if (![ctx canEvaluatePolicy:policy error:&canErr]) {
                std::string msg = canErr && canErr.localizedDescription ? canErr.localizedDescription.UTF8String : "Authentication unavailable";
                if (!usePassword) {
                    [host.embeddedAuthContext invalidate];
                    host.embeddedAuthContext = nil;
                    [host.embeddedAuthView removeFromSuperview];
                    host.embeddedAuthView = nil;
                }
                host.activeAuthContext = nil;
                dispatch_async(dispatch_get_main_queue(), ^{
                    completion({lg::DeviceAuthStatus::Unavailable, msg});
                });
                return true;
            }
            NSString* reason = nsStringUtf8(req.reason.empty() ? "Authenticate to continue" : req.reason);
            [ctx evaluatePolicy:policy localizedReason:reason reply:^(BOOL success, NSError* error) {
                lg::DeviceAuthResult res;
                if (success) {
                    res.status = lg::DeviceAuthStatus::Matched;
                } else {
                    std::string msg = error && error.localizedDescription ? error.localizedDescription.UTF8String : "";
                    if (error && [error.domain isEqualToString:LAErrorDomain]) {
                        switch ((LAError)error.code) {
                            case LAErrorUserCancel:
                            case LAErrorAppCancel:
                            case LAErrorSystemCancel:
                            case LAErrorInvalidContext:
                            case LAErrorNotInteractive:
                                res.status = lg::DeviceAuthStatus::Cancelled;
                                break;
                            case LAErrorUserFallback:
                                res.status = lg::DeviceAuthStatus::FallbackRequested;
                                break;
                            case LAErrorBiometryNotAvailable:
                            case LAErrorBiometryNotEnrolled:
                            case LAErrorBiometryLockout:
                            case LAErrorPasscodeNotSet:
                                res.status = lg::DeviceAuthStatus::Unavailable;
                                res.message = msg;
                                break;
                            default:
                                res.status = lg::DeviceAuthStatus::Failed;
                                res.message = msg;
                                break;
                        }
                    } else {
                        res.status = lg::DeviceAuthStatus::Failed;
                        res.message = msg;
                    }
                }
                dispatch_async(dispatch_get_main_queue(), ^{
                    LiquidGlassHostDelegate* strongHost = weakHost;
                    if (strongHost && strongHost.activeAuthContext == ctx) {
                        strongHost.activeAuthContext = nil;
                        if (!usePassword && (res.status == lg::DeviceAuthStatus::Unavailable)) {
                            [strongHost.embeddedAuthContext invalidate];
                            strongHost.embeddedAuthContext = nil;
                            [strongHost.embeddedAuthView removeFromSuperview];
                            strongHost.embeddedAuthView = nil;
                        }
                    }
                    completion(std::move(res));
                });
            }];
            return true;
        },
        [weakHost] {
            LiquidGlassHostDelegate* host = weakHost;
            if (!host) return;
            if (host.activeAuthContext) {
                [host.activeAuthContext invalidate];
                if (host.activeAuthContext == host.embeddedAuthContext) {
                    host.embeddedAuthContext = nil;
                    [host.embeddedAuthView removeFromSuperview];
                    host.embeddedAuthView = nil;
                }
                host.activeAuthContext = nil;
            }
        },
        [weakHost](std::optional<lg::Rect> boundsPt) -> bool {
            LiquidGlassHostDelegate* host = weakHost;
            if (!host || !host.metalView) return false;
            if (!boundsPt) {
                [host.embeddedAuthView removeFromSuperview];
                host.embeddedAuthView = nil;
                if (host.embeddedAuthContext) {
                    [host.embeddedAuthContext invalidate];
                    host.embeddedAuthContext = nil;
                }
                return true;
            }
            if (!lg::queryDeviceAuthCapabilities().biometricsOrCompanion) return false;
            const CGFloat stageW = MAX(1.0, boundsPt->w);
            const CGFloat stageH = MAX(1.0, boundsPt->h);
            const CGFloat viewY = host.metalView.isFlipped
                ? boundsPt->y
                : (host.metalView.bounds.size.height - boundsPt->y - stageH);
            const NSRect hostFrame = NSMakeRect(boundsPt->x, viewY, stageW, stageH);
            if (!host.embeddedAuthContext || !host.embeddedAuthView) {
                LAContext* ctx = [[LAContext alloc] init];
                ctx.touchIDAuthenticationAllowableReuseDuration = 0;
                ctx.localizedFallbackTitle = @"Use Password…";
                LAAuthenticationView* authView = [[LAAuthenticationView alloc] initWithContext:ctx controlSize:NSControlSizeRegular];
                NSSize natural = authView.fittingSize;
                if (natural.width < 1.0 || natural.height < 1.0) natural = authView.frame.size;
                if (natural.width < 1.0 || natural.height < 1.0) natural = NSMakeSize(64.0, 64.0);
                authView.translatesAutoresizingMaskIntoConstraints = YES;
                authView.frame = NSMakeRect(0.0, 0.0, natural.width, natural.height);
                LGEmbeddedAuthScaleHost* scaleHost = [[LGEmbeddedAuthScaleHost alloc] initWithFrame:hostFrame];
                scaleHost.naturalSize = natural;
                scaleHost.scale = MIN(stageW, stageH) / MAX(natural.width, natural.height);
                [scaleHost addSubview:authView];
                host.embeddedAuthContext = ctx;
                host.embeddedAuthView = scaleHost;
                [host.metalView addSubview:scaleHost];
            } else {
                if (!NSEqualRects(host.embeddedAuthView.frame, hostFrame))
                    host.embeddedAuthView.frame = hostFrame;
                if ([host.embeddedAuthView isKindOfClass:[LGEmbeddedAuthScaleHost class]]) {
                    LGEmbeddedAuthScaleHost* scaleHost = (LGEmbeddedAuthScaleHost*)host.embeddedAuthView;
                    const NSSize natural = scaleHost.naturalSize;
                    scaleHost.scale = MIN(stageW, stageH) / MAX(1.0, MAX(natural.width, natural.height));
                    [scaleHost applyScaleTransform];
                }
            }
            return true;
        });
    ensureMacSystemSessionObservers();
    lg::detail::WindowAccess::registerSessionApp(self.app);
    lg::detail::WindowAccess::attachPasswordVerification(*self.app,
        [weakHost](std::string password, lg::DeviceAuthCompletion completion) -> bool {
            LiquidGlassHostDelegate* host = weakHost;
            if (!host || !host.window) {
                lg::detail::secureZeroString(password);
                return false;
            }
            if (host->_passwordJob) {
                host->_passwordJob->cancelled.store(true);
                host->_passwordJob.reset();
            }
            auto job = std::make_shared<MacPasswordVerifyJob>();
            job->completion = std::move(completion);
            host->_passwordJob = job;
            auto pwBuf = std::make_shared<std::string>(std::move(password));
            dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
                lg::DeviceAuthResult res;
                if (job->cancelled.load()) {
                    lg::detail::secureZeroString(*pwBuf);
                    return;
                }
                res = macVerifyCurrentUserPasswordSync(*pwBuf);
                lg::detail::secureZeroString(*pwBuf);
                if (job->cancelled.load()) return;
                dispatch_async(dispatch_get_main_queue(), ^{
                    if (job->cancelled.load()) return;
                    LiquidGlassHostDelegate* strongHost = weakHost;
                    if (strongHost && strongHost->_passwordJob == job) {
                        strongHost->_passwordJob.reset();
                    }
                    auto done = std::exchange(job->completion, {});
                    if (done) done(std::move(res));
                });
            });
            return true;
        },
        [weakHost] {
            LiquidGlassHostDelegate* host = weakHost;
            if (!host || !host->_passwordJob) return;
            auto job = std::exchange(host->_passwordJob, {});
            job->cancelled.store(true);
            auto done = std::exchange(job->completion, {});
            if (done) done({lg::DeviceAuthStatus::Cancelled, "Password verification cancelled"});
        });
    lg::detail::WindowAccess::attachSharing(*self.app,
        [weakHost](lg::ShareRequest req, lg::ShareCompletion completion) -> bool {
            LiquidGlassHostDelegate* host = weakHost;
            if (!host || !host.metalView || req.items.empty()) return false;
            NSMutableArray* nsItems = [NSMutableArray arrayWithCapacity:req.items.size()];
            for (const auto& item : req.items) {
                if (item.value.empty()) continue;
                if (item.kind == lg::ShareItemKind::URL) {
                    NSURL* u = [NSURL URLWithString:nsStringUtf8(item.value)];
                    if (u) [nsItems addObject:u];
                } else if (item.kind == lg::ShareItemKind::FilePath) {
                    NSURL* u = [NSURL fileURLWithPath:nsStringUtf8(item.value)];
                    if (u) [nsItems addObject:u];
                } else {
                    [nsItems addObject:nsStringUtf8(item.value)];
                }
            }
            if (nsItems.count == 0) return false;
            NSSharingServicePicker* picker = [[NSSharingServicePicker alloc] initWithItems:nsItems];
            LGSharePickerDelegate* del = [[LGSharePickerDelegate alloc] init];
            del.completion = std::move(completion);
            picker.delegate = del;
            host.shareDelegate = del;
            NSRectEdge edge = NSRectEdgeMaxY;
            switch (req.preferredEdge) {
                case lg::SharePreferredEdge::MinY: edge = NSRectEdgeMinY; break;
                case lg::SharePreferredEdge::MaxY: edge = NSRectEdgeMaxY; break;
                case lg::SharePreferredEdge::MinX: edge = NSRectEdgeMinX; break;
                case lg::SharePreferredEdge::MaxX: edge = NSRectEdgeMaxX; break;
            }
            NSRect anchor = NSMakeRect(req.anchorRect.x, req.anchorRect.y,
                                       std::max(1.0f, req.anchorRect.w), std::max(1.0f, req.anchorRect.h));
            [picker showRelativeToRect:anchor ofView:host.metalView preferredEdge:edge];
            return true;
        });
    lg::detail::WindowAccess::attachAccessibility(*self.app,
        [weakHost](const std::vector<lg::AccessibilityNode>& nodes) -> bool {
            LiquidGlassHostDelegate* host = weakHost;
            if (!host || !host.metalView) return false;
            [host.metalView updateAccessibilityNodes:nodes];
            return true;
        },
        [weakHost](const std::string& message) -> bool {
            LiquidGlassHostDelegate* host = weakHost;
            if (!host || !host.window || message.empty()) return false;
            NSDictionary* info = @{
                NSAccessibilityAnnouncementKey: nsStringUtf8(message),
                NSAccessibilityPriorityKey: @(NSAccessibilityPriorityMedium)
            };
            NSAccessibilityPostNotificationWithUserInfo(host.window, NSAccessibilityAnnouncementRequestedNotification, info);
            return true;
        });
    lg::detail::WindowAccess::attachImmediateFrame(*self.app,
        [weakHost](lg::FrameSubmissionOptions options, lg::FrameSubmissionCompletion completion) -> lg::FrameSubmissionResult {
            LiquidGlassHostDelegate* host = weakHost;
            if (!host) {
                lg::FrameSubmissionResult res{lg::FrameSubmissionStatus::WindowUnavailable,
                                              lg::FrameSubmissionGuarantee::Unconfirmed,
                                              "Window host is no longer alive"};
                if (completion) completion(res);
                return res;
            }
            [host wakeDisplay];
            return [host submitImmediateFrameWithOptions:options completion:std::move(completion)];
        });
    [NSWorkspace.sharedWorkspace.notificationCenter addObserver:self selector:@selector(accessibilityPreferencesChanged:)
        name:NSWorkspaceAccessibilityDisplayOptionsDidChangeNotification object:nil];
    self.app->setWindowActionCallback([weakWin](int action) {
        NSWindow* w = weakWin;
        if (!w) return;
        if (action == 0 && w.sheetParent) [w.sheetParent endSheet:w];
        else if (action == 0) [w close];
        else if (action == 1) [w miniaturize:nil];
        else if (action == 2) [w zoom:nil];
    });
    _renderer.resize((int)(wc.defaultWidth * scale), (int)(wc.defaultHeight * scale), (float)scale);

    _lastTime = std::chrono::steady_clock::now();
    if (wc.openAtCursor && !parent) {
        const NSPoint pointer = NSEvent.mouseLocation;
        NSScreen* screen = NSScreen.mainScreen;
        for (NSScreen* candidate in NSScreen.screens) {
            if (NSPointInRect(pointer, candidate.frame)) { screen = candidate; break; }
        }
        if (screen) {
            const NSRect work = screen.visibleFrame;
            const NSRect cur = self.window.frame;
            const CGFloat w = std::min(NSWidth(cur), std::max<CGFloat>(1.0, NSWidth(work) - 24.0));
            const CGFloat h = std::min(NSHeight(cur), std::max<CGFloat>(1.0, NSHeight(work) - 24.0));
            const CGFloat minX = NSMinX(work) + 12.0;
            const CGFloat maxX = std::max(minX, NSMaxX(work) - 12.0 - w);
            const CGFloat minY = NSMinY(work) + 12.0;
            const CGFloat maxY = std::max(minY, NSMaxY(work) - 12.0 - h);
            const CGFloat x = std::round(std::clamp(pointer.x - w * 0.5, minX, maxX));
            const CGFloat y = std::round(std::clamp(pointer.y + 26.0 - h, minY, maxY));
            [self.window setFrameOrigin:NSMakePoint(x, y)];
        } else {
            [self.window center];
        }
    } else {
        [self.window center];
    }
    [activeHosts addObject:self];
    if (parent) {
        [parent beginSheet:self.window completionHandler:^(NSModalResponse response) {
            if (self.displayLink) [self.window close];
        }];
    } else [self.window makeKeyAndOrderFront:nil];
    if (!NSApp.isActive) [NSApp activateIgnoringOtherApps:YES];
    [self.metalView updateFocus];

    self.displayLink = [self.metalView displayLinkWithTarget:self selector:@selector(onDisplayLink:)];
    [self updateDisplayLinkFrameRate];
    [self.displayLink addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSRunLoopCommonModes];
    [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(windowDidChangeScreen:)
        name:NSWindowDidChangeScreenNotification object:self.window];
    [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(windowDidMove:)
        name:NSWindowDidMoveNotification object:self.window];
    [NSWorkspace.sharedWorkspace.notificationCenter addObserver:self selector:@selector(activeSpaceDidChange:)
        name:NSWorkspaceActiveSpaceDidChangeNotification object:nil];
    [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(windowVisibilityChanged:)
        name:NSWindowDidChangeOcclusionStateNotification object:self.window];
    if (_retainedApp) {
        [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(applicationDidBecomeActive:)
             name:NSApplicationDidBecomeActiveNotification object:nil];
        [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(applicationDidResignActive:)
             name:NSApplicationDidResignActiveNotification object:nil];
    }
    if (self.app) lg::detail::WindowAccess::updatePreferences(*self.app, lg::querySystemPreferences());
    [self refreshBehindWindowTint];
    return YES;
}

- (void)windowWillClose:(NSNotification*)note {
    if (!self.displayLink) return;
    [self cancelScheduledWake];
    [self.displayLink invalidate];
    self.displayLink = nil;
    [NSNotificationCenter.defaultCenter removeObserver:self];
    [NSWorkspace.sharedWorkspace.notificationCenter removeObserver:self];
    if (self.gestureMonitor) { [NSEvent removeMonitor:self.gestureMonitor]; self.gestureMonitor = nil; }
    lg::detail::WindowAccess::detachDialogs(*self.app);
    if (self.window.attachedSheet) [self.window endSheet:self.window.attachedSheet];
    if (self.window.sheetParent) [self.window.sheetParent endSheet:self.window];
    [self.popup orderOut:nil];
    self.window.delegate = nil;
    [self.metalView cancelDragSource];
    self.metalView.renderer = nullptr;
    self.metalView.app = nullptr;
    lg::detail::WindowAccess::detach(*self.app);
    self.app = nullptr;
    // Allow the input callback that requested close to unwind.
    dispatch_async(dispatch_get_main_queue(), ^{ [activeHosts removeObject:self]; });
}

- (void)accessibilityPreferencesChanged:(NSNotification*)note {
    // NSWorkspace normally posts on the main thread. Deliver the public hook
    // on that thread even if this changes in a future OS release.
    if (NSThread.isMainThread) {
        [self wakeDisplay];
        if (self.app) lg::detail::WindowAccess::updatePreferences(*self.app, lg::querySystemPreferences());
    } else {
        __weak LiquidGlassHostDelegate* weakSelf = self;
        dispatch_async(dispatch_get_main_queue(), ^{ [weakSelf accessibilityPreferencesChanged:nil]; });
    }
}

- (void)refreshBehindWindowTint {
    if (!self.window) return;
    NSScreen* screen = self.window.screen ?: [NSScreen mainScreen];
    if (!screen) return;
    const NSRect wf = self.window.frame;
    const NSRect sf = screen.frame;
    const lg::Rect winRect{float(wf.origin.x), float(wf.origin.y), float(wf.size.width), float(wf.size.height)};
    const lg::Rect scrRect{float(sf.origin.x), float(sf.origin.y), float(sf.size.width), float(sf.size.height)};
    NSURL* wallURL = [NSWorkspace.sharedWorkspace desktopImageURLForScreen:screen];
    NSString* wallPath = (wallURL && wallURL.isFileURL) ? [wallURL.path copy] : nil;
    int64_t mtimeSec = 0;
    if (wallPath.length > 0) {
        struct stat st{};
        if (stat(wallPath.UTF8String, &st) == 0) {
            if (S_ISREG(st.st_mode)) mtimeSec = int64_t(st.st_mtimespec.tv_sec);
            else wallPath = nil;
        } else {
            wallPath = nil;
        }
    }
    bool hasFill = false;
    lg::Vec4 fillCol{};
    NSDictionary* opts = [NSWorkspace.sharedWorkspace desktopImageOptionsForScreen:screen];
    if (NSColor* c = [opts objectForKey:NSWorkspaceDesktopImageFillColorKey]) {
        if (NSColor* srgb = [c colorUsingColorSpace:NSColorSpace.sRGBColorSpace]) {
            hasFill = true;
            fillCol = {float(srgb.redComponent), float(srgb.greenComponent), float(srgb.blueComponent), 1.0f};
        }
    }
    __weak LiquidGlassHostDelegate* weakSelf = self;
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
        const lg::Vec4 tint = lg::detail::sampleMacBehindWindowTint(
            wallPath, mtimeSec, winRect, scrRect, hasFill, fillCol);
        dispatch_async(dispatch_get_main_queue(), ^{
            LiquidGlassHostDelegate* strongSelf = weakSelf;
            if (!strongSelf || !strongSelf.window) return;
            strongSelf->_renderer.setBehindWindowTint(tint);
            if (strongSelf.app) lg::detail::WindowAccess::updateBehindWindowTint(*strongSelf.app, tint);
            [strongSelf wakeDisplay];
        });
    });
}

- (void)activeSpaceDidChange:(NSNotification*)note { (void)note; [self refreshBehindWindowTint]; }
- (void)windowDidMove:(NSNotification*)note { (void)note; [self refreshBehindWindowTint]; }
- (void)windowDidResize:(NSNotification*)note { [self wakeDisplay]; [self refreshBehindWindowTint]; }
- (void)windowDidBecomeKey:(NSNotification*)note { [self wakeDisplay]; [self.metalView updateFocus]; }
- (void)windowDidResignKey:(NSNotification*)note { [self wakeDisplay]; [self.metalView updateFocus]; }
- (void)windowWillEnterFullScreen:(NSNotification*)note {
    (void)note;
    if ([self.window.toolbar isKindOfClass:LGUnifiedChromeToolbar.class]) {
        LGUnifiedChromeToolbar* tb = (LGUnifiedChromeToolbar*)self.window.toolbar;
        tb.allowFullscreenHide = YES;
        tb.visible = NO;
    }
}
- (void)windowDidEnterFullScreen:(NSNotification*)note {
    (void)note;
    if (self.app) lg::detail::WindowAccess::updateFullscreen(*self.app, true);
}
- (void)restoreUnifiedToolbarAfterFullScreen {
    if ([self.window.toolbar isKindOfClass:LGUnifiedChromeToolbar.class]) {
        LGUnifiedChromeToolbar* tb = (LGUnifiedChromeToolbar*)self.window.toolbar;
        tb.allowFullscreenHide = NO;
        if (!tb.isVisible) tb.visible = YES;
        if (self.window.toolbarStyle != NSWindowToolbarStyleUnified)
            self.window.toolbarStyle = NSWindowToolbarStyleUnified;
    }
}
- (void)windowDidExitFullScreen:(NSNotification*)note {
    (void)note;
    [self restoreUnifiedToolbarAfterFullScreen];
    if (self.app) lg::detail::WindowAccess::updateFullscreen(*self.app, false);
}
- (void)windowDidFailToEnterFullScreen:(NSWindow*)window {
    (void)window;
    [self restoreUnifiedToolbarAfterFullScreen];
}
- (void)applicationDidBecomeActive:(NSNotification*)note { [self wakeDisplay]; [self.metalView updateFocus]; }
- (void)applicationDidResignActive:(NSNotification*)note { [self wakeDisplay]; [self.metalView updateFocus]; }

- (void)updateDisplayLinkFrameRate {
    if (!self.displayLink) return;
    NSScreen* screen = self.window.screen ?: [NSScreen mainScreen];
    float maxFps = screen ? float(std::max<NSInteger>(60, screen.maximumFramesPerSecond)) : 120.0f;
    self.displayLink.preferredFrameRateRange = CAFrameRateRangeMake(60.0f, maxFps, maxFps);
}
- (void)windowDidChangeScreen:(NSNotification*)note {
    (void)note;
    [self wakeDisplay];
    _renderer.invalidateFrame();
    [self updateDisplayLinkFrameRate];
    [self refreshBehindWindowTint];
}
- (void)windowVisibilityChanged:(NSNotification*)note {
    [self wakeDisplay];
    _renderer.invalidateFrame();
    // A display link can pause while a window is covered or on another Space.
    // Draw the current key state as soon as the window becomes visible again.
    if (!(self.window.occlusionState & NSWindowOcclusionStateVisible))
        _renderer.releaseTransientResources();
    else if (self.displayLink)
        [self onDisplayLink:self.displayLink];
}

- (void)syncPopupAfterRender {
    const auto b = _popupList.popupFrame;
    if (b.w <= 0 || !self.window.isKeyWindow) {
        if (self.popup.isVisible) {
            [self.window removeChildWindow:self.popup];
            [self.popup orderOut:nil];
        }
        return;
    }
    NSRect screen = [self.window convertRectToScreen:[self.metalView convertRect:
        NSMakeRect(b.x,b.y,b.w,b.h) toView:nil]];
    if (!self.popup) {
        self.popup = [[GlassPopupPanel alloc] initWithContentRect:screen
            styleMask:NSWindowStyleMaskBorderless | NSWindowStyleMaskNonactivatingPanel
            backing:NSBackingStoreBuffered defer:NO];
        self.popup.owner = self.metalView;
        if (!self.app->windowConfig().animateWindowVisibility)
            self.popup.animationBehavior = NSWindowAnimationBehaviorNone;
        self.popup.opaque = NO;
        self.popup.backgroundColor = NSColor.clearColor;
        self.popup.hasShadow = NO;
        self.popup.acceptsMouseMovedEvents = YES;
        self.popup.contentView.wantsLayer = YES;
        self.popup.contentView.layer = [CAMetalLayer layer];
    }
    self.popup.ignoresMouseEvents = _popupList.popupIgnoresMouse;
    self.popup.alphaValue = 1.0;
    if (!NSEqualRects(self.popup.frame, screen)) [self.popup setFrame:screen display:NO];
    if (!self.popup.isVisible) [self.window addChildWindow:self.popup ordered:NSWindowAbove];
    _renderer.renderPopup((__bridge void*)self.popup.contentView.layer, _popupList);
}

static lg::CursorShape effectiveCursorShape(const lg::DrawList& list) {
    return list.textCursor ? lg::CursorShape::IBeam : list.cursorShape;
}

static NSCursor* nsCursorForShape(lg::CursorShape shape) {
    switch (shape) {
        case lg::CursorShape::IBeam:           return NSCursor.IBeamCursor;
        case lg::CursorShape::PointingHand:    return NSCursor.pointingHandCursor;
        case lg::CursorShape::Crosshair:       return NSCursor.crosshairCursor;
        case lg::CursorShape::OpenHand:        return NSCursor.openHandCursor;
        case lg::CursorShape::ClosedHand:      return NSCursor.closedHandCursor;
        case lg::CursorShape::ResizeLeftRight: return NSCursor.resizeLeftRightCursor;
        case lg::CursorShape::ResizeUpDown:    return NSCursor.resizeUpDownCursor;
        case lg::CursorShape::NotAllowed:      return NSCursor.operationNotAllowedCursor;
        default:                               return NSCursor.arrowCursor;
    }
}

- (lg::FrameSubmissionResult)submitImmediateFrameWithOptions:(lg::FrameSubmissionOptions)options
                                                  completion:(lg::FrameSubmissionCompletion)completion {
    if (!self.app || !self.window || !self.metalView) {
        lg::FrameSubmissionResult res{lg::FrameSubmissionStatus::WindowUnavailable,
                                      lg::FrameSubmissionGuarantee::Unconfirmed,
                                      "Window or Metal view is unavailable"};
        if (completion) completion(res);
        return res;
    }
    NSSize bounds = self.metalView.bounds.size;
    BOOL hidden = !self.window.isVisible || self.window.isMiniaturized || bounds.width < 2.0 || bounds.height < 2.0;
    if (hidden && !options.allowWhileHidden) {
        lg::FrameSubmissionResult res{lg::FrameSubmissionStatus::WindowHidden,
                                      lg::FrameSubmissionGuarantee::Unconfirmed,
                                      "Window is hidden, minimized, or zero-sized"};
        if (completion) completion(res);
        return res;
    }
    NSScreen* display = self.window.screen;
    lg::detail::WindowAccess::updateDisplayHeadroom(*self.app, display ? float(display.maximumExtendedDynamicRangeColorComponentValue) : 1.0f);
    if (!self.app) {
        lg::FrameSubmissionResult res{lg::FrameSubmissionStatus::WindowUnavailable,
                                      lg::FrameSubmissionGuarantee::Unconfirmed,
                                      "Window detached before frame build"};
        if (completion) completion(res);
        return res;
    }
    _popupList.clear();
    _drawList.popupTarget = &_popupList;
    _drawList.popupRoom = display ? std::max(0.0, NSMaxX(display.visibleFrame) - NSMaxX(self.window.frame)) : 0.0;
    lg::CursorShape prevCursor = effectiveCursorShape(_drawList);
    self.app->buildDrawList(_drawList, _renderer);
    if (!self.app) {
        lg::FrameSubmissionResult res{lg::FrameSubmissionStatus::WindowUnavailable,
                                      lg::FrameSubmissionGuarantee::Unconfirmed,
                                      "Window detached during frame build"};
        if (completion) completion(res);
        return res;
    }
    lg::CursorShape nextCursor = effectiveCursorShape(_drawList);
    if (prevCursor != nextCursor && self.window.isKeyWindow)
        [nsCursorForShape(nextCursor) set];

    std::shared_ptr<lg::FrameSubmissionCompletion> asyncCbHold;
    std::function<void(bool)> onGpuDone;
    if (completion && !options.waitForCompletion) {
        asyncCbHold = std::make_shared<lg::FrameSubmissionCompletion>(std::move(completion));
        __weak LiquidGlassHostDelegate* weakSelf = self;
        onGpuDone = [asyncCbHold, weakSelf](bool completed) {
            dispatch_async(dispatch_get_main_queue(), ^{
                auto cb = std::exchange(*asyncCbHold, {});
                if (!cb) return;
                LiquidGlassHostDelegate* strong = weakSelf;
                if (!strong || !strong.app) {
                    cb({lg::FrameSubmissionStatus::WindowUnavailable,
                        lg::FrameSubmissionGuarantee::Unconfirmed,
                        "Window detached before GPU completion"});
                    return;
                }
                if (completed) {
                    cb({lg::FrameSubmissionStatus::Presented,
                        lg::FrameSubmissionGuarantee::GpuCompleted,
                        {}});
                } else {
                    cb({lg::FrameSubmissionStatus::Failed,
                        lg::FrameSubmissionGuarantee::Unconfirmed,
                        "Metal command buffer did not complete"});
                }
            });
        };
    }

    const BOOL behindBlurImmediate = (_drawList.backdrop.style == (uint32_t)lg::BackdropStyle::BehindWindowBlur);
    const BOOL darkImmediate = (_drawList.backdrop.darkMode != 0u);
    const BOOL hasUnderlayImmediate = (_drawList.underlayPunchoutRect.w > 0.f && _drawList.underlayPunchoutRect.h > 0.f);
    CAMetalLayer* metalLayerImmediate = self.metalView.metalLayer;
    const BOOL prevPresentsImmediate = metalLayerImmediate ? metalLayerImmediate.presentsWithTransaction : NO;
    const BOOL syncTxImmediate =
        metalLayerImmediate && !prevPresentsImmediate &&
        [self needsTransactionSyncForBehindBlur:behindBlurImmediate hasUnderlay:hasUnderlayImmediate];
    if (syncTxImmediate) {
        [CATransaction begin];
        [CATransaction setDisableActions:YES];
        metalLayerImmediate.presentsWithTransaction = YES;
    }
    if (behindBlurImmediate || hasUnderlayImmediate)
        [self.metalView syncBehindWindowBlur:behindBlurImmediate darkMode:darkImmediate hasUnderlay:hasUnderlayImmediate];
    bool submitted = _renderer.renderImmediate(_drawList, options.waitForCompletion, std::move(onGpuDone));
    if (!behindBlurImmediate && !hasUnderlayImmediate &&
        (submitted || (!_presentedHasUnderlay && !_presentedBehindBlur)))
        [self.metalView syncBehindWindowBlur:NO darkMode:darkImmediate hasUnderlay:NO];
    if (submitted) [self recordPresentedBackdrop:behindBlurImmediate hasUnderlay:hasUnderlayImmediate];
    [self syncPopupAfterRender];
    if (syncTxImmediate) [CATransaction commit];
    [CATransaction flush];
    if (syncTxImmediate) metalLayerImmediate.presentsWithTransaction = prevPresentsImmediate;

    if (!submitted) {
        lg::FrameSubmissionResult res{hidden ? lg::FrameSubmissionStatus::WindowHidden : lg::FrameSubmissionStatus::Failed,
                                      lg::FrameSubmissionGuarantee::Unconfirmed,
                                      hidden ? "Window is hidden and no drawable was available"
                                             : "Failed to acquire Metal drawable or complete command buffer"};
        if (asyncCbHold) {
            auto cb = std::exchange(*asyncCbHold, {});
            if (cb) cb(res);
        } else if (completion) {
            completion(res);
        }
        return res;
    }
    if (options.waitForCompletion) {
        lg::FrameSubmissionResult res{lg::FrameSubmissionStatus::Presented,
                                      lg::FrameSubmissionGuarantee::GpuCompleted,
                                      {}};
        if (completion) completion(res);
        return res;
    }
    return {lg::FrameSubmissionStatus::Submitted,
            lg::FrameSubmissionGuarantee::CompositorHandedOff,
            {}};
}

- (BOOL)pauseSettledFrame {
    const double delay = self.app->frameDelay();
    if (delay == 0 || _windowResizeActive || self.window.inLiveResize ||
        self.popup.isVisible || !_renderer.canPauseDisplayLink()) return NO;
    [self requestIdleWithWakeAfter:delay];
    self.displayLink.paused = YES;
    _renderer.releaseTransientResources();
    return YES;
}

- (void)onDisplayLink:(CADisplayLink*)link {
    if (!self.app) return;
    lg::detail::WindowAccess::FrameScope frameScope(self.app);
    auto now = std::chrono::steady_clock::now();
    float dt = std::chrono::duration<float>(now - _lastTime).count();
    _lastTime = now;
    // Keep both the frame geometry and its matching Metal drawable in one
    // Core Animation transaction, including the final frame of the resize.
    struct ResizePresentation {
        CAMetalLayer* layer;
        BOOL previous = NO;
        explicit ResizePresentation(CAMetalLayer* value) : layer(value) {
            if (!layer) return;
            previous = layer.presentsWithTransaction;
            [CATransaction begin];
            [CATransaction setDisableActions:YES];
            layer.presentsWithTransaction = YES;
        }
        ~ResizePresentation() {
            if (!layer) return;
            [CATransaction commit];
            layer.presentsWithTransaction = previous;
        }
    } presentation(_windowResizeActive ? self.metalView.metalLayer : nil);
    if (_windowResizeActive) {
        double elapsed = std::chrono::duration<double>(now - _windowResizeStart).count();
        double t = std::clamp(elapsed / _windowResizeDuration, 0.0, 1.0);
        double eased = 1.0 - (1.0 - t) * (1.0 - t) * (1.0 - t);
        auto interpolate = [eased](CGFloat from, CGFloat to) { return from + (to - from) * eased; };
        const CGFloat scale = std::max<CGFloat>(1.0, self.window.backingScaleFactor);
        auto pixel = [scale](CGFloat value) { return std::round(value * scale) / scale; };
        const CGFloat width = pixel(interpolate(_windowResizeFrom.size.width, _windowResizeTo.size.width));
        const CGFloat height = pixel(interpolate(_windowResizeFrom.size.height, _windowResizeTo.size.height));
        const CGFloat top = pixel(interpolate(NSMaxY(_windowResizeFrom), NSMaxY(_windowResizeTo)));
        const NSRect frame = NSMakeRect(
            pixel(interpolate(_windowResizeFrom.origin.x, _windowResizeTo.origin.x)),
            top - height, width, height);
        _windowResizeActive = t < 1.0;
        if (!NSEqualRects(frame, self.window.frame))
            [self.window setFrame:frame display:NO animate:NO];
    }
    NSScreen* display = self.window.screen;
    lg::detail::WindowAccess::updateDisplayHeadroom(*self.app, display ? float(display.maximumExtendedDynamicRangeColorComponentValue) : 1.0f);
    if (!self.app) return;
    // Skip application work as well as GPU submission on irrelevant events.
    if ([self pauseSettledFrame]) return;
    self.app->tick(dt);
    if (!self.app) return;
    if (!(self.window.occlusionState & NSWindowOcclusionStateVisible) &&
        !_windowResizeActive && !self.popup.isVisible && !_renderer.hasPendingCapture()) return;
    const BOOL nativeButtons = self.app->windowConfig().macOSNativeWindowButtons;
    if (nativeButtons != self.nativeButtonsVisible) [self applyNativeWindowButtons:nativeButtons];
    if (nativeButtons && (self.window.styleMask & NSWindowStyleMaskFullScreen) == 0 &&
        [self.window.toolbar isKindOfClass:LGUnifiedChromeToolbar.class]) {
        LGUnifiedChromeToolbar* tb = (LGUnifiedChromeToolbar*)self.window.toolbar;
        if (!tb.allowFullscreenHide && !tb.isVisible) tb.visible = YES;
    }
    _popupList.clear();
    _drawList.popupTarget = &_popupList;
    _drawList.popupRoom = std::max(0.0, NSMaxX(self.window.screen.visibleFrame) - NSMaxX(self.window.frame));
    lg::CursorShape prevCursor = effectiveCursorShape(_drawList);
    self.app->buildDrawList(_drawList, _renderer);
    if (!self.app) return;
    lg::CursorShape nextCursor = effectiveCursorShape(_drawList);
    if (prevCursor != nextCursor && self.window.isKeyWindow)
        [nsCursorForShape(nextCursor) set];
    const BOOL behindBlur = (_drawList.backdrop.style == (uint32_t)lg::BackdropStyle::BehindWindowBlur);
    const BOOL darkBackdrop = (_drawList.backdrop.darkMode != 0u);
    const BOOL hasUnderlay = (_drawList.underlayPunchoutRect.w > 0.f && _drawList.underlayPunchoutRect.h > 0.f);
    // Synchronize Metal presentation with Core Animation whenever the underlay
    // punchout moves or layer opacity changes, so child-view geometry,
    // CAMetalLayer.opaque, and the new Metal drawable commit atomically.
    CAMetalLayer* metalLayer = self.metalView.metalLayer;
    const BOOL prevPresents = metalLayer ? metalLayer.presentsWithTransaction : NO;
    const BOOL syncTx =
        metalLayer && !prevPresents &&
        [self needsTransactionSyncForBehindBlur:behindBlur hasUnderlay:hasUnderlay];
    if (syncTx) {
        [CATransaction begin];
        [CATransaction setDisableActions:YES];
        metalLayer.presentsWithTransaction = YES;
    }
    if (behindBlur || hasUnderlay)
        [self.metalView syncBehindWindowBlur:behindBlur darkMode:darkBackdrop hasUnderlay:hasUnderlay];
    const bool rendered = _renderer.renderIfChanged(_drawList);
    if (!behindBlur && !hasUnderlay &&
        (rendered || (!_presentedHasUnderlay && !_presentedBehindBlur)))
        [self.metalView syncBehindWindowBlur:NO darkMode:darkBackdrop hasUnderlay:NO];
    if (rendered) [self recordPresentedBackdrop:behindBlur hasUnderlay:hasUnderlay];
    _unchangedFrames = rendered ? 0 : (_unchangedFrames + 1);
    [self syncPopupAfterRender];
    if (syncTx) {
        [CATransaction commit];
        [CATransaction flush];
        metalLayer.presentsWithTransaction = prevPresents;
    }
    if (!self.app || [self pauseSettledFrame]) return;
    // Legacy callers opt into idle explicitly. Unchanged pixels alone cannot
    // justify stopping tick().
    if (self.idleRequested && _unchangedFrames >= 2 &&
        !_windowResizeActive && !self.window.inLiveResize &&
        _renderer.canPauseDisplayLink() && !self.popup.isVisible) {
        self.displayLink.paused = YES;
        _renderer.releaseTransientResources();
    }
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication*)sender {
    return macLifecycle().config.keepAliveWithoutWindows ? NO : YES;
}

- (BOOL)applicationShouldHandleReopen:(NSApplication*)sender hasVisibleWindows:(BOOL)flag {
    auto cb = macLifecycle().config.onReopen;
    if (cb) cb(flag ? true : false);
    return YES;
}

- (NSApplicationTerminateReply)applicationShouldTerminate:(NSApplication*)sender {
    auto& lc = macLifecycle();
    if (!lc.terminated && lc.config.onQuitRequested) {
        auto cb = lc.config.onQuitRequested;
        if (!cb()) return NSTerminateCancel;
    }
    return NSTerminateNow;
}

- (void)applicationWillTerminate:(NSNotification*)note {
    [self runIdempotentShutdown];
}
@end

namespace {
static bool isMacAppBundle() {
    NSURL* url = NSBundle.mainBundle.bundleURL;
    return url && [url.pathExtension.lowercaseString isEqualToString:@"app"];
}
static lg::NotificationPermission mapUNAuthStatus(UNAuthorizationStatus st) {
    switch (st) {
        case UNAuthorizationStatusNotDetermined: return lg::NotificationPermission::NotDetermined;
        case UNAuthorizationStatusDenied:        return lg::NotificationPermission::Denied;
        case UNAuthorizationStatusAuthorized:    return lg::NotificationPermission::Authorized;
        case UNAuthorizationStatusProvisional:   return lg::NotificationPermission::Provisional;
        default:                                 return lg::NotificationPermission::Unavailable;
    }
}
} // namespace

@interface LGNotificationDelegate : NSObject <UNUserNotificationCenterDelegate> {
    lg::ForegroundNotificationPolicy _policy;
    std::function<void(lg::DesktopNotificationActivation)> _onActivate;
    bool _installed;
}
+ (instancetype)shared;
- (void)ensureInstalled;
- (void)setPolicy:(lg::ForegroundNotificationPolicy)policy;
- (void)setActivationCallback:(std::function<void(lg::DesktopNotificationActivation)>)cb;
@end

@implementation LGNotificationDelegate
+ (instancetype)shared {
    static LGNotificationDelegate* inst = nil;
    static dispatch_once_t tok;
    dispatch_once(&tok, ^{ inst = [[LGNotificationDelegate alloc] init]; });
    return inst;
}
- (void)ensureInstalled {
    if (_installed || !isMacAppBundle()) return;
    _installed = true;
    UNUserNotificationCenter.currentNotificationCenter.delegate = self;
}
- (void)setPolicy:(lg::ForegroundNotificationPolicy)policy { _policy = policy; }
- (void)setActivationCallback:(std::function<void(lg::DesktopNotificationActivation)>)cb {
    _onActivate = std::move(cb);
    [self ensureInstalled];
}
- (void)userNotificationCenter:(UNUserNotificationCenter*)center
       willPresentNotification:(UNNotification*)notification
         withCompletionHandler:(void (^)(UNNotificationPresentationOptions))completionHandler {
    UNNotificationPresentationOptions opts = 0;
    if (_policy.showBanner) opts |= UNNotificationPresentationOptionBanner;
    if (_policy.showInList) opts |= UNNotificationPresentationOptionList;
    if (_policy.playSound)  opts |= UNNotificationPresentationOptionSound;
    completionHandler(opts);
}
- (void)userNotificationCenter:(UNUserNotificationCenter*)center
didReceiveNotificationResponse:(UNNotificationResponse*)response
         withCompletionHandler:(void (^)(void))completionHandler {
    std::string nid = response.notification.request.identifier ? response.notification.request.identifier.UTF8String : "";
    std::string aid = response.actionIdentifier ? response.actionIdentifier.UTF8String : "";
    auto cb = _onActivate;
    if (cb) {
        if (NSThread.isMainThread) cb({nid, aid});
        else dispatch_async(dispatch_get_main_queue(), ^{ cb({nid, aid}); });
    }
    completionHandler();
}
@end

static void wakeAllMacHostDisplays() {
    if (!activeHosts) return;
    for (LiquidGlassHostDelegate* host in activeHosts) {
        [host wakeDisplay];
    }
}

namespace lg {

std::string getClipboardText() {
    @autoreleasepool {
        NSPasteboard* pb = [NSPasteboard generalPasteboard];
        NSString* s = [pb stringForType:NSPasteboardTypeString];
        if (!s) return {};
        const char* utf8 = [s UTF8String];
        return utf8 ? std::string(utf8) : std::string{};
    }
}

void setClipboardText(const std::string& text) {
    @autoreleasepool {
        NSPasteboard* pb = [NSPasteboard generalPasteboard];
        [pb clearContents];
        NSString* s = [NSString stringWithUTF8String:text.c_str()];
        if (s) [pb setString:s forType:NSPasteboardTypeString];
    }
}

FileDialogCapabilities queryFileDialogCapabilities() {
    return {true, true, true, true};
}

SystemPreferences querySystemPreferences() {
    return {bool(NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion)};
}

namespace {
struct MacMenuBarSettings {
    MenuBarVisibility visibility = MenuBarVisibility::AutoToggle;
    MenuBarToggleBinding toggleBinding = MenuBarToggleBinding::altKey();
    MenuBarStyleConfig style{};
    bool revealed = false;
};
static MacMenuBarSettings& macMenuSettings() {
    static MacMenuBarSettings s;
    return s;
}
} // namespace

MenuBarCapabilities queryMenuBarCapabilities() {
    return {true, true, true, true, false, false, false};
}

bool setApplicationMenuBar(AppMenuBar menuBar) {
    @autoreleasepool {
        [[LGMenuBarController shared] applyMenuBar:std::move(menuBar)];
    }
    return true;
}

void clearApplicationMenuBar() {
    @autoreleasepool {
        [[LGMenuBarController shared] clearMenuBar];
    }
}

void refreshApplicationMenuBar() {
    @autoreleasepool {
        [[LGMenuBarController shared] refreshMenuBar];
    }
}

void setMenuBarVisibility(MenuBarVisibility visibility) {
    macMenuSettings().visibility = visibility;
}

MenuBarVisibility menuBarVisibility() {
    return macMenuSettings().visibility;
}

void setMenuBarToggleBinding(MenuBarToggleBinding binding) {
    macMenuSettings().toggleBinding = binding;
}

MenuBarToggleBinding menuBarToggleBinding() {
    return macMenuSettings().toggleBinding;
}

void setMenuBarStyle(MenuBarStyleConfig style) {
    macMenuSettings().style = std::move(style);
}

const MenuBarStyleConfig& menuBarStyle() {
    return macMenuSettings().style;
}

void setMenuBarRevealed(bool revealed) {
    macMenuSettings().revealed = revealed;
}

bool isMenuBarRevealed() {
    return true; // macOS system menu bar is always available at screen top
}

void toggleMenuBar() {
    macMenuSettings().revealed = !macMenuSettings().revealed;
}

NotificationCapabilities queryNotificationCapabilities() {
    @autoreleasepool {
        bool bundled = isMacAppBundle();
        return {bundled, bundled, bundled, bundled, bundled};
    }
}

void queryNotificationPermission(std::function<void(NotificationPermission, std::string)> completion) {
    if (!completion) return;
    @autoreleasepool {
        if (!isMacAppBundle()) {
            dispatch_async(dispatch_get_main_queue(), ^{
                completion(NotificationPermission::Unavailable, "macOS desktop notifications require an .app bundle");
            });
            return;
        }
        [[LGNotificationDelegate shared] ensureInstalled];
        [UNUserNotificationCenter.currentNotificationCenter getNotificationSettingsWithCompletionHandler:^(UNNotificationSettings* settings) {
            auto perm = mapUNAuthStatus(settings.authorizationStatus);
            dispatch_async(dispatch_get_main_queue(), ^{
                completion(perm, {});
            });
        }];
    }
}

void requestNotificationPermission(std::function<void(NotificationPermission, std::string)> completion) {
    @autoreleasepool {
        if (!isMacAppBundle()) {
            if (completion) {
                dispatch_async(dispatch_get_main_queue(), ^{
                    completion(NotificationPermission::Unavailable, "macOS desktop notifications require an .app bundle");
                });
            }
            return;
        }
        [[LGNotificationDelegate shared] ensureInstalled];
        UNAuthorizationOptions opts = UNAuthorizationOptionAlert | UNAuthorizationOptionSound;
        [UNUserNotificationCenter.currentNotificationCenter requestAuthorizationWithOptions:opts completionHandler:^(BOOL granted, NSError* error) {
            std::string msg = error ? std::string(error.localizedDescription.UTF8String ?: "") : "";
            NotificationPermission perm = granted ? NotificationPermission::Authorized
                : (error ? NotificationPermission::Unavailable : NotificationPermission::Denied);
            if (completion) {
                dispatch_async(dispatch_get_main_queue(), ^{
                    completion(perm, msg);
                });
            }
        }];
    }
}

void setForegroundNotificationPolicy(ForegroundNotificationPolicy policy) {
    @autoreleasepool {
        [[LGNotificationDelegate shared] setPolicy:policy];
    }
}

void setNotificationActivationCallback(std::function<void(DesktopNotificationActivation)> callback) {
    @autoreleasepool {
        [[LGNotificationDelegate shared] setActivationCallback:std::move(callback)];
    }
}

void postDesktopNotification(DesktopNotificationRequest request,
                             std::function<void(DesktopNotificationResult)> completion) {
    @autoreleasepool {
        if (!isMacAppBundle()) {
            if (completion) {
                dispatch_async(dispatch_get_main_queue(), ^{
                    completion({NotificationPostStatus::Unavailable, request.id,
                                "macOS desktop notifications require an .app bundle"});
                });
            }
            return;
        }
        [[LGNotificationDelegate shared] ensureInstalled];
        NSString* ident = request.id.empty() ? NSUUID.UUID.UUIDString : nsStringUtf8(request.id);
        std::string finalId = ident ? std::string(ident.UTF8String) : request.id;
        UNUserNotificationCenter* center = UNUserNotificationCenter.currentNotificationCenter;
        [center getNotificationSettingsWithCompletionHandler:^(UNNotificationSettings* settings) {
            if (settings.authorizationStatus == UNAuthorizationStatusDenied) {
                if (completion) {
                    dispatch_async(dispatch_get_main_queue(), ^{
                        completion({NotificationPostStatus::Denied, finalId, "Notifications are denied in System Settings"});
                    });
                }
                return;
            }
            UNMutableNotificationContent* content = [[UNMutableNotificationContent alloc] init];
            content.title = nsStringUtf8(request.title);
            if (!request.subtitle.empty()) content.subtitle = nsStringUtf8(request.subtitle);
            content.body = nsStringUtf8(request.body);
            if (request.playSound) content.sound = UNNotificationSound.defaultSound;
            UNNotificationRequest* unReq = [UNNotificationRequest requestWithIdentifier:ident content:content trigger:nil];
            [center addNotificationRequest:unReq withCompletionHandler:^(NSError* error) {
                if (!completion) return;
                DesktopNotificationResult res;
                res.id = finalId;
                if (error) {
                    res.status = NotificationPostStatus::Failed;
                    res.message = error.localizedDescription ? error.localizedDescription.UTF8String : "Failed to post notification";
                } else {
                    res.status = NotificationPostStatus::Posted;
                }
                dispatch_async(dispatch_get_main_queue(), ^{ completion(std::move(res)); });
            }];
        }];
    }
}

void removeDesktopNotification(const std::string& id) {
    if (id.empty()) return;
    @autoreleasepool {
        if (!isMacAppBundle()) return;
        NSArray<NSString*>* ids = @[nsStringUtf8(id)];
        UNUserNotificationCenter* center = UNUserNotificationCenter.currentNotificationCenter;
        [center removePendingNotificationRequestsWithIdentifiers:ids];
        [center removeDeliveredNotificationsWithIdentifiers:ids];
    }
}

DeviceAuthCapabilities queryDeviceAuthCapabilities() {
    @autoreleasepool {
        DeviceAuthCapabilities caps;
        LAContext* bioCtx = [[LAContext alloc] init];
        NSError* err = nil;
        LAPolicy bioPolicy;
        if (@available(macOS 15.0, *)) bioPolicy = LAPolicyDeviceOwnerAuthenticationWithBiometricsOrCompanion;
        else bioPolicy = LAPolicyDeviceOwnerAuthenticationWithBiometricsOrWatch;
        caps.biometricsOrCompanion = [bioCtx canEvaluatePolicy:bioPolicy error:&err] ? true : false;
        caps.embeddedViewSupported = caps.biometricsOrCompanion;
        switch (bioCtx.biometryType) {
            case LABiometryTypeTouchID: caps.biometryLabel = "Touch ID"; break;
            case LABiometryTypeFaceID:  caps.biometryLabel = "Face ID"; break;
            case LABiometryTypeOpticID: caps.biometryLabel = "Optic ID"; break;
            default: break;
        }
        LAContext* ownerCtx = [[LAContext alloc] init];
        err = nil;
        caps.deviceOwnerAuth = [ownerCtx canEvaluatePolicy:LAPolicyDeviceOwnerAuthentication error:&err] ? true : false;
        caps.inlinePasswordVerification = macCanVerifyCurrentUserPassword();
        caps.currentUserDisplayName = macCurrentUserDisplayName();
        return caps;
    }
}

SystemSessionCapabilities querySystemSessionCapabilities() {
    return {true, true, true};
}

uint64_t addSystemSessionListener(SystemSessionHandler handler) {
    ensureMacSystemSessionObservers();
    return detail::WindowAccess::addSystemSessionListenerInternal(std::move(handler));
}

void removeSystemSessionListener(uint64_t listenerId) {
    detail::WindowAccess::removeSystemSessionListenerInternal(listenerId);
}

namespace detail {
DeviceAuthResult verifyCurrentUserPasswordDirect(std::string password) {
    return macVerifyCurrentUserPasswordSync(password);
}
}

PopupCanvasCapabilities queryPopupCanvasCapabilities() {
    return {true, true, true};
}

ShareCapabilities queryShareCapabilities() {
    return {true, true, true};
}

AccessibilityCapabilities queryAccessibilityCapabilities() {
    return {true, true, true, true, true};
}

int runPlatformApp(PlatformApp& app, AppLifecycleConfig lifecycle) {
    @autoreleasepool {
        auto& lc = macLifecycle();
        lc.config = std::move(lifecycle);
        lc.terminated = false;
        lc.running = false;
        NSApplication* nsApp = [NSApplication sharedApplication];
        [nsApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        __attribute__((objc_precise_lifetime)) LiquidGlassHostDelegate* delegate = [[LiquidGlassHostDelegate alloc] init];
        delegate.app = &app;
        nsApp.delegate = delegate;
        [nsApp run];
        [delegate runIdempotentShutdown];
        nsApp.delegate = nil;
        lc.config = {};
    }
    return 0;
}

int runPlatformApp(PlatformApp& app) {
    return runPlatformApp(app, AppLifecycleConfig{});
}

bool openApplicationWindow(std::shared_ptr<PlatformApp> window) {
    if (!window) return false;
    auto& lc = macLifecycle();
    if (!lc.running || lc.terminated) return false;
    if (!activeHosts) activeHosts = [NSMutableSet set];
    LiquidGlassHostDelegate* host = [[LiquidGlassHostDelegate alloc] init];
    [host setRetainedApp:std::move(window)];
    return bool([host showWithParent:nil]);
}

void requestApplicationQuit() {
    auto& lc = macLifecycle();
    if (lc.terminated) return;
    if (lc.config.onQuitRequested) {
        auto cb = lc.config.onQuitRequested;
        if (!cb()) return;
    }
    if (NSApp && [NSApp.delegate isKindOfClass:[LiquidGlassHostDelegate class]]) {
        [(LiquidGlassHostDelegate*)NSApp.delegate runIdempotentShutdown];
    } else {
        lc.terminated = true;
        lc.running = false;
        auto cb = std::exchange(lc.config.onWillTerminate, {});
        if (cb) cb();
    }
    if (NSApp) {
        [NSApp stop:nil];
        NSEvent* wakeup = [NSEvent otherEventWithType:NSEventTypeApplicationDefined
                                             location:NSZeroPoint
                                        modifierFlags:0
                                            timestamp:0
                                         windowNumber:0
                                              context:nil
                                              subtype:0
                                                data1:0
                                                data2:0];
        if (wakeup) [NSApp postEvent:wakeup atStart:YES];
    }
}

void triggerApplicationReopen() {
    auto cb = macLifecycle().config.onReopen;
    if (!cb) return;
    bool hasVisible = liveWindowCount() > 0;
    if (NSThread.isMainThread) cb(hasVisible);
    else dispatch_async(dispatch_get_main_queue(), ^{ cb(liveWindowCount() > 0); });
}

void setMacDisplayLinkIdle(PlatformApp& app, bool idle, double nextWakeSeconds) {
    for (LiquidGlassHostDelegate* host in activeHosts) {
        if (host.app != &app) continue;
        if (idle) [host requestIdleWithWakeAfter:nextWakeSeconds];
        else [host wakeDisplay];
        break;
    }
}

size_t liveWindowCount() {
    if (!activeHosts) return 0;
    size_t count = 0;
    for (LiquidGlassHostDelegate* host in activeHosts) {
        if (host.app && host.displayLink) ++count;
    }
    return count;
}

int runHeadlessSession(PlatformApp& app, float scaleFactor,
                       const std::function<int(MetalRenderer&)>& fn) {
    @autoreleasepool {
        NSApplication* nsApp = [NSApplication sharedApplication];
        [nsApp setActivationPolicy:NSApplicationActivationPolicyAccessory];

        const auto& wc = app.windowConfig();
        const float W = wc.defaultWidth;
        const float H = wc.defaultHeight;
        const float scale = (scaleFactor > 0.0f) ? scaleFactor : 2.0f;

        NSWindow* win = [[NSWindow alloc] initWithContentRect:NSMakeRect(-4000, -4000, W, H)
                                                    styleMask:NSWindowStyleMaskBorderless
                                                      backing:NSBackingStoreBuffered
                                                        defer:NO];
        win.releasedWhenClosed = NO;
        win.alphaValue = 0.0;
        NSView* view = [[NSView alloc] initWithFrame:NSMakeRect(0, 0, W, H)];
        view.wantsLayer = YES;
        CAMetalLayer* layer = [CAMetalLayer layer];
        layer.contentsScale = scale;
        layer.drawableSize = CGSizeMake(W * scale, H * scale);
        layer.frame = CGRectMake(0, 0, W, H);
        view.layer = layer;
        win.contentView = view;
        [win orderBack:nil];

        MetalRenderer renderer;
        if (!renderer.init((__bridge void*)layer, scale)) {
            [win close];
            return 1;
        }
        renderer.resize((int)(W * scale), (int)(H * scale), scale);
        app.setViewport(W, H);

        int rc = fn(renderer);
        [win close];
        return rc;
    }
}

} // namespace lg
