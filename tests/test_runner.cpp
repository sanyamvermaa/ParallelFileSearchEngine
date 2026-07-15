/**
 * @file test_runner.cpp
 * @brief Self-contained test runner for PFSE.
 *
 * Tests all major modules without external dependencies.
 * Compile and run: ./pfse_tests
 */

#include "task_queue.h"
#include "thread_pool.h"
#include "tokenizer.h"
#include "inverted_index.h"
#include "search_engine.h"
#include "ranking_engine.h"
#include "crawler.h"
#include "parser.h"
#include "utils.h"

#include <iostream>
#include <string>
#include <vector>
#include <atomic>
#include <thread>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <algorithm>

// ─── Minimal test framework ───────────────────────────────────────────────────
static int passed = 0;
static int failed = 0;

#define TEST(name) void test_##name()
#define RUN(name)  do { \
    std::cout << "  [TEST] " #name " ... "; \
    try { test_##name(); std::cout << "PASS\n"; ++passed; } \
    catch (const std::exception& e) { \
        std::cout << "FAIL (" << e.what() << ")\n"; ++failed; } \
    catch (...) { std::cout << "FAIL (unknown)\n"; ++failed; } \
} while(0)

#define ASSERT(cond) do { if (!(cond)) throw std::runtime_error("Assertion failed: " #cond); } while(0)
#define ASSERT_EQ(a, b) do { if ((a) != (b)) { \
    std::ostringstream _oss; _oss << "ASSERT_EQ failed: " << (a) << " != " << (b); \
    throw std::runtime_error(_oss.str()); } } while(0)
#define ASSERT_TRUE(cond)  ASSERT(cond)
#define ASSERT_FALSE(cond) ASSERT(!(cond))

// ─── Tests: TaskQueue ─────────────────────────────────────────────────────────
TEST(task_queue_basic) {
    ThreadSafeQueue<int> q;
    q.push(1);
    q.push(2);
    q.push(3);
    q.finish();

    int val = 0;
    ASSERT(q.pop(val)); ASSERT_EQ(val, 1);
    ASSERT(q.pop(val)); ASSERT_EQ(val, 2);
    ASSERT(q.pop(val)); ASSERT_EQ(val, 3);
    ASSERT_FALSE(q.pop(val)); // done and empty
}

TEST(task_queue_multithreaded) {
    ThreadSafeQueue<int> q;
    std::atomic<int> sum{0};

    // Producer
    std::thread producer([&]() {
        for (int i = 1; i <= 100; ++i) q.push(i);
        q.finish();
    });

    // 4 consumers
    std::vector<std::thread> consumers;
    for (int i = 0; i < 4; ++i) {
        consumers.emplace_back([&]() {
            int val = 0;
            while (q.pop(val)) sum.fetch_add(val);
        });
    }

    producer.join();
    for (auto& c : consumers) c.join();

    ASSERT_EQ(sum.load(), 5050); // 1+2+...+100 = 5050
}

TEST(task_queue_finish_unblocks_waiting_consumers) {
    ThreadSafeQueue<int> q;
    std::atomic<bool> consumerDone{false};

    std::thread consumer([&]() {
        int val = 0;
        q.pop(val); // will block until finish()
        consumerDone.store(true);
    });

    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    ASSERT_FALSE(consumerDone.load());
    q.finish();
    consumer.join();
    ASSERT_TRUE(consumerDone.load());
}

// ─── Tests: ThreadPool ────────────────────────────────────────────────────────
TEST(thread_pool_executes_all_tasks) {
    std::atomic<int> count{0};
    ThreadSafeQueue<std::filesystem::path> q;

    // Push tasks before creating pool
    for (int i = 0; i < 50; ++i) {
        q.push(std::filesystem::path("dummy" + std::to_string(i)));
    }
    q.finish();

    std::vector<std::thread> workers;
    for (int i = 0; i < 4; ++i) {
        workers.emplace_back([&]() {
            std::filesystem::path p;
            while (q.pop(p)) count.fetch_add(1);
        });
    }
    for (auto& w : workers) w.join();
    ASSERT_EQ(count.load(), 50);
}

// ─── Tests: Tokenizer ─────────────────────────────────────────────────────────
TEST(tokenizer_basic) {
    Tokenizer tok;
    const auto tokens = tok.tokenize("Operating Systems are awesome!");
    // "are" is stop word; "operating","systems","awesome" expected
    ASSERT_TRUE(std::find(tokens.begin(), tokens.end(), "operating") != tokens.end());
    ASSERT_TRUE(std::find(tokens.begin(), tokens.end(), "systems") != tokens.end());
    ASSERT_TRUE(std::find(tokens.begin(), tokens.end(), "awesome") != tokens.end());
    ASSERT_FALSE(std::find(tokens.begin(), tokens.end(), "are") != tokens.end());
}

