#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>

#include "platform_macos.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>

@interface GlassMetalView : NSView
@property (nonatomic) lg::MetalRenderer* renderer;
@property (nonatomic) lg::PlatformApp* app;
@property (nonatomic) lg::DrawList* drawList;
@end

@implementation GlassMetalView

+ (Class)layerClass { return [CAMetalLayer class]; }

- (instancetype)initWithFrame:(NSRect)frame {
    self = [super initWithFrame:frame];
    if (self) {
        self.wantsLayer = YES;
        self.layer = [CAMetalLayer layer];
        NSTrackingArea* ta = [[NSTrackingArea alloc] initWithRect:self.bounds
                                                          options:(NSTrackingMouseMoved | NSTrackingActiveAlways | NSTrackingInVisibleRect)
                                                            owner:self
                                                         userInfo:nil];
        [self addTrackingArea:ta];
    }
    return self;
}

- (BOOL)acceptsFirstResponder { return YES; }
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
    NSPoint p = [self convertPoint:ev.locationInWindow fromView:nil];
    return {(float)p.x, (float)p.y};
}

- (void)mouseMoved:(NSEvent*)ev {
    auto p = [self ptFromEvent:ev];
    lg::InputEvent ie{}; ie.type = lg::InputEvent::MouseMove; ie.x = p.x; ie.y = p.y;
    self.app->onInput(ie);
}
- (void)mouseDragged:(NSEvent*)ev {
    auto p = [self ptFromEvent:ev];
    lg::InputEvent ie{}; ie.type = lg::InputEvent::MouseMove; ie.x = p.x; ie.y = p.y;
    self.app->onInput(ie);
}
- (void)mouseDown:(NSEvent*)ev {
    auto p = [self ptFromEvent:ev];
    if (self.app->windowConfig().movableByTitlebar && self.app->isEmptyTitlebar(p.x, p.y)) {
        self.window.movable = YES;
        [self.window performWindowDragWithEvent:ev];
        self.window.movable = NO;
        return;
    }
    lg::InputEvent ie{};
    ie.type = lg::InputEvent::MouseDown;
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
- (void)mouseUp:(NSEvent*)ev {
    auto p = [self ptFromEvent:ev];
    lg::InputEvent ie{}; ie.type = lg::InputEvent::MouseUp; ie.x = p.x; ie.y = p.y;
    self.app->onInput(ie);
}
- (void)scrollWheel:(NSEvent*)ev {
    float dy = (float)(ev.hasPreciseScrollingDeltas ? ev.scrollingDeltaY : ev.scrollingDeltaY * 12.0);
    lg::InputEvent ie{}; ie.type = lg::InputEvent::Scroll; ie.dx = (float)ev.scrollingDeltaX; ie.dy = dy;
    self.app->onInput(ie);
}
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
        if (ch == 'w' || ch == 'W') {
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
@end

@interface GlassWindow : NSWindow
@property (weak) GlassMetalView* glassView;
@property (nonatomic) BOOL trackingGlassMouse;
@end

@implementation GlassWindow
- (void)sendEvent:(NSEvent*)event {
    if (self.glassView && self.glassView.app) {
        if (event.type == NSEventTypeLeftMouseDown) {
            NSPoint p = [self.glassView convertPoint:event.locationInWindow fromView:nil];
            NSRect b = self.glassView.bounds;
            BOOL onResizeEdge = (p.x <= 5.0 || p.x >= b.size.width - 5.0 || p.y <= 5.0 || p.y >= b.size.height - 5.0);
            if (!onResizeEdge) {
                if (self.glassView.app->windowConfig().movableByTitlebar &&
                    self.glassView.app->isEmptyTitlebar((float)p.x, (float)p.y)) {
                    [self makeKeyAndOrderFront:nil];
                    if (event.clickCount == 2) {
                        [self performZoom:nil];
                        return;
                    }
                    self.movable = YES;
                    [self performWindowDragWithEvent:event];
                    self.movable = NO;
                    return;
                }
                self.trackingGlassMouse = YES;
                [self makeKeyAndOrderFront:nil];
                [self makeFirstResponder:self.glassView];
                [self.glassView mouseDown:event];
                return;
            }
        } else if (self.trackingGlassMouse && event.type == NSEventTypeLeftMouseDragged) {
            [self.glassView mouseDragged:event];
            return;
        } else if (self.trackingGlassMouse && event.type == NSEventTypeLeftMouseUp) {
            self.trackingGlassMouse = NO;
            [self.glassView mouseUp:event];
            return;
        }
    }
    [super sendEvent:event];
}
@end

@interface LiquidGlassHostDelegate : NSObject <NSApplicationDelegate>
@property (strong) GlassWindow* window;
@property (strong) GlassMetalView* metalView;
@property (strong) CADisplayLink* displayLink;
@property (nonatomic) lg::PlatformApp* app;
@end

@implementation LiquidGlassHostDelegate {
    lg::MetalRenderer _renderer;
    lg::DrawList _drawList;
    std::chrono::steady_clock::time_point _lastTime;
}

- (void)applicationDidFinishLaunching:(NSNotification*)note {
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
    self.window.hasShadow = wc.hasShadow ? YES : NO;
    self.window.titlebarAppearsTransparent = YES;
    self.window.titleVisibility = NSWindowTitleHidden;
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
    self.metalView.drawList = &_drawList;
    self.window.contentView = self.metalView;
    self.window.glassView = self.metalView;

    CGFloat scale = self.window.backingScaleFactor > 0 ? self.window.backingScaleFactor : 2.0;
    if (!_renderer.init((__bridge void*)self.metalView.layer, (float)scale)) {
        fprintf(stderr, "MetalRenderer init failed!\n");
        [NSApp terminate:nil];
        return;
    }
    self.app->setViewport(wc.defaultWidth, wc.defaultHeight);
    __weak NSWindow* weakWin = self.window;
    self.app->setWindowActionCallback([weakWin](int action) {
        NSWindow* w = weakWin;
        if (!w) return;
        if (action == 0) [w close];
        else if (action == 1) [w miniaturize:nil];
        else if (action == 2) [w zoom:nil];
    });
    _renderer.resize((int)(wc.defaultWidth * scale), (int)(wc.defaultHeight * scale), (float)scale);

    _lastTime = std::chrono::steady_clock::now();
    [self.window center];
    [self.window makeKeyAndOrderFront:nil];
    [NSApp activateIgnoringOtherApps:YES];

    self.displayLink = [self.metalView displayLinkWithTarget:self selector:@selector(onDisplayLink:)];
    self.displayLink.preferredFrameRateRange = CAFrameRateRangeMake(60.0f, 120.0f, 120.0f);
    [self.displayLink addToRunLoop:[NSRunLoop mainRunLoop] forMode:NSRunLoopCommonModes];
}

- (void)onDisplayLink:(CADisplayLink*)link {
    auto now = std::chrono::steady_clock::now();
    float dt = std::chrono::duration<float>(now - _lastTime).count();
    _lastTime = now;
    self.app->tick(dt);
    self.app->buildDrawList(_drawList, _renderer);
    _renderer.render(_drawList);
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
        LiquidGlassHostDelegate* delegate = [[LiquidGlassHostDelegate alloc] init];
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
