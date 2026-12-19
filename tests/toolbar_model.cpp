#ifdef NDEBUG
#undef NDEBUG
#endif
#include "elements.hpp"
#include <cassert>

using namespace lg;

int main() {
    ToolbarModel bar;
    Rect wide{10, 0, 240, 50};
    assert(bar.items().empty() && bar.layout(wide).visibleItems.empty());
    bar.config.rightInset = 0;
    bar.config.itemGap = 4;
    int changes = 0, added = 0, removed = 0, actions = 0;
    bar.onInsert = [&](auto id) { assert(bar.find(id)); ++added; };
    bar.onRemove = [&](auto id) { assert(!bar.find(id)); ++removed; };
    bar.onSelectionChange = [&](auto id) { assert(id == bar.selectedItemIdentifier()); ++changes; };
    auto make = [](std::string id) {
        ToolbarItem item;
        item.id = std::move(id);
        item.width = 40;
        return item;
    };
    auto a = make("a"), b = make("b"), c = make("c"), d = make("d");
    a.selectable = true;
    a.badge = "2";
    a.label = "First";
    b.visibilityPriority = 1;
    bool allowed = false;
    b.validation = [&] { return allowed; };
    b.action = [&] { ++actions; };
    c.movable = false;
    d.hidden = true;
    assert(bar.append(a) && bar.append(c) && bar.insert(b, 1) && bar.append(d));
    assert(!bar.append(b) && !bar.insert(make("x"), 8) && !bar.append({}));
    assert(added == 4 && !bar.perform("d") && !bar.move("c", 1));
    assert(bar.perform("a") && bar.select("a") && changes == 1);
    auto all = bar.layout(wide, 16);
    assert(all.visibleItems.size() == 3 && all.overflow.empty() && all.overflowFrame.w == 0);
    assert(all.find("a")->state.selected && !all.find("b")->state.enabled);
    assert(all.hit(all.find("a")->frame.center()) == "a");
    assert(!all.hit(all.find("b")->frame.center()) && !bar.perform("b"));
    allowed = true;
    bar.validateVisibleItems(all);
    assert(all.find("b")->state.enabled && bar.perform("b") && actions == 1);

    auto narrow = bar.layout({0,0,60,50}, 16);
    assert(narrow.visibleItems.size() == 1 && narrow.find("b")->frame.w == 40);
    assert(narrow.overflowFrame.x == 44 && narrow.overflowFrame.w == 16);
    assert((narrow.overflow == std::vector<std::string>{"a","c"}));
    assert(bar.move("a", 2) && bar.selectedItemIdentifier() == "a");
    assert((bar.itemIdentifiers() == std::vector<std::string>{"b","c","a","d"}));
    auto medium = bar.layout({0,0,84,50});
    assert(medium.find("b") && medium.find("c") && !medium.find("a"));
    b.width = 100;
    b.autovalidates = false;
    assert(bar.replace(b));
    allowed = false;
    all = bar.layout(wide);
    assert(all.find("b")->state.enabled);
    bar.validateVisibleItems(all);
    assert(!all.find("b")->state.enabled && !bar.perform("b"));
    medium = bar.layout({0,0,84,50});
    assert(!medium.find("b") && medium.find("c") && medium.find("a"));
    a.action = [&] { bar.remove("a"); };
    assert(bar.replace(a) && bar.perform("a"));
    assert(!bar.selectedItemIdentifier() && changes == 2 && removed == 1);
    assert(!bar.remove("a") && !bar.removeAt(6));
    bar.config.visible = false;
    assert(bar.layout(wide).visibleItems.empty() && !bar.perform("b"));
}
