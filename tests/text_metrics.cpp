#include "text_metrics.hpp"
#include <cassert>
#include <cmath>

using namespace lg;
using detail::TextMetricsCache;

static void widths() {
    TextMetricsCache cache, other;
    int probes = 0;
    auto measure = [&] { return float(++probes) + .375f; };
    auto regular = FontWeight::Regular;
    assert(cache.measure("", 13, regular, measure) == 0);
    std::string label = "Title";
    assert(cache.measure(label, 13, regular, measure) == 1.375f);
    label[0] = 't';
    assert(cache.measure(label, 13, regular, measure) == 2.375f);
    assert(cache.measure("Title", 13, regular, measure) == 1.375f);
    assert(cache.measure("Title", 13.01f, regular, measure) == 3.375f);
    assert(cache.measure("Title", 13, FontWeight::Bold, measure) == 4.375f);
    assert(other.measure("Title", 13, regular, measure) == 5.375f);
    auto stats = cache.stats();
    assert(stats.widthEntries == 4 && stats.widthHits == 1 && stats.widthMisses == 4);

    std::string large(TextMetricsCache::maxWidthBytes + 1, 'x');
    assert(cache.measure(large, 13, regular, measure) == 6.375f);
    assert(cache.measure(large, 13, regular, measure) == 7.375f);
    assert(cache.stats().widthEntries == 4);
}

static void fitting() {
    TextMetricsCache cache;
    // Five points per code point, including the ellipsis.
    auto measure = [&](const std::string& s) {
        return cache.measure(s, 13, FontWeight::Regular, [&] {
            float width = 0;
            for (unsigned char c : s) if ((c & 0xc0) != 0x80) width += 5;
            return width;
        });
    };
    auto fit = [&](const std::string& s, float width) {
        return cache.fit(s, width, 13, FontWeight::Regular, measure);
    };
    assert(fit("A", 12.99f).empty());
    assert(fit("", 13).empty());
    assert(cache.stats().widthMisses == 0);
    assert(fit("ABC", 15) == "ABC");
    assert(fit("ABC", std::nextafter(15.f, 0.f)) == "A…");
    assert(fit("AB    CD", 20) == "AB…");
    assert(fit("A🙂 BCD", 15) == "A🙂…");
    assert(fit("A🙂 BCD", 13) == "A…");
    assert(fit("   ABC", 13) == "…");

    const std::string title = "File with a long title";
    assert(fit(title, 25) == "File…");
    const auto before = cache.stats();
    for (int i = 0; i < 100; ++i) assert(fit(title, 25) == "File…");
    auto after = cache.stats();
    assert(after.fitHits == before.fitHits + 100 && after.fitMisses == before.fitMisses);
    assert(after.widthHits == before.widthHits && after.widthMisses == before.widthMisses);
    assert(cache.fit(title, 25, 14, FontWeight::Regular, [](const auto&) { return 1; }) == title);
    assert(cache.fit(title, 25, 13, FontWeight::Medium, [](const auto&) { return 1; }) == title);

    const std::string full(255, 'x');
    assert(fit(full, 2000) == full);
    assert(fit(full + "y", 2000) == full + "…");
    const auto hits = cache.stats().fitHits;
    assert(fit(full + "y" + std::string(100000, 'z'), 2000) == full + "…");
    assert(cache.stats().fitHits == hits + 1);
    const std::string nearLimit(253, 'x');
    assert(fit(nearLimit + "🙂", 2000) == nearLimit + "…");
}

static void invalidation() {
    TextMetricsCache cache;
    auto fit = [&](float advance, bool rollover = false) {
        return cache.fit("ABC", 13, 13, FontWeight::Regular, [&](const std::string& s) {
            return cache.measure(s, 13, FontWeight::Regular, [&] {
                if (rollover) cache.clear();
                return advance;
            });
        });
    };
    assert(fit(12) == "ABC");
    cache.clear();
    assert(cache.stats().widthEntries == 0 && cache.stats().fitEntries == 0);
    assert(fit(14) == "…");
    assert(cache.stats().fitMisses == 2);
    cache.clear();
    assert(fit(12, true) == "ABC");
    assert(cache.stats().widthEntries == 0 && cache.stats().fitEntries == 0);
    assert(fit(14) == "…");
}

static void capacity() {
    TextMetricsCache cache;
    for (size_t i = 0; i < TextMetricsCache::widthCapacity * 3; ++i) {
        std::string label = std::to_string(i);
        assert(cache.measure(label, 13, FontWeight::Regular, [&] { return float(i); }) == float(i));
        assert(cache.fit(label, 80, 13, FontWeight::Regular, [](const auto&) { return 12; }) == label);
    }
    assert(cache.stats().widthEntries <= TextMetricsCache::widthCapacity);
    assert(cache.stats().fitEntries <= TextMetricsCache::fitCapacity);
}

int main() {
    widths();
    fitting();
    invalidation();
    capacity();
}
