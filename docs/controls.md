# Choose a control

> **Branch:** `main` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/controls) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Match the behavior to the right object. The desktop branch has five controls that GlassApp manages automatically and a larger set of independent components.

## Managed controls
| Goal | Create once |
| --- | --- |
| Run an action | `app.button(...)` or [GlassButton](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/api-glassbutton) |
| Respond to contact without an action | [InteractiveGlass](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/api-interactiveglass) |
| Toggle a preference | [Switch](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/api-switch) |
| Adjust a number | [Slider](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/api-slider) |
| Choose a label | [SegmentedControl](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/api-segmentedcontrol) |
| Paint cached artwork or text | `app.layer(...)` |

## Independent components
Keep these in your host and [route events](./host.md) yourself. Passing them to `GlassApp::add` on `main` causes a compile-time error.

| Goal | Start here |
| --- | --- |
| Edit text or filter results | [Text fields](./fields.md) |
| Show commands or a current choice | [Menus](./menus.md) |
| Navigate documents | [Tabs & toolbars](./tabs.md) |
| Browse a table or tree | [Lists](./lists.md) |
| Confirm an action | [Alerts & sheets](./dialogs.md) |
| Select a calendar value | [DatePicker](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/api-datepicker) |
| Draw a checkbox or radio | [Drawing functions](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/functions) |

Press **/** to find a member like `onCommit`. Types ending in `Config` contain appearance and behavior settings.
