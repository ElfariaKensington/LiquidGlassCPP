# Tabs & toolbars

> **Branch:** `main` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/tabs) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

A document tab handles its own close and reload actions. A toolbar groups commands that operate on the current document.

## One tab
~~~cpp
lg::Tab document;
document.frame = {12, 8, 210, 36};
document.addItem({0, [](const lg::ElementContext& c, lg::DrawList& out, lg::Rect slot) {
    lg::drawTabLabel(c, out, "Notes", slot.x, slot.center().y, slot.x, slot.right(), true);
}});
bool closeRequested = false;
document.onClose = [&] { closeRequested = true; };
document.showMoreOptions = true;
document.contextMenu.addItem("Duplicate", 42);
~~~

A zero-width item shares remaining space. Positive widths reserve slots. Finish routing a close event before removing the tab.

## Choose a toolbar
- [ToolbarModel](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/api-toolbarmodel) manages identity and ordering. Keep stable item IDs.
- [PreferenceToolbar](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/api-preferencetoolbar) provides a preferences strip. Supply accessible names alongside icons.
- [TabDrag](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/api-tabdrag) and [TabTransition](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/api-tabtransition) help with custom document strips.

Resize the window until items overflow. Verify their actions and enabled state in the smaller layout.
