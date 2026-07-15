# Parallel File Search Engine (PFSE)

> A production-quality multithreaded file indexing and search engine built in C++17.
> Designed to demonstrate advanced OS and concurrency concepts in technical interviews.

---

## Overview

PFSE recursively scans directory trees, indexes file contents using an **inverted index**, and provides fast keyword-based search with ranking. The system is built around a classic **producer-consumer** architecture with a fixed-size thread pool, thread-safe task queue, and readers-writer locking on the shared index.

**Key capabilities:**
- Multi-threaded indexing with configurable thread count
- Single keyword, multi-keyword, and exact phrase search
- TF-based result ranking
- Persistent index (save/load to disk)
- File watching (auto-detects changes and re-indexes)
- Search suggestions (prefix autocomplete)
- Live benchmarking across 1/2/4/8 threads
- Interactive REPL with full command interface

---

## Architecture

```
                     ┌─────────────────────┐
                     │  Directory Traverser │  (Producer Thread)
                     │     std::filesystem  │
                     └──────────┬──────────┘
                                │  push(path)
                                ▼
                     ┌─────────────────────┐
                     │    Task Queue        │  ThreadSafeQueue<path>
                     │  mutex + cond_var   │  — No busy waiting
                     │  graceful shutdown  │  — finish() unblocks all
                     └──────────┬──────────┘
                                │  pop(path)
              ┌─────────────────┼──────────────────┐
              ▼                 ▼                   ▼
        ┌──────────┐     ┌──────────┐        ┌──────────┐
        │ Worker 1 │     │ Worker 2 │   ...  │ Worker N │  (Consumer Threads)
        └────┬─────┘     └────┬─────┘        └────┬─────┘
             │                │                    │
             └────────────────┼────────────────────┘
                              │
                     ┌────────┴────────┐
                     │   File Parser   │  — Binary detection
                     │                 │  — Large file streaming
                     └────────┬────────┘
                              │
                     ┌────────┴────────┐
                     │   Tokenizer     │  — Lowercase
                     │                 │  — Strip punctuation
                     │                 │  — Remove stop words
                     └────────┬────────┘
                              │  addOccurrences()
                              ▼
                     ┌─────────────────────────────────┐
                     │        Inverted Index            │
                     │  unordered_map<word,             │
                     │    vector<FileOccurrence>>       │
                     │  std::shared_mutex (R/W lock)    │
                     └────────┬────────────────────────┘
                              │
              ┌───────────────┼─────────────────┐
              ▼               ▼                  ▼
       ┌────────────┐  ┌──────────────┐  ┌─────────────┐
       │   Keyword  │  │ Multi-keyword│  │   Phrase    │
       │   Search   │  │   Search     │  │   Search    │
       └──────┬─────┘  └──────┬───────┘  └──────┬──────┘
              └───────────────┼──────────────────┘
                              │
                     ┌────────┴────────┐
                     │ Ranking Engine  │  — Score = freq_weight × freq
                     │                 │           + match_weight × matched_kw
                     │                 │           - size_penalty × log2(size)
                     │                 │           + phrase_bonus (if phrase match)
                     └─────────────────┘
```

---

## Threading Model

### Thread Types
| Thread | Role | Count |
|--------|------|-------|
| Main thread | REPL, orchestration | 1 |
| Producer (Crawler) | Directory traversal, task enqueue | 1 |
| Workers (Thread Pool) | Parse → Tokenize → Index | N (configurable) |
| File Watcher | Background polling for file changes | 0 or 1 |

### Thread Pool Design

Workers are created **once** at startup — no per-task thread creation overhead. Each worker runs an infinite loop calling `ThreadSafeQueue::pop()`, which **blocks via `condition_variable::wait()`** until a task is available. This is a true blocking wait with **no busy spinning**.

```
Worker loop:
  while (queue.pop(task)) {  ← blocks here until task available or queue.finish()
      process(task);
  }
  // exits cleanly when queue is done and empty
```

---

## Producer-Consumer Pattern

```
Producer (Crawler)              Consumer (Worker Thread)
─────────────────               ───────────────────────
crawl(rootPath)                 while queue.pop(path):
  for file in directory:            content = parser.parse(path)
    queue.push(file)      ───────>  tokens  = tokenizer.tokenize(content)
queue.finish()            signals   index.addOccurrences(...)
                          ───────>
                                 (exits cleanly after finish+empty)
```

- **`queue.push()`** — holds lock, enqueues, calls `notify_one()` to wake one worker
- **`queue.pop()`** — holds lock, calls `wait(lock, predicate)` — sleeps if empty and not done
- **`queue.finish()`** — sets `done=true`, calls `notify_all()` — all workers drain remaining tasks then exit
- **No busy waiting** — all waits are `condition_variable`-based

