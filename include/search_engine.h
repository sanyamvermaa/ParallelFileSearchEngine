#pragma once

#include "inverted_index.h"
#include "tokenizer.h"
#include <string>
#include <vector>

/**
 * @brief Result of a search query against the inverted index.
 */
struct SearchResult {
    std::string path;
    double score{0.0};
    int totalFrequency{0};
    int matchedKeywords{0};
    std::uintmax_t fileSize{0};
    bool phraseMatch{false};
};

/**
 * @brief Search engine providing keyword, multi-keyword, and phrase search.
 *
 * Reads from InvertedIndex using shared locks — fully concurrent-safe.
 */
class SearchEngine {
public:
    explicit SearchEngine(const InvertedIndex& index, const Tokenizer& tokenizer);

    /**
     * @brief Single keyword search.
     */
    std::vector<SearchResult> search(const std::string& keyword) const;

    /**
     * @brief Multi-keyword search: union of results ranked by keyword coverage.
     */
    std::vector<SearchResult> searchMulti(const std::vector<std::string>& keywords) const;

    /**
     * @brief Phrase search: finds files containing all words in the phrase
     *        in close proximity (position-based).
     * @param phrase  Raw phrase string (will be tokenized internally)
     */
    std::vector<SearchResult> searchPhrase(const std::string& phrase) const;

    /**
     * @brief Auto-dispatch: if query starts/ends with '"', treat as phrase;
     *        otherwise split into keywords and do multi search.
     */
    std::vector<SearchResult> query(const std::string& raw) const;

private:
    bool hasPhraseMatcher(const std::string& filePath,
                          const std::vector<std::string>& phraseTokens) const;

    const InvertedIndex& index_;
    const Tokenizer& tokenizer_;
};
