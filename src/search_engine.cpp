#include "search_engine.h"
#include <unordered_map>
#include <algorithm>
#include <sstream>

SearchEngine::SearchEngine(const InvertedIndex& index, const Tokenizer& tokenizer)
    : index_(index), tokenizer_(tokenizer) {}

std::vector<SearchResult> SearchEngine::search(const std::string& keyword) const {
    const std::string lower = [&]() {
        std::string s = keyword;
        std::transform(s.begin(), s.end(), s.begin(),
            [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return s;
    }();

    const auto occurrences = index_.lookup(lower);
    std::vector<SearchResult> results;
    results.reserve(occurrences.size());

    for (const auto& occ : occurrences) {
        SearchResult r;
        r.path = occ.path;
        r.totalFrequency = occ.frequency;
        r.matchedKeywords = 1;
        r.fileSize = occ.fileSize;
        results.push_back(r);
    }
    return results;
}

std::vector<SearchResult> SearchEngine::searchMulti(
    const std::vector<std::string>& keywords) const {

    // Map: file path → accumulated result
    std::unordered_map<std::string, SearchResult> resultMap;

    for (const auto& kw : keywords) {
        const std::string lower = [&]() {
            std::string s = kw;
            std::transform(s.begin(), s.end(), s.begin(),
                [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return s;
        }();

        const auto occs = index_.lookup(lower);
        for (const auto& occ : occs) {
            auto& r = resultMap[occ.path];
            r.path = occ.path;
            r.totalFrequency += occ.frequency;
            r.matchedKeywords++;
            r.fileSize = occ.fileSize;
        }
    }

    std::vector<SearchResult> results;
    results.reserve(resultMap.size());
    for (auto& [path, r] : resultMap) {
        results.push_back(std::move(r));
    }
    return results;
}

bool SearchEngine::hasPhraseMatcher(const std::string& filePath,
                                    const std::vector<std::string>& phraseTokens) const {
    if (phraseTokens.empty()) return false;

    // Get positions for first word
    const auto firstOccs = index_.lookup(phraseTokens[0]);
    std::vector<int> candidatePositions;
    for (const auto& occ : firstOccs) {
        if (occ.path == filePath) {
            candidatePositions = occ.positions;
            break;
        }
    }
    if (candidatePositions.empty()) return false;

    // For each candidate starting position, check if the rest of the phrase follows
    for (int startPos : candidatePositions) {
        bool match = true;
        for (std::size_t i = 1; i < phraseTokens.size(); ++i) {
            const int expectedPos = startPos + static_cast<int>(i);
            const auto wordOccs = index_.lookup(phraseTokens[i]);
            bool found = false;
            for (const auto& occ : wordOccs) {
                if (occ.path != filePath) continue;
                for (int p : occ.positions) {
                    if (p == expectedPos) { found = true; break; }
                }
                if (found) break;
            }
            if (!found) { match = false; break; }
        }
        if (match) return true;
    }
    return false;
}

std::vector<SearchResult> SearchEngine::searchPhrase(const std::string& phrase) const {
    const auto phraseTokens = tokenizer_.tokenize(phrase);
    if (phraseTokens.empty()) return {};

    // Start with files matching all tokens (intersection)
    auto results = searchMulti(phraseTokens);

    // Filter and mark phrase matches using position verification
    std::vector<SearchResult> phraseResults;
    phraseResults.reserve(results.size());

    for (auto& r : results) {
        if (r.matchedKeywords == static_cast<int>(phraseTokens.size())) {
            r.phraseMatch = hasPhraseMatcher(r.path, phraseTokens);
        }
        phraseResults.push_back(std::move(r));
    }

    return phraseResults;
}

std::vector<SearchResult> SearchEngine::query(const std::string& raw) const {
    std::string trimmed = raw;
    // Trim leading/trailing spaces
    while (!trimmed.empty() && trimmed.front() == ' ') trimmed.erase(0, 1);
    while (!trimmed.empty() && trimmed.back() == ' ') trimmed.pop_back();

    // Phrase search if surrounded by quotes
    if (trimmed.size() >= 2 && trimmed.front() == '"' && trimmed.back() == '"') {
        const std::string phrase = trimmed.substr(1, trimmed.size() - 2);
        return searchPhrase(phrase);
    }

    // Multi-keyword search
    const auto keywords = tokenizer_.tokenize(trimmed);
    if (keywords.empty()) return {};
    if (keywords.size() == 1) return search(keywords[0]);
    return searchMulti(keywords);
}
