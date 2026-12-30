#pragma once
#include "safe_queue.hpp"

#include <algorithm>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <tuple>
#include <type_traits>
#include <vector>

class ThreadPool {
public:
    // За замовчуванням потоків стільки, скільки логічних ядер.
    explicit ThreadPool(unsigned count = std::thread::hardware_concurrency()) {
        count = std::max(count, 1u);  // hardware_concurrency() може дати 0
        workers_.reserve(count);
        try {
            for (unsigned i = 0; i < count; ++i)
                workers_.emplace_back(&ThreadPool::work, this);
        } catch (...) {
            shutdown();  // зупиняємо ті потоки, що встигли запуститися
            throw;
        }
    }

    ~ThreadPool() { shutdown(); }

    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    // Приймає функцію з будь-якими аргументами, повертає std::future.
    template <class Fn, class... Args>
    auto enqueue(Fn&& fn, Args&&... args) {
        using Result =
            std::invoke_result_t<std::decay_t<Fn>, std::decay_t<Args>...>;

        auto job = std::make_shared<std::packaged_task<Result()>>(
            [fn = std::decay_t<Fn>(std::forward<Fn>(fn)),
             pack = std::tuple<std::decay_t<Args>...>(
                 std::forward<Args>(args)...)]() mutable -> Result {
                return std::apply(std::move(fn), std::move(pack));
            });

        std::future<Result> result = job->get_future();
        if (!jobs_.put([job] { (*job)(); }))
            throw std::runtime_error("пул зупинено, нові задачі не приймаються");
        return result;
    }

    // Плавна зупинка: нових задач не беремо, а чергу виконуємо до кінця.
    void shutdown() {
        std::call_once(stopped_, [this] {
            jobs_.close();
            for (auto& worker : workers_) worker.join();
        });
    }

    std::size_t threads() const { return workers_.size(); }

private:
    void work() {
        while (auto job = jobs_.take()) (*job)();
    }

    SafeQueue<std::function<void()>> jobs_;
    std::vector<std::thread> workers_;
    std::once_flag stopped_;
};
