#include "async_images.hpp"
#include "png_writer.hpp"
#include <cassert>
#include <chrono>
#include <future>

using namespace lg;
using namespace std::chrono_literals;
namespace fs = std::filesystem;

struct Files {
    fs::path dir = "async-images-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    fs::path a = dir/"a.png", b = dir/"b.png", c = dir/"c.png";
    fs::path big = dir/"big.png", missing = dir/"missing.png";
    static constexpr uint8_t pixels[] = {255,0,0,255, 0,255,0,255};
    Files() {
        assert(fs::create_directory(dir));
        for (const auto& path : {a,b,c}) assert(writeRGBA8PNG(path.string(),1,1,pixels));
        assert(writeRGBA8PNG(big.string(),2,1,pixels));
    }
    ~Files() { fs::remove_all(dir); }
};

struct Events {
    std::mutex mutex;
    std::condition_variable changed;
    unsigned calls = 0;
    void signal() {
        std::lock_guard lock(mutex);
        ++calls;
        changed.notify_all();
    }
    void wait(unsigned count) {
        std::unique_lock lock(mutex);
        assert(changed.wait_for(lock, 5s, [&] { return calls >= count; }));
    }
};

static void drain(const AsyncImages& cache) {
    const auto limit = std::chrono::steady_clock::now() + 5s;
    while (cache.stats().pending) {
        assert(std::chrono::steady_clock::now() < limit);
        std::this_thread::yield();
    }
}

static void reuseAndEviction(const Files& files) {
    Events events;
    AsyncImages cache(8);
    const auto caller = std::this_thread::get_id();
    cache.setWake([&] {
        assert(std::this_thread::get_id() != caller);
        assert(cache.stats().bytes <= 8); // Callback can reenter the cache.
        events.signal();
    });
    assert(!cache.request({}) && cache.stats().misses == 0);
    assert(!cache.request(files.a));
    events.wait(1);
    assert(!cache.request(files.b));
    events.wait(2);
    auto held = cache.request(files.b);
    assert(held && held.pixels().size() == 4 && held.pixels()[0] == 255);
    const auto rev = cache.request(files.a).revision(); // Make B the LRU.
    assert(rev && !cache.request(files.c));
    events.wait(3);
    auto stats = cache.stats();
    assert(stats.bytes == 8 && stats.entries == 2 && stats.evictions == 1);
    assert(cache.request(files.a).revision() == rev);
    assert(cache.request(files.b).revision() == held.revision());
    assert(cache.stats().hits == 4 && cache.stats().loads == 3);
    held = {};
    assert(!cache.request(files.b)); // Released after eviction, reload on demand.
    events.wait(4);
    auto visible = cache.request(files.b);
    cache.clear();
    assert(visible && visible.pixels()[0] == 255 && cache.stats().bytes == 0);
    assert(!cache.request(files.b));
    events.wait(5);
    assert(cache.request(files.b).revision() != visible.revision());
}

static void failuresAndRetry(const Files& files) {
    Events events;
    AsyncImages cache(4);
    cache.setWake([&] { events.signal(); });
    assert(!cache.request(files.big));
    events.wait(1);
    assert(!cache.request(files.missing));
    events.wait(2);
    assert(writeRGBA8PNG(files.missing.string(),1,1,Files::pixels));
    for (int i = 0; i < 100; ++i) {
        assert(!cache.request(files.big));
        assert(!cache.request(files.missing));
    }
    auto stats = cache.stats();
    assert(stats.failures == 2 && stats.oversized == 1 && stats.bytes == 0);
    assert(stats.failed == 2 && stats.misses == 2 && stats.pending == 0);
    assert(!cache.retry(files.missing));
    events.wait(3);
    assert(cache.request(files.missing) && cache.stats().failed == 1);
    for (int i = 0; i < 160; ++i) {
        cache.request(files.dir/std::to_string(i));
        drain(cache);
    }
    assert(cache.stats().failed == 128);
}

static void queueAndClear(const Files& files) {
    std::promise<void> started, resume;
    auto gate = resume.get_future();
    Events events;
    AsyncImages cache;
    cache.setWake([&] {
        started.set_value();
        gate.wait(); // Hold the only worker at a known boundary between jobs.
    });
    cache.request(files.a);
    assert(started.get_future().wait_for(5s) == std::future_status::ready);
    cache.setWake([&] { events.signal(); });
    for (int i = 0; i < 100; ++i) assert(!cache.request(files.b));
    auto stats = cache.stats();
    assert(stats.pending == 1 && stats.coalesced == 99);
    for (int i = 0; i < 100; ++i) cache.request(files.dir/std::to_string(i));
    stats = cache.stats();
    assert(stats.pending == 64 && stats.dropped == 37);
    cache.clear();
    assert(cache.stats().pending == 0 && cache.stats().entries == 0);
    auto later = files.dir/"later.png";
    assert(!cache.request(later));
    assert(writeRGBA8PNG(later.string(),1,1,Files::pixels));
    resume.set_value();
    events.wait(1);
    assert(cache.request(later) && cache.stats().loads == 2);
}

static void overloadedView(const Files& files) {
    Events events;
    unsigned draws = 0;
    AsyncImages cache(4); // Three visible images, space for only one.
    cache.setWake([&] {
        assert(++draws <= 3);
        for (const auto& path : {files.a,files.b,files.c}) cache.request(path);
        events.signal();
    });
    cache.request(files.a);
    events.wait(3);
    drain(cache);
    auto stats = cache.stats();
    assert(stats.bytes == 4 && stats.entries == 1 && stats.dropped == 2);
    assert(stats.evictions == 2 && stats.loads == 5);
    cache.setWake([&] { events.signal(); });
    assert(!cache.request(files.a)); // Once visible alone it can enter immediately.
    events.wait(4);
    assert(cache.request(files.a));
}

static void mixedSizes(const Files& files) {
    Events events;
    AsyncImages cache(8);
    cache.setWake([&] {
        if (cache.stats().loads == 2) {
            cache.request(files.big);
            assert(cache.request(files.c));
        }
        events.signal();
    });
    cache.request(files.a);
    events.wait(1);
    cache.request(files.c);
    events.wait(2);
    drain(cache);
    // Keeping C rules out the larger image. A still fits and should survive.
    auto stats = cache.stats();
    assert(stats.dropped == 1 && stats.evictions == 0 && stats.bytes == 8);
    assert(cache.request(files.a) && cache.request(files.c));
}

static void releaseFromWake(const Files& files) {
    auto cache = std::make_unique<AsyncImages>();
    std::promise<void> armed;
    auto finished = std::make_shared<std::promise<void>>();
    auto done = finished->get_future();
    cache->setWake([&cache, gate = armed.get_future().share(), finished] {
        gate.wait();
        cache.reset(); // Never join the worker from its own callback.
        finished->set_value();
    });
    cache->request(files.a);
    armed.set_value();
    assert(done.wait_for(5s) == std::future_status::ready && !cache);
}

int main() {
    Files files;
    reuseAndEviction(files);
    failuresAndRetry(files);
    queueAndClear(files);
    releaseFromWake(files);
    overloadedView(files);
    mixedSizes(files);
}
