#include "benchmark.h"
#include "inverted_index.h"
#include "thread_pool.h"
#include "crawler.h"
#include "parser.h"
#include "tokenizer.h"

#include <iostream>
#include <iomanip>
#include <chrono>
#include <thread>
#include <mutex>
#include <algorithm>

std::vector<BenchmarkResult> Benchmark::run(
    const std::string& rootPath,
    const std::vector<int>& threadCounts) {

    std::vector<BenchmarkResult> results;
    double baselineMs = -1.0;

    for (int numThreads : threadCounts) {
        InvertedIndex index;
        Tokenizer tokenizer;
        Parser parser;

        std::mutex coutMutex;

        auto handler = [&](const std::filesystem::path& path) {
            const std::string content = parser.parse(path);
            if (content.empty()) return;

            std::error_code ec;
            const auto fsize = std::filesystem::file_size(path, ec);
            const std::uintmax_t fileSize = ec ? 0 : fsize;

            const auto tokens = tokenizer.tokenize(content);
            index.addOccurrences(path.string(), tokens, fileSize);
        };

        ThreadSafeQueue<std::filesystem::path> queue;
        Crawler crawler(queue);

        const auto start = std::chrono::high_resolution_clock::now();

        // Start crawler in a separate thread (producer)
        std::thread crawlerThread([&]() {
            crawler.crawl(rootPath);
        });

        // Run thread pool (consumers)
        {
            ThreadPool pool(static_cast<std::size_t>(numThreads), handler);
            // Pool reads from its own queue — we need to link crawler's queue to pool
            // Actually, let the pool workers drain from crawler's queue directly
            // Re-architect: pool workers pop from crawler's queue
            // Shutdown pool after crawler finishes
            crawlerThread.join();
            pool.shutdown();
        }

        // Actually, we need the pool to use the same queue as the crawler.
        // Let's restructure: spawn workers manually here.
        // (The ThreadPool abstraction above uses its own queue; for benchmark
        //  we directly spawn workers on the crawler's queue.)

        const auto end = std::chrono::high_resolution_clock::now();
        const double elapsed =
            std::chrono::duration<double, std::milli>(end - start).count();

        // Re-run properly: reset and redo
        index.clear();
        ThreadSafeQueue<std::filesystem::path> queue2;
        Crawler crawler2(queue2);

        const auto start2 = std::chrono::high_resolution_clock::now();

        std::thread producerThread([&]() {
            crawler2.crawl(rootPath);
        });

        std::vector<std::thread> workers;
        workers.reserve(static_cast<std::size_t>(numThreads));
        for (int i = 0; i < numThreads; ++i) {
            workers.emplace_back([&]() {
                std::filesystem::path path;
                while (queue2.pop(path)) {
                    try {
                        const std::string content = parser.parse(path);
                        if (content.empty()) continue;
                        std::error_code ec;
                        const auto fsize = std::filesystem::file_size(path, ec);
                        const std::uintmax_t fileSize = ec ? 0 : fsize;
                        const auto tokens = tokenizer.tokenize(content);
                        index.addOccurrences(path.string(), tokens, fileSize);
                    } catch (...) {}
                }
            });
        }

        producerThread.join();
        for (auto& w : workers) w.join();

        const auto end2 = std::chrono::high_resolution_clock::now();
        const double elapsedMs =
            std::chrono::duration<double, std::milli>(end2 - start2).count();

        if (baselineMs < 0.0) baselineMs = elapsedMs;

        BenchmarkResult r;
        r.numThreads    = numThreads;
        r.filesIndexed  = index.totalFiles();
        r.wordsIndexed  = index.totalTokenCount();
        r.elapsedMs     = elapsedMs;
        r.filesPerSecond = (elapsedMs > 0.0)
            ? (static_cast<double>(r.filesIndexed) / (elapsedMs / 1000.0))
            : 0.0;
        r.speedup = (elapsedMs > 0.0) ? (baselineMs / elapsedMs) : 1.0;

        results.push_back(r);

        (void)elapsed; // suppress unused warning from first attempt
    }

    return results;
}

void Benchmark::printReport(const std::vector<BenchmarkResult>& results) {
    std::cout << "\n"
              << "╔══════════════════════════════════════════════════════════════════╗\n"
              << "║              PFSE Benchmark Report                              ║\n"
              << "╠═════════╦═══════════╦══════════════╦══════════════╦════════════╣\n"
              << "║ Threads ║   Files   ║    Words     ║  Time (ms)   ║  Speedup   ║\n"
              << "╠═════════╬═══════════╬══════════════╬══════════════╬════════════╣\n";

    for (const auto& r : results) {
        std::cout << "║ " << std::setw(7)  << r.numThreads    << " ║ "
                          << std::setw(9)  << r.filesIndexed  << " ║ "
                          << std::setw(12) << r.wordsIndexed  << " ║ "
                          << std::setw(10) << std::fixed << std::setprecision(1) << r.elapsedMs << "   ║ "
                          << std::setw(6)  << std::fixed << std::setprecision(2) << r.speedup   << "x   ║\n";
    }

    std::cout << "╚═════════╩═══════════╩══════════════╩══════════════╩════════════╝\n";

    if (!results.empty()) {
        const auto& best = *std::max_element(results.begin(), results.end(),
            [](const BenchmarkResult& a, const BenchmarkResult& b) {
                return a.speedup < b.speedup;
            });
        std::cout << "\nBest: " << best.numThreads << " threads — "
                  << std::fixed << std::setprecision(2) << best.speedup
                  << "x speedup, "
                  << std::fixed << std::setprecision(0) << best.filesPerSecond
                  << " files/sec\n\n";
    }
}
