// Thread-safe queue implementation example
// Demonstrates producer-consumer with mutex and condition_variable

#include <queue>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <iostream>

template<typename T>
class SafeQueue {
    std::queue<T> q;
    std::mutex mtx;
    std::condition_variable cv;
    bool done = false;
public:
    void push(T val) {
        std::unique_lock<std::mutex> lock(mtx);
        q.push(std::move(val));
        cv.notify_one();
    }

    bool pop(T& val) {
        std::unique_lock<std::mutex> lock(mtx);
        cv.wait(lock, [this]{ return !q.empty() || done; });
        if (q.empty()) return false;
        val = std::move(q.front());
        q.pop();
        return true;
    }

    void finish() {
        done = true;
        cv.notify_all();
    }
};

int main() {
    SafeQueue<int> queue;

    std::thread producer([&]() {
        for (int i = 1; i <= 10; ++i) {
            queue.push(i);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        queue.finish();
    });

    std::thread consumer([&]() {
        int val;
        while (queue.pop(val)) {
            std::cout << "Consumed: " << val << "\n";
        }
    });

    producer.join();
    consumer.join();
    return 0;
}
