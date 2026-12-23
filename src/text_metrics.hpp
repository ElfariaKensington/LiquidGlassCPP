#pragma once
#include "renderer.hpp"
#include <algorithm>
#include <array>
#include <string_view>

namespace lg::detail {

// Keep scalar measurements and fitted labels separate from the GPU atlas.
// Entries own their text, but hits can compare the caller's bytes in place.
class TextMetricsCache {
    static constexpr size_t fitLimit = 256;
    static constexpr size_t ways = 4;

    // Four candidates per hash bucket bound both lookup and eviction work.
    // A long stream of changing titles leaves frequently used labels intact.
    template<class Value, size_t Buckets>
    struct Table {
        struct Entry {
            uint64_t used = 0;
            float width, sizePt;
            FontWeight weight;
            std::string text;
            Value value;
        };
        std::vector<std::array<Entry, ways>> rows;
        uint64_t hits = 0, misses = 0, generation = 0;
        size_t count = 0;

        void clear() {
            rows.clear();
            count = 0;
            ++generation;
        }

        template<class Compute>
        Value get(std::string_view text, float width, float sizePt, FontWeight weight, Compute compute) {
            if (rows.empty()) rows.resize(Buckets);
            size_t hash = std::hash<std::string_view>{}(text);
            hash ^= std::hash<float>{}(sizePt) * 31 + size_t(weight);
            hash ^= std::hash<float>{}(width);
            auto& row = rows[hash % Buckets];
            auto* oldest = &row.front();
            for (auto& entry : row) {
                if (entry.used && entry.width == width && entry.sizePt == sizePt &&
                    entry.weight == weight && entry.text == text) {
                    ++hits;
                    entry.used = hits + misses;
                    return entry.value;
                }
                if (entry.used < oldest->used) oldest = &entry;
            }
            ++misses;
            // A native width probe can roll over the atlas, clearing both
            // tables in the middle of a fit. Never write into the old row.
            const uint64_t before = generation;
            Value value = compute();
            if (before == generation) {
                if (!oldest->used) ++count;
                *oldest = {hits + misses, width, sizePt, weight, std::string(text), value};
            }
            return value;
        }
    };

    Table<float, 257> widths_;
    Table<std::string, 67> fits_;

public:
    static constexpr size_t maxWidthBytes = 512;
    static constexpr size_t widthCapacity = 257 * ways;
    static constexpr size_t fitCapacity = 67 * ways;

    void clear() {
        widths_.clear();
        fits_.clear();
    }

    TextMetricsStats stats() const {
        return {widths_.hits, widths_.misses, fits_.hits, fits_.misses, widths_.count, fits_.count};
    }

    template<class Compute>
    float measure(const std::string& text, float sizePt, FontWeight weight, Compute compute) {
        if (text.empty()) return 0;
        if (text.size() > maxWidthBytes) {
            ++widths_.misses;
            return compute();
        }
        return widths_.get(text, 0, sizePt, weight, compute);
    }

    template<class Measure>
    std::string fit(const std::string& text, float width, float sizePt, FontWeight weight, Measure measure) {
        if (width < sizePt) return {};
        // The search never reads past byte 255, even for a much longer
        // title. Keep the last byte for the UTF-8 continuation check.
        const auto key = std::string_view(text).substr(0, fitLimit);
        return fits_.get(key, width, sizePt, weight, [&] {
            if (text.size() < fitLimit && measure(text) <= width) return text;
            auto prefix = [&](size_t n) {
                while (n && n < text.size() && (text[n] & 0xc0) == 0x80) --n;
                while (n && text[n - 1] == ' ') --n;
                return text.substr(0, n) + "…";
            };
            size_t lo = 0, hi = key.size();
            while (lo + 1 < hi) {
                const size_t mid = (lo + hi) / 2;
                if (measure(prefix(mid)) <= width) lo = mid;
                else hi = mid;
            }
            return prefix(lo);
        });
    }
};

} // namespace lg::detail
