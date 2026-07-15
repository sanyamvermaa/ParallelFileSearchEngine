#include "tokenizer.h"
#include <algorithm>
#include <sstream>
#include <cctype>

Tokenizer::Tokenizer() {
    stopWords_ = {
        "the","is","a","an","and","or","in","of","to","for","it",
        "this","that","with","as","are","was","be","by","at","on",
        "but","not","from","were","been","has","have","had","do",
        "does","did","will","would","could","should","may","might",
        "shall","can","its","if","so","my","we","he","she","they",
        "you","i","me","him","her","us","them","what","which","who",
        "whom","when","where","why","how","all","each","every","both",
        "few","more","most","other","some","such","no","nor","only",
        "own","same","than","too","very","s","t","just","don","about",
        "after","before","up","down","out","over","under","again"
    };
}

std::vector<std::string> Tokenizer::tokenize(const std::string& text) const {
    // Step 1: lowercase + replace non-alphanumeric with space
    std::string cleaned;
    cleaned.reserve(text.size());
    for (char ch : text) {
        if (std::isalnum(static_cast<unsigned char>(ch))) {
            cleaned += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        } else {
            cleaned += ' ';
        }
    }

    // Step 2: split on whitespace, filter stop words and short tokens
    std::vector<std::string> tokens;
    std::istringstream iss(cleaned);
    std::string word;
    while (iss >> word) {
        if (word.size() < 2) continue;            // skip single chars
        if (isStopWord(word)) continue;
        tokens.push_back(std::move(word));
    }

    return tokens;
}

bool Tokenizer::isStopWord(const std::string& word) const {
    return stopWords_.count(word) > 0;
}
