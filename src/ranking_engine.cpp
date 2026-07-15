#include "ranking_engine.h"
#include <algorithm>
#include <cmath>

double RankingEngine::score(const SearchResult& r) const {
    double s = 0.0;
    s += FREQ_WEIGHT  * static_cast<double>(r.totalFrequency);
    s += MATCH_WEIGHT * static_cast<double>(r.matchedKeywords);
    s -= SIZE_PENALTY * std::log2(static_cast<double>(r.fileSize) + 1.0);
    if (r.phraseMatch) s += PHRASE_BONUS;
    return s;
}

void RankingEngine::rank(std::vector<SearchResult>& results) const {
    // Assign scores
    for (auto& r : results) {
        r.score = score(r);
    }
    // Sort descending
    std::sort(results.begin(), results.end(),
        [](const SearchResult& a, const SearchResult& b) {
            return a.score > b.score;
        });
}
