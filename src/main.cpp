#include "engine.h"
#include "benchmark.h"
#include "utils.h"

#include <iostream>
#include <string>
#include <vector>
#include <iomanip>
#include <algorithm>
#include <cstring>

// ─── ANSI Color Codes ─────────────────────────────────────────────────────────
#ifdef _WIN32
#define ANSI_SUPPORTED false
#else
#define ANSI_SUPPORTED true
#endif

static const char* CYAN   = ANSI_SUPPORTED ? "\033[36m"  : "";
static const char* GREEN  = ANSI_SUPPORTED ? "\033[32m"  : "";
static const char* YELLOW = ANSI_SUPPORTED ? "\033[33m"  : "";
static const char* BOLD   = ANSI_SUPPORTED ? "\033[1m"   : "";
static const char* RESET  = ANSI_SUPPORTED ? "\033[0m"   : "";
static const char* RED    = ANSI_SUPPORTED ? "\033[31m"  : "";
static const char* DIM    = ANSI_SUPPORTED ? "\033[2m"   : "";

// ─── Help ─────────────────────────────────────────────────────────────────────
static void printHelp() {
    std::cout << "\n"
        << BOLD << "  PFSE — Parallel File Search Engine\n" << RESET
        << "  ─────────────────────────────────────────────────────────\n"
        << CYAN  << "  search <word>              " << RESET << "Single keyword search\n"
        << CYAN  << "  search <w1> <w2> ...       " << RESET << "Multi-keyword search\n"
        << CYAN  << "  search \"phrase here\"       " << RESET << "Exact phrase search\n"
        << CYAN  << "  suggest <prefix>           " << RESET << "Autocomplete suggestions\n"
        << CYAN  << "  stats                      " << RESET << "Show index statistics\n"
        << CYAN  << "  benchmark                  " << RESET << "Run thread benchmark\n"
        << CYAN  << "  save <file>                " << RESET << "Save index to disk\n"
        << CYAN  << "  load <file>                " << RESET << "Load index from disk\n"
        << CYAN  << "  watch [interval_sec]       " << RESET << "Start file watcher\n"
        << CYAN  << "  unwatch                    " << RESET << "Stop file watcher\n"
        << CYAN  << "  help                       " << RESET << "Show this help\n"
        << CYAN  << "  quit / exit                " << RESET << "Exit PFSE\n"
        << "  ─────────────────────────────────────────────────────────\n\n";
}

// ─── Print Results ────────────────────────────────────────────────────────────
static void printResults(const std::vector<SearchResult>& results) {
    if (results.empty()) {
        std::cout << YELLOW << "  No results found.\n" << RESET;
        return;
    }

    const int show = std::min(static_cast<int>(results.size()), 20);
    std::cout << "\n"
              << GREEN << BOLD << "  " << results.size() << " result(s) found"
              << RESET;
    if (static_cast<int>(results.size()) > show) {
        std::cout << " (showing top " << show << ")";
    }
    std::cout << "\n\n";

    for (int i = 0; i < show; ++i) {
        const auto& r = results[static_cast<std::size_t>(i)];
        std::cout << BOLD << "  " << (i + 1) << ". " << RESET
                  << r.path << "\n";
        std::cout << DIM
                  << "     Score: " << std::fixed << std::setprecision(1) << r.score
                  << "  │  Freq: " << r.totalFrequency
                  << "  │  Keywords matched: " << r.matchedKeywords
                  << "  │  Size: " << utils::formatSize(r.fileSize);
        if (r.phraseMatch) std::cout << "  │  " << GREEN << "★ Phrase match" << RESET;
        std::cout << "\n" << RESET;
    }
    std::cout << "\n";
}

