#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>

#include "platform_macos.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>

@interface GlassMetalView : NSView
@property (nonatomic) lg::MetalRenderer* renderer;
@property (nonatomic) lg::PlatformApp* app;
@property (nonatomic) NSInteger trackedButton;
@property (nonatomic) BOOL focused;
@property (nonatomic) BOOL focusKnown;
@property (strong) NSMutableArray<NSEvent*>* firstClick;
- (void)updateFocus;
- (void)pointerDown:(NSEvent*)event;
- (void)pointerMotion:(NSEvent*)event;
@end

@implementation GlassMetalView

+ (Class)layerClass { return [CAMetalLayer class]; }

- (instancetype)initWithFrame:(NSRect)frame {
    self = [super initWithFrame:frame];
    if (self) {
        self.wantsLayer = YES;
        self.layer = [CAMetalLayer layer];
        NSTrackingArea* ta = [[NSTrackingArea alloc] initWithRect:self.bounds
                                                          options:(NSTrackingMouseMoved | NSTrackingMouseEnteredAndExited | NSTrackingEnabledDuringMouseDrag | NSTrackingActiveAlways | NSTrackingInVisibleRect)
                                                            owner:self
                                                         userInfo:nil];
        [self addTrackingArea:ta];
    }
    return self;
}

- (BOOL)acceptsFirstResponder { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent*)event { return YES; }
- (BOOL)isFlipped { return YES; }

