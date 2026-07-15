#pragma once

#include "inverted_index.h"
#include "search_engine.h"
#include "ranking_engine.h"
#include "tokenizer.h"
#include "crawler.h"
#include "parser.h"
#include "task_queue.h"

#include <string>
#include <vector>
#include <atomic>
#include <thread>
#include <chrono>
#include <filesystem>

/**
 * @brief Summary statistics for the current index state.
 */
struct Stats {
    std::size_t totalFiles{0};
    std::size_t totalUniqueWords{0};
    std::size_t totalTokens{0};
    double indexBuildMs{0.0};
    std::size_t numThreadsUsed{0};
    std::vector<std::pair<std::string, int>> topTerms;
};

/**
 * @brief Top-level engine orchestrator.
 *
 * Ties together the crawler, thread pool, parser, tokenizer,
 * inverted index, search engine, and ranking engine.
 * Also manages the file-watching background thread.
 */
class Engine {
public:
    explicit Engine(std::size_t numThreads = 0);
    ~Engine();

    // Non-copyable
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    /**
     * @brief Index all files under rootPath using the thread pool.
     * Blocks until indexing is complete.
     */
    void buildIndex(const std::string& rootPath);

    /**
     * @brief Perform a search query (auto-dispatches to keyword/multi/phrase).
     * @return Ranked search results.
     */
    std::vector<SearchResult> search(const std::string& query);

    /**
     * @brief Save the current index to disk.
     */
    void saveIndex(const std::string& filepath);

    /**
     * @brief Load an existing index from disk.
     */
    void loadIndex(const std::string& filepath);

    /**
     * @brief Start background file watcher on the last indexed directory.
     * Polls every watchIntervalSec seconds for file modifications.
     */
    void startWatcher(int watchIntervalSec = 5);

    /**
     * @brief Stop the file watcher.
     */
    void stopWatcher();

    /**
     * @brief Return autocomplete suggestions for a prefix.
     * @param prefix  Partial word to complete
     * @param maxSuggestions  Maximum number of suggestions to return
     */
    std::vector<std::string> suggest(const std::string& prefix,
                                     int maxSuggestions = 10) const;

    /**
     * @brief Return current index statistics.
     */
    Stats getStats() const;

    std::size_t numThreads() const { return numThreads_; }

private:
    void processFile(const std::filesystem::path& path);
    void watcherLoop(int intervalSec);
    void reindexFile(const std::filesystem::path& path);

    std::size_t numThreads_;
    std::string lastRootPath_;
    double lastBuildMs_{0.0};

    InvertedIndex index_;
    Tokenizer tokenizer_;
    Parser parser_;
    SearchEngine searchEngine_;
    RankingEngine rankingEngine_;

    // Sorted term cache for suggestions (rebuilt after each index build)
    mutable std::vector<std::string> termCache_;
    mutable bool termCacheDirty_{true};

    // File watcher
    std::thread watcherThread_;
    std::atomic<bool> watcherRunning_{false};

    // Snapshot of file modification times for change detection
    std::unordered_map<std::string, std::filesystem::file_time_type> fileModTimes_;
    mutable std::mutex watcherMutex_;
};
