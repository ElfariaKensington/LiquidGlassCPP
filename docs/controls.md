# HTML component catalog

> **Branch:** `web` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/controls) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

The web branch registers 28 control types and one surface. Pick a control for a live example, its event contract and a complete HTML file.

## Match a task
| HTML tag | Purpose |
| --- | --- |
| [`lg-surface`](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-surface) | Share one canvas between controls. |
| [`lg-button`](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-button) | Trigger an action with a label or symbol. |
| [`lg-glass`](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-glass) | Give a decorative area contact feedback. |
| [`lg-switch`](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-switch) | Enable or disable one setting. |
| [`lg-slider`](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-slider) | Adjust a continuous or stepped value. |
| [`lg-segmented`](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-segmented) | Switch between related views in place. |
| [`lg-pages`](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-pages) | Show position in a sequence of pages. |
| [`lg-checkbox`](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-checkbox) | Let a user pick any number of independent options. |
| [`lg-radio`](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-radio) | Choose one option in a group. |
| [`lg-progress`](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-progress) | Display completion of background work. |
| [`lg-field`](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-field) | Edit a short string. |
| [`lg-search`](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-search) | Filter results and handle Return. |
| [`lg-textarea`](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-textarea) | Collect text across multiple lines. |
| [`lg-date`](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-date) | Edit a calendar date using segments. |
| [`lg-time`](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-time) | Edit hours and minutes. |
| [`lg-push`](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-push) | Run a desktop-style command. |
| [`lg-popup`](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-popup) | Choose a value from a compact desktop list. |
| [`lg-menu`](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-menu) | Show commands from a compact mobile trigger. |
| [`lg-tabs`](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-tabs) | Navigate between top-level sections. |
| [`lg-toolbar`](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-toolbar) | Place related actions in a row. |
| [`lg-sidebar`](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-sidebar) | Show a vertical section selector. |
| [`lg-navigation`](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-navigation) | Pair a title with navigation and actions. |
| [`lg-table`](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-table) | Display rows with aligned columns. |
| [`lg-outline`](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-outline) | Browse grouped rows. |
| [`lg-sheet`](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-sheet) | Present supporting information in a sheet. |
| [`lg-popover`](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-popover) | Attach brief information to another control. |
| [`lg-cover`](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-cover) | Present the backdrop across the entire surface. |
| [`lg-alert`](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-alert) | Ask for a decision before discarding changes. |
| [`lg-confirm`](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-confirm) | Confirm a specific action. |

## Shared rules
- Put each control directly inside [lg-surface](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-surface). Use CSS on the surface for layout.
- Give an icon-only action an `aria-label`. Treat Boolean attributes as presence flags.
- Use [events](./events.md) for changes. Native HTML form submission does not automatically collect these controls.
- The underlying C++ API is larger than the registered HTML tag set. Use [the C++ index](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/api) to explore it.
