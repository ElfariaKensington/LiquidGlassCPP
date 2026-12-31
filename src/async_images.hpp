#pragma once
#include "image.hpp"
#include <condition_variable>
#include <functional>
#include <list>
#include <mutex>
#if defined(__EMSCRIPTEN__)
#include <emscripten.h>
#else
#include <thread>
#endif
#include <unordered_map>

namespace lg {

// The budget covers retained decoded RGBA pixels. Decoding one file and Images
// retained by the caller can use additional memory. Treat shared pixels as
// immutable. Keep a copy while visible, especially for a large scrolling view.
class AsyncImages {
    using Path = std::filesystem::path;
    using Paths = std::list<Path>;
    using Wake = std::function<void()>;

public:
    struct Stats {
        size_t bytes = 0, entries = 0, pending = 0, failed = 0;
        uint64_t hits = 0, misses = 0, coalesced = 0, evictions = 0;
        uint64_t loads = 0, failures = 0, oversized = 0, dropped = 0;
    };

    explicit AsyncImages(size_t byteBudget = 32u * 1024 * 1024)
        : state_(std::make_shared<State>(byteBudget)) {}
    AsyncImages(const AsyncImages&) = delete;
    AsyncImages& operator=(const AsyncImages&) = delete;

    ~AsyncImages() {
#if !defined(__EMSCRIPTEN__)
        if (!worker_.joinable()) return;
#endif
        {
            std::lock_guard lock(state_->mutex);
            state_->stopping = true;
        }
#if !defined(__EMSCRIPTEN__)
        state_->changed.notify_one();
        // A wake callback can release the final owner. The worker still owns
        // State and will exit on its next iteration in that case.
        if (worker_.get_id() == std::this_thread::get_id()) worker_.detach();
        else worker_.join();
#endif
    }

    // Use the same call to preload or draw. No path probing or file I/O here.
    // Pending, missing, over-budget and queue-limited requests return empty.
    Image request(const Path& path) { return lookup(path, false); }

    // Missing, corrupt and oversized files are remembered until retry, clear
    // or displacement from the bounded failure history.
    Image retry(const Path& path) { return lookup(path, true); }

    // Called on the worker outside the lock. Post an event to the UI thread.
    // An already dispatched callback may finish after setWake({}) or clear().
    void setWake(Wake wake) {
        auto next = wake ? std::make_shared<Wake>(std::move(wake)) : nullptr;
        std::lock_guard lock(state_->mutex);
        state_->wake.swap(next);
    }

    Stats stats() const {
        std::lock_guard lock(state_->mutex);
        return state_->stats;
    }

    // Forget results and cancel queued work. A decode in flight may finish,
    // but cannot repopulate the cache. Cumulative counters survive clear().
    void clear() {
        auto& s = *state_;
        std::lock_guard lock(s.mutex);
        ++s.generation;
        s.items.clear();
        s.queue.clear();
        s.ready.clear();
        s.evicted.clear();
        s.failed.clear();
        s.stats.bytes = s.stats.entries = s.stats.pending = s.stats.failed = 0;
    }

private:
    static constexpr size_t maxPending = 64, maxFailed = 128, maxEntries = 512;
    enum class Status { Pending, Ready, Evicted, Failed };
    struct Item {
        Status status = Status::Pending;
        Paths::iterator position;
        Image image;
        std::weak_ptr<detail::ImageData> previous;
        uint64_t used = 0;
        size_t bytes = 0;
    };

    struct State {
        explicit State(size_t budget) : budget(budget) {}
        const size_t budget;
        std::mutex mutex;
        std::condition_variable changed;
        std::shared_ptr<Wake> wake;
        bool stopping = false;
        uint64_t generation = 0, clock = 0;
        Stats stats;
        std::unordered_map<Path, Item> items;
        Paths queue, ready, evicted, failed;

        void trim(Paths& paths, size_t limit) {
            if (paths.size() <= limit) return;
            items.erase(paths.back());
            paths.pop_back();
        }

        void release(Paths& source, Item& item) {
            item.previous = item.image.data_;
            item.image = {};
            item.status = Status::Evicted;
            evicted.splice(evicted.begin(), source, item.position);
            trim(evicted, maxEntries);
        }

