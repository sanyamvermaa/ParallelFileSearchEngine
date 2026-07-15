#include "thread_pool.h"
#include <stdexcept>
#include <thread>

ThreadPool::ThreadPool(std::size_t numThreads, Handler handler)
    : handler_(std::move(handler)) {
    if (numThreads == 0) {
        numThreads = std::thread::hardware_concurrency();
        if (numThreads == 0) numThreads = 2;
    }
    workers_.reserve(numThreads);
    for (std::size_t i = 0; i < numThreads; ++i) {
        workers_.emplace_back(&ThreadPool::workerLoop, this);
    }
}

ThreadPool::~ThreadPool() {
    if (!shutdown_.load()) {
        shutdown();
    }
}

void ThreadPool::submit(const Task& task) {
    if (shutdown_.load()) {
        throw std::runtime_error("ThreadPool: cannot submit after shutdown");
    }
    queue_.push(task);
}

void ThreadPool::shutdown() {
    if (shutdown_.exchange(true)) return; // already shut down
    queue_.finish();
    for (auto& t : workers_) {
        if (t.joinable()) t.join();
    }
}

void ThreadPool::restart(std::size_t numThreads) {
    if (!shutdown_.load()) shutdown();
    shutdown_.store(false);
    tasksCompleted_.store(0);
    queue_.reset();

    if (numThreads == 0) {
        numThreads = std::thread::hardware_concurrency();
        if (numThreads == 0) numThreads = 2;
    }
    workers_.clear();
    workers_.reserve(numThreads);
    for (std::size_t i = 0; i < numThreads; ++i) {
        workers_.emplace_back(&ThreadPool::workerLoop, this);
    }
}

void ThreadPool::workerLoop() {
    Task task;
    while (queue_.pop(task)) {
        try {
            handler_(task);
        } catch (const std::exception& e) {
            // Log but do not crash — error resilience requirement
            (void)e;
        } catch (...) {
            // Swallow unknown exceptions
        }
        ++tasksCompleted_;
    }
}
