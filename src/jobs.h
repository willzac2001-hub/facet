// Facet - thread pool. parallelFor() for frame work, async() for background work.
#pragma once
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace facet {
class Jobs {
public:
    static Jobs& get() { static Jobs j; return j; }
    int workers() const { return int(threads_.size()); }

    void async(std::function<void()> fn) { push(std::move(fn), false); }

    // Splits [0,n) into `grain` sized blocks. The calling thread helps, so nesting is safe.
    template <class F> void parallelFor(int n, int grain, F&& fn) {
        if (n <= 0) return;
        int blocks = (n + grain - 1) / grain;
        if (blocks == 1 || threads_.empty()) { for (int i = 0; i < n; i++) fn(i); return; }
        struct State { std::atomic<int> next{0}, done{0}; };
        auto st = std::make_shared<State>();
        auto* f = &fn;
        auto run = [st, f, n, grain, blocks] {
            for (int b; (b = st->next.fetch_add(1)) < blocks;) {
                for (int i = b * grain, e = std::min(n, i + grain); i < e; i++) (*f)(i);
                st->done.fetch_add(1, std::memory_order_release);
            }
        };
        int helpers = std::min(blocks - 1, workers());
        for (int i = 0; i < helpers; i++) push(run, true);
        run();
        while (st->done.load(std::memory_order_acquire) < blocks) std::this_thread::yield();
    }

    ~Jobs() {
        { std::lock_guard l(m_); quit_ = true; queue_.clear(); }
        cv_.notify_all();
        for (auto& t : threads_) t.join();
    }

private:
    Jobs() {
        int n = std::max(1, int(std::thread::hardware_concurrency()) - 1);
        for (int i = 0; i < n; i++) threads_.emplace_back([this] {
            for (;;) {
                std::function<void()> job;
                {
                    std::unique_lock l(m_);
                    cv_.wait(l, [&] { return quit_ || !queue_.empty(); });
                    if (quit_) return;
                    job = std::move(queue_.front());
                    queue_.pop_front();
                }
                job();
            }
        });
    }
    void push(std::function<void()> fn, bool urgent) { // frame work jumps ahead of background work
        { std::lock_guard l(m_); if (urgent) queue_.push_front(std::move(fn)); else queue_.push_back(std::move(fn)); }
        cv_.notify_one();
    }
    std::vector<std::thread> threads_;
    std::deque<std::function<void()>> queue_;
    std::mutex m_;
    std::condition_variable cv_;
    bool quit_ = false;
};
} // namespace facet
