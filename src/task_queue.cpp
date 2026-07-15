// task_queue.cpp
// ThreadSafeQueue is a fully templated header-only class.
// This file exists to satisfy the build system and can hold
// explicit instantiation declarations if needed in the future.

#include "task_queue.h"
#include <filesystem>

// Explicit instantiation for the path queue used by the crawler
template class ThreadSafeQueue<std::filesystem::path>;
