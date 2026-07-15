#pragma once

#include "task_queue.h"
#include <filesystem>
#include <functional>
#include <thread>
#include <vector>
#include <atomic>

/**
 * @brief Fixed-size thread pool implementing the consumer side of
 *        the producer-consumer pattern.
 *
 * Worker threads are created once at construction. Each thread loops
 * on ThreadSafeQueue::pop() which blocks without busy-waiting until
 * a task is available or the queue is finished.
 *
 * Usage:
 *   ThreadPool pool(4);
 *   pool.submit(path1);
 *   pool.submit(path2);
 *   pool.shutdown();  // waits for all workers to finish
 */
class ThreadPool {
public:
    using Task = std::filesystem::path;
    using Handler = std::function<void(const Task&)>;

    /**
     * @param numThreads  Number of worker threads (0 = hardware concurrency)
     * @param handler     Callable invoked by each worker for every task
     */
    explicit ThreadPool(std::size_t numThreads, Handler handler);

    // Non-copyable, non-movable
    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    ~ThreadPool();

    /**
     * @brief Submit a file path for processing.
     */
    void submit(const Task& task);

    /**
     * @brief Signal no more tasks will be submitted and wait for all workers.
     */
    void shutdown();

    /**
     * @brief Reset pool for reuse with the same handler (clears queue, restarts workers).
     */
    void restart(std::size_t numThreads);

    std::size_t numThreads() const { return workers_.size(); }
    std::size_t tasksCompleted() const { return tasksCompleted_.load(); }
    bool isShutdown() const { return shutdown_.load(); }

private:
    void workerLoop();

    ThreadSafeQueue<Task> queue_;
    Handler handler_;
    std::vector<std::thread> workers_;
    std::atomic<std::size_t> tasksCompleted_{0};
    std::atomic<bool> shutdown_{false};
};