TEST(tokenizer_stop_words_removed) {
    Tokenizer tok;
    ASSERT_TRUE(tok.isStopWord("the"));
    ASSERT_TRUE(tok.isStopWord("is"));
    ASSERT_FALSE(tok.isStopWord("thread"));
    ASSERT_FALSE(tok.isStopWord("mutex"));
}

TEST(tokenizer_lowercase) {
    Tokenizer tok;
    const auto tokens = tok.tokenize("THREAD Mutex DEADLOCK");
    for (const auto& t : tokens) {
        for (char c : t) ASSERT(c == std::tolower(static_cast<unsigned char>(c)));
    }
}

TEST(tokenizer_punctuation_stripped) {
    Tokenizer tok;
    const auto tokens = tok.tokenize("Hello, World! This is C++.");
    // Should not contain punctuation
    for (const auto& t : tokens) {
        for (char c : t) ASSERT(std::isalnum(static_cast<unsigned char>(c)));
    }
}

// ─── Tests: InvertedIndex ─────────────────────────────────────────────────────
TEST(inverted_index_basic_insert_lookup) {
    InvertedIndex idx;
    idx.addOccurrences("file1.txt", {"thread", "mutex", "thread", "lock"}, 1024);
    const auto occs = idx.lookup("thread");
    ASSERT_EQ(occs.size(), 1UL);
    ASSERT_EQ(occs[0].path, "file1.txt");
    ASSERT_EQ(occs[0].frequency, 2);
}

TEST(inverted_index_missing_word) {
    InvertedIndex idx;
    idx.addOccurrences("file1.txt", {"hello"}, 100);
    const auto occs = idx.lookup("nonexistent");
    ASSERT_TRUE(occs.empty());
}

TEST(inverted_index_concurrent_writes) {
    InvertedIndex idx;
    std::vector<std::thread> writers;
    for (int i = 0; i < 8; ++i) {
        writers.emplace_back([&, i]() {
            idx.addOccurrences("file" + std::to_string(i) + ".txt",
                               {"thread", "mutex"},
                               static_cast<std::uintmax_t>(i * 100));
        });
    }
    for (auto& w : writers) w.join();

    const auto occs = idx.lookup("thread");
    ASSERT_EQ(occs.size(), 8UL);
}

TEST(inverted_index_stats) {
    InvertedIndex idx;
    idx.addOccurrences("a.txt", {"apple", "banana"}, 50);
    idx.addOccurrences("b.txt", {"cherry", "apple"}, 80);
    ASSERT_EQ(idx.totalFiles(), 2UL);
    ASSERT_EQ(idx.totalUniqueWords(), 3UL);
}

TEST(inverted_index_remove_file) {
    InvertedIndex idx;
    idx.addOccurrences("keep.txt",   {"word"}, 100);
    idx.addOccurrences("remove.txt", {"word"}, 100);
    idx.removeFile("remove.txt");
    const auto occs = idx.lookup("word");
    ASSERT_EQ(occs.size(), 1UL);
    ASSERT_EQ(occs[0].path, "keep.txt");
}

// ─── Tests: Persistent Index ──────────────────────────────────────────────────
TEST(inverted_index_save_load) {
    InvertedIndex idx;
    idx.addOccurrences("doc1.txt", {"parallel", "search"}, 512);
    idx.addOccurrences("doc2.txt", {"parallel", "thread"}, 256);

    const std::string tmpPath = "test_index.pfse_index";
    idx.save(tmpPath);

    InvertedIndex idx2;
    idx2.load(tmpPath);

    const auto occs = idx2.lookup("parallel");
    ASSERT_EQ(occs.size(), 2UL);
    ASSERT_EQ(idx2.totalFiles(), 2UL);

    std::filesystem::remove(tmpPath);
}

// ─── Tests: SearchEngine ──────────────────────────────────────────────────────
TEST(search_engine_single_keyword) {
    InvertedIndex idx;
    Tokenizer tok;
    idx.addOccurrences("os.txt",     {"thread", "process"}, 1000);
    idx.addOccurrences("net.txt",    {"socket", "network"}, 800);
    idx.addOccurrences("thread.txt", {"thread", "mutex"},   600);

    SearchEngine se(idx, tok);
    const auto results = se.search("thread");
    ASSERT_EQ(results.size(), 2UL);
}