---

## Synchronization Strategy

### TaskQueue
```cpp
std::mutex          mutex_;       // protects queue_
std::condition_variable cv_;      // sleep/wake workers
std::atomic<bool>   done_;        // signals shutdown
```

### InvertedIndex
```cpp
std::shared_mutex   mutex_;       // readers-writer lock
```
- **Multiple concurrent readers** (search queries) via `std::shared_lock`
- **Exclusive writer** (index updates from workers) via `std::unique_lock`
- This maximizes search throughput when indexing is complete

### File Watcher
```cpp
std::atomic<bool>   watcherRunning_;  // stop flag — atomic, no lock needed
std::mutex          watcherMutex_;    // protects fileModTimes_ snapshot
```

---

## Complexity Analysis

### Index Build
| Operation | Complexity |
|-----------|-----------|
| Directory traversal | O(F) — F = total files |
| Per-file tokenization | O(W) — W = words in file |
| Index insertion (hash map) | O(1) amortized |
| **Total build** | **O(F × W / N)** with N threads |

### Search
| Operation | Complexity |
|-----------|-----------|
| Single keyword lookup | O(1) average (hash map) |
| Multi-keyword (K words) | O(K × R) — R = avg results per word |
| Phrase search | O(K × P) — P = positions per word |
| Ranking (sort) | O(R log R) |

### Space
| Component | Space |
|-----------|-------|
| Inverted index | O(V × D) — V = vocabulary, D = avg docs per word |
| Position arrays | O(total tokens) |
| File mod-time map (watcher) | O(F) |

---

## Project Structure

```
ParallelFileSearchEngine/
├── src/
│   ├── main.cpp           — Interactive REPL
│   ├── engine.cpp         — Orchestrator (ties all modules)
│   ├── crawler.cpp        — Directory traverser (Producer)
│   ├── thread_pool.cpp    — Fixed-size worker pool (Consumer)
│   ├── task_queue.cpp     — Thread-safe queue
│   ├── parser.cpp         — File reader (binary-safe)
│   ├── tokenizer.cpp      — Text normalizer
│   ├── inverted_index.cpp — Core data structure (R/W locked)
│   ├── search_engine.cpp  — Keyword/multi/phrase search
│   ├── ranking_engine.cpp — Result scorer and sorter
│   ├── benchmark.cpp      — Multi-thread performance tests
│   └── utils.cpp          — String/formatting helpers
├── include/               — Header files (one per module)
├── tests/
│   └── test_runner.cpp    — Self-contained test suite (25+ tests)
├── examples/              — Sample files for demo indexing
├── docs/
├── screenshots/
├── CMakeLists.txt
└── .gitignore
```

---

## Build Instructions

### Prerequisites
- g++ with C++17 support (GCC 8+ or Clang 7+)
- CMake 3.16+
- `pthread` (Linux/macOS) — already linked by CMake

### Standard Build
```bash
# Clone/enter project directory
cd ParallelFileSearchEngine

# Configure
cmake -B build -DCMAKE_BUILD_TYPE=Release

# Build (all cores)
cmake --build build -j$(nproc)

# Run
./build/pfse ./examples
```

### Debug Build with AddressSanitizer
```bash
cmake -B build_asan -DCMAKE_BUILD_TYPE=Debug -DENABLE_ASAN=ON
cmake --build build_asan
./build_asan/pfse ./examples
```

### Run Tests
```bash
./build/pfse_tests
```

---

## Execution Examples

### Start and Index a Directory
```bash
./pfse /home/user/documents --threads 8
```
```
[Engine] Scanning /home/user/documents with 8 thread(s)...
[Engine] Indexed 1,823 files, 5,241,920 tokens in 2.31 sec using 8 thread(s)

pfse>
```

### Keyword Search
```
pfse> search thread
  3 result(s) found

  1. /docs/os_notes.txt
     Score: 45.2  │  Freq: 12  │  Keywords matched: 1  │  Size: 4.2 KB

  2. /cpp/thread_demo.cpp
     Score: 31.8  │  Freq: 7   │  Keywords matched: 1  │  Size: 1.1 KB
```

### Multi-Keyword Search
```
pfse> search producer consumer
  2 result(s) found

  1. /docs/os_notes.txt       (score: 98.4, keywords matched: 2)
  2. /cpp/thread_demo.cpp     (score: 44.0, keywords matched: 1)
```

