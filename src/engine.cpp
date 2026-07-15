#include "engine.h"
#include "utils.h"

#include <chrono>
#include <iostream>
#include <algorithm>
#include <thread>
#include <vector>
#include <filesystem>
#include <system_error>

// ─── Construction ─────────────────────────────────────────────────────────────

Engine::Engine(std::size_t numThreads)
    : numThreads_(numThreads == 0
                  ? static_cast<std::size_t>(std::thread::hardware_concurrency())
                  : numThreads)
    , searchEngine_(index_, tokenizer_)
{
    if (numThreads_ == 0) numThreads_ = 2;
}

Engine::~Engine() {
    stopWatcher();
}

// ─── Index Building ───────────────────────────────────────────────────────────

void Engine::processFile(const std::filesystem::path& path) {
    try {
        const std::string content = parser_.parse(path);
        if (content.empty()) return;

        std::error_code ec;
        const auto fsz = std::filesystem::file_size(path, ec);
        const std::uintmax_t fileSize = ec ? 0 : fsz;

        const auto tokens = tokenizer_.tokenize(content);
        if (tokens.empty()) return;

        index_.addOccurrences(path.string(), tokens, fileSize);

        // Track modification time for file watching
        std::error_code ec2;
        const auto mtime = std::filesystem::last_write_time(path, ec2);
        if (!ec2) {
            std::lock_guard<std::mutex> lock(watcherMutex_);
            fileModTimes_[path.string()] = mtime;
        }
    } catch (const std::exception& e) {
        std::cerr << "[Engine] Error processing " << path << ": " << e.what() << "\n";
    } catch (...) {
        std::cerr << "[Engine] Unknown error processing " << path << "\n";
    }
}

void Engine::buildIndex(const std::string& rootPath) {
    lastRootPath_ = rootPath;
    termCacheDirty_ = true;

    ThreadSafeQueue<std::filesystem::path> queue;
    Crawler crawler(queue);

    const auto start = std::chrono::high_resolution_clock::now();

    // Producer thread: crawl directory and push paths into queue
    std::thread producerThread([&]() {
        crawler.crawl(rootPath);
    });

    // Consumer threads: pop paths, parse, tokenize, and insert into index
    std::vector<std::thread> workers;
    workers.reserve(numThreads_);
    for (std::size_t i = 0; i < numThreads_; ++i) {
        workers.emplace_back([&]() {
            std::filesystem::path path;
            while (queue.pop(path)) {
                processFile(path);
            }
        });
    }

    producerThread.join();
    for (auto& w : workers) w.join();

    const auto end = std::chrono::high_resolution_clock::now();
    lastBuildMs_ = std::chrono::duration<double, std::milli>(end - start).count();

    std::cout << "[Engine] Indexed " << index_.totalFiles()
              << " files, " << utils::formatNumber(index_.totalTokenCount())
              << " tokens in " << utils::formatDuration(lastBuildMs_)
              << " using " << numThreads_ << " thread(s)\n";
}

// ─── Search ───────────────────────────────────────────────────────────────────

std::vector<SearchResult> Engine::search(const std::string& query) {
    auto results = searchEngine_.query(query);
    rankingEngine_.rank(results);
    return results;
}

// ─── Persistence ──────────────────────────────────────────────────────────────

void Engine::saveIndex(const std::string& filepath) {
    index_.save(filepath);
}

void Engine::loadIndex(const std::string& filepath) {
    index_.load(filepath);
    termCacheDirty_ = true;
}

// ─── File Watching ────────────────────────────────────────────────────────────

void Engine::startWatcher(int watchIntervalSec) {
    if (watcherRunning_.exchange(true)) return; // already running
    watcherThread_ = std::thread(&Engine::watcherLoop, this, watchIntervalSec);
}

void Engine::stopWatcher() {
    if (!watcherRunning_.exchange(false)) return; // not running
    if (watcherThread_.joinable()) watcherThread_.join();
}

void Engine::watcherLoop(int intervalSec) {
    std::cout << "[Watcher] Started — polling every " << intervalSec << "s\n";

    while (watcherRunning_.load()) {
        std::this_thread::sleep_for(std::chrono::seconds(intervalSec));
        if (!watcherRunning_.load()) break;

        // Copy file list under lock
        std::unordered_map<std::string, std::filesystem::file_time_type> snapshot;
        {
            std::lock_guard<std::mutex> lock(watcherMutex_);
            snapshot = fileModTimes_;
        }

        for (const auto& [path, oldMtime] : snapshot) {
            std::error_code ec;
            const auto newMtime = std::filesystem::last_write_time(path, ec);
            if (ec) {
                // File deleted — remove from index
                std::cout << "[Watcher] File removed: " << path << "\n";
                index_.removeFile(path);
                std::lock_guard<std::mutex> lock(watcherMutex_);
                fileModTimes_.erase(path);
                termCacheDirty_ = true;
                continue;
            }
            if (newMtime != oldMtime) {
                std::cout << "[Watcher] File changed: " << path << " — re-indexing\n";
                reindexFile(path);
                std::lock_guard<std::mutex> lock(watcherMutex_);
                fileModTimes_[path] = newMtime;
                termCacheDirty_ = true;
            }
        }
    }

    std::cout << "[Watcher] Stopped\n";
}

void Engine::reindexFile(const std::filesystem::path& path) {
    index_.removeFile(path.string());
    processFile(path);
}

// ─── Suggestions ──────────────────────────────────────────────────────────────

std::vector<std::string> Engine::suggest(const std::string& prefix,
                                         int maxSuggestions) const {
    if (termCacheDirty_) {
        termCache_ = index_.allTerms(); // already sorted
        termCacheDirty_ = false;
    }

    std::string lowerPrefix = prefix;
    std::transform(lowerPrefix.begin(), lowerPrefix.end(), lowerPrefix.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    // Binary search for first match
    auto it = std::lower_bound(termCache_.begin(), termCache_.end(), lowerPrefix);
    std::vector<std::string> suggestions;

    while (it != termCache_.end() &&
           it->substr(0, lowerPrefix.size()) == lowerPrefix) {
        suggestions.push_back(*it);
        ++it;
        if (static_cast<int>(suggestions.size()) >= maxSuggestions) break;
    }

    return suggestions;
}

// ─── Statistics ───────────────────────────────────────────────────────────────

Stats Engine::getStats() const {
    Stats s;
    s.totalFiles       = index_.totalFiles();
    s.totalUniqueWords = index_.totalUniqueWords();
    s.totalTokens      = index_.totalTokenCount();
    s.indexBuildMs     = lastBuildMs_;
    s.numThreadsUsed   = numThreads_;
    s.topTerms         = index_.topTerms(10);
    return s;
}