- (void)setFrameSize:(NSSize)newSize {
    [super setFrameSize:newSize];
    if (self.renderer && self.app) {
        CGFloat scale = self.window.backingScaleFactor > 0 ? self.window.backingScaleFactor : 2.0;
        self.app->setViewport((float)newSize.width, (float)newSize.height);
        self.renderer->resize((int)(newSize.width * scale), (int)(newSize.height * scale), (float)scale);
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
    else { e.dx = ev.deltaX; e.dy = ev.deltaY; }
    self.app->onInput(e);
}
- (void)scrollWheel:(NSEvent*)ev { [self dispatchGesture:ev type:lg::InputEvent::Scroll]; }
- (void)magnifyWithEvent:(NSEvent*)ev { [self dispatchGesture:ev type:lg::InputEvent::Magnify]; }
- (void)swipeWithEvent:(NSEvent*)ev { [self dispatchGesture:ev type:lg::InputEvent::Swipe]; }
- (BOOL)dispatchKeyEvent:(NSEvent*)ev {
    NSEventModifierFlags mods = ev.modifierFlags;
    bool cmd   = (mods & NSEventModifierFlagCommand) != 0;
    bool shift = (mods & NSEventModifierFlagShift) != 0;
    bool alt   = (mods & NSEventModifierFlagOption) != 0;
    bool ctrl  = (mods & NSEventModifierFlagControl) != 0;
    NSString* rawChars = ev.charactersIgnoringModifiers;
    char ch = (rawChars.length > 0) ? (char)[rawChars characterAtIndex:0] : 0;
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
    if (ev.type == NSEventTypeKeyDown && (ev.modifierFlags & NSEventModifierFlagCommand)) {
        return [self dispatchKeyEvent:ev];
    }
    return [super performKeyEquivalent:ev];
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
            window.movable = NO;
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
@end

@interface GlassWindow : NSWindow
@end
@implementation GlassWindow
// AppKit may consume Control-Tab for key-view traversal before keyDown:.
- (BOOL)handleTabShortcut:(NSEvent*)event {
    if (event.type != NSEventTypeKeyDown || event.keyCode != lg::KeyCode::Tab ||
        !(event.modifierFlags & NSEventModifierFlagControl) || !self.contentView) return NO;
    return [(GlassMetalView*)self.contentView dispatchKeyEvent:event];
}
- (BOOL)performKeyEquivalent:(NSEvent*)event {
    return [self handleTabShortcut:event] || [super performKeyEquivalent:event];
}
- (void)sendEvent:(NSEvent*)event {
    if ([self handleTabShortcut:event]) return;
    [super sendEvent:event];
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

@interface LiquidGlassHostDelegate : NSObject <NSApplicationDelegate, NSWindowDelegate>
@property (strong) GlassWindow* window;
- (BOOL)showWithParent:(NSWindow*)parent;
@property (strong) GlassPopupPanel* popup;
@property (strong) GlassMetalView* metalView;
@property (strong) CADisplayLink* displayLink;
@property (nonatomic) lg::PlatformApp* app;
@end

@implementation LiquidGlassHostDelegate {
    std::shared_ptr<lg::PlatformApp> _retainedApp;
    lg::MetalRenderer _renderer;
    lg::DrawList _drawList, _popupList;
    std::chrono::steady_clock::time_point _lastTime;
}

- (void)applicationDidFinishLaunching:(NSNotification*)note {
    activeHosts = [NSMutableSet set];
    if (![self showWithParent:nil]) [NSApp terminate:nil];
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
    self.window.hasShadow = wc.hasShadow ? YES : NO;
    self.window.titlebarAppearsTransparent = YES;
    self.window.titleVisibility = NSWindowTitleHidden;
    self.window.title = [NSString stringWithUTF8String:wc.title.c_str()] ?: @"";
    NSToolbar* tb = [[NSToolbar alloc] initWithIdentifier:@"UnifiedChromeToolbar"];
    self.window.toolbar = tb;
    self.window.toolbarStyle = NSWindowToolbarStyleUnified;
    self.window.movable = NO;
    self.window.movableByWindowBackground = NO;
    self.window.minSize = NSMakeSize(wc.minWidth, wc.minHeight);
    [[self.window standardWindowButton:NSWindowCloseButton] setHidden:YES];
    [[self.window standardWindowButton:NSWindowMiniaturizeButton] setHidden:YES];
    [[self.window standardWindowButton:NSWindowZoomButton] setHidden:YES];

    self.metalView = [[GlassMetalView alloc] initWithFrame:NSMakeRect(0, 0, wc.defaultWidth, wc.defaultHeight)];
    self.metalView.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    self.metalView.renderer = &_renderer;
    self.metalView.app = self.app;
    self.window.contentView = self.metalView;
    self.window.delegate = self;
    [self.window makeFirstResponder:self.metalView];

    CGFloat scale = self.window.backingScaleFactor > 0 ? self.window.backingScaleFactor : 2.0;
    if (!_renderer.init((__bridge void*)self.metalView.layer, (float)scale)) {
        fprintf(stderr, "MetalRenderer init failed!\n");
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
    [self.window center];
    [activeHosts addObject:self];
    if (parent) {
        [parent beginSheet:self.window completionHandler:^(NSModalResponse response) {
            if (self.displayLink) [self.window close];
        }];
    } else [self.window makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];
    [self.metalView updateFocus];

    self.displayLink = [self.metalView displayLinkWithTarget:self selector:@selector(onDisplayLink:)];
    self.displayLink.preferredFrameRateRange = CAFrameRateRangeMake(60.0f, 120.0f, 120.0f);
    [self.displayLink addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSRunLoopCommonModes];
    [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(windowVisibilityChanged:)
        name:NSWindowDidChangeOcclusionStateNotification object:self.window];
    if (_retainedApp) {
        [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(applicationDidBecomeActive:)
             name:NSApplicationDidBecomeActiveNotification object:nil];
        [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(applicationDidResignActive:)
             name:NSApplicationDidResignActiveNotification object:nil];
    }
    return YES;
}

- (void)windowWillClose:(NSNotification*)note {
    if (!self.displayLink) return;
    [self.displayLink invalidate];
    self.displayLink = nil;
    [NSNotificationCenter.defaultCenter removeObserver:self];
    if (self.window.attachedSheet) [self.window endSheet:self.window.attachedSheet];
    if (self.window.sheetParent) [self.window.sheetParent endSheet:self.window];
    [self.popup orderOut:nil];
    self.window.delegate = nil;
    self.metalView.renderer = nullptr;
    self.metalView.app = nullptr;
    lg::detail::WindowAccess::detach(*self.app);
    self.app = nullptr;
    // Allow the input callback that requested close to unwind.
    dispatch_async(dispatch_get_main_queue(), ^{ [activeHosts removeObject:self]; });
}

- (void)windowDidBecomeKey:(NSNotification*)note { [self.metalView updateFocus]; }
- (void)windowDidResignKey:(NSNotification*)note { [self.metalView updateFocus]; }
- (void)applicationDidBecomeActive:(NSNotification*)note { [self.metalView updateFocus]; }
- (void)applicationDidResignActive:(NSNotification*)note { [self.metalView updateFocus]; }

- (void)windowVisibilityChanged:(NSNotification*)note {
    // A display link can pause while a window is covered or on another Space.
    // Draw the current key state as soon as the window becomes visible again.
    if (self.displayLink && (self.window.occlusionState & NSWindowOcclusionStateVisible))
        [self onDisplayLink:self.displayLink];
}

- (void)onDisplayLink:(CADisplayLink*)link {
    if (!self.app) return;
    auto now = std::chrono::steady_clock::now();
    float dt = std::chrono::duration<float>(now - _lastTime).count();
    _lastTime = now;
    self.app->tick(dt);
    if (!self.app) return;
    _popupList.clear();
    _drawList.popupTarget = &_popupList;
    _drawList.popupRoom = std::max(0.0, NSMaxX(self.window.screen.visibleFrame) - NSMaxX(self.window.frame));
    bool wasText = _drawList.textCursor;
    self.app->buildDrawList(_drawList, _renderer);
    if (!self.app) return;
    if (wasText != _drawList.textCursor && self.window.isKeyWindow)
        [(_drawList.textCursor ? NSCursor.IBeamCursor : NSCursor.arrowCursor) set];
    _renderer.render(_drawList);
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
        self.popup.opaque = NO;
        self.popup.backgroundColor = NSColor.clearColor;
        self.popup.hasShadow = NO;
        self.popup.acceptsMouseMovedEvents = YES;
        self.popup.contentView.wantsLayer = YES;
        self.popup.contentView.layer = [CAMetalLayer layer];
    }
    self.popup.ignoresMouseEvents = _popupList.popupIgnoresMouse;
    if (!NSEqualRects(self.popup.frame, screen)) [self.popup setFrame:screen display:NO];
    if (!self.popup.isVisible) [self.window addChildWindow:self.popup ordered:NSWindowAbove];
    _renderer.renderPopup((__bridge void*)self.popup.contentView.layer, _popupList);
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication*)sender {
    return YES;
}
@end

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

int runPlatformApp(PlatformApp& app) {
    @autoreleasepool {
        NSApplication* nsApp = [NSApplication sharedApplication];
        [nsApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        __attribute__((objc_precise_lifetime)) LiquidGlassHostDelegate* delegate = [[LiquidGlassHostDelegate alloc] init];
        delegate.app = &app;
        nsApp.delegate = delegate;
        [nsApp run];
    }
    return 0;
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
