cmake_minimum_required(VERSION 3.20)

project(MemoryManager LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(MEMORY_MANAGER_ENABLE_ASAN "Build with AddressSanitizer" OFF)

if(MEMORY_MANAGER_ENABLE_ASAN)
    add_compile_options(-fsanitize=address -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address)
endif()

add_library(memory_manager
    src/alignment.cpp
    src/arena_resource.cpp
    src/hybrid_arena.cpp
    src/memory_pool.cpp
)

target_include_directories(memory_manager
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_options(memory_manager
    PRIVATE
        -Wall
        -Wextra
        -Wpedantic
)

add_executable(hybrid_memory_manager
    examples/hybrid_memory_manager.cpp
)

target_link_libraries(hybrid_memory_manager
    PRIVATE
        memory_manager
)

add_executable(arena_demo
    examples/arena_demo.cpp
)

target_link_libraries(arena_demo
    PRIVATE
        memory_manager
)

add_executable(hybrid_arena_demo
    examples/hybrid_arena_demo.cpp
)

target_link_libraries(hybrid_arena_demo
    PRIVATE
        memory_manager
)

add_executable(allocation_benchmark
    benchmarks/allocation_benchmark.cpp
)

target_link_libraries(allocation_benchmark
    PRIVATE
        memory_manager
)

add_executable(arena_tests
    tests/arena_tests.cpp
)

target_link_libraries(arena_tests
    PRIVATE
        memory_manager
)

add_executable(hybrid_arena_tests
    tests/hybrid_arena_tests.cpp
)

target_link_libraries(hybrid_arena_tests
    PRIVATE
        memory_manager
)

add_executable(memory_pool_tests
    tests/memory_pool_tests.cpp
)

target_link_libraries(memory_pool_tests
    PRIVATE
        memory_manager
)

enable_testing()
add_test(NAME arena_tests COMMAND arena_tests)
add_test(NAME hybrid_arena_tests COMMAND hybrid_arena_tests)
add_test(NAME memory_pool_tests COMMAND memory_pool_tests)
