# Find a mobile component

> **Branch:** `ios` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/controls) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Use `lg::ios::` for the portable mobile family. Shared primitives such as `Rect`, `Vec4`, `AlertOptions` and `GlassApp` live in `lg::`.

## Pick by intent
| Task | Guide |
| --- | --- |
| A tappable symbol, title or menu | [Button](./buttons.md) |
| Touch feedback across a card | [GlassEffectView](./glass.md) |
| Merge neighboring shapes | [GlassEffectContainer](./groups.md) |
| A toggle, range or segmented choice | [Value controls](./values.md) |
| Move through a carousel | [PageControl](./pages.md) |
| Change sections on phone and tablet | [TabBar](./tabs.md) |
| Place commands at the top or bottom | [Navigation & toolbar](./bars.md) |
| Search and clear a query | [SearchBar](./search.md) |
| Present details without leaving a page | [Sheet & popover](./sheets.md) |
| Ask for a decision | [Alert & confirmation](./dialogs.md) |

## Follow inherited members
A mobile button inherits its action from `lg::GlassButton`. A switch inherits value callbacks. Open the type in the [API browser](https://elfariakensington.github.io/LiquidGlassCPP/docs/#ios/api) to find its declared and inherited members.

## Choose a host
Use the portable family for a shared C++ draw list. Use [UIKit](./uikit.md) for a real native view hierarchy and system-managed interactions. Available bridge functions are indexed separately.
