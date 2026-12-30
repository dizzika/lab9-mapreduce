#pragma once
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <mutex>
#include <optional>
#include <utility>

// Черга, з якою безпечно працюють кілька потоків одночасно.
template <class T>
class SafeQueue {
public:
    // Кладе елемент у кінець черги.
    // Якщо черга вже закрита, елемент не приймається (false).
    bool put(T item) {
        std::unique_lock lock(m_);
        if (closed_) return false;
        items_.push_back(std::move(item));
        lock.unlock();
        ready_.notify_one();
        return true;
    }

    // Забирає елемент з початку черги, а якщо їх немає - спить.
    // Порожній optional означає: черга закрита і даних більше не буде.
    std::optional<T> take() {
        std::unique_lock lock(m_);
        ready_.wait(lock, [this] { return closed_ || !items_.empty(); });
        if (items_.empty()) return std::nullopt;
        std::optional<T> item(std::move(items_.front()));
        items_.pop_front();
        return item;
    }

    // Закриває чергу і будить усі потоки, що чекають у take().
    void close() {
        {
            std::lock_guard lock(m_);
            closed_ = true;
        }
        ready_.notify_all();
    }

    std::size_t size() const {
        std::lock_guard lock(m_);
        return items_.size();
    }

private:
    mutable std::mutex m_;
    std::condition_variable ready_;
    std::deque<T> items_;
    bool closed_ = false;
};
