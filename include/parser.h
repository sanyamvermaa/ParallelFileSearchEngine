#pragma once

#include <filesystem>
#include <string>

/**
 * @brief File parser that reads text files safely.
 *
 * Detects and skips binary files, handles encoding errors,
 * large files (streamed line-by-line), empty files, and
 * permission-denied errors — never throws to caller.
 */
class Parser {
public:
    Parser() = default;

    /**
     * @brief Parse a file and return its text content.
     * @return File content as string, or empty string on any error/skip.
     */
    std::string parse(const std::filesystem::path& filePath) const;

    /**
     * @brief Check if a file appears to be binary.
     * Reads first 512 bytes and checks for null bytes.
     */
    bool isBinary(const std::filesystem::path& filePath) const;

    /// Maximum file size to index (files larger than this are skipped). 50 MB.
    static constexpr std::uintmax_t MAX_FILE_SIZE = 50ULL * 1024 * 1024;
};