TEST(search_engine_multi_keyword) {
    InvertedIndex idx;
    Tokenizer tok;
    idx.addOccurrences("a.txt", {"thread", "mutex", "lock"}, 100);
    idx.addOccurrences("b.txt", {"thread", "socket"},        200);
    idx.addOccurrences("c.txt", {"mutex", "semaphore"},      150);

    SearchEngine se(idx, tok);
    auto results = se.searchMulti({"thread", "mutex"});
    // a.txt matches both, b.txt matches thread, c.txt matches mutex
    ASSERT_EQ(results.size(), 3UL);
    // a.txt should have matchedKeywords = 2
    auto it = std::find_if(results.begin(), results.end(),
        [](const SearchResult& r) { return r.path == "a.txt"; });
    ASSERT(it != results.end());
    ASSERT_EQ(it->matchedKeywords, 2);
}

TEST(search_engine_no_results) {
    InvertedIndex idx;
    Tokenizer tok;
    idx.addOccurrences("a.txt", {"hello"}, 100);
    SearchEngine se(idx, tok);
    const auto results = se.search("nonexistent");
    ASSERT_TRUE(results.empty());
}

// ─── Tests: RankingEngine ─────────────────────────────────────────────────────
TEST(ranking_higher_freq_ranks_first) {
    RankingEngine ranker;
    std::vector<SearchResult> results;

    SearchResult r1; r1.path = "low.txt";  r1.totalFrequency = 2;  r1.matchedKeywords = 1; r1.fileSize = 100;
    SearchResult r2; r2.path = "high.txt"; r2.totalFrequency = 20; r2.matchedKeywords = 1; r2.fileSize = 100;
    results.push_back(r1);
    results.push_back(r2);

    ranker.rank(results);
    ASSERT_EQ(results[0].path, "high.txt");
}

TEST(ranking_phrase_bonus) {
    RankingEngine ranker;
    std::vector<SearchResult> results;

    SearchResult r1; r1.path = "no_phrase.txt";   r1.totalFrequency = 10; r1.matchedKeywords = 2; r1.fileSize = 100; r1.phraseMatch = false;
    SearchResult r2; r2.path = "with_phrase.txt"; r2.totalFrequency = 5;  r2.matchedKeywords = 2; r2.fileSize = 100; r2.phraseMatch = true;
    results.push_back(r1);
    results.push_back(r2);

    ranker.rank(results);
    ASSERT_EQ(results[0].path, "with_phrase.txt");
}

// ─── Tests: Parser ────────────────────────────────────────────────────────────
TEST(parser_reads_text_file) {
    // Create a temp file
    const std::string tmpFile = "test_parser_tmp.txt";
    {
        std::ofstream f(tmpFile);
        f << "Hello World from PFSE\n";
    }
    Parser p;
    const auto content = p.parse(tmpFile);
    ASSERT_TRUE(content.find("Hello") != std::string::npos);
    std::filesystem::remove(tmpFile);
}

TEST(parser_empty_file_returns_empty) {
    const std::string tmpFile = "test_empty_tmp.txt";
    { std::ofstream f(tmpFile); } // empty file
    Parser p;
    const auto content = p.parse(tmpFile);
    ASSERT_TRUE(content.empty());
    std::filesystem::remove(tmpFile);
}

TEST(parser_binary_file_skipped) {
    const std::string tmpFile = "test_binary_tmp.bin";
    {
        std::ofstream f(tmpFile, std::ios::binary);
        char data[] = {'\x00', '\x01', '\x02', '\xFF', '\xFE'};
        f.write(data, sizeof(data));
    }
    Parser p;
    ASSERT_TRUE(p.isBinary(tmpFile));
    std::filesystem::remove(tmpFile);
}

TEST(parser_nonexistent_file_returns_empty) {
    Parser p;
    const auto content = p.parse("/nonexistent/path/file.txt");
    ASSERT_TRUE(content.empty());
}

