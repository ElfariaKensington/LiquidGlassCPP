# Embed a C++ screen in UIKit

> **Branch:** `ios` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/uikit) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Use this path when the surrounding screen already belongs to UIKit. Compile the bridge in a `.mm` file with ARC.

## Mount the view
~~~objective-c++
#import <UIKit/UIKit.h>
#include "glass_app.hpp"
#include "platform_ios.hpp"

UIView *MakeReaderView() {
    auto app = std::make_shared<lg::GlassApp>();
    auto& action = app->add<lg::ios::Button>({24, 88, 164, 52});
    action.configuration.title = "Continue";
    return lg::ios::makeView(app);
}
~~~

Create and mount the view on the main thread. Check for `nil`. Add it to the parent hierarchy and constrain its size. Each view owns its own application instance. Avoid capturing the shared pointer inside one of its own long-lived callbacks.

## Add a native action
~~~objective-c++
#include "ios_native.hpp"

UIButton *MakeAction() {
    auto c = lg::ios::ButtonConfiguration::prominentClearGlass();
    c.title = "Continue";
    return lg::ios::native::button(c, [] { NSLog(@"Continue"); });
}
~~~

Use the `LiquidGlassMetal` package product for the iOS host and Metal resources where appropriate. The optional adapters in `ios_native.hpp` target iOS UIKit and exclude Mac Catalyst.

## Ownership
A conversion creates a native snapshot. Hold the result and update it through UIKit or reapply configuration. The host owns delegates, navigation, constraints and lifecycle. See the [adapter list](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/native) to choose an overload.
