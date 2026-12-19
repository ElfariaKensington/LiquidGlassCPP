#ifdef NDEBUG
#undef NDEBUG
#endif
#include "selection.hpp"
#include <cassert>
#include <string>

using namespace lg;

int main() {
    Selection<std::string> single(false, false);
    int changes = 0, moves = 0;
    single.onChange = [&](auto ids) {
        assert(ids == single.selected());
        ++changes;
    };
    single.onFocusChange = [&](auto id) {
        assert(id == single.focused());
        ++moves;
    };
    auto enabled = [](const auto& id) { return id != "b"; };
    assert(!single.next() && !single.previous());
    assert(single.setItems({"a", "b", "c"}, enabled));
    assert(single.contains("a") && single.focused() == "a");
    assert(!single.clear() && !single.select("a", {.toggle=true}));
    assert(!single.select("b") && !single.focus("b"));
    assert(!single.selectAll() && !single.setSelection({"a","c"}));
    assert(single.next() && single.contains("c") && !single.next());
    assert(single.setItems({"c", "b", "d", "a"}, enabled));
    assert(single.indexOf("c") == 0 && changes == 2 && moves == 2);
    assert(!single.setItems({"a", "a"}) && single.items().size() == 4);
    assert(single.previous({}, true) && single.contains("a"));
    assert(single.setItems({"c", "b", "d"}, enabled));
    assert(single.focused() == "d" && single.contains("d"));
    assert(single.setItems({"b"}, enabled));
    assert(single.count() == 0 && !single.focused() && !single.previous());
    assert(single.setItems({"a", "b", "c"}, enabled));
    assert(single.last() && single.next({}, true) && single.contains("a"));

    Selection<int> multi(true);
    auto odd = [](int id) { return id % 2; };
    multi.setItems({1,2,3,4,5,6,7,9}, odd);
    assert(multi.count() == 0 && !multi.focused());
    assert(multi.focus(5) && multi.count() == 0);
    assert(multi.previous({.extend=true}) && multi.anchor() == 5);
    assert((multi.selected() == std::vector<int>{3,5}));
    assert(multi.next({.extend=true}) && multi.count() == 1);
    assert(multi.select(9, {.toggle=true}));
    assert(multi.select(7, {.toggle=true,.extend=true}));
    assert((multi.selected() == std::vector<int>{5,7,9}));
    assert(!multi.setSelection({1,2}) && multi.count() == 3);
    multi.setItems({9,1,5,7,2}, odd);
    assert(multi.focused() == 7 && multi.anchor() == 9);
    assert((multi.selected() == std::vector<int>{9,5,7}));
    assert(multi.select(1, {.extend=true}));
    assert((multi.selected() == std::vector<int>{9,1}));
    multi.setItems({9,1,5,7}, [](int id) { return id != 9; });
    assert(multi.anchor() == 1 && multi.count() == 1);
    assert(multi.selectAll() && multi.count() == 3);
    assert(multi.clear() && multi.count() == 0);
    assert(multi.setSelection({5,7}) && multi.focused() == 7);
    assert(multi.select(7, {.toggle=true}) && !multi.contains(7));
}