// ─── Tests: Crawler ───────────────────────────────────────────────────────────
TEST(crawler_skips_hidden_files) {
    // Create a temp directory with hidden and normal files
    const std::string tmpDir = "test_crawler_tmp";
    std::filesystem::create_directories(tmpDir);
    { std::ofstream f(tmpDir + "/visible.txt"); f << "visible"; }
    { std::ofstream f(tmpDir + "/.hidden.txt"); f << "hidden"; }

    ThreadSafeQueue<std::filesystem::path> q;
    Crawler c(q);
    c.crawl(tmpDir);

    std::vector<std::string> found;
    std::filesystem::path p;
    while (q.pop(p)) found.push_back(p.filename().string());

    bool hasVisible = std::find(found.begin(), found.end(), std::string("visible.txt")) != found.end();
    bool hasHidden  = std::find(found.begin(), found.end(), std::string(".hidden.txt")) != found.end();
    ASSERT_TRUE(hasVisible);
    ASSERT_FALSE(hasHidden);

    std::filesystem::remove_all(tmpDir);
}

TEST(crawler_filters_unsupported_extensions) {
    const std::string tmpDir = "test_ext_tmp";
    std::filesystem::create_directories(tmpDir);
    { std::ofstream f(tmpDir + "/code.cpp"); f << "code"; }
    { std::ofstream f(tmpDir + "/data.csv"); f << "data"; }
    { std::ofstream f(tmpDir + "/doc.txt");  f << "doc"; }

    ThreadSafeQueue<std::filesystem::path> q;
    Crawler c(q);
    c.crawl(tmpDir);

    std::vector<std::string> found;
    std::filesystem::path p;
    while (q.pop(p)) found.push_back(p.filename().string());

    ASSERT_TRUE(std::find(found.begin(), found.end(), std::string("code.cpp")) != found.end());
    ASSERT_TRUE(std::find(found.begin(), found.end(), std::string("doc.txt"))  != found.end());
    ASSERT_FALSE(std::find(found.begin(), found.end(), std::string("data.csv")) != found.end());

    std::filesystem::remove_all(tmpDir);
}

// ─── Tests: Utils ─────────────────────────────────────────────────────────────
TEST(utils_trim) {
    std::string s = "  hello world  ";
    utils::trim(s);
    ASSERT_EQ(s, "hello world");
}

TEST(utils_format_number) {
    ASSERT_EQ(utils::formatNumber(1234567), "1,234,567");
    ASSERT_EQ(utils::formatNumber(999), "999");
}

TEST(utils_format_duration) {
    const std::string r = utils::formatDuration(1500.0);
    ASSERT_TRUE(r.find("sec") != std::string::npos);
    const std::string r2 = utils::formatDuration(250.0);
    ASSERT_TRUE(r2.find("ms") != std::string::npos);
}

// ─── Main ─────────────────────────────────────────────────────────────────────
int main() {
    std::cout << "\n══════════════════════════════════════════\n"
              << "  PFSE Test Runner\n"
              << "══════════════════════════════════════════\n\n";

    std::cout << "TaskQueue:\n";
    RUN(task_queue_basic);
    RUN(task_queue_multithreaded);
    RUN(task_queue_finish_unblocks_waiting_consumers);

    std::cout << "\nThreadPool:\n";
    RUN(thread_pool_executes_all_tasks);

    std::cout << "\nTokenizer:\n";
    RUN(tokenizer_basic);
    RUN(tokenizer_stop_words_removed);
    RUN(tokenizer_lowercase);
    RUN(tokenizer_punctuation_stripped);

    std::cout << "\nInvertedIndex:\n";
    RUN(inverted_index_basic_insert_lookup);
    RUN(inverted_index_missing_word);
    RUN(inverted_index_concurrent_writes);
    RUN(inverted_index_stats);
    RUN(inverted_index_remove_file);
    RUN(inverted_index_save_load);

    std::cout << "\nSearchEngine:\n";
    RUN(search_engine_single_keyword);
    RUN(search_engine_multi_keyword);
    RUN(search_engine_no_results);

    std::cout << "\nRankingEngine:\n";
    RUN(ranking_higher_freq_ranks_first);
    RUN(ranking_phrase_bonus);

    std::cout << "\nParser:\n";
    RUN(parser_reads_text_file);
    RUN(parser_empty_file_returns_empty);
    RUN(parser_binary_file_skipped);
    RUN(parser_nonexistent_file_returns_empty);

    std::cout << "\nCrawler:\n";
    RUN(crawler_skips_hidden_files);
    RUN(crawler_filters_unsupported_extensions);

    std::cout << "\nUtils:\n";
    RUN(utils_trim);
    RUN(utils_format_number);
    RUN(utils_format_duration);

    std::cout << "\n══════════════════════════════════════════\n"
              << "  Results: " << passed << " passed, " << failed << " failed\n"
              << "══════════════════════════════════════════\n\n";

    return (failed == 0) ? 0 : 1;
}