// ─── Print Stats ──────────────────────────────────────────────────────────────
static void printStats(const Stats& s) {
    std::cout << "\n"
        << BOLD << "  ╔══════════════════════════════════════╗\n"
        << "  ║        Index Statistics              ║\n"
        << "  ╠══════════════════════════════════════╣\n" << RESET
        << "  ║  Files indexed   : " << std::setw(16) << utils::formatNumber(s.totalFiles) << " ║\n"
        << "  ║  Unique words    : " << std::setw(16) << utils::formatNumber(s.totalUniqueWords) << " ║\n"
        << "  ║  Total tokens    : " << std::setw(16) << utils::formatNumber(s.totalTokens) << " ║\n"
        << "  ║  Build time      : " << std::setw(16) << utils::formatDuration(s.indexBuildMs) << " ║\n"
        << "  ║  Threads used    : " << std::setw(16) << s.numThreadsUsed << " ║\n"
        << BOLD << "  ╚══════════════════════════════════════╝\n" << RESET;

    if (!s.topTerms.empty()) {
        std::cout << "\n" << BOLD << "  Top 10 Terms:\n" << RESET;
        for (std::size_t i = 0; i < s.topTerms.size(); ++i) {
            std::cout << "  " << (i + 1) << ". " << CYAN << s.topTerms[i].first
                      << RESET << " (" << s.topTerms[i].second << ")\n";
        }
    }
    std::cout << "\n";
}

