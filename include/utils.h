#pragma once

#include <string>
#include <vector>
#include <sstream>
#include <iomanip>
#include <chrono>
#include <algorithm>
#include <cctype>

namespace utils {

/**
 * @brief Remove leading and trailing whitespace from a string in-place.
 */
inline void trim(std::string& s) {
    const auto isSpace = [](unsigned char c) { return std::isspace(c); };
    s.erase(s.begin(),
            std::find_if_not(s.begin(), s.end(), isSpace));
    s.erase(std::find_if_not(s.rbegin(), s.rend(), isSpace).base(),
            s.end());
}

/**
 * @brief Split a search query respecting quoted phrases.
 * Returns the query with quotes intact if it's a phrase query.
 * e.g. `search "producer consumer"` → keeps as phrase
 *      `search thread mutex`         → splits into {"thread","mutex"}
 */
inline std::vector<std::string> splitQuery(const std::string& query) {
    std::vector<std::string> parts;
    std::istringstream iss(query);
    std::string token;
    bool inQuotes = false;
    std::string current;

    for (char ch : query) {
        if (ch == '"') {
            inQuotes = !inQuotes;
            current += ch;
        } else if (std::isspace(static_cast<unsigned char>(ch)) && !inQuotes) {
            if (!current.empty()) {
                parts.push_back(current);
                current.clear();
            }
        } else {
            current += ch;
        }
    }
    if (!current.empty()) parts.push_back(current);
    return parts;
}

/**
 * @brief Format duration in milliseconds to human-readable string.
 */
inline std::string formatDuration(double ms) {
    std::ostringstream oss;
    if (ms < 1000.0) {
        oss << std::fixed << std::setprecision(1) << ms << " ms";
    } else {
        oss << std::fixed << std::setprecision(2) << (ms / 1000.0) << " sec";
    }
    return oss.str();
}

/**
 * @brief Format a large number with comma separators.
 */
inline std::string formatNumber(std::size_t n) {
    std::string s = std::to_string(n);
    int insertPos = static_cast<int>(s.size()) - 3;
    while (insertPos > 0) {
        s.insert(static_cast<std::size_t>(insertPos), ",");
        insertPos -= 3;
    }
    return s;
}

/**
 * @brief Convert bytes to human-readable size string.
 */
inline std::string formatSize(std::uintmax_t bytes) {
    std::ostringstream oss;
    if (bytes < 1024) {
        oss << bytes << " B";
    } else if (bytes < 1024 * 1024) {
        oss << std::fixed << std::setprecision(1) << (bytes / 1024.0) << " KB";
    } else {
        oss << std::fixed << std::setprecision(1) << (bytes / (1024.0 * 1024.0)) << " MB";
    }
    return oss.str();
}

} // namespace utils
