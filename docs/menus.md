# Menus & pop-up buttons

> **Branch:** `main` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/menus) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Use a pop-up to display the current value and a context menu for commands.

## Store a choice by ID
~~~cpp
lg::PopUpButton quality;
quality.frame = {32, 74, 192, 36};
quality.addItem("Draft", 10);
quality.addItem("Standard", 20);
quality.addItem("High quality", 30);
quality.setValue(20);
int selected = quality.value();
quality.onChange = [&](int id) { selected = id; };
~~~

Positive IDs stay meaningful after reordering. Zero represents the placeholder. `onCommit` can report a repeated selection. The HTML [lg-popup](https://elfariakensington.github.io/LiquidGlassCPP/docs/#web/lg-popup) uses a zero-based index.

## Open a menu
~~~cpp
lg::ContextMenu menu;
menu.addItem("Open", 10).symbol = "sf:doc";
menu.addSeparator();
menu.addSubmenu("Move").addItem("Archive", 20);
menu.open({120, 80}, 960, 640);
~~~

Configure items before opening. Pass the anchor and viewport in points. Route input to the open menu first, advance its animation and draw above the content. `close()` dismisses it. `clear()` removes items.
