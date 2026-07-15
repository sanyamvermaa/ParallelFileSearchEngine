#pragma once

#include <queue>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <cstddef>

/**
 * @brief Thread-safe queue implementing producer-consumer pattern.
 *
 * Multiple producers push items; multiple consumers pop items.
 * Uses condition_variable — no busy waiting.
 * Supports graceful shutdown via finish().
 */
template <typename T>
class ThreadSafeQueue {
public:
    ThreadSafeQueue() : done_(false) {}

    // Non-copyable, non-movable
    ThreadSafeQueue(const ThreadSafeQueue&) = delete;
    ThreadSafeQueue& operator=(const ThreadSafeQueue&) = delete;

    /**
     * @brief Push an item onto the queue. Notifies one waiting consumer.
     */
    void push(T item) {
        {
            std::unique_lock<std::mutex> lock(mutex_);
            queue_.push(std::move(item));
        }
        cv_.notify_one();
    }

    /**
     * @brief Pop an item from the queue. Blocks until an item is available or done.
     * @return false if the queue is done and empty (worker should exit).
     */
    bool pop(T& item) {
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait(lock, [this] {
            return !queue_.empty() || done_.load();
        });
        if (queue_.empty()) {
            return false; // done and empty
        }
        item = std::move(queue_.front());
        queue_.pop();
        return true;
    }

    /**
     * @brief Signal that no more items will be pushed.
     * All waiting consumers will be unblocked.
     */
    void finish() {
        done_.store(true);
        cv_.notify_all();
    }

    /**
     * @brief Reset queue for reuse (clears done flag and contents).
     */
    void reset() {
        std::unique_lock<std::mutex> lock(mutex_);
        while (!queue_.empty()) queue_.pop();
        done_.store(false);
    }

    bool empty() const {
        std::unique_lock<std::mutex> lock(mutex_);
        return queue_.empty();
    }

    std::size_t size() const {
        std::unique_lock<std::mutex> lock(mutex_);
        return queue_.size();
    }

    bool isDone() const {
        return done_.load();
    }

private:
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::queue<T> queue_;
    std::atomic<bool> done_;
};
