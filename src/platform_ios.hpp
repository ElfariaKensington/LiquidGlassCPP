#pragma once
// Objective-C++ embedding. For a standalone C++ app use runPlatformApp from
// platform.hpp and the scene manifest in examples/ios/Info.plist.
#if defined(__APPLE__) && defined(__OBJC__) && defined(__cplusplus)
#import <TargetConditionals.h>
#if TARGET_OS_IOS
#import <UIKit/UIKit.h>
#include "platform.hpp"

namespace lg::ios {
// Create and mount on the main thread. The view owns the application and its
// Metal layer. Use a distinct PlatformApp instance per view.
UIView* _Nullable makeView(std::shared_ptr<PlatformApp> app);
}
#endif
#endif
