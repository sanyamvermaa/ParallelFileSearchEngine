#include "parser.h"
#include <fstream>
#include <sstream>
#include <iostream>
#include <array>
#include <system_error>

bool Parser::isBinary(const std::filesystem::path& filePath) const {
    std::ifstream file(filePath, std::ios::binary);
    if (!file.is_open()) return false;

    std::array<char, 512> buf{};
    file.read(buf.data(), static_cast<std::streamsize>(buf.size()));
    const std::streamsize bytesRead = file.gcount();

    for (std::streamsize i = 0; i < bytesRead; ++i) {
        if (buf[static_cast<std::size_t>(i)] == '\0') return true;
    }
    return false;
}

std::string Parser::parse(const std::filesystem::path& filePath) const {
    // Check existence and size first
    std::error_code ec;
    const auto fileSize = std::filesystem::file_size(filePath, ec);
    if (ec) return "";                      // permission denied or missing
    if (fileSize == 0) return "";           // empty file
    if (fileSize > MAX_FILE_SIZE) {
        std::cerr << "[Parser] Skipping large file (>50MB): " << filePath << "\n";
        return "";
    }

    // Binary detection
    if (isBinary(filePath)) return "";

    // Stream content line by line to handle encoding errors gracefully
    std::ifstream file(filePath);
    if (!file.is_open()) return "";

    std::ostringstream oss;
    std::string line;
    while (std::getline(file, line)) {
        // Replace invalid UTF-8 / non-printable chars with space
        for (char& ch : line) {
            // Keep printable ASCII, tabs, newlines; replace others with space
            const unsigned char uc = static_cast<unsigned char>(ch);
            if (uc < 0x09 || (uc > 0x0D && uc < 0x20 && uc != 0x1B)) {
                ch = ' ';
            }
        }
        oss << line << ' ';
    }

    if (file.bad()) {
        std::cerr << "[Parser] Read error: " << filePath << "\n";
    }

    return oss.str();
}
