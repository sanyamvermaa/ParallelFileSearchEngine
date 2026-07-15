#pragma once

#include <string>
#include <vector>
#include <unordered_map>
#include <shared_mutex>
#include <atomic>
#include <cstddef>
#include <utility>

/**
 * @brief Record of a word's occurrence in a specific file.
 */
struct FileOccurrence {
    std::string path;
    int frequency{0};
    std::uintmax_t fileSize{0};

    // For phrase search: sorted list of token positions in the file
    std::vector<int> positions;
};

/**
 * @brief Thread-safe inverted index.
 *
 * Core data structure:
 *   unordered_map<word, vector<FileOccurrence>>
 *
 * Thread-safety:
 *   - Writers (addOccurrences): exclusive lock via std::unique_lock<shared_mutex>
 *   - Readers  (lookup, stats): shared lock  via std::shared_lock<shared_mutex>
 *
 * This allows multiple concurrent readers with no contention unless a writer
 * is active — maximizing read parallelism during search.
 */
class InvertedIndex {
public:
    InvertedIndex() = default;

    // Non-copyable (contains a mutex)
    InvertedIndex(const InvertedIndex&) = delete;
    InvertedIndex& operator=(const InvertedIndex&) = delete;

    /**
     * @brief Add token occurrences from one file to the index (thread-safe, writer).
     * @param filePath  Absolute or relative path of the indexed file
     * @param tokens    Ordered list of tokens from the file (with positions)
     * @param fileSize  Size of the file in bytes
     */
    void addOccurrences(const std::string& filePath,
                        const std::vector<std::string>& tokens,
                        std::uintmax_t fileSize);

    /**
     * @brief Remove all entries for a specific file (used by file watcher).
     */
    void removeFile(const std::string& filePath);

    /**
     * @brief Look up a word and return all matching file occurrences (reader).
     * @return Empty vector if word not found.
     */
    std::vector<FileOccurrence> lookup(const std::string& word) const;

    /**
     * @brief Save the index to disk in a binary-like text format.
     */
    void save(const std::string& filepath) const;

    /**
     * @brief Load a previously saved index from disk.
     */
    void load(const std::string& filepath);

    // Statistics (all thread-safe via shared lock)
    std::size_t totalUniqueWords() const;
    std::size_t totalFiles() const;
    std::size_t totalTokenCount() const;

    /**
     * @brief Return top-N most frequent terms across all files.
     */
    std::vector<std::pair<std::string, int>> topTerms(int n) const;

    /**
     * @brief Return all indexed terms (for suggestion/autocomplete).
     */
    std::vector<std::string> allTerms() const;

    void clear();

private:
    // word -> list of file occurrences
    std::unordered_map<std::string, std::vector<FileOccurrence>> index_;

    // Set of all indexed file paths (for stats)
    std::unordered_map<std::string, std::uintmax_t> indexedFiles_; // path -> size

    mutable std::shared_mutex mutex_;
    std::atomic<std::size_t> totalTokens_{0};
};
