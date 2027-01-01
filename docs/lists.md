# Scroll, filter and select rows

> **Branch:** `main` · [Docs Index](README.md) · [Interactive Docs](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/lists) · [Live Web Demo](https://elfariakensington.github.io/LiquidGlassCPP/)

Keep row identity independent of visible order. Sorting a list should leave the same record selected.

## Show rows
~~~cpp
lg::TableView table;
table.frame = {20, 68, 440, 280};
table.setColumns({{"name", "Title", 260}, {"kind", "Type", 150}});
table.setRows({{"r1", {"Field notes", "Text"}},
               {"r2", {"Map", "Image"}}});
~~~

`TableView` reuses [OutlineView](https://elfariakensington.github.io/LiquidGlassCPP/docs/#main/api-outlineview) selection behavior. For trees supply `OutlineNode` roots and expand selected groups. Call `scrollRowIntoView` after programmatic selection.

## Scroll content
~~~cpp
lg::ScrollView scroll;
scroll.frame = {20, 70, 400, 250};
scroll.contentSize = {400, 1500};
scroll.vertical = true;
scroll.showsIndicators = true;
~~~

Draw relative to the translated content rectangle. Clip drawing and hit testing to the viewport. Reuse visible row slots and hide extras. Run sorting and filtering when data or the query changes.
