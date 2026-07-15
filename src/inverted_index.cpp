#include "inverted_index.h"
#include <fstream>
#include <sstream>
#include <algorithm>
#include <stdexcept>
#include <iostream>
#include <mutex>
#include <shared_mutex>

void InvertedIndex::addOccurrences(const std::string& filePath,
                                   const std::vector<std::string>& tokens,
                                   std::uintmax_t fileSize) {
    if (tokens.empty()) return;

    // Build per-file frequency map + position list
    std::unordered_map<std::string, FileOccurrence> fileMap;
    int pos = 0;
    for (const auto& token : tokens) {
        auto& occ = fileMap[token];
        if (occ.path.empty()) {
            occ.path = filePath;
            occ.fileSize = fileSize;
        }
        occ.frequency++;
        occ.positions.push_back(pos);
        ++pos;
    }

    totalTokens_.fetch_add(tokens.size());

    // Exclusive write lock
    std::unique_lock<std::shared_mutex> lock(mutex_);

    indexedFiles_[filePath] = fileSize;

    for (auto& [word, occ] : fileMap) {
        auto& entries = index_[word];
        // Check if file already exists in this word's list (re-indexing case)
        auto it = std::find_if(entries.begin(), entries.end(),
            [&filePath](const FileOccurrence& e) { return e.path == filePath; });
        if (it != entries.end()) {
            *it = std::move(occ);
        } else {
            entries.push_back(std::move(occ));
        }
    }
}

void InvertedIndex::removeFile(const std::string& filePath) {
    std::unique_lock<std::shared_mutex> lock(mutex_);
    indexedFiles_.erase(filePath);
    for (auto& [word, entries] : index_) {
        entries.erase(
            std::remove_if(entries.begin(), entries.end(),
                [&filePath](const FileOccurrence& e) { return e.path == filePath; }),
            entries.end());
    }
}

std::vector<FileOccurrence> InvertedIndex::lookup(const std::string& word) const {
    std::shared_lock<std::shared_mutex> lock(mutex_);
    auto it = index_.find(word);
    if (it == index_.end()) return {};
    return it->second;
}

std::size_t InvertedIndex::totalUniqueWords() const {
    std::shared_lock<std::shared_mutex> lock(mutex_);
    return index_.size();
}

std::size_t InvertedIndex::totalFiles() const {
    std::shared_lock<std::shared_mutex> lock(mutex_);
    return indexedFiles_.size();
}

std::size_t InvertedIndex::totalTokenCount() const {
    return totalTokens_.load();
}

std::vector<std::pair<std::string, int>> InvertedIndex::topTerms(int n) const {
    std::shared_lock<std::shared_mutex> lock(mutex_);
    std::vector<std::pair<std::string, int>> freqs;
    freqs.reserve(index_.size());

    for (const auto& [word, entries] : index_) {
        int total = 0;
        for (const auto& e : entries) total += e.frequency;
        freqs.emplace_back(word, total);
    }

    // Partial sort to get top-N
    const int topN = std::min(n, static_cast<int>(freqs.size()));
    std::partial_sort(freqs.begin(), freqs.begin() + topN, freqs.end(),
        [](const auto& a, const auto& b) { return a.second > b.second; });
    freqs.resize(static_cast<std::size_t>(topN));
    return freqs;
}

std::vector<std::string> InvertedIndex::allTerms() const {
    std::shared_lock<std::shared_mutex> lock(mutex_);
    std::vector<std::string> terms;
    terms.reserve(index_.size());
    for (const auto& [word, _] : index_) {
        terms.push_back(word);
    }
    std::sort(terms.begin(), terms.end());
    return terms;
}

void InvertedIndex::clear() {
    std::unique_lock<std::shared_mutex> lock(mutex_);
    index_.clear();
    indexedFiles_.clear();
    totalTokens_.store(0);
}

// ─── Persistence ─────────────────────────────────────────────────────────────
// Format:
//   WORD <word>
//   FILE <path> <freq> <filesize> <pos0> <pos1> ...
//   ...
//   (next WORD block)
// ─────────────────────────────────────────────────────────────────────────────

void InvertedIndex::save(const std::string& filepath) const {
    std::shared_lock<std::shared_mutex> lock(mutex_);
    std::ofstream out(filepath);
    if (!out.is_open()) {
        throw std::runtime_error("InvertedIndex::save: cannot open " + filepath);
    }

    for (const auto& [word, entries] : index_) {
        out << "WORD " << word << "\n";
        for (const auto& occ : entries) {
            out << "FILE " << occ.path << " " << occ.frequency
                << " " << occ.fileSize;
            for (int p : occ.positions) out << " " << p;
            out << "\n";
        }
    }
    out << "EOF\n";
    std::cout << "[Index] Saved " << index_.size() << " terms to " << filepath << "\n";
}

void InvertedIndex::load(const std::string& filepath) {
    std::ifstream in(filepath);
    if (!in.is_open()) {
        throw std::runtime_error("InvertedIndex::load: cannot open " + filepath);
    }

    std::unique_lock<std::shared_mutex> lock(mutex_);
    index_.clear();
    indexedFiles_.clear();
    totalTokens_.store(0);

    std::string line;
    std::string currentWord;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        if (line == "EOF") break;

        std::istringstream iss(line);
        std::string tag;
        iss >> tag;

        if (tag == "WORD") {
            iss >> currentWord;
        } else if (tag == "FILE" && !currentWord.empty()) {
            FileOccurrence occ;
            iss >> occ.path >> occ.frequency >> occ.fileSize;
            int p = 0;
            while (iss >> p) occ.positions.push_back(p);
            indexedFiles_[occ.path] = occ.fileSize;
            totalTokens_.fetch_add(static_cast<std::size_t>(occ.frequency));
            index_[currentWord].push_back(std::move(occ));
        }
    }
    std::cout << "[Index] Loaded " << index_.size() << " terms from " << filepath << "\n";
}