        bool complete(Paths& job, Image image) {
            auto& item = items.at(job.front());
            --stats.pending;
            ++stats.loads;
            item.bytes = size_t(image.width()) * image.height() * 4u;
            if (!image || item.bytes > budget) {
                ++stats.failures;
                if (image) ++stats.oversized;
                item.status = Status::Failed;
                failed.splice(failed.begin(), job, item.position);
                // Beyond the failure limit, rotating through missing files
                // must not keep scheduling redraws of the same placeholders.
                const bool notify = failed.size() <= maxFailed;
                trim(failed, maxFailed);
                stats.failed = failed.size();
                return notify;
            }

            // Use request order, not completion order. If more images are
            // visible than fit, an older request cannot continuously knock
            // out a newer visible image and trigger another redraw.
            auto pos = ready.begin();
            size_t available = budget;
            for (; pos != ready.end(); ++pos) {
                const auto& resident = items.at(*pos);
                if (resident.used < item.used) break;
                available -= resident.bytes;
            }
            if (item.bytes > available || (ready.size() == maxEntries && pos == ready.end())) {
                ++stats.dropped;
                release(job, item);
                return false;
            }
            ready.splice(pos, job, item.position);
            item.status = Status::Ready;
            item.image = std::move(image);
            while (stats.bytes > budget - item.bytes || ready.size() > maxEntries) {
                auto& old = items.at(ready.back());
                stats.bytes -= old.bytes;
                release(ready, old);
                ++stats.evictions;
            }
            stats.bytes += item.bytes;
            stats.entries = ready.size();
            return item.status == Status::Ready;
        }

        void run() {
            for (;;) {
                Paths job;
                uint64_t started;
                {
                    std::unique_lock lock(mutex);
#if defined(__EMSCRIPTEN__)
                    if (queue.empty()) return;
#else
                    changed.wait(lock, [&] { return stopping || !queue.empty(); });
#endif
                    if (stopping) return;
                    started = generation;
                    job.splice(job.begin(), queue, queue.begin());
                }
                Image image;
                try { image = loadImageFile(job.front()); }
                catch (...) { /* Handle a decoder exception like invalid input. */ }

                std::shared_ptr<Wake> notify;
                {
                    std::lock_guard lock(mutex);
                    if (stopping) return;
                    if (started != generation) continue;
                    if (complete(job, std::move(image))) notify = wake;
                }
                if (notify) {
                    try { (*notify)(); }
                    catch (...) { /* A failed host notification must not kill the worker. */ }
                }
#if defined(__EMSCRIPTEN__)
                return; // Yield between decodes so input and painting can run.
#endif
            }
        }
    };

    std::shared_ptr<State> state_;
#if !defined(__EMSCRIPTEN__)
    std::thread worker_;
#endif

    Image lookup(const Path& path, bool retryFailed) {
        if (path.empty()) return {};
        auto& s = *state_;
        std::lock_guard lock(s.mutex);
        if (s.stopping) return {};
        auto found = s.items.find(path);
        if (found != s.items.end()) {
            auto& item = found->second;
            item.used = ++s.clock;
            if (item.status == Status::Ready) {
                s.ready.splice(s.ready.begin(), s.ready, item.position);
                ++s.stats.hits;
                return item.image;
            }
            if (item.status == Status::Pending) {
                ++s.stats.coalesced;
                return {};
            }
            if (item.status == Status::Failed && !retryFailed) {
                s.failed.splice(s.failed.begin(), s.failed, item.position);
                return {};
            }
            if (item.status == Status::Evicted) {
                Image held;
                held.data_ = item.previous.lock();
                if (held) {
                    s.evicted.splice(s.evicted.begin(), s.evicted, item.position);
                    ++s.stats.hits;
                    return held;
                }
            }
        }
        if (s.stats.pending >= maxPending) {
            ++s.stats.dropped;
            return {};
        }
#if !defined(__EMSCRIPTEN__)
        if (!worker_.joinable()) worker_ = std::thread([s = state_] { s->run(); });
#endif
        if (found != s.items.end()) {
            auto& item = found->second;
            auto& history = item.status == Status::Failed ? s.failed : s.evicted;
            s.queue.splice(s.queue.end(), history, item.position);
            s.stats.failed = s.failed.size();
            item.status = Status::Pending;
        } else {
            auto& item = s.items[path];
            item.position = s.queue.insert(s.queue.end(), path);
            item.used = ++s.clock;
        }
        ++s.stats.pending;
        ++s.stats.misses;
#if defined(__EMSCRIPTEN__)
        // One callback per queued job. No pthreads or cross-origin isolation
        // required. The cache may be cleared or destroyed before dispatch.
        using Owner = std::shared_ptr<State>;
        emscripten_async_call([](void* arg) {
            std::unique_ptr<Owner> owner(static_cast<Owner*>(arg));
            (*owner)->run();
        }, new Owner(state_), 0);
#else
        s.changed.notify_one();
#endif
        return {};
    }
};

} // namespace lg
