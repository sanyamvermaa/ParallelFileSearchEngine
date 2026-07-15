#pragma once

#include <string>
#include <vector>
#include <unordered_set>

/**
 * @brief Text tokenizer: lowercase → strip punctuation → split → remove stop words.
 *
 * Thread-safe (stateless after construction — stop-word set is read-only).
 */
class Tokenizer {
public:
    Tokenizer();

    /**
     * @brief Tokenize a raw text string into cleaned word tokens.
     * @return Vector of normalized tokens with stop words removed.
     */
    std::vector<std::string> tokenize(const std::string& text) const;

    /**
     * @brief Check if a word is a stop word.
     */
    bool isStopWord(const std::string& word) const;

    const std::unordered_set<std::string>& stopWords() const { return stopWords_; }

private:
    std::unordered_set<std::string> stopWords_;
};
