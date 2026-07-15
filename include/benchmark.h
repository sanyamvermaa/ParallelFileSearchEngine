#pragma once

#include <string>
#include <vector>
#include <chrono>

/**
 * @brief Result of a single benchmark run at a specific thread count.
 */
struct BenchmarkResult {
    int numThreads{0};
    std::size_t filesIndexed{0};
    std::size_t wordsIndexed{0};
    double elapsedMs{0.0};
    double filesPerSecond{0.0};
    double speedup{1.0};  // relative to single-thread baseline
};

/**
 * @brief Benchmarking module: runs the indexing pipeline at multiple
 *        thread counts and reports performance metrics.
 */
class Benchmark {
public:
    /**
     * @brief Run indexing benchmarks.
     * @param rootPath     Directory to index
     * @param threadCounts List of thread counts to benchmark
     * @return Vector of results, one per thread count
     */
    static std::vector<BenchmarkResult> run(
        const std::string& rootPath,
        const std::vector<int>& threadCounts = {1, 2, 4, 8});

    /**
     * @brief Print a formatted benchmark report to stdout.
     */
    static void printReport(const std::vector<BenchmarkResult>& results);
};
