#include "elements.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>

using namespace lg;

static InputEvent makeKey(uint32_t code, char ch = 0, bool shift = false, bool cmd = false) {
    InputEvent e{};
    e.type = InputEvent::KeyDown;
    e.keyCode = code;
    e.ch = ch;
    e.shift = shift;
    e.cmd = cmd;
    return e;
}

struct DummyApp : PlatformApp {
    WindowConfig cfg;
    const WindowConfig& windowConfig() const override { return cfg; }
    void setViewport(float, float) override {}
    void setWindowActionCallback(std::function<void(int)>) override {}
    bool isEmptyTitlebar(float, float) const override { return false; }
    void onInput(const InputEvent&) override {}
    void tick(float) override {}
    void buildDrawList(DrawList&, Renderer&) override {}
};

int main() {
    // 1. Hierarchical OutlineView (HistoryPageView pattern: headers, groups, resizable columns, multi-select)
    OutlineView outline;
    outline.frame = {0, 0, 600, 240};
    outline.config.showHeader = true;
    outline.config.headerHeight = 26;
    outline.config.rowHeight = 24;
    outline.config.alternatingRowBackgrounds = true;
    outline.config.allowsMultipleSelection = true;
    outline.config.allowsColumnResizing = true;
    outline.config.allowsColumnReordering = true;
    outline.setColumns({
        {"website", "Website", 320, 120, 480, true, false},
        {"address", "Address", 280, 100, 0, true, false},
    });

    auto makeHistoryRoots = [] {
        OutlineNode today;
        today.id = "day-today";
        today.cells = {"Last Visited Today", ""};
        today.isGroup = true;
        today.initiallyExpanded = true;
        today.children = {
            {"h1", {"Example Docs", "https://example.com/docs"}, 24, true, false, false, {}},
            {"h2", {"News Home", "https://news.example.org"}, 24, true, false, false, {}},
            {"h3", {"Code Repo", "https://code.example.net"}, 24, true, false, false, {}},
        };
        OutlineNode yesterday;
        yesterday.id = "day-yesterday";
        yesterday.cells = {"Yesterday", ""};
        yesterday.isGroup = true;
        yesterday.initiallyExpanded = false;
        yesterday.children = {
            {"h4", {"Archive", "https://archive.example.com"}, 24, true, false, false, {}},
        };
        return std::vector<OutlineNode>{today, yesterday};
    };

    outline.setRoots(makeHistoryRoots());
    // Today expanded (1 + 3) + Yesterday collapsed (1) = 5 visible rows
    assert(outline.visibleRows().size() == 5);
    assert(outline.isExpanded("day-today") && !outline.isExpanded("day-yesterday"));

    // Select h1 by click, then Shift-click h3 for range selection
    InputEvent click{};
    click.type = InputEvent::MouseDown;
    click.x = 80;
    click.y = 26 + 24 + 12; // row index 1 = h1
    assert(outline.input(click));
    assert(outline.selectedRowIds() == std::vector<std::string>{"h1"});

    InputEvent shiftClick = click;
    shiftClick.shift = true;
    shiftClick.y = 26 + 24 * 3 + 12; // row index 3 = h3
    assert(outline.input(shiftClick));
    assert(outline.selectedRowIds() == (std::vector<std::string>{"h1", "h2", "h3"}));

    // Reload preserves both expansion AND selection by stable ID!
    outline.setRoots(makeHistoryRoots());
    assert(outline.visibleRows().size() == 5);
    assert(outline.selectedRowIds() == (std::vector<std::string>{"h1", "h2", "h3"}));

    // Keyboard activation (Return) and deletion (Backspace)
    std::vector<std::string> activated, deleted;
    outline.onActivate = [&](const std::vector<std::string>& ids) { activated = ids; };
    outline.onDelete = [&](const std::vector<std::string>& ids) { deleted = ids; };
    assert(outline.input(makeKey(KeyCode::Return)));
    assert(activated == (std::vector<std::string>{"h1", "h2", "h3"}));
    assert(outline.input(makeKey(KeyCode::Backspace)));
    assert(deleted == (std::vector<std::string>{"h1", "h2", "h3"}));

    // Keyboard Down -> Yesterday -> Right expands -> Left collapses
    assert(outline.input(makeKey(KeyCode::DownArrow)));
    assert(outline.selectedRowIds() == std::vector<std::string>{"day-yesterday"});
    assert(outline.input(makeKey(KeyCode::RightArrow)));
    assert(outline.isExpanded("day-yesterday") && outline.visibleRows().size() == 6);
    assert(outline.input(makeKey(KeyCode::LeftArrow)));
    assert(!outline.isExpanded("day-yesterday") && outline.visibleRows().size() == 5);

    // Context menu right-click selects row and invokes callback
    std::string ctxRow;
    outline.onContextMenu = [&](const std::string& id, Vec2) { ctxRow = id; };
    InputEvent ctxEv{};
    ctxEv.type = InputEvent::ContextMenu;
    ctxEv.x = 120;
    ctxEv.y = 26 + 24 * 2 + 12; // row index 2 = h2
    assert(outline.input(ctxEv));
    assert(ctxRow == "h2");

    // Column divider drag resize (clamped to minWidth=120, maxWidth=480)
    InputEvent colDown{};
    colDown.type = InputEvent::MouseDown;
    colDown.x = 320; // divider between col 0 and col 1
    colDown.y = 12;
    assert(outline.input(colDown));
    InputEvent colMove{};
    colMove.type = InputEvent::MouseMove;
    colMove.x = 400;
    colMove.y = 12;
    assert(outline.input(colMove));
    InputEvent colUp{};
    colUp.type = InputEvent::MouseUp;
    colUp.x = 400;
    colUp.y = 12;
    assert(outline.input(colUp));
    assert(std::fabs(outline.columns()[0].width - 400.0f) < 0.5f);

    // Column reorder drag (col 0 -> col 1)
    size_t reorderedFrom = 99, reorderedTo = 99;
    outline.onColumnReorder = [&](size_t f, size_t t) { reorderedFrom = f; reorderedTo = t; };
    InputEvent dragDown{};
    dragDown.type = InputEvent::MouseDown;
    dragDown.x = 100;
    dragDown.y = 12;
    assert(outline.input(dragDown));
    InputEvent dragMove{};
    dragMove.type = InputEvent::MouseMove;
    dragMove.x = 560;
    dragMove.y = 12;
    assert(outline.input(dragMove));
    InputEvent dragUp{};
    dragUp.type = InputEvent::MouseUp;
    dragUp.x = 560;
    dragUp.y = 12;
    assert(outline.input(dragUp));
    assert(reorderedFrom == 0 && reorderedTo == 1 && outline.columns()[0].id == "address");

    // 2. Flat headerless TableView (WebsiteDataSheetController pattern)
    TableView table;
    table.frame = {0, 0, 480, 120};
    table.config.showHeader = false;
    table.config.rowHeight = 36;
    table.config.allowsMultipleSelection = true;
    table.setColumns({{"site", "", 480, 200, 0, false, true}});
    std::vector<TableRow> rows;
    for (int i = 0; i < 10; ++i) {
        rows.push_back({"site-" + std::to_string(i), {"site" + std::to_string(i) + ".example.com"}, 36, true});
    }
    table.setRows(rows);
    assert(table.visibleRows().size() == 10);

    // Scroll down and verify scrollOffsetY clamps within bounds
    InputEvent scroll{};
    scroll.type = InputEvent::Scroll;
    scroll.x = 100;
    scroll.y = 60;
    scroll.dy = -100;
    assert(table.input(scroll));
    assert(table.scrollOffsetY() > 0.0f);

    // Custom cell renderer + real headless Metal draw check
    int customCellsDrawn = 0;
    table.customCellRenderer = [&](const TableCellDrawContext& cell, const ElementContext& ctx, DrawList& dl, Renderer&) {
        ++customCellsDrawn;
        dl.texts.push_back({cell.text, cell.cellRect.x, cell.cellRect.y + 8, 13, FontWeight::Medium,
                            {1, 1, 1, 1}, 0, 1, {cell.cellRect.x, cell.cellRect.y, cell.cellRect.w, cell.cellRect.h}});
    };

    Renderer r;
    DrawList dl;
    ElementContext ctx;
    outline.draw(ctx, dl, r);
    assert(!dl.uiMainRects.empty() && !dl.texts.empty());

    dl.clear();
    table.draw(ctx, dl, r);
    assert(customCellsDrawn > 0 && customCellsDrawn <= 5); // Only visible scrolled rows drawn
    assert(dl.uiOverlayRects.empty() && !dl.uiMainRects.empty()); // Main-layer scrollbar stays in uiMainRects

    // Overlay mode (for sheets/popovers) targets uiOverlayRects and tier 2
    dl.clear();
    outline.overlay = true;
    outline.draw(ctx, dl, r);
    assert(dl.uiMainRects.empty() && !dl.uiOverlayRects.empty() && !dl.texts.empty());
    for (const auto& t : dl.texts) assert(t.tier == 2);
    return 0;
}
