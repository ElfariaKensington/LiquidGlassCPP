# Test touch, layout and appearance

> **Branch:** `ios` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/testing) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Test portable interactions on desktop and platform behavior on the target device.

## Run portable tests
~~~sh
cmake -S . -B check-ios -DCMAKE_BUILD_TYPE=Release -DLG_BUILD_TESTS=ON -DLG_BUILD_STARTER=ON -DLG_BUILD_IOS_EXAMPLE=ON
cmake --build check-ios --config Release --parallel 4
ctest --test-dir check-ios -C Release --output-on-failure
./check-ios/GlassPhone --capture ./phone-captures
./check-ios/GlassControls --capture ./control-captures
~~~

## Gesture checklist
| Test | Expected result |
| --- | --- |
| Tap a button | One activation |
| Drag off a button and release | No accidental activation |
| Cancel a slider drag | The original value returns |
| Move a page indicator | One selection, followed by a smooth capsule exit |
| Present a modal | Covered actions remain inactive |
| Enable reduced motion | Final state stays correct without a long transition |

## Verify on the device
Check safe areas, text entry, accessibility and rotation. Desktop PNG captures represent the portable renderer in SDR. They cannot verify UIKit layout or physical HDR brightness.
