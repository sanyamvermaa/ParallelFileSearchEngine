#pragma once

#include "task_queue.h"
#include <filesystem>
#include <string>
#include <vector>
#include <unordered_set>
#include <atomic>

/**
 * @brief Recursive directory crawler — the Producer side of the
 *        producer-consumer pipeline.
 *
 * Walks the directory tree using std::filesystem::recursive_directory_iterator,
 * filters files by extension and visibility, then pushes valid paths onto the
 * shared ThreadSafeQueue.  When traversal completes, it calls queue.finish()
 * so workers know there is no more work.
 */
class Crawler {
public:
    /// File extensions that will be indexed
    static const std::unordered_set<std::string> SUPPORTED_EXTENSIONS;

    /**
     * @param queue  Shared task queue (owned externally)
     */
    explicit Crawler(ThreadSafeQueue<std::filesystem::path>& queue);

    /**
     * @brief Start recursive traversal from rootPath.
     *        Blocks until traversal is complete, then calls queue.finish().
     * @throws std::invalid_argument if rootPath does not exist or is not a directory.
     */
    void crawl(const std::filesystem::path& rootPath);

    /// Number of files enqueued in the last crawl
    std::size_t filesFound() const { return filesFound_.load(); }

    /// Number of paths skipped (hidden, unsupported, error)
    std::size_t filesSkipped() const { return filesSkipped_.load(); }

private:
    bool isHidden(const std::filesystem::path& p) const;
    bool isSupportedExtension(const std::filesystem::path& p) const;

    ThreadSafeQueue<std::filesystem::path>& queue_;
    std::atomic<std::size_t> filesFound_{0};
    std::atomic<std::size_t> filesSkipped_{0};
};