// ─── Main ─────────────────────────────────────────────────────────────────────
int main(int argc, char* argv[]) {
    std::cout << BOLD << CYAN
        << "\n  ██████╗ ███████╗███████╗███████╗\n"
           "  ██╔══██╗██╔════╝██╔════╝██╔════╝\n"
           "  ██████╔╝█████╗  ███████╗█████╗  \n"
           "  ██╔═══╝ ██╔══╝  ╚════██║██╔══╝  \n"
           "  ██║     ██║     ███████║███████╗\n"
           "  ╚═╝     ╚═╝     ╚══════╝╚══════╝\n"
        << RESET
        << BOLD << "  Parallel File Search Engine  v1.0\n" << RESET
        << "  C++17 │ Multithreaded │ Inverted Index\n\n";

    // Parse CLI arguments
    std::string rootPath;
    std::string loadIndexPath;
    std::size_t numThreads = 0;  // 0 = auto (hardware_concurrency)
    bool runBenchmarkOnStart = false;
    bool watchOnStart = false;
    int watchInterval = 5;

    for (int i = 1; i < argc; ++i) {
        const std::string arg(argv[i]);
        if (arg == "--threads" && i + 1 < argc) {
            numThreads = static_cast<std::size_t>(std::stoul(argv[++i]));
        } else if (arg == "--load-index" && i + 1 < argc) {
            loadIndexPath = argv[++i];
        } else if (arg == "--benchmark") {
            runBenchmarkOnStart = true;
        } else if (arg == "--watch") {
            watchOnStart = true;
            if (i + 1 < argc && std::isdigit(static_cast<unsigned char>(argv[i + 1][0]))) {
                watchInterval = std::stoi(argv[++i]);
            }
        } else if (arg == "--help" || arg == "-h") {
            std::cout << "Usage: ./pfse <root_dir> [options]\n"
                      << "  --threads N         Number of worker threads\n"
                      << "  --load-index FILE   Load a saved index instead of re-scanning\n"
                      << "  --benchmark         Run benchmark on startup\n"
                      << "  --watch [SECS]      Start file watcher (default: 5s interval)\n";
            return 0;
        } else if (arg[0] != '-') {
            rootPath = arg;
        }
    }

    if (rootPath.empty() && loadIndexPath.empty()) {
        std::cerr << RED << "Usage: ./pfse <root_directory> [--threads N] "
                  << "[--load-index FILE] [--benchmark] [--watch]\n" << RESET;
        return 1;
    }

    // Create engine
    Engine engine(numThreads);

    if (!loadIndexPath.empty()) {
        try {
            std::cout << "[Engine] Loading index from " << loadIndexPath << "...\n";
            engine.loadIndex(loadIndexPath);
        } catch (const std::exception& e) {
            std::cerr << RED << "[Engine] Failed to load index: " << e.what()
                      << "\n" << RESET;
            if (!rootPath.empty()) {
                std::cout << "[Engine] Falling back to scanning " << rootPath << "\n";
                engine.buildIndex(rootPath);
            }
        }
    } else if (!rootPath.empty()) {
        std::cout << "[Engine] Scanning " << rootPath << " with "
                  << (numThreads == 0 ? std::thread::hardware_concurrency() : numThreads)
                  << " thread(s)...\n";
        engine.buildIndex(rootPath);
    }

    // Optional benchmark on startup
    if (runBenchmarkOnStart && !rootPath.empty()) {
        std::cout << "[Benchmark] Running benchmark...\n";
        const auto results = Benchmark::run(rootPath);
        Benchmark::printReport(results);
    }

    // Optional file watcher on startup
    if (watchOnStart) {
        engine.startWatcher(watchInterval);
    }

    printHelp();

    // ─── REPL ────────────────────────────────────────────────────────────────
    std::string line;
    std::cout << BOLD << CYAN << "pfse> " << RESET;

    while (std::getline(std::cin, line)) {
        utils::trim(line);
        if (line.empty()) {
            std::cout << BOLD << CYAN << "pfse> " << RESET;
            continue;
        }

        // Tokenize command
        const std::string cmd = line.substr(0, line.find(' '));
        const std::string rest = (line.size() > cmd.size() + 1)
                                 ? line.substr(cmd.size() + 1)
                                 : "";

        if (cmd == "quit" || cmd == "exit" || cmd == "q") {
            engine.stopWatcher();
            std::cout << GREEN << "Goodbye!\n" << RESET;
            break;

        } else if (cmd == "help" || cmd == "h") {
            printHelp();

        } else if (cmd == "search" || cmd == "s") {
            if (rest.empty()) {
                std::cout << YELLOW << "  Usage: search <query> or search \"phrase\"\n" << RESET;
            } else {
                const auto results = engine.search(rest);
                printResults(results);
            }

        } else if (cmd == "suggest") {
            if (rest.empty()) {
                std::cout << YELLOW << "  Usage: suggest <prefix>\n" << RESET;
            } else {
                const auto suggestions = engine.suggest(rest);
                if (suggestions.empty()) {
                    std::cout << YELLOW << "  No suggestions for \"" << rest << "\"\n" << RESET;
                } else {
                    std::cout << "\n  Suggestions for \"" << CYAN << rest << RESET << "\":\n";
                    for (const auto& s : suggestions) {
                        std::cout << "    → " << s << "\n";
                    }
                    std::cout << "\n";
                }
            }

        } else if (cmd == "stats") {
            printStats(engine.getStats());

        } else if (cmd == "benchmark") {
            if (rootPath.empty()) {
                std::cout << RED << "  No root path provided. Restart with a directory.\n" << RESET;
            } else {
                std::cout << "[Benchmark] Running (this may take a moment)...\n";
                const auto bResults = Benchmark::run(rootPath);
                Benchmark::printReport(bResults);
            }

        } else if (cmd == "save") {
            if (rest.empty()) {
                std::cout << YELLOW << "  Usage: save <filepath>\n" << RESET;
            } else {
                try {
                    engine.saveIndex(rest);
                    std::cout << GREEN << "  Index saved to " << rest << "\n" << RESET;
                } catch (const std::exception& e) {
                    std::cout << RED << "  Error: " << e.what() << "\n" << RESET;
                }
            }

        } else if (cmd == "load") {
            if (rest.empty()) {
                std::cout << YELLOW << "  Usage: load <filepath>\n" << RESET;
            } else {
                try {
                    engine.loadIndex(rest);
                    std::cout << GREEN << "  Index loaded from " << rest << "\n" << RESET;
                } catch (const std::exception& e) {
                    std::cout << RED << "  Error: " << e.what() << "\n" << RESET;
                }
            }

        } else if (cmd == "watch") {
            int interval = watchInterval;
            if (!rest.empty()) {
                try { interval = std::stoi(rest); } catch (...) {}
            }
            engine.startWatcher(interval);
            std::cout << GREEN << "  File watcher started (interval: " << interval << "s)\n" << RESET;

        } else if (cmd == "unwatch") {
            engine.stopWatcher();
            std::cout << GREEN << "  File watcher stopped\n" << RESET;

        } else {
            std::cout << RED << "  Unknown command: \"" << cmd
                      << "\". Type 'help' for usage.\n" << RESET;
        }

        std::cout << BOLD << CYAN << "pfse> " << RESET;
    }

    return 0;
}
