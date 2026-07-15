#pragma once

#include "search_engine.h"
#include <vector>

/**
 * @brief Ranking engine: scores and sorts SearchResult vectors.
 *
 * Scoring formula:
 *   score = (freq_weight * totalFrequency)
 *         + (match_weight * matchedKeywords)
 *         - (size_penalty * log2(fileSize + 1))
 *         + (phrase_bonus  * phraseMatch)
 *
 * All weights are compile-time constants, tunable here.
 */
class RankingEngine {
public:
    // Scoring weights (tunable)
    static constexpr double FREQ_WEIGHT    = 2.0;
    static constexpr double MATCH_WEIGHT   = 5.0;
    static constexpr double SIZE_PENALTY   = 0.5;
    static constexpr double PHRASE_BONUS   = 20.0;

    RankingEngine() = default;

    /**
     * @brief Score and sort results in-place (highest score first).
     */
    void rank(std::vector<SearchResult>& results) const;

    /**
     * @brief Compute score for a single result.
     */
    double score(const SearchResult& r) const;
};
