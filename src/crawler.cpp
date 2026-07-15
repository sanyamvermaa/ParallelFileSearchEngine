#include "crawler.h"
#include <stdexcept>
#include <iostream>

const std::unordered_set<std::string> Crawler::SUPPORTED_EXTENSIONS = {
    ".txt", ".cpp", ".py", ".java", ".md",
    ".h", ".hpp", ".c", ".cs", ".js", ".ts", ".go", ".rs", ".rb", ".sh"
};

Crawler::Crawler(ThreadSafeQueue<std::filesystem::path>& queue)
    : queue_(queue) {}

void Crawler::crawl(const std::filesystem::path& rootPath) {
    filesFound_.store(0);
    filesSkipped_.store(0);

    if (!std::filesystem::exists(rootPath)) {
        queue_.finish();
        throw std::invalid_argument("Crawler: path does not exist: " + rootPath.string());
    }
    if (!std::filesystem::is_directory(rootPath)) {
        // Single file mode
        if (isSupportedExtension(rootPath) && !isHidden(rootPath)) {
            queue_.push(rootPath);
            ++filesFound_;
        }
        queue_.finish();
        return;
    }

    // Use recursive_directory_iterator with skip_permission_denied
    // follow_directory_symlinks = false prevents infinite loops from symlinks
    std::filesystem::directory_options opts =
        std::filesystem::directory_options::skip_permission_denied;

    try {
        for (auto it = std::filesystem::recursive_directory_iterator(
                 rootPath, opts);
             it != std::filesystem::recursive_directory_iterator(); ++it) {
            try {
                const auto& entry = *it;

                // Disable recursion into hidden directories
                if (entry.is_directory() && isHidden(entry.path())) {
                    it.disable_recursion_pending();
                    ++filesSkipped_;
                    continue;
                }

                // Skip symbolic links to avoid loops
                if (std::filesystem::is_symlink(entry.path())) {
                    ++filesSkipped_;
                    continue;
                }

                if (!entry.is_regular_file()) continue;

                if (isHidden(entry.path())) {
                    ++filesSkipped_;
                    continue;
                }

                if (!isSupportedExtension(entry.path())) {
                    ++filesSkipped_;
                    continue;
                }

                queue_.push(entry.path());
                ++filesFound_;

            } catch (const std::filesystem::filesystem_error& e) {
                // Log and continue — never crash
                std::cerr << "[Crawler] Warning: " << e.what() << "\n";
                ++filesSkipped_;
            }
        }
    } catch (const std::filesystem::filesystem_error& e) {
        std::cerr << "[Crawler] Error iterating directory: " << e.what() << "\n";
    }

    queue_.finish();
}

bool Crawler::isHidden(const std::filesystem::path& p) const {
    const std::string name = p.filename().string();
    return !name.empty() && name[0] == '.';
}

bool Crawler::isSupportedExtension(const std::filesystem::path& p) const {
    const std::string ext = p.extension().string();
    return SUPPORTED_EXTENSIONS.count(ext) > 0;
}