### Phrase Search
```
pfse> search "producer consumer"
  1 result(s) found

  1. /docs/os_notes.txt   ★ Phrase match
```

### Autocomplete Suggestions
```
pfse> suggest threa
  Suggestions for "threa":
    → thread
    → threads
    → threadpool
    → threadlocal
```

### Statistics
```
pfse> stats
  ╔══════════════════════════════════════╗
  ║        Index Statistics              ║
  ╠══════════════════════════════════════╣
  ║  Files indexed   :            1,823  ║
  ║  Unique words    :           42,816  ║
  ║  Total tokens    :        5,241,920  ║
  ║  Build time      :          2.31 sec ║
  ║  Threads used    :                8  ║
  ╚══════════════════════════════════════╝

  Top 10 Terms:
  1. thread (12,405)
  2. mutex   (8,921)
  ...
```

### Persistent Index
```
pfse> save myindex.pfse_index
  Index saved to myindex.pfse_index

# Later:
./pfse --load-index myindex.pfse_index
```

---

## Benchmark Results

*Example run on an 8-core machine indexing ~1,800 files:*

```
╔══════════════════════════════════════════════════════════════════╗
║              PFSE Benchmark Report                              ║
╠═════════╦═══════════╦══════════════╦══════════════╦════════════╣
║ Threads ║   Files   ║    Words     ║  Time (ms)   ║  Speedup   ║
╠═════════╬═══════════╬══════════════╬══════════════╬════════════╣
║       1 ║      1823 ║      5241920 ║     9248.0   ║   1.00x   ║
║       2 ║      1823 ║      5241920 ║     4981.0   ║   1.86x   ║
║       4 ║      1823 ║      5241920 ║     2683.0   ║   3.45x   ║
║       8 ║      1823 ║      5241920 ║     1621.0   ║   5.70x   ║
╚═════════╩═══════════╩══════════════╩══════════════╩════════════╝
```

*(Speedup < linear due to I/O bottleneck and index write contention.)*

---

## Interview Topics Covered

| Topic | Where demonstrated |
|-------|--------------------|
| Process vs Thread | Architecture diagram + threading model |
| Thread pool | `thread_pool.cpp` — fixed workers, amortized creation cost |
| Producer-consumer | Crawler (producer) + ThreadPool (consumers) |
| Mutex | `std::mutex` in TaskQueue; `std::unique_lock` in InvertedIndex |
| Condition variable | TaskQueue — blocks without busy-waiting |
| Shared mutex (R/W lock) | InvertedIndex — concurrent readers, exclusive writer |
| Race condition prevention | All shared state protected by appropriate locks |
| Critical section | `addOccurrences()` — exclusive lock around index update |
| Deadlock prevention | Single mutex per object, RAII lock guards throughout |
| Lock granularity | Per-word locking avoided; per-index shared_mutex used |
| File system traversal | `std::filesystem::recursive_directory_iterator` |
| Inverted index | `unordered_map<string, vector<FileOccurrence>>` |
| Time complexity | Documented in Complexity Analysis section |
| Benchmarking methodology | `benchmark.cpp` — wall-clock, multiple runs, speedup |
| Graceful shutdown | `queue.finish()` → `notify_all()` → workers drain and exit |

---

## Advanced Features

| Feature | Implementation |
|---------|----------------|
| Multi-keyword search | Union of per-keyword results, ranked by coverage |
| Phrase search | Position-based adjacency check in FileOccurrence::positions |
| Persistent index | `save()`/`load()` in InvertedIndex (text-based format) |
| File watching | Background thread polls `last_write_time` every N seconds |
| Search suggestions | Sorted term cache + `std::lower_bound` prefix search |
| Statistics | `stats` command shows files, words, top terms, build time |

---

## Future Improvements

- [ ] TF-IDF scoring for better relevance ranking
- [ ] Regex search support
- [ ] Wildcard matching (`thread*`)
- [ ] Index compression (delta encoding for positions)
- [ ] Parallel search for multi-keyword queries
- [ ] inotify/ReadDirectoryChangesW for true event-driven file watching
- [ ] Web UI with WebSocket-based live search
- [ ] Distributed indexing across multiple nodes

---

## Resume Bullets

> **Parallel File Search Engine** | C++17, STL, Multithreading, File System
>
> • Built a multithreaded file indexing and search engine that recursively scanned directory trees and constructed an inverted index for keyword-based retrieval across large file collections.
>
> • Implemented producer-consumer task scheduling and thread-safe indexing using `std::mutex`, `std::condition_variable`, and `std::shared_mutex`, enabling concurrent file processing and ranked search results with no busy-waiting.
