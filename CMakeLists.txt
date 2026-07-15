cmake_minimum_required(VERSION 3.16)
project(ParallelFileSearchEngine VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Compiler flags
add_compile_options(-Wall -Wextra -Werror)

# Optional: AddressSanitizer
option(ENABLE_ASAN "Enable AddressSanitizer" OFF)
if(ENABLE_ASAN)
    add_compile_options(-fsanitize=address -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=address)
endif()

find_package(Threads REQUIRED)

# Source files shared between main executable and tests
set(SOURCES
    src/engine.cpp
    src/crawler.cpp
    src/thread_pool.cpp
    src/task_queue.cpp
    src/parser.cpp
    src/tokenizer.cpp
    src/inverted_index.cpp
    src/search_engine.cpp
    src/ranking_engine.cpp
    src/benchmark.cpp
    src/utils.cpp
)

# Include directories
include_directories(include)

# Main executable
add_executable(pfse src/main.cpp ${SOURCES})
target_link_libraries(pfse Threads::Threads)

# Test executable (self-contained)
add_executable(pfse_tests tests/test_runner.cpp ${SOURCES})
target_link_libraries(pfse_tests Threads::Threads)
target_include_directories(pfse_tests PRIVATE include)

# Optional: GoogleTest
option(USE_GTEST "Use GoogleTest for unit tests" OFF)
if(USE_GTEST)
    include(FetchContent)
    FetchContent_Declare(
        googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
    )
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
    enable_testing()
    target_link_libraries(pfse_tests GTest::gtest_main)
    include(GoogleTest)
    gtest_discover_tests(pfse_tests)
endif()
